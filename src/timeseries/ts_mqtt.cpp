

#include "ts_mqtt.h"
#include <ArduinoJson.h>
#include "timeseries.h"
#include <Ticker.h>

using namespace timeseries;
namespace ts_mqtt
{
    namespace
    {
        bool publishJson(MqttClient *client, const String &topic, const JsonDocument &document)
        {
            client->beginMessage(topic, true);
            serializeJson(document, *client);
            return client->endMessage() == 1;
        }
    }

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
        bool mqttReported = false;
        if (!m_Client->connected())
        {
            Serial.println("MQTT: Not connected for health report");
        }
        else
        {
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
            mqttReported = publishJson(m_Client, topic, doc);
            if (mqttReported)
            {
                m_Client->beginMessage("iotedge/" + health.Device + "/availability", true);
                m_Client->print("online");
                mqttReported = m_Client->endMessage() == 1 && publishDiscovery(health);
            }
        }
        const bool httpReported = CTimeseries::reportHealth(health);
        return mqttReported || httpReported;
    }

    bool CTimeseriesMQTT::publishDiscovery(const DeviceHealth &health)
    {
        const String deviceID = "enlightened:" + health.Device;
        const String availabilityTopic = "iotedge/" + health.Device + "/availability";
        const String healthTopic = "iotedge/" + health.Device + "/health";

        JsonDocument firmware;
        firmware["name"] = "Firmware version";
        firmware["unique_id"] = "enlightened_" + health.Device + "_firmware_version";
        firmware["state_topic"] = healthTopic;
        firmware["value_template"] = "{{ value_json.firmware_version }}";
        firmware["entity_category"] = "diagnostic";
        firmware["availability_topic"] = availabilityTopic;
        firmware["payload_available"] = "online";
        firmware["payload_not_available"] = "offline";
        JsonObject firmwareDevice = firmware["device"].to<JsonObject>();
        JsonArray firmwareIdentifiers = firmwareDevice["identifiers"].to<JsonArray>();
        firmwareIdentifiers.add(deviceID);
        firmwareDevice["name"] = health.Device;
        firmwareDevice["sw_version"] = health.FirmwareVersion;
        if (!publishJson(m_Client, "homeassistant/sensor/" + health.Device + "_firmware_version/config", firmware))
        {
            return false;
        }

        JsonDocument uptime;
        uptime["name"] = "Uptime";
        uptime["unique_id"] = "enlightened_" + health.Device + "_uptime";
        uptime["state_topic"] = healthTopic;
        uptime["value_template"] = "{{ value_json.uptime_seconds }}";
        uptime["unit_of_measurement"] = "s";
        uptime["device_class"] = "duration";
        uptime["entity_category"] = "diagnostic";
        uptime["availability_topic"] = availabilityTopic;
        uptime["payload_available"] = "online";
        uptime["payload_not_available"] = "offline";
        JsonObject uptimeDevice = uptime["device"].to<JsonObject>();
        JsonArray uptimeIdentifiers = uptimeDevice["identifiers"].to<JsonArray>();
        uptimeIdentifiers.add(deviceID);
        uptimeDevice["name"] = health.Device;
        return publishJson(m_Client, "homeassistant/sensor/" + health.Device + "_uptime/config", uptime);
    }

}
