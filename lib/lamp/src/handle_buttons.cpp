#include "handle_buttons.h"

#include "events.h"
#include "button_inputs.h"
#include "mqtt_events.h"
#include "configman.h"
#include "domain/deadline.h"

light_level level = light_level::off;
static void (*buttonListener)(int) = nullptr;

void setButtonListener(void (*listener)(int button))
{
    buttonListener = listener;
}
unsigned long buttonResetTime = millis();

namespace
{
    void applyLevel(LedStrip *leds, light_level next)
    {
        level = next;
        const configman::Configuration &config = configman::getConfig();
        const configman::Light &color = next == light_level::low      ? config.LightLow
                                        : next == light_level::medium ? config.LightMedium
                                                                      : config.LightHigh;
        leds->m_LEDMode = next == light_level::off ? LedStrip::LEDModes::off : LedStrip::LEDModes::on;
        leds->m_Factor = 1.0;
        leds->setColor(color.Red, color.Green, color.Blue);
        leds->m_Owner = LedStrip::LEDOwner::button;
        leds->applyModeAndColor();
    }
}

void handleButton1(sunrise::CSunriseAlarm *sunrise, LedStrip *leds)
{
    Serial.println("Button 1 pressed");
    if (buttonListener != nullptr)
    {
        buttonListener(1);
    }
    if (sunrise != nullptr && sunrise->isRunning())
    {
        Serial.println("interrupt sunrise");
        sunrise->interruptAlarm();
        applyLevel(leds, light_level::off);
    }
    else
    {
        applyLevel(leds, nextLightLevel(level, leds->m_LEDMode == LedStrip::LEDModes::off,
                                        timing::deadlineReached(millis(), buttonResetTime)));
    }
    mqtt_events::publishStrip(leds);
    buttonResetTime = millis() + 5000;
}

void handleButton2()
{
    Serial.println("Button 2 pressed");
    if (buttonListener != nullptr)
    {
        buttonListener(2);
    }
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
