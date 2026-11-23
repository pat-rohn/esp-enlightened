#ifndef HA_BRIDGE_H
#define HA_BRIDGE_H

#include <Arduino.h>
#include <atomic>
#include <deque>

#include "ArduinoMqttClient.h"
#include "domain/ha_lamp.h"
#include "ha_discovery.h"
#include "mqtt_router.h"
#include "sunrise_alarm.h"
#include "timehelper.h"
#include "wake_light_service.h"

// The lamp's side of Home Assistant on the device: announces the entities,
// publishes their state when it changes, and carries out HA's commands.
// Everything runs in loop(). The payloads come from ha_lamp (host-tested).
class CHaBridge : public ha::Publisher
{
public:
    struct Parts
    {
        MqttClient *client = nullptr;
        sunrise::CSunriseAlarm *sunrise = nullptr;
        CWakeLight *wakeLight = nullptr;
        CTimeHelper *timeHelper = nullptr;
        std::atomic<bool> *restartTriggered = nullptr;
    };

    CHaBridge(const Parts &parts, const String &device);

    // Before the first connect: the command topics.
    void attach(uplink::MqttRouter &router);
    void setDeviceInfo(const ha::DeviceInfo &info) { m_DeviceInfo = info; }
    // On every new connection and when HA comes back online: discovery and
    // every state again. Only queues: loop() sends a few messages per pass,
    // so a burst of ~40 discovery messages never blocks the loop on a full
    // TCP buffer.
    void announce();
    // Every loop pass: sends queued discovery; states once a second.
    void loop();
    // A press of button 1 or 2, for HA's device triggers.
    void buttonPressed(int button);

    bool publish(const String &topic, const String &payload, bool retain) override;

private:
    void handleCommand(const String &topic, const String &payload);
    void publishStates();
    void publishIfChanged(const String &topic, const String &payload, String &last);
    String nextAlarm() const;

    static constexpr size_t kPerPass = 3;
    static constexpr unsigned long kRetryMs = 500;

    Parts m_Parts;
    std::deque<ha::Message> m_Outbox;
    unsigned long m_OutboxFailedMs = 0;
    bool m_OutboxFailed = false;
    String m_Device;
    ha::DeviceInfo m_DeviceInfo;
    bool m_Co2Announced = false;
    bool m_WasRunning = false;
    unsigned long m_LastRunMs = 0;
    String m_LastAlarm;
    String m_LastWake;
    String m_LastDisplay;
};

#endif
