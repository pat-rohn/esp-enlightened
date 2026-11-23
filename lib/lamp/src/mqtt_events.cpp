#include "mqtt_events.h"
#include <ArduinoJson.h>
#include "domain/light_handoff.h"

static_assert(light_effect::kModeOn == static_cast<int>(LedStrip::LEDModes::on), "light_effect modes");
static_assert(light_effect::kModeOff == static_cast<int>(LedStrip::LEDModes::off), "light_effect modes");
static_assert(light_effect::kModeCampfire == static_cast<int>(LedStrip::LEDModes::campfire), "light_effect modes");
static_assert(light_effect::kModeColorful == static_cast<int>(LedStrip::LEDModes::colorful), "light_effect modes");
static_assert(light_effect::kModeSunrise == static_cast<int>(LedStrip::LEDModes::sunrise), "light_effect modes");
static_assert(light_effect::kModePulse == static_cast<int>(LedStrip::LEDModes::pulse), "light_effect modes");

namespace mqtt_events
{
    namespace
    {
        MqttClient *mqttClient = nullptr;
        bool hasCommand = false;
        LightCommand command;
        String topic = "";
    }

    void setup(MqttClient *client, const String &t)
    {
        mqttClient = client;
        topic = t;
    }

    void onCommand(const String &payload)
    {
        Serial.printf("MQTT light command: %s\n", payload.c_str());
        LightCommand parsed;
        if (parseLightCommand(payload.c_str(), parsed))
        {
            command = parsed;
            hasCommand = true;
        }
        else
        {
            Serial.println("MQTT light command ignored");
        }
    }

    bool poll(LightCommand &received)
    {
        if (hasCommand)
        {
            hasCommand = false;
            received = command;
            return true;
        }
        return false;
    }

    void publishStrip(LedStrip *leds)
    {
        if (mqttClient == nullptr || leds == nullptr || !mqttClient->connected())
        {
            return;
        }
        const int mode = static_cast<int>(leds->m_LEDMode);
        const std::array<uint8_t, 3> c = leds->getColor();
        JsonDocument doc;
        doc["color_mode"] = "rgb";
        doc["state"] = mode == light_effect::kModeOff ? "OFF" : "ON";
        // A sunrise ramps up from 0: report where it is heading, as HA has no
        // notion of a ramp and 0 would read as off.
        doc["brightness"] = mode == light_effect::kModeSunrise ? 100 : brightnessPercent(leds->m_Factor * 100.0);
        JsonObject color = doc["color"].to<JsonObject>();
        color["r"] = c[0];
        color["g"] = c[1];
        color["b"] = c[2];
        const char *effect = light_effect::nameOf(mode);
        if (effect != nullptr)
        {
            doc["effect"] = effect;
        }

        String body;
        serializeJson(doc, body);
        const String stateTopic = topic + "json/status";
        mqttClient->beginMessage(stateTopic, static_cast<unsigned long>(body.length()), true);
        mqttClient->print(body);
        mqttClient->endMessage();
        Serial.printf("%s %s\n", stateTopic.c_str(), body.c_str());
    }
}
