#ifndef HA_LAMP_H
#define HA_LAMP_H

#include <Arduino.h>
#include <ctime>
#include <vector>

#include "domain/configuration.h"
#include "ha_discovery.h"

// The lamp in Home Assistant: alarm, wake light, display, light, buttons and
// device commands over MQTT discovery. Pure, so the host tests and the shared
// protocol vectors check every payload. Commands become partial config
// documents that go through configman::stageConfig(), the same path as
// PUT /api/config, so HA, the app and the page share one set of checks.
//
// Topics (no topic ends in /data or /health, which go-iotedge would read):
//   iotedge/<device>/<group>/state           retained JSON, group = alarm,
//                                            wakelight, display
//   iotedge/<device>/<group>/<field>/set     commands from HA, not retained
//   iotedge/<device>/alarm/event             sunrise events, not retained
//   iotedge/<device>/button/<n>              button presses, not retained
namespace ha_lamp
{
    // What this device has; decides which entities are announced.
    struct Features
    {
        int numberOfLeds = 0;     // 0: no light, alarm or wake light
        String lightTopic;        // MQTTTopic; empty: no light entity
        bool display = false;
        bool co2Calibration = false;
        bool button1 = false;
        bool button2 = false;
    };

    String stateTopic(const String &device, const char *group);
    String commandTopic(const String &device, const char *group, const char *field);
    // The one filter that covers every command topic above.
    String commandFilter(const String &device);
    String eventTopic(const String &device);
    String buttonTopic(const String &device, int button);
    String lightCommandTopic(const String &lightTopic);
    String lightStateTopic(const String &lightTopic);

    std::vector<ha::Message> discovery(const ha::DeviceInfo &device, const Features &features);
    // Announced on its own once the SCD30 shows up, which can be after connecting.
    ha::Message co2CalibrationDiscovery(const ha::DeviceInfo &device);

    // `nextAlarm` is an ISO 8601 time, or empty when no alarm is due.
    String alarmState(const configuration::SunriseSettings &settings, bool running,
                      const String &nextAlarm);
    // `status` from wake_light::statusName(); `secondOfDay` < 0 without a clock.
    String wakeLightState(const configuration::WakeLightSettings &settings, const char *status,
                          bool fading, long secondOfDay);
    String displayState(const configuration::DisplaySettings &display);
    // {"event_type": ..., "test": ...} for the alarm's event entity.
    String alarmEvent(const char *eventType, bool test);

    // The wake light schedule as one line: "07:30 green 15, 19:30 red 15",
    // sorted by time, fade left out when 0.
    String formatSchedule(const std::vector<configuration::WakeSwitch> &schedule);
    // Accepts "7:30" and "07:30", any spacing, a missing fade (0), and an
    // empty line for no entries. Same limits as the config: at most 8
    // entries, distinct times, fade 0..120. `out` is untouched on failure.
    bool parseSchedule(const String &line, std::vector<configuration::WakeSwitch> &out,
                       String *error = nullptr);

    // Seconds from now until the next alarm starts, or -1 when none is set.
    // `weekday` as CTimeHelper::getWeekDay(), `secondOfDay` local, < 0 without
    // a clock.
    long secondsToNextAlarm(const configuration::SunriseSettings &settings, int weekday,
                            long secondOfDay);
    // "2026-11-24T06:30:00+00:00"
    String isoUtc(time_t time);

    enum class Action
    {
        None,        // ignored: unknown, invalid or nothing would change
        StageConfig, // `config` is a partial config document
        TestSunrise,
        StopSunrise,
        Restart,
        CalibrateCo2,
    };

    struct Command
    {
        Action action = Action::None;
        String config;
        String reason; // why it was ignored, for the log
    };

    // A message on one of the command topics, against the config now.
    Command translate(const String &device, const String &topic, const String &payload,
                      const configuration::Configuration &current);
}

#endif
