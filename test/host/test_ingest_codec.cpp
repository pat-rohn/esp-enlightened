#include <unity.h>
#include "Arduino.h"

#include "../../../lib/uplink/src/ingest_codec.cpp"

// The exact bodies go-iotedge receives. Field names and order are the
// contract; see the iot-workspace map of HTTP endpoints.

void test_init_device_body()
{
    ingest::DeviceDesc device("kitchen", "ESP32;fw:x;ip:192.168.1.2");
    device.Sensors.push_back("Temperature");
    device.Sensors.push_back("CO2");
    TEST_ASSERT_EQUAL_STRING(
        "{\"Device\":{\"Name\":\"kitchen\",\"Description\":\"ESP32;fw:x;ip:192.168.1.2\","
        "\"Sensors\":[\"Temperature\",\"CO2\"]}}",
        ingest::encodeInitDevice(device).c_str());
}

void test_health_body()
{
    ingest::DeviceHealth health;
    health.Device = "kitchen";
    health.BootID = "a1b2-3c";
    health.FirmwareVersion = "2026-11-06-abc1234";
    health.UptimeSeconds = 120;
    health.FreeHeapBytes = 40000;
    health.WiFiRSSI = -61;
    health.TimeSynced = true;
    health.SensorAgeSeconds = 5;
    TEST_ASSERT_EQUAL_STRING(
        "{\"device\":\"kitchen\",\"boot_id\":\"a1b2-3c\",\"firmware_version\":\"2026-11-06-abc1234\","
        "\"uptime_seconds\":120,\"free_heap_bytes\":40000,\"wifi_rssi\":-61,"
        "\"time_synced\":true,\"sensor_age_seconds\":5}",
        ingest::encodeHealth(health).c_str());
}

void test_upload_body_sends_values_as_text()
{
    ingest::Series series;
    series.Tag = "kitchenTemperature";
    series.Points.push_back({"2026-11-06T19:00:00.000Z", 21.5});
    series.Points.push_back({"2026-11-06T19:01:00.000Z", 21.25});
    TEST_ASSERT_EQUAL_STRING(
        "[{\"Tag\":\"kitchenTemperature\","
        "\"Timestamps\":[\"2026-11-06T19:00:00.000Z\",\"2026-11-06T19:01:00.000Z\"],"
        "\"Values\":[\"21.5000\",\"21.2500\"]}]",
        ingest::encodeUpload({series}).c_str());
}

void test_log_body()
{
    TEST_ASSERT_EQUAL_STRING("{\"Device\":\"kitchen\",\"Text\":\"No sensors found\",\"Level\":2}",
                             ingest::encodeLog("kitchen", "No sensors found", 2).c_str());
}

void test_small_values_keep_their_digits()
{
    TEST_ASSERT_EQUAL_STRING("415.0000", ingest::formatValue(415.0).c_str());
    TEST_ASSERT_EQUAL_STRING("0.00050", ingest::formatValue(0.0005).c_str());
    TEST_ASSERT_EQUAL_STRING("0.00000200", ingest::formatValue(0.000002).c_str());
}

void test_server_url_adds_http_only_to_a_bare_address()
{
    TEST_ASSERT_EQUAL_STRING("http://frick-server.local:3004",
                             ingest::serverUrl("frick-server.local:3004").c_str());
    TEST_ASSERT_EQUAL_STRING("https://iot.example:3004",
                             ingest::serverUrl("https://iot.example:3004").c_str());
}
