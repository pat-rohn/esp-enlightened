#ifndef TIMERSERIES_MQTT_H
#define TIMERSERIES_MQTT_H

#include <Arduino.h>

#ifdef ESP8266
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#endif /* ESP8266 */

#ifdef ESP32
#include "WiFi.h"
#include <HTTPClient.h>
#endif /* ESP32 */

#include "timeseries.h"
#include "timehelper.h"
#include "ArduinoMqttClient.h"
#include "ha_discovery.h"
#include <map>
#include <set>

using namespace timeseries;

namespace ts_mqtt
{
    class CTimeseriesMQTT : public CTimeseries
    {

    public:
        CTimeseriesMQTT(const String &topic, const String &server,
                        CTimeHelper *timehelper, MqttClient *client,
                        const String &deviceID = "");
        virtual ~CTimeseriesMQTT(){};

        void newValue(const String &name, const double &value);
        bool reportHealth(const DeviceHealth &health) override;

        // Shown on the device page in Home Assistant (F2).
        void setDeviceInfo(const ha::DeviceInfo &info) { m_DeviceInfo = info; }
        // A measurement older than this shows "unavailable" in HA (F4).
        void setExpireAfter(int seconds) { m_ExpireAfterSeconds = seconds; }
        // Publish discovery again with the next reading and health report:
        // after a new connection, or when HA comes back online (F3).
        void rediscover();

    private:
        ha::DeviceInfo deviceInfo(const String &device) const;
        bool publishDiscovery(const DeviceHealth &health);
        void publishMeasurementDiscovery(const String &metric);
        String m_DeviceID;
        ha::DeviceInfo m_DeviceInfo;
        int m_ExpireAfterSeconds = 0;
        bool m_DiagnosticsDiscovered = false;
        std::set<String> m_DiscoveredMetrics;
        String m_Topic;
        MqttClient *m_Client;
    };

}
#endif