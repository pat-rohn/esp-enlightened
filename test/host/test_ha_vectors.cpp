#include <unity.h>
#include "Arduino.h"

#include <ArduinoJson.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "domain/configuration_codec.h"
#include "domain/ha_lamp.h"
#include "ha_discovery.h"

// The Home Assistant vectors in ../enlightened-protocol (vectors/ha-*): the
// state JSON, the commands and the whole discovery of a device. The same files
// drive the Home Assistant contract test there (ha/), which feeds them to a real
// Home Assistant. With HA_VECTORS_WRITE=1 this test writes the firmware's
// output into the vectors instead of comparing; review the diff before
// committing it.

namespace
{
    namespace fs = std::filesystem;

    fs::path protocolDir()
    {
        const char *overridden = std::getenv("ENLIGHTENED_PROTOCOL_DIR");
        return overridden != nullptr ? fs::path(overridden) : fs::path("../enlightened-protocol");
    }

    bool writing()
    {
        const char *write = std::getenv("HA_VECTORS_WRITE");
        return write != nullptr && std::string(write) == "1";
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

    String json(JsonVariantConst value)
    {
        String out;
        serializeJson(value, out);
        return out;
    }

    // Runs `fill` on every vector of `dir`: it compares the firmware's output
    // with the vector, or with HA_VECTORS_WRITE=1 writes it in.
    void forEachVector(const char *dir, const std::function<void(JsonDocument &, const std::string &)> &fill)
    {
        std::vector<fs::path> files;
        const fs::path path = protocolDir() / "vectors" / dir;
        if (fs::is_directory(path))
        {
            for (const auto &entry : fs::directory_iterator(path))
            {
                if (entry.path().extension() == ".json")
                {
                    files.push_back(entry.path());
                }
            }
        }
        std::sort(files.begin(), files.end());
        if (files.empty())
        {
            const std::string message = "no vectors in " + path.string();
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
            TEST_ASSERT_FALSE_MESSAGE(deserializeJson(vector, readFile(file)), file.string().c_str());
            fill(vector, file.string());
            if (writing())
            {
                String out;
                serializeJsonPretty(vector, out);
                std::ofstream(file) << out.c_str() << "\n";
            }
        }
    }

    // Compares, or sets the field when writing.
    void expectString(JsonDocument &vector, const char *key, const String &actual, const std::string &file)
    {
        if (writing())
        {
            vector[key] = actual;
            return;
        }
        TEST_ASSERT_EQUAL_STRING_MESSAGE(text(vector[key]).c_str(), actual.c_str(), file.c_str());
    }

    configuration::Configuration configFrom(JsonVariantConst current, const std::string &file)
    {
        String error;
        auto parsed = configuration::deserializeConfig(json(current).c_str(), configuration::Configuration(),
                                                       configuration::ParseMode::Strict, &error);
        TEST_ASSERT_TRUE_MESSAGE(parsed.first, (file + ": " + error.c_str()).c_str());
        return parsed.second;
    }

    const char *actionName(ha_lamp::Action action)
    {
        switch (action)
        {
        case ha_lamp::Action::StageConfig: return "stage_config";
        case ha_lamp::Action::TestSunrise: return "test_sunrise";
        case ha_lamp::Action::StopSunrise: return "stop_sunrise";
        case ha_lamp::Action::Restart: return "restart";
        case ha_lamp::Action::CalibrateCo2: return "calibrate_co2";
        default: return "none";
        }
    }
}

void test_ha_command_vectors()
{
    forEachVector("ha-commands", [](JsonDocument &vector, const std::string &file)
                  {
        const configuration::Configuration current = configFrom(vector["current"], file);
        const ha_lamp::Command command =
            ha_lamp::translate(text(vector["device"]), text(vector["topic"]), text(vector["payload"]), current);
        expectString(vector, "action", actionName(command.action), file);
        expectString(vector, "config", command.config, file);
        if (command.action == ha_lamp::Action::StageConfig)
        {
            // What the device stages must be a config it accepts.
            configuration::Configuration next = configFrom(vector["current"], file);
            String error;
            TEST_ASSERT_TRUE_MESSAGE(configuration::deserializeConfig(command.config.c_str(), next,
                                                                      configuration::ParseMode::Strict, &error)
                                         .first,
                                     file.c_str());
        } });
}

void test_ha_alarm_state_vectors()
{
    forEachVector("ha-alarm-state", [](JsonDocument &vector, const std::string &file)
                  {
        JsonVariantConst input = vector["input"];
        const configuration::SunriseSettings settings =
            configuration::deserializeSunrise(input["SunriseSettings"], configuration::SunriseSettings(),
                                              configuration::ParseMode::Strict);
        expectString(vector, "body",
                     ha_lamp::alarmState(settings, input["Running"].as<bool>(), text(input["Next"])), file); });
}

void test_ha_wakelight_state_vectors()
{
    forEachVector("ha-wakelight-state", [](JsonDocument &vector, const std::string &file)
                  {
        JsonVariantConst input = vector["input"];
        const configuration::WakeLightSettings settings =
            configuration::deserializeWakeLight(input["WakeLight"], configuration::WakeLightSettings(),
                                                configuration::ParseMode::Strict);
        expectString(vector, "body",
                     ha_lamp::wakeLightState(settings, text(input["Status"]).c_str(), input["Fading"].as<bool>(),
                                             input["SecondOfDay"].as<long>()),
                     file); });
}

void test_ha_display_state_vectors()
{
    forEachVector("ha-display-state", [](JsonDocument &vector, const std::string &file)
                  {
        JsonDocument doc;
        doc["DisplayType"] = 1;
        doc["DisplayBrightness"] = vector["input"]["DisplayBrightness"];
        doc["DisplayNightBrightness"] = vector["input"]["DisplayNightBrightness"];
        const configuration::Configuration config = configFrom(doc.as<JsonVariantConst>(), file);
        expectString(vector, "body", ha_lamp::displayState(config.Display), file); });
}

void test_ha_discovery_vectors()
{
    forEachVector("ha-discovery", [](JsonDocument &vector, const std::string &file)
                  {
        JsonVariantConst d = vector["device"];
        ha::DeviceInfo device;
        device.id = text(d["id"]);
        device.swVersion = text(d["swVersion"]);
        device.model = text(d["model"]);
        device.hwVersion = text(d["hwVersion"]);
        device.ip = text(d["ip"]);
        device.mac = text(d["mac"]);
        JsonVariantConst f = vector["features"];
        ha_lamp::Features features;
        features.numberOfLeds = f["numberOfLeds"].as<int>();
        features.lightTopic = text(f["lightTopic"]);
        features.display = f["display"].as<bool>();
        features.co2Calibration = f["co2Calibration"].as<bool>();
        features.button1 = f["button1"].as<bool>();
        features.button2 = f["button2"].as<bool>();

        // In the order the device publishes: health, readings, the lamp.
        std::vector<ha::Message> messages = ha::healthDiscovery(device);
        for (JsonVariantConst metric : vector["metrics"].as<JsonArrayConst>())
        {
            messages.push_back(ha::measurementDiscovery(device, text(metric), vector["expireAfter"].as<int>()));
        }
        if (vector["lamp"].as<bool>())
        {
            for (const ha::Message &message : ha_lamp::discovery(device, features))
            {
                messages.push_back(message);
            }
        }

        if (writing())
        {
            JsonArray out = vector["messages"].to<JsonArray>();
            for (const ha::Message &message : messages)
            {
                JsonObject entry = out.add<JsonObject>();
                entry["topic"] = message.topic;
                entry["payload"] = message.payload;
            }
            return;
        }
        JsonArrayConst expected = vector["messages"].as<JsonArrayConst>();
        TEST_ASSERT_EQUAL_MESSAGE(expected.size(), messages.size(), file.c_str());
        for (size_t i = 0; i < messages.size(); ++i)
        {
            const std::string where = file + ": " + messages[i].topic.c_str();
            TEST_ASSERT_EQUAL_STRING_MESSAGE(text(expected[i]["topic"]).c_str(), messages[i].topic.c_str(), where.c_str());
            TEST_ASSERT_EQUAL_STRING_MESSAGE(text(expected[i]["payload"]).c_str(), messages[i].payload.c_str(), where.c_str());
        } });
}
