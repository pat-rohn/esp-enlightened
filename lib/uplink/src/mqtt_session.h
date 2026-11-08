#ifndef UPLINK_MQTT_SESSION_H
#define UPLINK_MQTT_SESSION_H

#include <Arduino.h>
#include "ArduinoMqttClient.h"
#include "domain/retry_backoff.h"
#include "logging.h"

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
        static constexpr unsigned long kBrokerAnswerTimeoutMs = 5000;

        struct Settings
        {
            bool enabled = false;
            String serverAddress;
            int port = 1883;
            String deviceID;
            String ingestToken;
        };

        CMqttSession(const Settings &settings, logging::CLogger *logger);

        // Connects when MQTT is enabled, a broker is set, WiFi is up and
        // the client is not connected yet. Blocks for the broker's answer.
        // After a failure the next attempt waits (5 s doubling to 1 min).
        // True only when this call made the connection, so the caller
        // subscribes once per connection.
        bool connect();
        // Every loop pass: keepalive and incoming messages.
        void poll();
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
        timing::RetryBackoff m_Backoff{5000, 60000};
        unsigned long m_LastFailLog = 0;
        bool m_NoBrokerLogged = false;
    };
}

#endif
