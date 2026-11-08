#ifndef READINGS_H
#define READINGS_H

#include <Arduino.h>
#include <map>

// Sensor readings as the rest of the firmware sees them, and the cache the
// main loop fills. Kept apart from the sensor drivers so the display, the LED
// colour policy and the web page can read values without linking the drivers.
namespace sensor
{
    struct SensorData
    {
        String name;
        double value;
        bool isValid;
        String unit;
        SensorData() : name("Unknown"), value(-9999), isValid(false), unit("1")
        {
        }

    };

    // sensor::getValues() does real I2C/OneWire/serial I/O and is only ever safe to
    // call from the main loop. The HTTP task must not touch the buses, so the
    // loop caches what it last measured and /api/status serves that instead.
    // Readings are at most MeasureInterval old, which is what they are anyway.
    void cacheValues(const std::map<String, SensorData> &values);
    // For loop() only: this is the map loop() replaces.
    const std::map<String, SensorData> &getCachedValues();
    // For any task.
    std::map<String, SensorData> copyCachedValues();
    // Seconds since the cache was filled, or -1 when nothing has been measured.
    long getCachedValuesAgeSeconds();

    // SCD30 forced recalibration, between the web task and the driver; see
    // domain/co2_calibration.h.
    enum class Co2CalibrationState
    {
        none = 0,     // no SCD30
        settling = 1, // it has not measured for two minutes yet
        ready = 2,
    };
    // Any task.
    Co2CalibrationState co2CalibrationState();
    // Any task; loop() carries it out. False unless the state is `ready`.
    bool requestCo2Calibration(int referencePpm);
    // The driver, in loop().
    void setCo2CalibrationState(Co2CalibrationState state);
    int takeRequestedCo2Ppm();
}

#endif
