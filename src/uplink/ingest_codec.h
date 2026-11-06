#ifndef UPLINK_INGEST_CODEC_H
#define UPLINK_INGEST_CODEC_H

#include <Arduino.h>
#include <vector>

// Bodies the firmware sends to go-iotedge, built in one place so the host
// tests can check them against the shared protocol vectors. Nothing here does
// I/O; the HTTP and MQTT uplinks only move the strings.
namespace ingest
{
    struct DeviceDesc
    {
        String Name;
        std::vector<String> Sensors;
        String Description;
        DeviceDesc() {}
        DeviceDesc(const String &name, const String &desc) : Name(name), Description(desc) {}
    };

    struct DeviceHealth
    {
        String Device;
        String BootID;
        String FirmwareVersion;
        unsigned long UptimeSeconds = 0;
        unsigned long FreeHeapBytes = 0;
        // Signal strength of whatever link the device uses. Sent as
        // "wifi_rssi" for now; renaming it is a contract change.
        int WiFiRSSI = 0;
        bool TimeSynced = false;
        long SensorAgeSeconds = -1;
    };

    struct DataPoint
    {
        String Timestamp;
        double Value;
    };

    struct Series
    {
        String Tag;
        std::vector<DataPoint> Points;
    };

    // ServerAddress may carry its scheme; a bare host:port gets http://.
    String serverUrl(const String &serverAddress);

    // A measurement as text: more decimals for small values, so a reading of
    // 0.00002 does not collapse to "0.0000". Also the MQTT measurement payload.
    String formatValue(double value);

    // POST /init-device
    String encodeInitDevice(const DeviceDesc &device);
    // POST /monitoring/health and MQTT iotedge/<device>/health
    String encodeHealth(const DeviceHealth &health);
    // POST /timeseries/save (also accepted as /upload-data)
    String encodeUpload(const std::vector<Series> &series);
    // POST /api/log; level 0=Debug .. 3=Error
    String encodeLog(const String &device, const String &text, int level);
}

#endif
