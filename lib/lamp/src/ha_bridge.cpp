#include "ha_bridge.h"

#include <time.h>

#include "configman.h"
#include "domain/co2_calibration.h"
#include "readings.h"

namespace
{
    // Like POST /api/alarm/test without a duration.
    constexpr double kTestSunriseSeconds = 30.0;

    ha_lamp::Features featuresOf(const configman::Configuration &config)
    {
        ha_lamp::Features features;
        features.numberOfLeds = config.NumberOfLEDs > 0 ? config.NumberOfLEDs : 0;
        // Without a topic of its own the light would answer every device's
        // json/set; the light is only announced with one.
        features.lightTopic = config.MQTTTopic;
        features.display = config.Display.Type != configuration::DisplayNone;
        features.co2Calibration = sensor::co2CalibrationState() != sensor::Co2CalibrationState::none;
        features.button1 = config.Button1 >= 0;
        features.button2 = config.Button2 >= 0;
        return features;
    }
}

CHaBridge::CHaBridge(const Parts &parts, const String &device)
    : m_Parts(parts), m_Device(device)
{
}

void CHaBridge::attach(uplink::MqttRouter &router)
{
    router.add(ha_lamp::commandFilter(m_Device), [this](const String &topic, const String &payload)
               { handleCommand(topic, payload); });
}

bool CHaBridge::publish(const String &topic, const String &payload, bool retain)
{
    MqttClient *client = m_Parts.client;
    if (client == nullptr || !client->connected())
    {
        return false;
    }
    // Known size: the buffered mode truncates above the client's TX buffer.
    client->beginMessage(topic, static_cast<unsigned long>(payload.length()), retain);
    client->print(payload);
    return client->endMessage() == 1;
}

void CHaBridge::announce()
{
    const ha_lamp::Features features = featuresOf(configman::getConfig());
    m_Co2Announced = features.co2Calibration;
    m_Outbox.clear();
    for (const ha::Message &message : ha_lamp::discovery(m_DeviceInfo, features))
    {
        m_Outbox.push_back(message);
    }
    m_OutboxFailed = false;
    Serial.printf("HA: %u discovery messages queued\n", static_cast<unsigned>(m_Outbox.size()));
    // States go out again once discovery is through.
    m_LastAlarm = "";
    m_LastWake = "";
    m_LastDisplay = "";
}

void CHaBridge::loop()
{
    if (m_Parts.client == nullptr || !m_Parts.client->connected())
    {
        return;
    }
    const unsigned long now = millis();
    if (!m_Outbox.empty())
    {
        if (m_OutboxFailed && now - m_OutboxFailedMs < kRetryMs)
        {
            return;
        }
        for (size_t i = 0; i < kPerPass && !m_Outbox.empty(); ++i)
        {
            const ha::Message &message = m_Outbox.front();
            if (!publish(message.topic, message.payload, message.retain))
            {
                m_OutboxFailed = true;
                m_OutboxFailedMs = now;
                return;
            }
            m_OutboxFailed = false;
            m_Outbox.pop_front();
        }
        return;
    }
    if (now - m_LastRunMs < 1000)
    {
        return;
    }
    m_LastRunMs = now;
    // The SCD30 can show up after connecting.
    if (!m_Co2Announced && sensor::co2CalibrationState() != sensor::Co2CalibrationState::none)
    {
        m_Outbox.push_back(ha_lamp::co2CalibrationDiscovery(m_DeviceInfo));
        m_Co2Announced = true;
        return;
    }
    publishStates();
}

void CHaBridge::buttonPressed(int button)
{
    publish(ha_lamp::buttonTopic(m_Device, button), "short_press", false);
}

String CHaBridge::nextAlarm() const
{
    if (m_Parts.timeHelper == nullptr || !m_Parts.timeHelper->isTimeSet())
    {
        return "";
    }
    const long seconds = ha_lamp::secondsToNextAlarm(configman::getConfig().AlarmSettings,
                                                     m_Parts.timeHelper->getWeekDay(),
                                                     m_Parts.timeHelper->secondOfDay());
    if (seconds < 0)
    {
        return "";
    }
    // To the minute, so a second ticking over between the reads above does
    // not publish a new state.
    const time_t at = ((time(nullptr) + seconds + 30) / 60) * 60;
    return ha_lamp::isoUtc(at);
}

void CHaBridge::publishIfChanged(const String &topic, const String &payload, String &last)
{
    if (payload == last.c_str())
    {
        return;
    }
    if (publish(topic, payload, true))
    {
        last = payload;
    }
}

void CHaBridge::publishStates()
{
    const configman::Configuration &config = configman::getConfig();
    if (config.Display.Type != configuration::DisplayNone)
    {
        publishIfChanged(ha_lamp::stateTopic(m_Device, "display"), ha_lamp::displayState(config.Display),
                         m_LastDisplay);
    }
    if (config.NumberOfLEDs <= 0)
    {
        return;
    }
    sunrise::CSunriseAlarm *sunrise = m_Parts.sunrise;
    if (sunrise != nullptr)
    {
        const bool running = sunrise->isRunning();
        if (running != m_WasRunning)
        {
            const char *event = running               ? "sunrise_started"
                                : sunrise->wasStopped() ? "sunrise_stopped"
                                                        : "sunrise_finished";
            publish(ha_lamp::eventTopic(m_Device), ha_lamp::alarmEvent(event, sunrise->isTest()), false);
            m_WasRunning = running;
        }
        publishIfChanged(ha_lamp::stateTopic(m_Device, "alarm"),
                         ha_lamp::alarmState(config.AlarmSettings, sunrise->isRunningOrRequested(), nextAlarm()),
                         m_LastAlarm);
    }
    if (m_Parts.wakeLight != nullptr)
    {
        const long second = m_Parts.timeHelper != nullptr ? m_Parts.timeHelper->secondOfDay() : -1;
        publishIfChanged(ha_lamp::stateTopic(m_Device, "wakelight"),
                         ha_lamp::wakeLightState(config.WakeLight,
                                                 wake_light::statusName(m_Parts.wakeLight->state()),
                                                 m_Parts.wakeLight->fading(), second),
                         m_LastWake);
    }
}

void CHaBridge::handleCommand(const String &topic, const String &payload)
{
    const ha_lamp::Command command = ha_lamp::translate(m_Device, topic, payload, configman::getConfig());
    Serial.printf("HA command %s: %s\n", topic.c_str(), payload.c_str());
    switch (command.action)
    {
    case ha_lamp::Action::None:
        Serial.printf("HA command ignored: %s\n", command.reason.c_str());
        break;
    case ha_lamp::Action::StageConfig:
    {
        // Applied, saved and handed to the alarm and wake light by loop(),
        // like PUT /api/config. The state goes out once it is applied.
        String error;
        if (!configman::stageConfig(command.config.c_str(), nullptr, &error))
        {
            Serial.printf("HA command refused: %s\n", error.c_str());
        }
        break;
    }
    case ha_lamp::Action::TestSunrise:
        if (m_Parts.sunrise != nullptr)
        {
            m_Parts.sunrise->requestTest(kTestSunriseSeconds);
        }
        break;
    case ha_lamp::Action::StopSunrise:
        if (m_Parts.sunrise != nullptr && m_Parts.sunrise->isRunning())
        {
            m_Parts.sunrise->interruptAlarm();
        }
        break;
    case ha_lamp::Action::Restart:
        if (m_Parts.restartTriggered != nullptr)
        {
            m_Parts.restartTriggered->store(true);
        }
        break;
    case ha_lamp::Action::CalibrateCo2:
        if (!sensor::requestCo2Calibration(Co2Calibration::kFreshAirPpm))
        {
            Serial.println("HA: CO2 calibration not possible now (no SCD30, or measuring < 2 min)");
        }
        break;
    }
}
