#include "wake_light_service.h"

CWakeLight::CWakeLight(LedStrip *ledStrip, CTimeHelper *timeHelper)
    : m_LedStrip(ledStrip), m_TimeHelper(timeHelper)
{
}

void CWakeLight::applySettings(const configman::WakeLightSettings &settings)
{
    m_Settings = settings;
    Serial.printf("Wake light: %d LEDs, %u switches\n", m_Settings.Leds,
                  static_cast<unsigned>(m_Settings.Schedule.size()));
    update();
}

void CWakeLight::run()
{
    const unsigned long now = millis();
    if (m_HasRun && now - m_LastRunMs < 1000)
    {
        return;
    }
    m_HasRun = true;
    m_LastRunMs = now;
    update();
}

void CWakeLight::update()
{
    if (m_LedStrip == nullptr)
    {
        return;
    }
    const long second = m_TimeHelper != nullptr ? m_TimeHelper->secondOfDay() : -1;
    const wake_light::Output out = wake_light::evaluate(m_Settings, second);
    if (out.State != m_State.load())
    {
        Serial.printf("Wake light: %s\n", wake_light::statusName(out.State));
    }
    m_State.store(out.State);
    m_Fading.store(out.Fading);
    m_LedStrip->setTailOverlay(out.State == wake_light::Status::Disabled ? 0 : m_Settings.Leds,
                               out.Color.Red, out.Color.Green, out.Color.Blue);
}
