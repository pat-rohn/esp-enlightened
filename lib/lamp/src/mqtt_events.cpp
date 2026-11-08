#include "mqtt_events.h"
#include <ArduinoJson.h>
#include "domain/light_handoff.h"

namespace mqtt_events
{
    MqttClient *mqttClient;
    bool hasCommand = false;
    LightCommand command;
    String topic = "";

    void setup(MqttClient *client, const String t)
    {
        mqttClient = client;
        topic = t;

        if (!mqttClient->connected())
        {
            Serial.println("Mqtt Event: Not connected.");
            return;
        }
        Serial.println("You're connected to the MQTT broker!");
        Serial.println();
        // set the message receive callback
        subscribe();
        // mqttClient->subscribe(String(topic + "status").c_str());
        // topics can be unsubscribed using:
        // mqttClient->unsubscribe(topic);
        Serial.print("Topic: ");
        Serial.println(topic);
    }
    
    void subscribe(){
        mqttClient->onMessage(onMqttMessage);
        Serial.println("\nSubscribing to topics: " + String(topic));
        mqttClient->subscribe(String(topic + "json/set").c_str());
    }

    void sendStateTopic(std::array<uint8_t, 3> c, bool on, double factor)
    {
        if (mqttClient == nullptr)
        {
            return;
        }
        if (!mqttClient->connected())
        {
            Serial.println("MQTT: Not connected");
            return;
        }
        JsonDocument doc;
        /*
        {
            "color_mode": "rgb",
            "state": "ON",
            "brightness": 6,
            "color": {
                "r": 100,
                "g": 70,
                "b": 35
            }
        }
        */
        doc["color_mode"] = "rgb";
        doc["state"] = on ? "ON" : "OFF";
        doc["brightness"] = brightnessPercent(factor * 100.0);
        JsonDocument docRGB;
        docRGB["r"] = c[0];
        docRGB["g"] = c[1];
        docRGB["b"] = c[2];
        doc["color"] = docRGB;

        char buffer[512];
        serializeJsonPretty(doc, buffer);

        mqttClient->beginMessage(String(topic + "json/status").c_str());
        mqttClient->print(buffer);
        Serial.printf("%s %s\n", String(topic + "json/status").c_str(), buffer);
        mqttClient->endMessage();
    }

    bool poll(LightCommand &received)
    {
        // No client in offline mode, no connection without a broker: both
        // are normal, so stay quiet (this runs on every loop pass).
        if (mqttClient == nullptr || !mqttClient->connected())
        {
            return false;
        }
        mqttClient->poll();
        if (hasCommand)
        {
            hasCommand = false;
            received = command;
            return true;
        }
        return false;
    }

    void onMqttMessage(int messageSize)
    {
        String payload = "";
        while (mqttClient->available())
        {
            payload += (char)mqttClient->read();
        }
        Serial.printf("MQTT command (%d bytes): %s\n", messageSize, payload.c_str());
        LightCommand parsed;
        if (parseLightCommand(payload.c_str(), parsed))
        {
            command = parsed;
            hasCommand = true;
        }
        else
        {
            Serial.println("MQTT command ignored");
        }
    }
}
