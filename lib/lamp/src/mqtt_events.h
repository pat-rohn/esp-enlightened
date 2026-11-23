#ifndef MQTT_EVENTS_H
#define MQTT_EVENTS_H

#include <Arduino.h>
#include "ArduinoMqttClient.h"
#include "domain/light_command.h"
#include "ledstrip.h"

// The light in Home Assistant: JSON schema on <MQTTTopic>json/set and
// <MQTTTopic>json/status. The discovery config comes from ha_lamp (H6), so no
// YAML is needed; the topics are the ones a hand-written YAML light used.
namespace mqtt_events
{
    void setup(MqttClient *mqttClient, const String &topic);
    // The router hands json/set payloads here; handleMQTT() in loop() applies
    // them through poll().
    void onCommand(const String &payload);
    // True when a command arrived.
    bool poll(LightCommand &received);
    // What the strip shows, retained, so HA knows it after a restart (F1).
    // Any mode but off is ON; an animation is reported as its effect.
    void publishStrip(LedStrip *leds);
}

#endif
