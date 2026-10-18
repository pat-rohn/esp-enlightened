

#include "ts_mqtt.h"
#include <ArduinoJson.h>
#include "timeseries.h"
#include <Ticker.h>

using namespace timeseries;
namespace ts_mqtt
{

    CTimeseriesMQTT::CTimeseriesMQTT(
        const String &topic,
        const String &server,
        CTimeHelper *timehelper,
        MqttClient *client) : CTimeseries(server, timehelper),
                              m_Topic(topic),
                              m_Client(client)
    {
    }

    void CTimeseriesMQTT::newValue(const String &name, const double &value)
    {
        Serial.printf("MQTT add value: %s\n", name.c_str());
        String topic = m_Topic + name + "/data";
        if (!m_Client->connected())
        {
            Serial.println("MQTT: Not connected");
            return;
        }
        String val = convertValue(value);
        m_Client->beginMessage(topic);
        m_Client->print(val);
        m_Client->endMessage();
        Serial.printf("%s %s\n", topic.c_str(), val.c_str());
    }

    bool CTimeseriesMQTT::reportHealth(const DeviceHealth &health)
    {
        if (!m_Client->connected())
        {
            Serial.println("MQTT: Not connected for health report");
            return false;
        }
        JsonDocument doc;
        doc["device"] = health.Device;
        doc["boot_id"] = health.BootID;
        doc["firmware_version"] = health.FirmwareVersion;
        doc["uptime_seconds"] = health.UptimeSeconds;
        doc["free_heap_bytes"] = health.FreeHeapBytes;
        doc["wifi_rssi"] = health.WiFiRSSI;
        doc["time_synced"] = health.TimeSynced;
        doc["sensor_age_seconds"] = health.SensorAgeSeconds;

        const String topic = "iotedge/" + health.Device + "/health";
        m_Client->beginMessage(topic, true);
        serializeJson(doc, *m_Client);
        return m_Client->endMessage() == 1;
    }

}
