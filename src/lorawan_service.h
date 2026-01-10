#ifndef LORAWAN_SERVICE_H
#define LORAWAN_SERVICE_H

#include <Arduino.h>
#include <map>
#include "sensors/sensors.h"

namespace lorawan
{
    enum class LoRaWANState
    {
        NOT_INITIALIZED,
        INITIALIZING,
        JOINING,
        JOINED,
        SENDING,
        ERROR
    };

    // Initialize LoRaWAN with configuration
    bool init(String devEUI, String appEUI, String appKey, String frequencyPlan,
              int nssPin, int rstPin, int dio0Pin, int dio1Pin, int dio2Pin);

    // Process LoRaWAN events (call in main loop)
    void process();

    // Check if LoRaWAN is ready to send data
    bool isJoined();

    // Send sensor data via LoRaWAN
    bool sendSensorData(const std::map<String, sensor::SensorData> &sensorData);

    // Get current state
    LoRaWANState getState();

    // Get last error message
    String getLastError();

    // Reset LoRaWAN module
    void reset();
}

#endif // LORAWAN_SERVICE_H
