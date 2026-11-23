#include "ha_discovery.h"

#include "ha_metric.h"

namespace ha
{
    bool publishAll(Publisher &publisher, const std::vector<Message> &messages)
    {
        for (const Message &message : messages)
        {
            if (!publisher.publish(message.topic, message.payload, message.retain))
            {
                return false;
            }
        }
        return true;
    }

    String availabilityTopic(const String &device)
    {
        return "iotedge/" + device + "/availability";
    }

    String discoveryTopic(const char *component, const String &device, const String &objectId)
    {
        return String("homeassistant/") + component + "/" + device + "_" + objectId + "/config";
    }

    String uniqueId(const String &device, const String &objectId)
    {
        return "enlightened_" + device + "_" + objectId;
    }

    void addDevice(JsonDocument &doc, const DeviceInfo &device)
    {
        doc["availability_topic"] = availabilityTopic(device.id);
        doc["payload_available"] = "online";
        doc["payload_not_available"] = "offline";
        JsonObject block = doc["device"].to<JsonObject>();
        // go-iotedge uses the same identifier for last_seen and restarts.
        block["identifiers"].to<JsonArray>().add("enlightened:" + device.id);
        block["name"] = device.id;
        block["manufacturer"] = "esp-enlightened";
        block["model"] = device.model.isEmpty() ? String("esp-enlightened") : device.model;
        if (!device.hwVersion.isEmpty())
        {
            block["hw_version"] = device.hwVersion;
        }
        if (!device.swVersion.isEmpty())
        {
            block["sw_version"] = device.swVersion;
        }
        if (!device.ip.isEmpty())
        {
            block["configuration_url"] = "http://" + device.ip + "/";
        }
        if (!device.mac.isEmpty())
        {
            JsonArray connection = block["connections"].to<JsonArray>().add<JsonArray>();
            connection.add("mac");
            connection.add(device.mac);
        }
    }

    JsonDocument entity(const DeviceInfo &device, const String &objectId, const char *name)
    {
        JsonDocument doc;
        doc["name"] = name;
        doc["unique_id"] = uniqueId(device.id, objectId);
        addDevice(doc, device);
        return doc;
    }

    Message discovery(const char *component, const DeviceInfo &device, const String &objectId,
                      const JsonDocument &doc)
    {
        Message message;
        message.topic = discoveryTopic(component, device.id, objectId);
        serializeJson(doc, message.payload);
        return message;
    }

    Message measurementDiscovery(const DeviceInfo &device, const String &metric,
                                 int expireAfterSeconds)
    {
        const ha_metric::Meta meta = ha_metric::metaFor(metric);
        JsonDocument doc = entity(device, metric, metric.c_str());
        doc["state_topic"] = "iotedge/" + device.id + "/state/" + metric;
        doc["state_class"] = meta.stateClass;
        if (meta.unit != nullptr)
        {
            doc["unit_of_measurement"] = meta.unit;
        }
        if (meta.deviceClass != nullptr)
        {
            doc["device_class"] = meta.deviceClass;
        }
        if (expireAfterSeconds > 0)
        {
            doc["expire_after"] = expireAfterSeconds;
        }
        return discovery("sensor", device, metric, doc);
    }

    std::vector<Message> healthDiscovery(const DeviceInfo &device)
    {
        struct Entity
        {
            const char *component;
            const char *metric;
            const char *name;
            const char *valueTemplate;
            const char *unit;
            const char *deviceClass;
        };
        static const Entity entities[] = {
            {"sensor", "firmware_version", "Firmware version", "{{ value_json.firmware_version }}", nullptr, nullptr},
            {"sensor", "uptime", "Uptime", "{{ value_json.uptime_seconds }}", "s", "duration"},
            {"sensor", "wifi_rssi", "Wi-Fi RSSI", "{{ value_json.wifi_rssi }}", "dBm", "signal_strength"},
            {"sensor", "free_heap", "Free heap", "{{ value_json.free_heap_bytes }}", "B", "data_size"},
            {"sensor", "sensor_age", "Sensor freshness", "{{ value_json.sensor_age_seconds }}", "s", "duration"},
            {"binary_sensor", "time_synced", "Clock synchronized", "{{ 'ON' if value_json.time_synced else 'OFF' }}", nullptr, nullptr},
        };

        std::vector<Message> messages;
        // Connectivity follows the retained availability topic (LWT/birth) only.
        JsonDocument connectivity = entity(device, "connectivity", "Connectivity");
        connectivity["state_topic"] = availabilityTopic(device.id);
        connectivity["payload_on"] = "online";
        connectivity["payload_off"] = "offline";
        connectivity["device_class"] = "connectivity";
        connectivity["entity_category"] = "diagnostic";
        // Its own state is the availability topic: without this it would show
        // "unavailable" exactly when it should show "disconnected".
        connectivity.remove("availability_topic");
        connectivity.remove("payload_available");
        connectivity.remove("payload_not_available");
        messages.push_back(discovery("binary_sensor", device, "connectivity", connectivity));

        const String healthTopic = "iotedge/" + device.id + "/health";
        for (const Entity &e : entities)
        {
            JsonDocument doc = entity(device, e.metric, e.name);
            doc["state_topic"] = healthTopic;
            doc["value_template"] = e.valueTemplate;
            doc["entity_category"] = "diagnostic";
            if (e.unit != nullptr)
            {
                doc["unit_of_measurement"] = e.unit;
            }
            if (e.deviceClass != nullptr)
            {
                doc["device_class"] = e.deviceClass;
            }
            messages.push_back(discovery(e.component, device, e.metric, doc));
        }
        return messages;
    }
}
