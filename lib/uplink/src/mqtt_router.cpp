#include "mqtt_router.h"

#include <cstring>

namespace uplink
{
    void MqttRouter::add(const String &filter, Handler handler)
    {
        m_Filters.push_back(filter);
        m_Handlers.push_back(handler);
    }

    bool MqttRouter::enqueue(const String &topic, const String &payload)
    {
        if (m_Queue.size() >= kMaxQueued || payload.length() > kMaxPayload)
        {
            Serial.printf("MQTT: dropped message on %s\n", topic.c_str());
            return false;
        }
        m_Queue.push_back(Queued{topic, payload});
        return true;
    }

    size_t MqttRouter::dispatch()
    {
        size_t handled = 0;
        while (!m_Queue.empty())
        {
            const Queued message = m_Queue.front();
            m_Queue.pop_front();
            for (size_t i = 0; i < m_Filters.size(); ++i)
            {
                if (matches(m_Filters[i], message.topic))
                {
                    m_Handlers[i](message.topic, message.payload);
                    ++handled;
                    break;
                }
            }
        }
        return handled;
    }

    bool MqttRouter::matches(const String &filter, const String &topic)
    {
        const char *f = filter.c_str();
        const char *t = topic.c_str();
        while (true)
        {
            const char *fEnd = std::strchr(f, '/');
            const char *tEnd = std::strchr(t, '/');
            const size_t fLen = fEnd != nullptr ? static_cast<size_t>(fEnd - f) : std::strlen(f);
            const size_t tLen = tEnd != nullptr ? static_cast<size_t>(tEnd - t) : std::strlen(t);
            if (fLen == 1 && f[0] == '#')
            {
                return fEnd == nullptr;
            }
            const bool levelMatches = (fLen == 1 && f[0] == '+') ||
                                      (fLen == tLen && std::strncmp(f, t, fLen) == 0);
            if (!levelMatches)
            {
                return false;
            }
            if (fEnd == nullptr || tEnd == nullptr)
            {
                return fEnd == nullptr && tEnd == nullptr;
            }
            f = fEnd + 1;
            t = tEnd + 1;
        }
    }
}
