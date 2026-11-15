
#include <Arduino.h>

#ifndef WATER_SENSOR_H
#define WATER_SENSOR_H

namespace watersensor
{
    // Clicks since the previous call.
    double getClicks();
    // Clicks since boot; never reset while the device runs.
    uint32_t getTotalClicks();
    void start(uint8_t pin);
}

#endif