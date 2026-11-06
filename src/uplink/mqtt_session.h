#ifndef UPLINK_MQTT_SESSION_H
#define UPLINK_MQTT_SESSION_H

#include <Arduino.h>
#include "ArduinoMqttClient.h"
#include "uplink/logging.h"

#ifdef ESP8266
#include <ESP8266WiFi.h>
#endif
#ifdef ESP32
#include <WiFi.h>
#endif

namespace uplink
{
    // The connection to go-iotedge's MQTT broker: last will, ingest-token
    // login and the retained availability topic Home Assistant follows.
    class CMqttSession
    {
    public:
        struct Settings
        {
            bool enabled = false;
            String serverAddress;
            int port = 1883;
            String deviceID;
            String ingestToken;
        };

        CMqttSession(const Settings &settings, logging::CLogger *logger);

        // Connects when MQTT is enabled, WiFi is up and the client is not
        // connected yet. Blocks for the broker's answer.
        void connect();
        void publishAvailability(const char *state);
        bool connected() { return m_Client.connected(); }
        bool enabled() const { return m_Settings.enabled; }
        // Publishes "offline" and closes the connection (before deep sleep).
        void stop();
        MqttClient *client() { return &m_Client; }

    private:
        Settings m_Settings;
        logging::CLogger *m_Logger;
        WiFiClient m_WifiClient;
        MqttClient m_Client;
        unsigned long m_LastFailLog = 0;
    };
}

#endif
