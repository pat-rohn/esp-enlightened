#ifndef HA_DISCOVERY_H
#define HA_DISCOVERY_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>

// Home Assistant MQTT discovery: what every entity of a device shares (device
// block, availability) and the measurement and health entities. Pure, so the
// host tests check the payloads; ts_mqtt and the lamp's bridge publish them.
namespace ha
{
    // Shown on the device page in Home Assistant. Every discovery message of a
    // device carries the same block, so HA keeps one device.
    struct DeviceInfo
    {
        String id;        // SensorID
        String swVersion; // firmware version
        String model;     // the board
        String hwVersion; // the chip
        String ip;        // for the "Visit" link; empty leaves it out
        String mac;       // "AA:BB:CC:DD:EE:FF"; empty leaves it out
    };

    struct Message
    {
        String topic;
        String payload;
        bool retain = true;
    };

    // Where the device publishes; MqttClient on the device, a recording fake
    // in the host tests.
    class Publisher
    {
    public:
        virtual ~Publisher() {}
        virtual bool publish(const String &topic, const String &payload, bool retain) = 0;
    };

    // Publishes every message; false when one fails (the rest are not sent).
    bool publishAll(Publisher &publisher, const std::vector<Message> &messages);

    String availabilityTopic(const String &device);
    // homeassistant/<component>/<device>_<objectId>/config
    String discoveryTopic(const char *component, const String &device, const String &objectId);
    String uniqueId(const String &device, const String &objectId);

    // Availability and the device block.
    void addDevice(JsonDocument &doc, const DeviceInfo &device);
    // name, unique_id, availability and the device block.
    JsonDocument entity(const DeviceInfo &device, const String &objectId, const char *name);
    Message discovery(const char *component, const DeviceInfo &device, const String &objectId,
                      const JsonDocument &doc);

    // A measurement such as "Temperature" on iotedge/<device>/state/<metric>.
    // `expireAfterSeconds` > 0 makes HA show "unavailable" when no reading came
    // for that long.
    Message measurementDiscovery(const DeviceInfo &device, const String &metric,
                                 int expireAfterSeconds);
    // Connectivity and the diagnostics read from iotedge/<device>/health.
    std::vector<Message> healthDiscovery(const DeviceInfo &device);
}

#endif
