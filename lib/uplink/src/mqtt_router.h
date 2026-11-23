#ifndef MQTT_ROUTER_H
#define MQTT_ROUTER_H

#include <Arduino.h>
#include <deque>
#include <functional>
#include <vector>

namespace uplink
{
    // ArduinoMqttClient has one message callback. The router owns it: each
    // part of the firmware adds the topic filters it wants, the session
    // subscribes them on every new connection, and messages are handed out
    // from loop(), after the client's poll, never from inside the callback.
    class MqttRouter
    {
    public:
        using Handler = std::function<void(const String &topic, const String &payload)>;

        static constexpr size_t kMaxQueued = 8;
        static constexpr size_t kMaxPayload = 1024;

        // An MQTT filter: "+" for one level, a trailing "#" for the rest.
        void add(const String &filter, Handler handler);
        const std::vector<String> &filters() const { return m_Filters; }

        // From the client callback. Drops the message when the queue is full
        // or the payload too long; true when it was queued.
        bool enqueue(const String &topic, const String &payload);
        // From loop(): hands out what was queued, in order. Returns how many
        // messages had a handler.
        size_t dispatch();

        static bool matches(const String &filter, const String &topic);

    private:
        struct Queued
        {
            String topic;
            String payload;
        };
        std::vector<String> m_Filters;
        std::vector<Handler> m_Handlers;
        std::deque<Queued> m_Queue;
    };
}

#endif
