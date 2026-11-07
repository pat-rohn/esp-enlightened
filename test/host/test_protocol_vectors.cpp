#include <unity.h>
#include "Arduino.h"

#include <ArduinoJson.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "ingest_codec.h"

// The shared vectors in ../enlightened-protocol (or $ENLIGHTENED_PROTOCOL_DIR):
// each one holds a body's fields as `input` and the exact `body` the firmware
// must send. go-iotedge decodes the same bodies in its own tests. Without the
// sibling checkout these tests are ignored, unless ENLIGHTENED_PROTOCOL_DIR
// is set (CI), where they fail.

namespace
{
    namespace fs = std::filesystem;

    fs::path protocolDir()
    {
        const char *overridden = std::getenv("ENLIGHTENED_PROTOCOL_DIR");
        return overridden != nullptr ? fs::path(overridden) : fs::path("../enlightened-protocol");
    }

    std::vector<fs::path> vectorsOf(const char *contract)
    {
        std::vector<fs::path> files;
        const fs::path dir = protocolDir() / "vectors" / contract;
        if (!fs::is_directory(dir))
        {
            return files;
        }
        for (const auto &entry : fs::directory_iterator(dir))
        {
            if (entry.path().extension() == ".json")
            {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        return files;
    }

    std::string readFile(const fs::path &path)
    {
        std::ifstream in(path);
        std::stringstream buffer;
        buffer << in.rdbuf();
        return buffer.str();
    }

    String text(JsonVariantConst value)
    {
        const char *s = value.as<const char *>();
        return String(s == nullptr ? "" : s);
    }

    // Runs `check` on every vector of `contract`. Without vectors the test
    // is ignored for a plain sibling checkout, but fails when
    // ENLIGHTENED_PROTOCOL_DIR is set: CI sets it, and a broken pin there
    // must not pass silently.
    template <typename Check>
    void forEachVector(const char *contract, Check check)
    {
        const std::vector<fs::path> files = vectorsOf(contract);
        if (files.empty())
        {
            const std::string message = "no vectors in " + (protocolDir() / "vectors" / contract).string();
            if (std::getenv("ENLIGHTENED_PROTOCOL_DIR") != nullptr)
            {
                TEST_FAIL_MESSAGE(message.c_str());
            }
            TEST_IGNORE_MESSAGE(message.c_str());
            return;
        }
        for (const fs::path &file : files)
        {
            JsonDocument vector;
            const DeserializationError error = deserializeJson(vector, readFile(file));
            TEST_ASSERT_FALSE_MESSAGE(error, file.string().c_str());
            const String expected = text(vector["body"]);
            const String actual = check(vector["input"].as<JsonObjectConst>());
            TEST_ASSERT_EQUAL_STRING_MESSAGE(expected.c_str(), actual.c_str(), file.string().c_str());
        }
    }
}

void test_protocol_init_device_vectors()
{
    forEachVector("init-device", [](JsonObjectConst input)
                  {
        ingest::DeviceDesc device(text(input["Name"]), text(input["Description"]));
        for (JsonVariantConst sensor : input["Sensors"].as<JsonArrayConst>())
        {
            device.Sensors.push_back(text(sensor));
        }
        return ingest::encodeInitDevice(device); });
}

void test_protocol_health_vectors()
{
    forEachVector("monitoring-health", [](JsonObjectConst input)
                  {
        ingest::DeviceHealth health;
        health.Device = text(input["Device"]);
        health.BootID = text(input["BootID"]);
        health.FirmwareVersion = text(input["FirmwareVersion"]);
        health.UptimeSeconds = input["UptimeSeconds"].as<unsigned long>();
        health.FreeHeapBytes = input["FreeHeapBytes"].as<unsigned long>();
        health.WiFiRSSI = input["WiFiRSSI"].as<int>();
        health.TimeSynced = input["TimeSynced"].as<bool>();
        health.SensorAgeSeconds = input["SensorAgeSeconds"].as<long>();
        return ingest::encodeHealth(health); });
}

void test_protocol_upload_vectors()
{
    forEachVector("upload-data", [](JsonObjectConst input)
                  {
        std::vector<ingest::Series> series;
        for (JsonObjectConst entry : input["Series"].as<JsonArrayConst>())
        {
            ingest::Series one;
            one.Tag = text(entry["Tag"]);
            for (JsonObjectConst point : entry["Points"].as<JsonArrayConst>())
            {
                one.Points.push_back({text(point["Timestamp"]), point["Value"].as<double>()});
            }
            series.push_back(one);
        }
        return ingest::encodeUpload(series); });
}

void test_protocol_log_vectors()
{
    forEachVector("api-log", [](JsonObjectConst input)
                  { return ingest::encodeLog(text(input["Device"]), text(input["Text"]), input["Level"].as<int>()); });
}
