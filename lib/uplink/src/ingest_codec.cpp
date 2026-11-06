#include "ingest_codec.h"

#include <ArduinoJson.h>

namespace ingest
{
    String formatValue(double value)
    {
        if (value < 0.00001)
        {
            return String(value, 8);
        }
        if (value < 0.001)
        {
            return String(value, 5);
        }
        return String(value, 4);
    }

    String encodeInitDevice(const DeviceDesc &device)
    {
        JsonDocument doc;
        JsonObject devObj = doc["Device"].to<JsonObject>();
        devObj["Name"] = device.Name;
        devObj["Description"] = device.Description;
        JsonArray sensors = devObj["Sensors"].to<JsonArray>();
        for (const auto &s : device.Sensors)
        {
            sensors.add(s);
        }
        String body;
        serializeJson(doc, body);
        return body;
    }

    String encodeHealth(const DeviceHealth &health)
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
        String body;
        serializeJson(doc, body);
        return body;
    }

    String encodeUpload(const std::vector<Series> &series)
    {
        // An empty upload serializes as "null", as it always has.
        JsonDocument doc;
        for (const Series &entry : series)
        {
            JsonObject tsEntry = doc.add<JsonObject>();
            tsEntry["Tag"] = entry.Tag;
            JsonArray timestamps = tsEntry["Timestamps"].to<JsonArray>();
            JsonArray values = tsEntry["Values"].to<JsonArray>();
            for (const DataPoint &point : entry.Points)
            {
                timestamps.add(point.Timestamp);
                values.add(formatValue(point.Value));
            }
        }
        String body;
        serializeJson(doc, body);
        return body;
    }

    String serverUrl(const String &serverAddress)
    {
        return serverAddress.indexOf("://") >= 0 ? serverAddress : "http://" + serverAddress;
    }

    String encodeLog(const String &device, const String &text, int level)
    {
        JsonDocument doc;
        doc["Device"] = device;
        doc["Text"] = text;
        doc["Level"] = level;
        String body;
        serializeJson(doc, body);
        return body;
    }
}
