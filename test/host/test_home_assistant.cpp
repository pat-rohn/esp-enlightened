#include <ArduinoJson.h>
#include <unity.h>

#include <set>
#include <string>

#include "Arduino.h"
#include "domain/configuration_codec.h"
#include "domain/light_command.h"

#include "../../../lib/uplink/src/ha_discovery.cpp"
#include "../../../lib/uplink/src/mqtt_router.cpp"
#include "../../../lib/lamp/src/domain/ha_lamp.cpp"

// Home Assistant over MQTT: the router, discovery payloads, state JSON and the
// translation of HA commands into partial config documents. The commands are
// fed back through the real config codec, as stageConfig() does on the device.

using configuration::Configuration;
using configuration::Time;
using configuration::WakeSwitch;
using ha_lamp::Action;

namespace
{
    ha::DeviceInfo device()
    {
        ha::DeviceInfo info;
        info.id = "AnnaLight";
        info.swVersion = "2026-11-23-abc1234";
        info.model = "Espressif ESP32 Dev Module";
        info.hwVersion = "ESP32-D0WD-V3 rev3";
        info.ip = "192.168.1.105";
        info.mac = "AA:BB:CC:DD:EE:FF";
        return info;
    }

    ha_lamp::Features fullLamp()
    {
        ha_lamp::Features features;
        features.numberOfLeds = 30;
        features.lightTopic = "frick/AnnaLight/";
        features.display = true;
        features.co2Calibration = true;
        features.button1 = true;
        features.button2 = true;
        return features;
    }

    Configuration lampConfig()
    {
        Configuration config;
        config.SensorID = "AnnaLight";
        config.NumberOfLEDs = 30;
        config.AlarmSettings.IsActivated = false;
        config.AlarmSettings.SunriseLightTime = 20.0;
        for (auto &day : config.AlarmSettings.DaySettings)
        {
            day.second.AlarmTime = Time(8, 30);
            day.second.IsActive = false;
        }
        return config;
    }

    JsonDocument parse(const String &text)
    {
        JsonDocument doc;
        TEST_ASSERT_EQUAL_MESSAGE(DeserializationError::Ok, deserializeJson(doc, text.c_str()).code(), text.c_str());
        return doc;
    }

    // What the device would hold after staging the command's document.
    Configuration applied(const ha_lamp::Command &command, const Configuration &current)
    {
        TEST_ASSERT_TRUE(command.action == Action::StageConfig);
        String error;
        auto result = configuration::deserializeConfig(command.config.c_str(), current,
                                                       configuration::ParseMode::Strict, &error);
        TEST_ASSERT_TRUE_MESSAGE(result.first, error.c_str());
        return result.second;
    }

    ha_lamp::Command send(const char *field, const char *payload, const char *group = "alarm",
                          const Configuration &config = lampConfig())
    {
        return ha_lamp::translate("AnnaLight", ha_lamp::commandTopic("AnnaLight", group, field), payload, config);
    }

    bool endsWith(const std::string &text, const std::string &suffix)
    {
        return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    class RecordingPublisher : public ha::Publisher
    {
    public:
        int failAt = -1;
        std::vector<ha::Message> sent;
        bool publish(const String &topic, const String &payload, bool retain) override
        {
            if (static_cast<int>(sent.size()) == failAt)
            {
                return false;
            }
            ha::Message message;
            message.topic = topic;
            message.payload = payload;
            message.retain = retain;
            sent.push_back(message);
            return true;
        }
    };
}

// --- Router -------------------------------------------------------------------

void test_router_matches_mqtt_filters()
{
    using uplink::MqttRouter;
    TEST_ASSERT_TRUE(MqttRouter::matches("homeassistant/status", "homeassistant/status"));
    TEST_ASSERT_FALSE(MqttRouter::matches("homeassistant/status", "homeassistant/statuses"));
    TEST_ASSERT_TRUE(MqttRouter::matches("iotedge/A/+/+/set", "iotedge/A/alarm/enabled/set"));
    TEST_ASSERT_FALSE(MqttRouter::matches("iotedge/A/+/+/set", "iotedge/A/alarm/set"));
    TEST_ASSERT_FALSE(MqttRouter::matches("iotedge/A/+/+/set", "iotedge/B/alarm/enabled/set"));
    TEST_ASSERT_FALSE(MqttRouter::matches("iotedge/A/+/+/set", "iotedge/A/alarm/enabled/set/x"));
    TEST_ASSERT_TRUE(MqttRouter::matches("iotedge/#", "iotedge/A/alarm/enabled/set"));
    TEST_ASSERT_TRUE(MqttRouter::matches("json/set", "json/set"));
    TEST_ASSERT_TRUE(MqttRouter::matches("frick/AnnaLight/json/set", "frick/AnnaLight/json/set"));
    TEST_ASSERT_FALSE(MqttRouter::matches("frick/AnnaLight/json/set", "frick/FlameLight/json/set"));
}

void test_router_hands_out_queued_messages_in_order_to_the_first_match()
{
    uplink::MqttRouter router;
    std::vector<std::string> seen;
    router.add("a/+", [&](const String &topic, const String &payload)
               { seen.push_back(std::string("plus:") + topic.c_str() + "=" + payload.c_str()); });
    router.add("a/b", [&](const String &, const String &)
               { seen.push_back("exact"); });
    router.enqueue("a/b", "1");
    router.enqueue("x/y", "2");
    router.enqueue("a/c", "3");
    TEST_ASSERT_EQUAL(0u, seen.size()); // nothing from inside the callback
    TEST_ASSERT_EQUAL(2u, router.dispatch());
    TEST_ASSERT_EQUAL(2u, seen.size());
    TEST_ASSERT_EQUAL_STRING("plus:a/b=1", seen[0].c_str());
    TEST_ASSERT_EQUAL_STRING("plus:a/c=3", seen[1].c_str());
    TEST_ASSERT_EQUAL(0u, router.dispatch());
}

void test_router_drops_messages_beyond_its_limits()
{
    uplink::MqttRouter router;
    int handled = 0;
    router.add("#", [&](const String &, const String &) { ++handled; });
    for (size_t i = 0; i < uplink::MqttRouter::kMaxQueued; ++i)
    {
        TEST_ASSERT_TRUE(router.enqueue("t", "x"));
    }
    TEST_ASSERT_FALSE(router.enqueue("t", "one too many"));
    TEST_ASSERT_FALSE(router.enqueue("u", String(std::string(uplink::MqttRouter::kMaxPayload + 1, 'x'))));
    router.dispatch();
    TEST_ASSERT_EQUAL(static_cast<int>(uplink::MqttRouter::kMaxQueued), handled);
}

// --- Shared discovery ------------------------------------------------------------

void test_device_block_links_the_page_and_the_mac()
{
    JsonDocument doc;
    ha::addDevice(doc, device());
    TEST_ASSERT_EQUAL_STRING("iotedge/AnnaLight/availability", doc["availability_topic"]);
    TEST_ASSERT_EQUAL_STRING("enlightened:AnnaLight", doc["device"]["identifiers"][0]);
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.105/", doc["device"]["configuration_url"]);
    TEST_ASSERT_EQUAL_STRING("mac", doc["device"]["connections"][0][0]);
    TEST_ASSERT_EQUAL_STRING("AA:BB:CC:DD:EE:FF", doc["device"]["connections"][0][1]);
    TEST_ASSERT_EQUAL_STRING("2026-11-23-abc1234", doc["device"]["sw_version"]);

    ha::DeviceInfo bare;
    bare.id = "Node";
    JsonDocument plain;
    ha::addDevice(plain, bare);
    TEST_ASSERT_EQUAL_STRING("esp-enlightened", plain["device"]["model"]);
    TEST_ASSERT_TRUE(plain["device"]["configuration_url"].isNull());
    TEST_ASSERT_TRUE(plain["device"]["connections"].isNull());
}

void test_measurement_discovery_expires_stale_readings()
{
    ha::Message message = ha::measurementDiscovery(device(), "Temperature", 90);
    TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/AnnaLight_Temperature/config", message.topic.c_str());
    TEST_ASSERT_TRUE(message.retain);
    JsonDocument doc = parse(message.payload);
    TEST_ASSERT_EQUAL_STRING("iotedge/AnnaLight/state/Temperature", doc["state_topic"]);
    TEST_ASSERT_EQUAL_STRING("enlightened_AnnaLight_Temperature", doc["unique_id"]);
    TEST_ASSERT_EQUAL_STRING("temperature", doc["device_class"]);
    TEST_ASSERT_EQUAL(90, doc["expire_after"].as<int>());

    JsonDocument never = parse(ha::measurementDiscovery(device(), "CO2", 0).payload);
    TEST_ASSERT_TRUE(never["expire_after"].isNull());
}

void test_health_discovery_keeps_connectivity_free_of_availability()
{
    const std::vector<ha::Message> messages = ha::healthDiscovery(device());
    TEST_ASSERT_EQUAL(7u, messages.size());
    JsonDocument connectivity = parse(messages[0].payload);
    TEST_ASSERT_EQUAL_STRING("homeassistant/binary_sensor/AnnaLight_connectivity/config", messages[0].topic.c_str());
    TEST_ASSERT_TRUE(connectivity["availability_topic"].isNull());
    TEST_ASSERT_EQUAL_STRING("iotedge/AnnaLight/availability", connectivity["state_topic"]);
    JsonDocument uptime = parse(messages[2].payload);
    TEST_ASSERT_EQUAL_STRING("iotedge/AnnaLight/availability", uptime["availability_topic"]);
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.105/", uptime["device"]["configuration_url"]);
}

void test_publish_all_stops_at_the_first_failure()
{
    RecordingPublisher publisher;
    publisher.failAt = 2;
    TEST_ASSERT_FALSE(ha::publishAll(publisher, ha::healthDiscovery(device())));
    TEST_ASSERT_EQUAL(2u, publisher.sent.size());
    RecordingPublisher ok;
    TEST_ASSERT_TRUE(ha::publishAll(ok, ha::healthDiscovery(device())));
    TEST_ASSERT_EQUAL(7u, ok.sent.size());
}

// --- Lamp discovery -------------------------------------------------------------

void test_lamp_entities_share_one_device_and_have_unique_ids()
{
    const std::vector<ha::Message> messages = ha_lamp::discovery(device(), fullLamp());
    std::set<std::string> ids;
    std::set<std::string> topics;
    for (const ha::Message &message : messages)
    {
        TEST_ASSERT_TRUE(message.retain);
        TEST_ASSERT_TRUE_MESSAGE(topics.insert(message.topic.c_str()).second, message.topic.c_str());
        JsonDocument doc = parse(message.payload);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("enlightened:AnnaLight", doc["device"]["identifiers"][0], message.topic.c_str());
        if (!doc["unique_id"].isNull())
        {
            TEST_ASSERT_TRUE_MESSAGE(ids.insert(doc["unique_id"].as<const char *>()).second, message.topic.c_str());
        }
    }
    // restart, 2 triggers, CO2, 2 display, light, alarm switch, 7 days x 2,
    // duration, running, next, test, stop, event, wake light x 3
    TEST_ASSERT_EQUAL(31u, messages.size());
}

void test_every_lamp_topic_is_one_the_device_handles_and_go_iotedge_ignores()
{
    const ha_lamp::Features features = fullLamp();
    const String filter = ha_lamp::commandFilter("AnnaLight");
    for (const ha::Message &message : ha_lamp::discovery(device(), features))
    {
        JsonDocument doc = parse(message.payload);
        for (const char *key : {"state_topic", "command_topic", "topic", "json_attributes_topic"})
        {
            const char *topic = doc[key].as<const char *>();
            if (topic == nullptr)
            {
                continue;
            }
            TEST_ASSERT_FALSE_MESSAGE(endsWith(topic, "/data"), topic);
            TEST_ASSERT_FALSE_MESSAGE(endsWith(topic, "/health"), topic);
        }
        const char *command = doc["command_topic"].as<const char *>();
        if (command != nullptr)
        {
            const bool handled = uplink::MqttRouter::matches(filter, command) ||
                                 ha_lamp::lightCommandTopic(features.lightTopic) == command;
            TEST_ASSERT_TRUE_MESSAGE(handled, command);
        }
    }
}

void test_a_device_without_leds_announces_only_device_entities()
{
    ha_lamp::Features features;
    features.button1 = true;
    const std::vector<ha::Message> messages = ha_lamp::discovery(device(), features);
    TEST_ASSERT_EQUAL(2u, messages.size());
    TEST_ASSERT_EQUAL_STRING("homeassistant/button/AnnaLight_restart/config", messages[0].topic.c_str());
    JsonDocument trigger = parse(messages[1].payload);
    TEST_ASSERT_EQUAL_STRING("homeassistant/device_automation/AnnaLight_button_1/config", messages[1].topic.c_str());
    TEST_ASSERT_EQUAL_STRING("trigger", trigger["automation_type"]);
    TEST_ASSERT_EQUAL_STRING("iotedge/AnnaLight/button/1", trigger["topic"]);
    TEST_ASSERT_EQUAL_STRING("button_short_press", trigger["type"]);
    TEST_ASSERT_EQUAL_STRING("short_press", trigger["payload"]);
    TEST_ASSERT_TRUE(trigger["availability_topic"].isNull());
}

void test_the_light_is_announced_with_its_effects_only_with_a_topic()
{
    ha_lamp::Features features = fullLamp();
    bool found = false;
    for (const ha::Message &message : ha_lamp::discovery(device(), features))
    {
        if (message.topic == "homeassistant/light/AnnaLight_light/config")
        {
            found = true;
            JsonDocument doc = parse(message.payload);
            TEST_ASSERT_EQUAL_STRING("json", doc["schema"]);
            TEST_ASSERT_EQUAL_STRING("frick/AnnaLight/json/set", doc["command_topic"]);
            TEST_ASSERT_EQUAL_STRING("frick/AnnaLight/json/status", doc["state_topic"]);
            TEST_ASSERT_EQUAL(100, doc["brightness_scale"].as<int>());
            TEST_ASSERT_EQUAL(4u, doc["effect_list"].size());
            TEST_ASSERT_EQUAL_STRING("solid", doc["effect_list"][0]);
        }
    }
    TEST_ASSERT_TRUE(found);

    features.lightTopic = "";
    for (const ha::Message &message : ha_lamp::discovery(device(), features))
    {
        TEST_ASSERT_FALSE(message.topic == "homeassistant/light/AnnaLight_light/config");
    }
}

// --- State ------------------------------------------------------------------------

void test_alarm_state_carries_every_entity_value()
{
    Configuration config = lampConfig();
    config.AlarmSettings.IsActivated = true;
    config.AlarmSettings.DaySettings[configuration::Tuesday] = configuration::AlarmWeekday();
    config.AlarmSettings.DaySettings[configuration::Tuesday].IsActive = true;
    config.AlarmSettings.DaySettings[configuration::Tuesday].AlarmTime = Time(6, 5);
    JsonDocument doc = parse(ha_lamp::alarmState(config.AlarmSettings, true, "2026-11-24T05:05:00+00:00"));
    TEST_ASSERT_TRUE(doc["Enabled"].as<bool>());
    TEST_ASSERT_TRUE(doc["Running"].as<bool>());
    TEST_ASSERT_EQUAL(20, doc["Duration"].as<int>());
    TEST_ASSERT_EQUAL_STRING("2026-11-24T05:05:00+00:00", doc["Next"]);
    TEST_ASSERT_TRUE(doc["Tuesday"]["On"].as<bool>());
    TEST_ASSERT_EQUAL_STRING("06:05", doc["Tuesday"]["Time"]);
    TEST_ASSERT_FALSE(doc["Monday"]["On"].as<bool>());

    // Present and null, so the template can tell "no alarm" from a missing key.
    const String none = ha_lamp::alarmState(config.AlarmSettings, false, "");
    TEST_ASSERT_TRUE(none.indexOf("\"Next\":null") >= 0);
}

void test_wake_light_state_names_the_next_switch()
{
    configuration::WakeLightSettings wake;
    wake.Leds = 2;
    wake.Schedule = {WakeSwitch(Time(19, 30), configuration::WakeRed, 15),
                     WakeSwitch(Time(7, 30), configuration::WakeGreen, 15)};
    JsonDocument morning = parse(ha_lamp::wakeLightState(wake, "red", false, 6 * 3600));
    TEST_ASSERT_EQUAL_STRING("red", morning["State"]);
    TEST_ASSERT_EQUAL(2, morning["Leds"].as<int>());
    TEST_ASSERT_EQUAL_STRING("07:30 green 15, 19:30 red 15", morning["Schedule"]);
    TEST_ASSERT_EQUAL_STRING("07:30 green", morning["Next"]);
    JsonDocument noon = parse(ha_lamp::wakeLightState(wake, "green", false, 12 * 3600));
    TEST_ASSERT_EQUAL_STRING("19:30 red", noon["Next"]);
    JsonDocument night = parse(ha_lamp::wakeLightState(wake, "red", false, 22 * 3600));
    TEST_ASSERT_EQUAL_STRING("07:30 green", night["Next"]);
    JsonDocument noClock = parse(ha_lamp::wakeLightState(wake, "no-clock", false, -1));
    TEST_ASSERT_TRUE(noClock["Next"].isNull());
}

void test_alarm_event_payload()
{
    JsonDocument doc = parse(ha_lamp::alarmEvent("sunrise_stopped", true));
    TEST_ASSERT_EQUAL_STRING("sunrise_stopped", doc["event_type"]);
    TEST_ASSERT_TRUE(doc["test"].as<bool>());
}

// --- Commands ---------------------------------------------------------------------

void test_alarm_switch_commands_stage_the_matching_config()
{
    const Configuration current = lampConfig();
    Configuration next = applied(send("enabled", "ON"), current);
    TEST_ASSERT_TRUE(next.AlarmSettings.IsActivated);

    next = applied(send("wednesday", "ON"), current);
    TEST_ASSERT_TRUE(next.AlarmSettings.DaySettings.at(configuration::Wednesday).IsActive);
    TEST_ASSERT_EQUAL(8, next.AlarmSettings.DaySettings.at(configuration::Wednesday).AlarmTime.Hours);
    TEST_ASSERT_FALSE(next.AlarmSettings.DaySettings.at(configuration::Thursday).IsActive);
    TEST_ASSERT_FALSE(next.AlarmSettings.IsActivated);
}

void test_alarm_time_commands_keep_the_other_days()
{
    const Configuration current = lampConfig();
    Configuration next = applied(send("friday_time", " 7:05 "), current);
    TEST_ASSERT_EQUAL(7, next.AlarmSettings.DaySettings.at(configuration::Friday).AlarmTime.Hours);
    TEST_ASSERT_EQUAL(5, next.AlarmSettings.DaySettings.at(configuration::Friday).AlarmTime.Minutes);
    TEST_ASSERT_EQUAL(8, next.AlarmSettings.DaySettings.at(configuration::Saturday).AlarmTime.Hours);
    TEST_ASSERT_EQUAL_STRING("{\"SunriseSettings\":{\"Friday\":{\"AlarmTime\":\"07:05\"}}}",
                             send("friday_time", "7:05").config.c_str());
}

void test_sunrise_duration_accepts_whole_minutes_in_range()
{
    const Configuration current = lampConfig();
    TEST_ASSERT_EQUAL_DOUBLE(15.0, applied(send("duration", "15.0"), current).AlarmSettings.SunriseLightTime);
    TEST_ASSERT_EQUAL_DOUBLE(120.0, applied(send("duration", "120"), current).AlarmSettings.SunriseLightTime);
    TEST_ASSERT_TRUE(send("duration", "0").action == Action::None);
    TEST_ASSERT_TRUE(send("duration", "121").action == Action::None);
    TEST_ASSERT_TRUE(send("duration", "12.5").action == Action::None);
    TEST_ASSERT_TRUE(send("duration", "abc").action == Action::None);
}

void test_bad_commands_change_nothing()
{
    const char *badTimes[] = {"25:00", "8:60", "abc", "", "7", "07:30:00", "-1:00"};
    for (const char *payload : badTimes)
    {
        TEST_ASSERT_TRUE_MESSAGE(send("monday_time", payload).action == Action::None, payload);
    }
    const char *badSwitches[] = {"on", "true", "1", "", "{\"state\":\"ON\"}"};
    for (const char *payload : badSwitches)
    {
        TEST_ASSERT_TRUE_MESSAGE(send("enabled", payload).action == Action::None, payload);
    }
    TEST_ASSERT_TRUE(send("funday", "ON").action == Action::None);
    TEST_ASSERT_TRUE(send("enabled", "ON", "nothing").action == Action::None);
    const Configuration config = lampConfig();
    TEST_ASSERT_TRUE(ha_lamp::translate("AnnaLight", "iotedge/FlameLight/alarm/enabled/set", "ON", config).action == Action::None);
    TEST_ASSERT_TRUE(ha_lamp::translate("AnnaLight", "iotedge/AnnaLight/alarm/enabled", "ON", config).action == Action::None);
    TEST_ASSERT_TRUE(ha_lamp::translate("AnnaLight", "iotedge/AnnaLight/alarm/x/enabled/set", "ON", config).action == Action::None);
}

void test_a_command_that_changes_nothing_stages_nothing()
{
    Configuration current = lampConfig();
    TEST_ASSERT_TRUE(send("enabled", "OFF", "alarm", current).action == Action::None);
    TEST_ASSERT_TRUE(send("monday", "OFF", "alarm", current).action == Action::None);
    TEST_ASSERT_TRUE(send("monday_time", "08:30", "alarm", current).action == Action::None);
    TEST_ASSERT_TRUE(send("duration", "20", "alarm", current).action == Action::None);
    TEST_ASSERT_TRUE(send("leds", "0", "wakelight", current).action == Action::None);
    TEST_ASSERT_TRUE(send("schedule", "19:30 red 15, 7:30 green 15", "wakelight", current).action == Action::None);
    TEST_ASSERT_EQUAL_STRING("unchanged", send("enabled", "OFF", "alarm", current).reason.c_str());
}

void test_buttons_and_device_commands_map_to_actions()
{
    TEST_ASSERT_TRUE(send("test", "PRESS").action == Action::TestSunrise);
    TEST_ASSERT_TRUE(send("stop", "PRESS").action == Action::StopSunrise);
    TEST_ASSERT_TRUE(send("restart", "PRESS", "device").action == Action::Restart);
    TEST_ASSERT_TRUE(send("calibrate_co2", "PRESS", "device").action == Action::CalibrateCo2);
    TEST_ASSERT_TRUE(send("shutdown", "PRESS", "device").action == Action::None);
}

void test_lamp_commands_need_leds_and_display_commands_a_display()
{
    Configuration bare = lampConfig();
    bare.NumberOfLEDs = 0;
    TEST_ASSERT_TRUE(send("enabled", "ON", "alarm", bare).action == Action::None);
    TEST_ASSERT_TRUE(send("restart", "PRESS", "device", bare).action == Action::Restart);
    TEST_ASSERT_TRUE(send("brightness", "40", "display").action == Action::None);

    Configuration withDisplay = lampConfig();
    withDisplay.Display.Type = configuration::DisplayModLcd28RevB;
    Configuration next = applied(send("brightness", "40", "display", withDisplay), withDisplay);
    TEST_ASSERT_EQUAL(40, next.Display.Brightness);
    next = applied(send("night_brightness", "0", "display", withDisplay), withDisplay);
    TEST_ASSERT_EQUAL(0, next.Display.NightBrightness);
    TEST_ASSERT_TRUE(send("brightness", "101", "display", withDisplay).action == Action::None);
}

void test_wake_light_commands_stage_leds_and_the_schedule()
{
    const Configuration current = lampConfig();
    Configuration next = applied(send("leds", "3", "wakelight"), current);
    TEST_ASSERT_EQUAL(3, next.WakeLight.Leds);
    TEST_ASSERT_TRUE(send("leds", "31", "wakelight").action == Action::None);
    TEST_ASSERT_TRUE(send("leds", "-1", "wakelight").action == Action::None);

    next = applied(send("schedule", "6:45 orange, 07:15 GREEN 10, 20:00 red 30", "wakelight"), current);
    TEST_ASSERT_EQUAL(3u, next.WakeLight.Schedule.size());
    TEST_ASSERT_EQUAL_STRING("06:45 orange, 07:15 green 10, 20:00 red 30",
                             ha_lamp::formatSchedule(next.WakeLight.Schedule).c_str());
    next = applied(send("schedule", "", "wakelight"), current);
    TEST_ASSERT_EQUAL(0u, next.WakeLight.Schedule.size());
    TEST_ASSERT_EQUAL(30, next.NumberOfLEDs); // the rest stays
}

void test_schedule_line_refuses_what_the_config_refuses()
{
    const char *bad[] = {
        "07:30 purple",
        "07:30 green 121",
        "07:30 green -1",
        "24:00 red",
        "07:30",
        "07:30 green 15 extra",
        "07:30 green, 07:30 red",
        "1:00 red, 2:00 red, 3:00 red, 4:00 red, 5:00 red, 6:00 red, 7:00 red, 8:00 red, 9:00 red",
        "07:30 green,",
        "junk",
    };
    for (const char *line : bad)
    {
        std::vector<WakeSwitch> out = {WakeSwitch(Time(1, 1), configuration::WakeRed, 0)};
        String error;
        TEST_ASSERT_FALSE_MESSAGE(ha_lamp::parseSchedule(line, out, &error), line);
        TEST_ASSERT_FALSE_MESSAGE(error.isEmpty(), line);
        TEST_ASSERT_EQUAL_MESSAGE(1u, out.size(), line); // untouched
        TEST_ASSERT_TRUE_MESSAGE(send("schedule", line, "wakelight").action == Action::None, line);
    }
    std::vector<WakeSwitch> eight;
    TEST_ASSERT_TRUE(ha_lamp::parseSchedule(
        "1:00 red, 2:00 red, 3:00 red, 4:00 red, 5:00 red, 6:00 red, 7:00 green, 8:00 off", eight));
    TEST_ASSERT_EQUAL(8u, eight.size());
    TEST_ASSERT_LESS_OR_EQUAL(255u, ha_lamp::formatSchedule(eight).length());
}

void test_schedule_line_round_trips()
{
    std::vector<WakeSwitch> parsed;
    TEST_ASSERT_TRUE(ha_lamp::parseSchedule("  19:30  red 15 ,7:30 green 15,6:45 orange 0 ", parsed));
    const String line = ha_lamp::formatSchedule(parsed);
    TEST_ASSERT_EQUAL_STRING("06:45 orange, 07:30 green 15, 19:30 red 15", line.c_str());
    std::vector<WakeSwitch> again;
    TEST_ASSERT_TRUE(ha_lamp::parseSchedule(line, again));
    TEST_ASSERT_EQUAL_STRING(line.c_str(), ha_lamp::formatSchedule(again).c_str());
}

// --- Next alarm --------------------------------------------------------------------

void test_next_alarm_finds_the_next_active_day()
{
    configuration::SunriseSettings alarm;
    alarm.IsActivated = true;
    alarm.DaySettings[configuration::Monday].IsActive = true;
    alarm.DaySettings[configuration::Monday].AlarmTime = Time(7, 0);
    alarm.DaySettings[configuration::Wednesday].IsActive = true;
    alarm.DaySettings[configuration::Wednesday].AlarmTime = Time(6, 30);
    const long monday6 = 6 * 3600;
    TEST_ASSERT_EQUAL(3600, ha_lamp::secondsToNextAlarm(alarm, configuration::Monday, monday6));
    // Monday 7:00 has started: next is Wednesday 6:30.
    TEST_ASSERT_EQUAL(2 * 86400 + 6 * 3600 + 1800 - 7 * 3600,
                      ha_lamp::secondsToNextAlarm(alarm, configuration::Monday, 7 * 3600));
    // Thursday: next is Monday.
    TEST_ASSERT_EQUAL(4 * 86400 + 7 * 3600 - 12 * 3600,
                      ha_lamp::secondsToNextAlarm(alarm, configuration::Thursday, 12 * 3600));
    // Only one day, already past today: a week ahead.
    alarm.DaySettings[configuration::Wednesday].IsActive = false;
    TEST_ASSERT_EQUAL(7 * 86400 - 3600, ha_lamp::secondsToNextAlarm(alarm, configuration::Monday, 8 * 3600));
    TEST_ASSERT_EQUAL(-1, ha_lamp::secondsToNextAlarm(alarm, configuration::Monday, -1));
    alarm.IsActivated = false;
    TEST_ASSERT_EQUAL(-1, ha_lamp::secondsToNextAlarm(alarm, configuration::Monday, monday6));
    alarm.IsActivated = true;
    alarm.DaySettings[configuration::Monday].IsActive = false;
    TEST_ASSERT_EQUAL(-1, ha_lamp::secondsToNextAlarm(alarm, configuration::Monday, monday6));
}

void test_iso_utc_format()
{
    TEST_ASSERT_EQUAL_STRING("1970-01-01T00:00:00+00:00", ha_lamp::isoUtc(0).c_str());
    TEST_ASSERT_EQUAL_STRING("2026-11-24T06:30:00+00:00", ha_lamp::isoUtc(1795501800).c_str());
}

// --- Light effects -----------------------------------------------------------------

void test_light_command_reads_effects()
{
    LightCommand command;
    TEST_ASSERT_TRUE(parseLightCommand("{\"effect\":\"campfire\"}", command));
    TEST_ASSERT_TRUE(command.hasEffect);
    TEST_ASSERT_EQUAL(light_effect::kModeCampfire, command.effectMode);
    TEST_ASSERT_FALSE(parseLightCommand("{\"effect\":\"sunrise\"}", command));
    TEST_ASSERT_TRUE(parseLightCommand("{\"state\":\"ON\",\"effect\":\"nope\"}", command));
    TEST_ASSERT_FALSE(command.hasEffect);
    TEST_ASSERT_EQUAL_STRING("pulse", light_effect::nameOf(light_effect::kModePulse));
    TEST_ASSERT_NULL(light_effect::nameOf(light_effect::kModeOff));
    TEST_ASSERT_NULL(light_effect::nameOf(light_effect::kModeSunrise));
}

void test_on_keeps_a_running_effect_and_off_wins()
{
    using namespace light_effect;
    // HA sends "ON" with every brightness change: campfire keeps burning.
    TEST_ASSERT_EQUAL(kModeCampfire, nextMode(kModeCampfire, true, true, false, 0));
    TEST_ASSERT_EQUAL(kModeOn, nextMode(kModeOff, true, true, false, 0));
    TEST_ASSERT_EQUAL(kModeOn, nextMode(kModeSunrise, true, true, false, 0));
    TEST_ASSERT_EQUAL(kModePulse, nextMode(kModeOff, true, true, true, kModePulse));
    TEST_ASSERT_EQUAL(kModeOn, nextMode(kModeColorful, false, false, true, kModeOn));
    TEST_ASSERT_EQUAL(kModeOff, nextMode(kModeCampfire, true, false, true, kModePulse));
    TEST_ASSERT_EQUAL(kModeColorful, nextMode(kModeColorful, false, false, false, 0));
}
