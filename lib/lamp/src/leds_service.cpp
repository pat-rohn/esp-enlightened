#include "leds_service.h"

#include "mqtt_events.h"

CLEDService::CLEDService(LedStrip *ledStrip)
    : m_LedStrip(ledStrip),
      m_Handoff(int(LedStrip::LEDModes::on), int(LedStrip::LEDModes::pulse),
                LedStrip::ownerName(LedStrip::LEDOwner::manual))
{
    m_Handoff.publish(readStrip());
}

LightValues CLEDService::readStrip() const
{
    const std::array<uint8_t, 3> color = m_LedStrip->getColor();
    LightValues values;
    values.red = color[0];
    values.green = color[1];
    values.blue = color[2];
    values.brightness = m_LedStrip->m_Factor * 100.0;
    values.mode = int(m_LedStrip->m_LEDMode);
    values.owner = LedStrip::ownerName(m_LedStrip->m_Owner);
    return values;
}

void CLEDService::update()
{
    LightValues requested;
    if (m_Handoff.take(requested))
    {
        Serial.printf("Apply light: mode %d, brightness %f\n", requested.mode, requested.brightness);
        m_LedStrip->m_Owner = LedStrip::LEDOwner::manual;
        m_LedStrip->m_LEDMode = static_cast<LedStrip::LEDModes>(requested.mode);
        m_LedStrip->m_Factor = requested.brightness / 100.0;
        m_LedStrip->setColor(requested.red, requested.green, requested.blue);
        m_LedStrip->applyModeAndColor();
        mqtt_events::sendStateTopic(m_LedStrip->getColor(),
                                    m_LedStrip->m_LEDMode == LedStrip::LEDModes::on,
                                    m_LedStrip->m_Factor);
    }
    m_Handoff.publish(readStrip());
}
