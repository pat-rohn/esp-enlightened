#ifndef HANDLE_BUTTONS_H
#define HANDLE_BUTTONS_H

#include <Arduino.h>
#include "leds_service.h"
#include "sunrise_alarm.h"
#include "domain/button_levels.h"

extern light_level level;
extern unsigned long buttonResetTime;

void handleButton1(sunrise::CSunriseAlarm *sunrise, LedStrip *leds);
void handleButton2();
void handleButtons(sunrise::CSunriseAlarm *sunrise, LedStrip *leds);

#endif // HANDLE_BUTTONS_H
