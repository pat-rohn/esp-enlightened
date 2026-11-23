#ifndef HANDLE_BUTTONS_H
#define HANDLE_BUTTONS_H

#include <Arduino.h>
#include "leds_service.h"
#include "sunrise_alarm.h"
#include "domain/button_levels.h"

extern light_level level;
extern unsigned long buttonResetTime;

// Told about every press of button 1 or 2 (physical, web or touch), for
// Home Assistant's device triggers. Called from loop().
void setButtonListener(void (*listener)(int button));
void handleButton1(sunrise::CSunriseAlarm *sunrise, LedStrip *leds);
void handleButton2();
void handleButtons(sunrise::CSunriseAlarm *sunrise, LedStrip *leds);

#endif // HANDLE_BUTTONS_H
