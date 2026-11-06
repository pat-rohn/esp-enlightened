#include "handle_buttons.h"

#include "events.h"
#include "led/button_inputs.h"
#include "mqtt_events.h"
#include "configman.h"
#include "domain/deadline.h"

light_level level = light_level::off;
unsigned long buttonResetTime = millis();

void handleButton1(sunrise::CSunriseAlarm *sunrise, LedStrip *leds)
{
    Serial.println("Button 1 pressed");
    if (sunrise != nullptr && sunrise->run())
    {
        Serial.println("interrupt sunrise");
        sunrise->interruptAlarm();
        Serial.println("turn off");
        leds->m_LEDMode = LedStrip::LEDModes::off;
        level = light_level::off;
        leds->m_Factor = 1.0;
        leds->setColor(configman::getConfig().LightHigh.Red, configman::getConfig().LightHigh.Green, configman::getConfig().LightHigh.Blue);
        leds->m_Owner = LedStrip::LEDOwner::button;
        leds->applyModeAndColor();
        return;
    }

    LedStrip::LEDModes mode = leds->m_LEDMode;
    if (mode == LedStrip::LEDModes::off || level == light_level::off)
    {
        Serial.println("Turn to low");
        leds->m_LEDMode = LedStrip::LEDModes::on;
        level = light_level::low;
        leds->m_Factor = 1.0;
        leds->setColor(configman::getConfig().LightLow.Red, configman::getConfig().LightLow.Green, configman::getConfig().LightLow.Blue);
        leds->m_Owner = LedStrip::LEDOwner::button;
        leds->applyModeAndColor();
    }
    else if (timing::deadlineReached(millis(), buttonResetTime))
    {
        Serial.println("turn off");
        leds->m_LEDMode = LedStrip::LEDModes::off;
        level = light_level::off;
        leds->m_Factor = 1.0;
        leds->setColor(configman::getConfig().LightHigh.Red, configman::getConfig().LightHigh.Green, configman::getConfig().LightHigh.Blue);
        leds->m_Owner = LedStrip::LEDOwner::button;
        leds->applyModeAndColor();
    }
    else
    {
        if (level == light_level::low)
        {
            Serial.println("turn to medium");
            leds->m_LEDMode = LedStrip::LEDModes::on;
            level = light_level::medium;
            leds->m_Factor = 1.0;
            leds->setColor(configman::getConfig().LightMedium.Red, configman::getConfig().LightMedium.Green, configman::getConfig().LightMedium.Blue);
            leds->m_Owner = LedStrip::LEDOwner::button;
        leds->applyModeAndColor();
        }
        else if (level == light_level::medium)
        {
            Serial.println("turn to high");
            leds->m_LEDMode = LedStrip::LEDModes::on;
            level = light_level::high;
            leds->m_Factor = 1.0;
            leds->setColor(configman::getConfig().LightHigh.Red, configman::getConfig().LightHigh.Green, configman::getConfig().LightHigh.Blue);
            leds->m_Owner = LedStrip::LEDOwner::button;
        leds->applyModeAndColor();
        }
        else
        {
            Serial.println("turn off");
            leds->m_LEDMode = LedStrip::LEDModes::off;
            level = light_level::off;
            leds->m_Factor = 1.0;
            leds->setColor(configman::getConfig().LightHigh.Red, configman::getConfig().LightHigh.Green, configman::getConfig().LightHigh.Blue);
            leds->m_Owner = LedStrip::LEDOwner::button;
        leds->applyModeAndColor();
        }
    }
    mqtt_events::sendStateTopic(leds->getColor(), leds->m_LEDMode == LedStrip::LEDModes::on, leds->m_Factor);
    buttonResetTime = millis() + 5000;
}

void handleButton2()
{
    Serial.println("Button 2 pressed");
    CallEvent(configman::getConfig().Button2GetURL);
}

void handleButtons(sunrise::CSunriseAlarm *sunrise, LedStrip *leds)
{
    button_inputs::update();
    if (button_inputs::button1.pressed)
    {
        handleButton1(sunrise, leds);
        button_inputs::button1.pressed = false;
    }
    if (button_inputs::button2.pressed)
    {
        handleButton2();
        button_inputs::button2.pressed = false;
    }
}
