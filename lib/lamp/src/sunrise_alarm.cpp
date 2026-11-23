#include "sunrise_alarm.h"
#include "domain/deadline.h"
#include "mqtt_events.h"

using namespace sunrise;

CSunriseAlarm::CSunriseAlarm(LedStrip *ledStrip, CTimeHelper *timelper) : m_LedStrip(ledStrip),
                                                                          m_TimeHelper(timelper)
{
    m_Settings = configman::SunriseSettings();
    m_AlarmStartTime = millis();
    m_AlarmEndTime = millis();
    m_IsAlarmActive = false;
}

void CSunriseAlarm::applySettings(const configman::SunriseSettings &settings)
{
    m_Settings = settings;
    if (!m_Settings.IsActivated && m_IsAlarmActive)
    {
        Serial.println("Alarm deactivated - stop running sunrise");
        m_WasStopped = true;
        stopSunrise();
    }
    auto doc = configman::serializeSunrise(&settings);

    char buffer[2000];
    serializeJsonPretty(doc, buffer);
    if (settings.IsActivated)
    {
        Serial.printf("Applied settings: %s", buffer);
    }
}

bool CSunriseAlarm::run()
{
    // A sunrise that is already playing has to be advanced and stopped no
    // matter what the schedule says -- a test alarm [F11] runs while the
    // schedule is disarmed, and previously the activation guards below would
    // have returned early and left it playing forever.
    if (m_IsAlarmActive)
    {
        if (timing::deadlineReached(millis(), m_AlarmEndTime))
        {
            Serial.println("Stop Sunrise");
            stopSunrise();
            return false;
        }
        m_LedStrip->runModeAction();
        return true;
    }

    // Without a clock the weekday and time are from 1970: wait.
    if (!m_Settings.IsActivated || !m_TimeHelper->isTimeSet())
    {
        return false;
    }
    configman::weekday_t weekday = static_cast<configman::weekday_t>(m_TimeHelper->getWeekDay());
    const configman::AlarmWeekday &day = m_Settings.DaySettings.at(weekday);
    auto currentTime = m_TimeHelper->getHoursAndMinutes();
    const bool alarmDue = day.IsActive && day.AlarmTime.Hours == currentTime.first &&
                          day.AlarmTime.Minutes == currentTime.second;
    if (m_Trigger.shouldFire(weekday, currentTime.first, currentTime.second, alarmDue))
    {
        Serial.printf("Activate Sunrise: %ld:%ld (%f)\n",
                      currentTime.first, currentTime.second, m_Settings.SunriseLightTime);
        beginSunrise(m_Settings.SunriseLightTime * 60.0, false);
        return true;
    }

    return false;
}

double CSunriseAlarm::progress() const
{
    if (!m_IsAlarmActive)
    {
        return -1.0;
    }
    const unsigned long duration = m_AlarmEndTime - m_AlarmStartTime;
    if (duration == 0)
    {
        return 1.0;
    }
    const unsigned long elapsed = millis() - m_AlarmStartTime;
    return elapsed >= duration ? 1.0 : static_cast<double>(elapsed) / duration;
}

void CSunriseAlarm::startTest(double durationSeconds)
{
    Serial.printf("Test sunrise over %f s\n", durationSeconds);
    beginSunrise(durationSeconds, true);
}

void CSunriseAlarm::requestTest(double durationSeconds)
{
    m_RequestedTestMs = static_cast<uint32_t>(durationSeconds * 1000.0);
}

void CSunriseAlarm::startRequestedTest()
{
    const uint32_t requestedMs = m_RequestedTestMs.exchange(0);
    if (requestedMs != 0)
    {
        startTest(requestedMs / 1000.0);
    }
}

void CSunriseAlarm::interruptAlarm()
{
    if (m_IsAlarmActive)
    {
        m_WasStopped = true;
    }
    m_AlarmEndTime = millis();
}

// The light starts dark and reaches full brightness `durationSeconds` later,
// so the sunrise *begins* at the alarm time rather than finishing there.
void CSunriseAlarm::beginSunrise(double durationSeconds, bool test)
{
    m_IsTest = test;
    m_WasStopped = false;
    m_IsAlarmActive = true;
    m_AlarmStartTime = millis();
    m_AlarmEndTime = m_AlarmStartTime + static_cast<unsigned long>(durationSeconds * 1000.0);
    m_LedStrip->m_Factor = 0.0;
    m_LedStrip->m_Owner = LedStrip::LEDOwner::sunrise;
    m_LedStrip->m_LEDMode = LedStrip::LEDModes::sunrise;
    m_LedStrip->m_SunriseStartTime = millis();
    Serial.printf("Alarm start/end: %ld/%ld", m_LedStrip->m_SunriseStartTime, m_AlarmEndTime);
    m_LedStrip->m_SunriseDuration = durationSeconds;
    m_LedStrip->applyModeAndColor();
    m_LedStrip->runModeAction();
    // On, at the brightness it is heading for: Home Assistant has no notion of
    // a ramp, and 0 would read as off.
    mqtt_events::publishStrip(m_LedStrip);
}

void CSunriseAlarm::stopSunrise()
{
    m_IsAlarmActive = false;
    m_LedStrip->m_LEDMode = LedStrip::LEDModes::off;
    // Not after a button stopped it: the button is the last writer then.
    if (m_LedStrip->m_Owner == LedStrip::LEDOwner::sunrise)
    {
        m_LedStrip->m_Owner = LedStrip::LEDOwner::manual;
    }

    m_LedStrip->applyModeAndColor();
    mqtt_events::publishStrip(m_LedStrip);
}