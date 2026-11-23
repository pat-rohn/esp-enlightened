#include "domain/ha_lamp.h"

#include <ArduinoJson.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

#include "domain/configuration_codec.h"
#include "domain/light_command.h"

using configuration::Configuration;
using configuration::SunriseSettings;
using configuration::Time;
using configuration::WakeLightSettings;
using configuration::WakeSwitch;

namespace ha_lamp
{
    namespace
    {
        struct Day
        {
            configuration::weekday_t weekday;
            const char *name;  // as in the config
            const char *field; // in topics and object ids
        };
        constexpr Day kDays[] = {
            {configuration::Monday, "Monday", "monday"},
            {configuration::Tuesday, "Tuesday", "tuesday"},
            {configuration::Wednesday, "Wednesday", "wednesday"},
            {configuration::Thursday, "Thursday", "thursday"},
            {configuration::Friday, "Friday", "friday"},
            {configuration::Saturday, "Saturday", "saturday"},
            {configuration::Sunday, "Sunday", "sunday"},
        };

        const char *const kWakeStates[] = {"off", "red", "orange", "green"};
        const char *const kWakeStatuses[] = {"disabled", "no-clock", "off", "red", "orange", "green"};
        const char *const kAlarmEvents[] = {"sunrise_started", "sunrise_finished", "sunrise_stopped"};

        constexpr int kSunriseMinutesMin = 1;
        constexpr int kSunriseMinutesMax = 120;
        constexpr size_t kScheduleLineMax = 255; // HA's limit for a text entity

        String toString(const JsonDocument &doc)
        {
            String text;
            serializeJson(doc, text);
            return text;
        }

        long secondsOf(const Time &time)
        {
            return static_cast<long>(time.Hours) * 3600 + time.Minutes * 60;
        }

        std::vector<WakeSwitch> sorted(std::vector<WakeSwitch> schedule)
        {
            std::stable_sort(schedule.begin(), schedule.end(),
                             [](const WakeSwitch &a, const WakeSwitch &b)
                             { return secondsOf(a.At) < secondsOf(b.At); });
            return schedule;
        }

        bool wakeStateOf(const std::string &name, int &state)
        {
            for (int i = 0; i < 4; ++i)
            {
                if (name == kWakeStates[i])
                {
                    state = i; // WakeOff .. WakeGreen
                    return true;
                }
            }
            return false;
        }

        std::string trim(const std::string &text)
        {
            size_t begin = 0;
            size_t end = text.size();
            while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
            {
                ++begin;
            }
            while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
            {
                --end;
            }
            return text.substr(begin, end - begin);
        }

        bool parseSwitch(const String &payload, bool &on)
        {
            if (payload == "ON")
            {
                on = true;
                return true;
            }
            if (payload == "OFF")
            {
                on = false;
                return true;
            }
            return false;
        }

        // A whole number in [min, max]; HA's number entity may send "50.0".
        bool parseWhole(const String &payload, int min, int max, int &value)
        {
            const std::string text = trim(payload.c_str());
            if (text.empty())
            {
                return false;
            }
            char *end = nullptr;
            const double number = std::strtod(text.c_str(), &end);
            if (end == nullptr || *end != '\0' || !std::isfinite(number) ||
                std::fabs(number - std::round(number)) > 1e-6)
            {
                return false;
            }
            const double rounded = std::round(number);
            if (rounded < min || rounded > max)
            {
                return false;
            }
            value = static_cast<int>(rounded);
            return true;
        }

        Command ignored(const String &reason)
        {
            Command command;
            command.reason = reason;
            return command;
        }

        Command stage(const JsonDocument &patch)
        {
            Command command;
            command.action = Action::StageConfig;
            command.config = toString(patch);
            return command;
        }

        Command simple(Action action)
        {
            Command command;
            command.action = action;
            return command;
        }

        // The device block and availability for one entity, its own topics added
        // by the caller.
        JsonDocument base(const ha::DeviceInfo &device, const String &objectId, const char *name)
        {
            return ha::entity(device, objectId, name);
        }

        void addOptions(JsonDocument &doc, const char *key, const char *const *values, size_t count)
        {
            JsonArray options = doc[key].to<JsonArray>();
            for (size_t i = 0; i < count; ++i)
            {
                options.add(values[i]);
            }
        }

        Command translateAlarm(const String &field, const String &payload, const SunriseSettings &alarm)
        {
            JsonDocument patch;
            JsonObject sunrise = patch["SunriseSettings"].to<JsonObject>();
            if (field == "test")
            {
                return simple(Action::TestSunrise);
            }
            if (field == "stop")
            {
                return simple(Action::StopSunrise);
            }
            if (field == "enabled")
            {
                bool on = false;
                if (!parseSwitch(payload, on))
                {
                    return ignored("expected ON or OFF");
                }
                if (on == alarm.IsActivated)
                {
                    return ignored("unchanged");
                }
                sunrise["IsActivated"] = on;
                return stage(patch);
            }
            if (field == "duration")
            {
                int minutes = 0;
                if (!parseWhole(payload, kSunriseMinutesMin, kSunriseMinutesMax, minutes))
                {
                    return ignored("expected minutes 1..120");
                }
                if (std::fabs(alarm.SunriseLightTime - minutes) < 1e-9)
                {
                    return ignored("unchanged");
                }
                sunrise["SunriseLightTime"] = minutes;
                return stage(patch);
            }
            for (const Day &day : kDays)
            {
                const configuration::AlarmWeekday &current = alarm.DaySettings.at(day.weekday);
                if (field == day.field)
                {
                    bool on = false;
                    if (!parseSwitch(payload, on))
                    {
                        return ignored("expected ON or OFF");
                    }
                    if (on == current.IsActive)
                    {
                        return ignored("unchanged");
                    }
                    sunrise[day.name].to<JsonObject>()["IsActive"] = on;
                    return stage(patch);
                }
                if (field == (String(day.field) + "_time").c_str())
                {
                    Time time;
                    const std::string text = trim(payload.c_str());
                    if (!configuration::parseTimeOfDay(text.c_str(), time))
                    {
                        return ignored("expected HH:MM");
                    }
                    if (time.Hours == current.AlarmTime.Hours && time.Minutes == current.AlarmTime.Minutes)
                    {
                        return ignored("unchanged");
                    }
                    sunrise[day.name].to<JsonObject>()["AlarmTime"] = configuration::formatTimeOfDay(time);
                    return stage(patch);
                }
            }
            return ignored("unknown alarm field");
        }

        Command translateWakeLight(const String &field, const String &payload, const Configuration &current)
        {
            JsonDocument patch;
            JsonObject wake = patch["WakeLight"].to<JsonObject>();
            if (field == "leds")
            {
                const int max = std::max(0, std::min(current.NumberOfLEDs, configuration::kLedsMax));
                int leds = 0;
                if (!parseWhole(payload, 0, max, leds))
                {
                    return ignored("expected 0.." + String(max));
                }
                if (leds == current.WakeLight.Leds)
                {
                    return ignored("unchanged");
                }
                wake["Leds"] = leds;
                return stage(patch);
            }
            if (field == "schedule")
            {
                std::vector<WakeSwitch> schedule;
                String error;
                if (!parseSchedule(payload, schedule, &error))
                {
                    return ignored(error);
                }
                if (formatSchedule(schedule) == formatSchedule(current.WakeLight.Schedule).c_str())
                {
                    return ignored("unchanged");
                }
                JsonArray entries = wake["Schedule"].to<JsonArray>();
                for (const WakeSwitch &entry : schedule)
                {
                    JsonObject item = entries.add<JsonObject>();
                    item["At"] = configuration::formatTimeOfDay(entry.At);
                    item["State"] = kWakeStates[entry.State];
                    item["FadeMinutes"] = entry.FadeMinutes;
                }
                return stage(patch);
            }
            return ignored("unknown wake light field");
        }

        Command translateDisplay(const String &field, const String &payload,
                                 const configuration::DisplaySettings &display)
        {
            const char *key = nullptr;
            int currentValue = 0;
            if (field == "brightness")
            {
                key = "DisplayBrightness";
                currentValue = display.Brightness;
            }
            else if (field == "night_brightness")
            {
                key = "DisplayNightBrightness";
                currentValue = display.NightBrightness;
            }
            else
            {
                return ignored("unknown display field");
            }
            int value = 0;
            if (!parseWhole(payload, 0, 100, value))
            {
                return ignored("expected 0..100");
            }
            if (value == currentValue)
            {
                return ignored("unchanged");
            }
            JsonDocument patch;
            patch[key] = value;
            return stage(patch);
        }
    }

    String stateTopic(const String &device, const char *group)
    {
        return "iotedge/" + device + "/" + group + "/state";
    }

    String commandTopic(const String &device, const char *group, const char *field)
    {
        return "iotedge/" + device + "/" + group + "/" + field + "/set";
    }

    String commandFilter(const String &device)
    {
        return "iotedge/" + device + "/+/+/set";
    }

    String eventTopic(const String &device)
    {
        return "iotedge/" + device + "/alarm/event";
    }

    String buttonTopic(const String &device, int button)
    {
        return "iotedge/" + device + "/button/" + String(button);
    }

    String lightCommandTopic(const String &lightTopic)
    {
        return lightTopic + "json/set";
    }

    String lightStateTopic(const String &lightTopic)
    {
        return lightTopic + "json/status";
    }

    std::vector<ha::Message> discovery(const ha::DeviceInfo &device, const Features &features)
    {
        std::vector<ha::Message> messages;
        const String &id = device.id;

        // Device commands: always there.
        {
            JsonDocument restart = base(device, "restart", "Restart");
            restart["command_topic"] = commandTopic(id, "device", "restart");
            restart["device_class"] = "restart";
            restart["entity_category"] = "config";
            messages.push_back(ha::discovery("button", device, "restart", restart));
        }

        const int buttons[] = {features.button1 ? 1 : 0, features.button2 ? 2 : 0};
        for (const int button : buttons)
        {
            if (button == 0)
            {
                continue;
            }
            const String objectId = "button_" + String(button);
            JsonDocument trigger;
            trigger["automation_type"] = "trigger";
            trigger["topic"] = buttonTopic(id, button);
            trigger["type"] = "button_short_press";
            trigger["subtype"] = objectId;
            trigger["payload"] = "short_press";
            ha::addDevice(trigger, device);
            // Triggers have no availability.
            trigger.remove("availability_topic");
            trigger.remove("payload_available");
            trigger.remove("payload_not_available");
            messages.push_back(ha::discovery("device_automation", device, objectId, trigger));
        }

        if (features.co2Calibration)
        {
            messages.push_back(co2CalibrationDiscovery(device));
        }

        if (features.display)
        {
            const String displayState = stateTopic(id, "display");
            const struct
            {
                const char *field;
                const char *name;
            } numbers[] = {{"brightness", "Display brightness"},
                           {"night_brightness", "Display night brightness"}};
            for (const auto &number : numbers)
            {
                const String objectId = String("display_") + number.field;
                JsonDocument doc = base(device, objectId, number.name);
                doc["state_topic"] = displayState;
                doc["value_template"] = String("{{ value_json.") +
                                        (strcmp(number.field, "brightness") == 0 ? "Brightness" : "NightBrightness") +
                                        " }}";
                doc["command_topic"] = commandTopic(id, "display", number.field);
                doc["min"] = 0;
                doc["max"] = 100;
                doc["step"] = 1;
                doc["unit_of_measurement"] = "%";
                doc["mode"] = "slider";
                doc["entity_category"] = "config";
                messages.push_back(ha::discovery("number", device, objectId, doc));
            }
        }

        if (features.numberOfLeds <= 0)
        {
            return messages;
        }

        // The light itself.
        if (!features.lightTopic.isEmpty())
        {
            JsonDocument light = base(device, "light", "Light");
            light["schema"] = "json";
            light["command_topic"] = lightCommandTopic(features.lightTopic);
            light["state_topic"] = lightStateTopic(features.lightTopic);
            light["brightness"] = true;
            light["brightness_scale"] = 100;
            light["supported_color_modes"].to<JsonArray>().add("rgb");
            light["effect"] = true;
            JsonArray effects = light["effect_list"].to<JsonArray>();
            for (const light_effect::Effect &effect : light_effect::kEffects)
            {
                effects.add(effect.name);
            }
            messages.push_back(ha::discovery("light", device, "light", light));
        }

        // Alarm.
        const String alarmState = stateTopic(id, "alarm");
        {
            JsonDocument doc = base(device, "alarm", "Alarm");
            doc["state_topic"] = alarmState;
            doc["value_template"] = "{{ 'ON' if value_json.Enabled else 'OFF' }}";
            doc["command_topic"] = commandTopic(id, "alarm", "enabled");
            doc["icon"] = "mdi:alarm";
            messages.push_back(ha::discovery("switch", device, "alarm", doc));
        }
        for (const Day &day : kDays)
        {
            const String switchId = String("alarm_") + day.field;
            JsonDocument active = base(device, switchId, day.name);
            active["state_topic"] = alarmState;
            active["value_template"] = String("{{ 'ON' if value_json.") + day.name + ".On else 'OFF' }}";
            active["command_topic"] = commandTopic(id, "alarm", day.field);
            active["icon"] = "mdi:calendar-check";
            active["entity_category"] = "config";
            messages.push_back(ha::discovery("switch", device, switchId, active));

            const String timeId = switchId + "_time";
            const String timeName = String(day.name) + " time";
            JsonDocument time = base(device, timeId, timeName.c_str());
            time["state_topic"] = alarmState;
            time["value_template"] = String("{{ value_json.") + day.name + ".Time }}";
            time["command_topic"] = commandTopic(id, "alarm", (String(day.field) + "_time").c_str());
            time["pattern"] = "^([01]?[0-9]|2[0-3]):[0-5][0-9]$";
            time["min"] = 4;
            time["max"] = 5;
            time["icon"] = "mdi:clock-outline";
            time["entity_category"] = "config";
            messages.push_back(ha::discovery("text", device, timeId, time));
        }
        {
            JsonDocument doc = base(device, "sunrise_duration", "Sunrise duration");
            doc["state_topic"] = alarmState;
            doc["value_template"] = "{{ value_json.Duration }}";
            doc["command_topic"] = commandTopic(id, "alarm", "duration");
            doc["min"] = kSunriseMinutesMin;
            doc["max"] = kSunriseMinutesMax;
            doc["step"] = 1;
            doc["unit_of_measurement"] = "min";
            doc["mode"] = "box";
            doc["entity_category"] = "config";
            messages.push_back(ha::discovery("number", device, "sunrise_duration", doc));
        }
        {
            JsonDocument doc = base(device, "sunrise_running", "Sunrise running");
            doc["state_topic"] = alarmState;
            doc["value_template"] = "{{ 'ON' if value_json.Running else 'OFF' }}";
            doc["icon"] = "mdi:weather-sunset-up";
            messages.push_back(ha::discovery("binary_sensor", device, "sunrise_running", doc));
        }
        {
            JsonDocument doc = base(device, "next_alarm", "Next alarm");
            doc["state_topic"] = alarmState;
            // "None" makes the sensor unknown when no alarm is set.
            doc["value_template"] = "{{ value_json.Next if value_json.Next else 'None' }}";
            doc["device_class"] = "timestamp";
            messages.push_back(ha::discovery("sensor", device, "next_alarm", doc));
        }
        {
            JsonDocument doc = base(device, "sunrise_test", "Test sunrise");
            doc["command_topic"] = commandTopic(id, "alarm", "test");
            doc["icon"] = "mdi:weather-sunset-up";
            doc["entity_category"] = "config";
            messages.push_back(ha::discovery("button", device, "sunrise_test", doc));
        }
        {
            JsonDocument doc = base(device, "sunrise_stop", "Stop sunrise");
            doc["command_topic"] = commandTopic(id, "alarm", "stop");
            doc["icon"] = "mdi:stop";
            messages.push_back(ha::discovery("button", device, "sunrise_stop", doc));
        }
        {
            JsonDocument doc = base(device, "sunrise_event", "Sunrise");
            doc["state_topic"] = eventTopic(id);
            addOptions(doc, "event_types", kAlarmEvents, 3);
            doc["icon"] = "mdi:weather-sunset-up";
            messages.push_back(ha::discovery("event", device, "sunrise_event", doc));
        }

        // Wake light.
        const String wakeState = stateTopic(id, "wakelight");
        {
            JsonDocument doc = base(device, "wake_light", "Wake light");
            doc["state_topic"] = wakeState;
            doc["value_template"] = "{{ value_json.State }}";
            doc["device_class"] = "enum";
            addOptions(doc, "options", kWakeStatuses, 6);
            doc["json_attributes_topic"] = wakeState;
            doc["json_attributes_template"] =
                "{{ {'fading': value_json.Fading, 'next': value_json.Next} | tojson }}";
            doc["icon"] = "mdi:traffic-light";
            messages.push_back(ha::discovery("sensor", device, "wake_light", doc));
        }
        {
            JsonDocument doc = base(device, "wake_light_schedule", "Wake light schedule");
            doc["state_topic"] = wakeState;
            doc["value_template"] = "{{ value_json.Schedule }}";
            doc["command_topic"] = commandTopic(id, "wakelight", "schedule");
            doc["max"] = static_cast<int>(kScheduleLineMax);
            doc["icon"] = "mdi:calendar-clock";
            doc["entity_category"] = "config";
            messages.push_back(ha::discovery("text", device, "wake_light_schedule", doc));
        }
        {
            JsonDocument doc = base(device, "wake_light_leds", "Wake light LEDs");
            doc["state_topic"] = wakeState;
            doc["value_template"] = "{{ value_json.Leds }}";
            doc["command_topic"] = commandTopic(id, "wakelight", "leds");
            doc["min"] = 0;
            doc["max"] = std::min(features.numberOfLeds, configuration::kLedsMax);
            doc["step"] = 1;
            doc["mode"] = "box";
            doc["entity_category"] = "config";
            messages.push_back(ha::discovery("number", device, "wake_light_leds", doc));
        }
        return messages;
    }

    ha::Message co2CalibrationDiscovery(const ha::DeviceInfo &device)
    {
        JsonDocument doc = base(device, "calibrate_co2", "Calibrate CO2 (fresh air)");
        doc["command_topic"] = commandTopic(device.id, "device", "calibrate_co2");
        doc["icon"] = "mdi:molecule-co2";
        doc["entity_category"] = "config";
        return ha::discovery("button", device, "calibrate_co2", doc);
    }

    String alarmState(const SunriseSettings &settings, bool running, const String &nextAlarm)
    {
        JsonDocument doc;
        doc["Enabled"] = settings.IsActivated;
        doc["Duration"] = settings.SunriseLightTime;
        doc["Running"] = running;
        if (nextAlarm.isEmpty())
        {
            doc["Next"] = nullptr;
        }
        else
        {
            doc["Next"] = nextAlarm;
        }
        for (const Day &day : kDays)
        {
            const configuration::AlarmWeekday &setting = settings.DaySettings.at(day.weekday);
            JsonObject entry = doc[day.name].to<JsonObject>();
            entry["On"] = setting.IsActive;
            entry["Time"] = configuration::formatTimeOfDay(setting.AlarmTime);
        }
        return toString(doc);
    }

    String wakeLightState(const WakeLightSettings &settings, const char *status, bool fading,
                          long secondOfDay)
    {
        JsonDocument doc;
        doc["State"] = status;
        doc["Fading"] = fading;
        doc["Leds"] = settings.Leds;
        doc["Schedule"] = formatSchedule(settings.Schedule);
        const std::vector<WakeSwitch> schedule = sorted(settings.Schedule);
        if (secondOfDay < 0 || schedule.empty())
        {
            doc["Next"] = nullptr;
        }
        else
        {
            const WakeSwitch *next = &schedule.front();
            for (const WakeSwitch &entry : schedule)
            {
                if (secondsOf(entry.At) > secondOfDay % (24L * 3600))
                {
                    next = &entry;
                    break;
                }
            }
            doc["Next"] = configuration::formatTimeOfDay(next->At) + " " + kWakeStates[next->State];
        }
        return toString(doc);
    }

    String displayState(const configuration::DisplaySettings &display)
    {
        JsonDocument doc;
        doc["Brightness"] = display.Brightness;
        doc["NightBrightness"] = display.NightBrightness;
        return toString(doc);
    }

    String alarmEvent(const char *eventType, bool test)
    {
        JsonDocument doc;
        doc["event_type"] = eventType;
        doc["test"] = test;
        return toString(doc);
    }

    String formatSchedule(const std::vector<WakeSwitch> &schedule)
    {
        String line;
        for (const WakeSwitch &entry : sorted(schedule))
        {
            if (!line.isEmpty())
            {
                line += ", ";
            }
            line += configuration::formatTimeOfDay(entry.At) + " " +
                    kWakeStates[std::max(0, std::min(3, entry.State))];
            if (entry.FadeMinutes > 0)
            {
                line += " " + String(entry.FadeMinutes);
            }
        }
        return line;
    }

    bool parseSchedule(const String &line, std::vector<WakeSwitch> &out, String *error)
    {
        const auto fail = [error](const String &reason)
        {
            if (error != nullptr)
            {
                *error = reason;
            }
            return false;
        };
        const std::string text = line.c_str();
        if (text.size() > kScheduleLineMax)
        {
            return fail("schedule: longer than 255 characters");
        }
        std::vector<WakeSwitch> entries;
        if (trim(text).empty())
        {
            out = entries;
            return true;
        }
        size_t start = 0;
        while (start <= text.size())
        {
            size_t comma = text.find(',', start);
            if (comma == std::string::npos)
            {
                comma = text.size();
            }
            const std::string part = trim(text.substr(start, comma - start));
            start = comma + 1;

            std::vector<std::string> tokens;
            size_t pos = 0;
            while (pos < part.size())
            {
                while (pos < part.size() && std::isspace(static_cast<unsigned char>(part[pos])))
                {
                    ++pos;
                }
                size_t end = pos;
                while (end < part.size() && !std::isspace(static_cast<unsigned char>(part[end])))
                {
                    ++end;
                }
                if (end > pos)
                {
                    tokens.push_back(part.substr(pos, end - pos));
                }
                pos = end;
            }
            if (tokens.size() < 2 || tokens.size() > 3)
            {
                return fail(String("schedule: expected \"HH:MM state [fade]\", got \"") + part.c_str() + "\"");
            }
            WakeSwitch entry;
            if (!configuration::parseTimeOfDay(tokens[0].c_str(), entry.At))
            {
                return fail(String("schedule: bad time \"") + tokens[0].c_str() + "\"");
            }
            std::string state = tokens[1];
            std::transform(state.begin(), state.end(), state.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (!wakeStateOf(state, entry.State))
            {
                return fail(String("schedule: state must be off, red, orange or green, got \"") +
                            tokens[1].c_str() + "\"");
            }
            entry.FadeMinutes = 0;
            if (tokens.size() == 3)
            {
                int fade = 0;
                if (!parseWhole(String(tokens[2].c_str()), 0, configuration::kWakeFadeMinutesMax, fade))
                {
                    return fail(String("schedule: fade must be 0..120 minutes, got \"") + tokens[2].c_str() + "\"");
                }
                entry.FadeMinutes = fade;
            }
            for (const WakeSwitch &other : entries)
            {
                if (secondsOf(other.At) == secondsOf(entry.At))
                {
                    return fail("schedule: two entries at " + configuration::formatTimeOfDay(entry.At));
                }
            }
            entries.push_back(entry);
            if (static_cast<int>(entries.size()) > configuration::kWakeSwitchesMax)
            {
                return fail("schedule: at most " + String(configuration::kWakeSwitchesMax) + " entries");
            }
            if (comma == text.size())
            {
                break;
            }
        }
        out = sorted(entries);
        return true;
    }

    long secondsToNextAlarm(const SunriseSettings &settings, int weekday, long secondOfDay)
    {
        if (!settings.IsActivated || secondOfDay < 0 || weekday < 0 || weekday > 6)
        {
            return -1;
        }
        for (int days = 0; days <= 7; ++days)
        {
            const auto day = static_cast<configuration::weekday_t>((weekday + days) % 7);
            const configuration::AlarmWeekday &setting = settings.DaySettings.at(day);
            if (!setting.IsActive)
            {
                continue;
            }
            const long until = days * 24L * 3600 + secondsOf(setting.AlarmTime) - secondOfDay;
            if (until > 0)
            {
                return until;
            }
        }
        return -1;
    }

    String isoUtc(time_t time)
    {
        struct tm utc;
        gmtime_r(&time, &utc);
        char buffer[32];
        strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S+00:00", &utc);
        return String(buffer);
    }

    Command translate(const String &device, const String &topic, const String &payload,
                      const Configuration &current)
    {
        const std::string prefix = std::string("iotedge/") + device.c_str() + "/";
        const std::string suffix = "/set";
        const std::string text = topic.c_str();
        if (text.size() <= prefix.size() + suffix.size() || text.compare(0, prefix.size(), prefix) != 0 ||
            text.compare(text.size() - suffix.size(), suffix.size(), suffix) != 0)
        {
            return ignored("not a command topic");
        }
        const std::string middle = text.substr(prefix.size(), text.size() - prefix.size() - suffix.size());
        const size_t slash = middle.find('/');
        if (slash == std::string::npos || middle.find('/', slash + 1) != std::string::npos)
        {
            return ignored("not a command topic");
        }
        const String group = String(middle.substr(0, slash).c_str());
        const String field = String(middle.substr(slash + 1).c_str());

        if (group == "device")
        {
            if (field == "restart")
            {
                return simple(Action::Restart);
            }
            if (field == "calibrate_co2")
            {
                return simple(Action::CalibrateCo2);
            }
            return ignored("unknown device field");
        }
        if (group == "display")
        {
            if (current.Display.Type == configuration::DisplayNone)
            {
                return ignored("no display");
            }
            return translateDisplay(field, payload, current.Display);
        }
        if (current.NumberOfLEDs <= 0)
        {
            return ignored("no LEDs");
        }
        if (group == "alarm")
        {
            return translateAlarm(field, payload, current.AlarmSettings);
        }
        if (group == "wakelight")
        {
            return translateWakeLight(field, payload, current);
        }
        return ignored("unknown group");
    }
}
