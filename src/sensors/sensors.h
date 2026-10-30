#ifndef SENSORS_H
#define SENSORS_H

#include <vector>
#include <Arduino.h>
#include <Wire.h>
#include <map>
#include "dhtsensor.h"

namespace sensor
{

    enum class SensorType
    {
        unknown = 0,
        bme280 = 1,
        dht22 = 2,
        cjmcu = 3,
        bmp280 = 4,
        sht30 = 5,
        sgp30 = 6,
        mhz19 = 7,
        scd30 = 8,
        watersensor = 9,
        windsensor = 10,
        scd40 = 11,
        ds18b20 = 12,
        analogSensor = 13,
    };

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

    // The I2C bus the sensors scan. The display's touch controller must use
    // this same object: on the ESP32 core a second TwoWire on the same port
    // skips allocating its buffers in begin() and crashes on first use.
    TwoWire &i2cBus();

    bool sensorsInit(int serialRX, int serialTX, int oneWirePin);
    void findAndInitSensors();
#if USE_ALL_SENSORS
    void findAndInitMHZ19();
#endif
    std::map<String, SensorData> getValues();

    // getValues() does real I2C/OneWire/serial I/O and is only ever safe to
    // call from the main loop. The HTTP task must not touch the buses, so the
    // loop caches what it last measured and /api/status serves that instead.
    // Readings are at most MeasureInterval old, which is what they are anyway.
    void cacheValues(const std::map<String, SensorData> &values);
    const std::map<String, SensorData> &getCachedValues();
    // Seconds since the cache was filled, or -1 when nothing has been measured.
    long getCachedValuesAgeSeconds();
    std::array<SensorData, 3> getDHT22();
    std::array<SensorData, 3> getSCD30();
#if USE_ALL_SENSORS
    std::array<SensorData, 3> getEnv();
    std::array<SensorData, 3> getBME280();
    std::array<SensorData, 3> getMHZ19();
#endif
    std::array<SensorData, 3> getSCD40();
    std::array<SensorData, 3> getWaterValues();
    std::array<SensorData, 3> getWindValues();
    std::array<SensorData, 3> getDS18B20Values();
    std::array<SensorData, 3> getAnalogValues();
    void initI2CSensor(uint8_t address);
    void initSCD30();
    bool initSCD40();
    const String &getDescription();
    std::vector<String> getSensorNames();

    void scd40printUint16Hex(uint16_t value);
    void scd40printSerialNumber(uint16_t serial0, uint16_t serial1, uint16_t serial2);

}

#endif
