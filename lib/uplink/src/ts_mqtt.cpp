

#include "ts_mqtt.h"
#include <ArduinoJson.h>
#include "timeseries.h"

using namespace timeseries;
namespace ts_mqtt
{
    namespace
    {
        bool publishText(MqttClient *client, const String &topic, const String &payload, bool retain)
        {
            // Stream with a known size; the buffered mode truncates payloads above the 128/256 byte TX buffer.
            client->beginMessage(topic, static_cast<unsigned long>(payload.length()), retain);
            client->print(payload);
            return client->endMessage() == 1;
        }
    }

    CTimeseriesMQTT::CTimeseriesMQTT(
        const String &topic,
        const String &server,
        CTimeHelper *timehelper,
        MqttClient *client,
        const String &deviceID) : CTimeseries(server, timehelper),
                                  m_DeviceID(deviceID),
                                  m_Topic(topic),
                                  m_Client(client)
    {
    }

    void CTimeseriesMQTT::newValue(const String &name, const double &value)
    {
        Serial.printf("MQTT add value: %s\n", name.c_str());
        String topic = m_Topic + name + "/data";
        if (!m_Client->connected() || WiFi.status() != WL_CONNECTED)
        {
            Serial.println("MQTT: Not connected");
            m_DiscoveredMetrics.clear();
            keepOffline(name, value);
            return;
        }
        String val = convertValue(value);
        m_Client->beginMessage(topic);
        m_Client->print(val);
        m_Client->endMessage();
        Serial.printf("%s %s\n", topic.c_str(), val.c_str());

        // Retained copy for Home Assistant; the legacy topic above stays unchanged.
        if (m_DeviceID.length() > 0 && name.startsWith(m_DeviceID))
        {
            const String metric = name.substring(m_DeviceID.length());
            if (metric.length() > 0)
            {
                if (m_DiscoveredMetrics.count(metric) == 0)
                {
                    publishMeasurementDiscovery(metric);
                    m_DiscoveredMetrics.insert(metric);
                }
                m_Client->beginMessage("iotedge/" + m_DeviceID + "/state/" + metric, true);
                m_Client->print(val);
                m_Client->endMessage();
            }
        }
    }

    bool CTimeseriesMQTT::reportHealth(const DeviceHealth &health)
    {
        bool mqttReported = false;
        if (!m_Client->connected())
        {
            Serial.println("MQTT: Not connected for health report");
            m_DiagnosticsDiscovered = false;
        }
        else
        {
            const String body = ingest::encodeHealth(health);
            const String topic = "iotedge/" + health.Device + "/health";
            m_Client->beginMessage(topic, static_cast<unsigned long>(body.length()), true);
            m_Client->print(body);
            mqttReported = m_Client->endMessage() == 1;
            if (mqttReported)
            {
                m_Client->beginMessage("iotedge/" + health.Device + "/availability", true);
                m_Client->print("online");
                mqttReported = m_Client->endMessage() == 1;
                if (mqttReported && !m_DiagnosticsDiscovered)
                {
                    m_DiagnosticsDiscovered = publishDiscovery(health);
                    mqttReported = m_DiagnosticsDiscovered;
                }
            }
        }
        // HTTP only as the fallback: it blocks the loop for up to 3 s, and the
        // server would do the same work twice.
        return mqttReported || CTimeseries::reportHealth(health);
    }

    void CTimeseriesMQTT::rediscover()
    {
        m_DiscoveredMetrics.clear();
        m_DiagnosticsDiscovered = false;
    }

    ha::DeviceInfo CTimeseriesMQTT::deviceInfo(const String &device) const
    {
        ha::DeviceInfo info = m_DeviceInfo;
        info.id = device;
        return info;
    }

    void CTimeseriesMQTT::publishMeasurementDiscovery(const String &metric)
    {
        const ha::Message message =
            ha::measurementDiscovery(deviceInfo(m_DeviceID), metric, m_ExpireAfterSeconds);
        publishText(m_Client, message.topic, message.payload, message.retain);
    }

    bool CTimeseriesMQTT::publishDiscovery(const DeviceHealth &health)
    {
        ha::DeviceInfo info = deviceInfo(health.Device);
        if (info.swVersion.isEmpty())
        {
            info.swVersion = health.FirmwareVersion;
        }
        for (const ha::Message &message : ha::healthDiscovery(info))
        {
            if (!publishText(m_Client, message.topic, message.payload, message.retain))
            {
                return false;
            }
        }
        return true;
    }

}
