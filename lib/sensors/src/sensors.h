#ifndef SENSORS_H
#define SENSORS_H

#include <vector>
#include <Arduino.h>
#include <Wire.h>
#include <map>
#include "dhtsensor.h"
#include "readings.h"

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


    // The I2C bus the sensors scan. The display's touch controller must use
    // this same object: on the ESP32 core a second TwoWire on the same port
    // skips allocating its buffers in begin() and crashes on first use.
    TwoWire &i2cBus();

    // loop() only, on every pass: carries out an SCD30 calibration when due.
    void serviceCo2Calibration();

    bool sensorsInit(int serialRX, int serialTX, int oneWirePin);
    void findAndInitSensors();
#if USE_ALL_SENSORS
    void findAndInitMHZ19();
#endif
    std::map<String, SensorData> getValues();

    std::array<SensorData, 3> getDHT22();
    std::array<SensorData, 3> getSCD30();
#if USE_ALL_SENSORS
    std::array<SensorData, 3> getEnv();
    std::array<SensorData, 2> getSHT30();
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
