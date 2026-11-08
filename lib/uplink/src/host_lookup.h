#ifndef UPLINK_HOST_LOOKUP_H
#define UPLINK_HOST_LOOKUP_H

#include <Arduino.h>
#include "domain/retry_backoff.h"

class IPAddress;

namespace uplink
{
    // A failed name lookup blocks the loop for seconds. MQTT and HTTP share one
    // lookup: a result is kept until a connection to it fails, and a failure is
    // not tried again before its backoff has passed, whichever client asks.
    // The resolver is a parameter so this can be tested on the host.
    class HostLookup
    {
    public:
        using Resolver = bool (*)(const char *host, uint32_t &ip);

        HostLookup(Resolver resolver, unsigned long firstDelayMs, unsigned long maxDelayMs)
            : m_Resolver(resolver), m_Backoff(firstDelayMs, maxDelayMs)
        {
        }

        bool resolve(const String &host, unsigned long now, uint32_t &ip)
        {
            if (m_HasResult && m_Host == host)
            {
                ip = m_Ip;
                return true;
            }
            if (!(m_Host == host))
            {
                m_Host = host;
                m_HasResult = false;
                m_Backoff.succeed();
            }
            if (!m_Backoff.ready(now))
            {
                return false;
            }
            if (!m_Resolver(host.c_str(), m_Ip))
            {
                m_Backoff.fail(now);
                return false;
            }
            m_Backoff.succeed();
            m_HasResult = true;
            ip = m_Ip;
            return true;
        }

        // A connection to the kept address failed: it may have moved.
        void forget() { m_HasResult = false; }

        unsigned long retryDelayMs() const { return m_Backoff.delayMs(); }

    private:
        Resolver m_Resolver;
        timing::RetryBackoff m_Backoff;
        String m_Host;
        uint32_t m_Ip = 0;
        bool m_HasResult = false;
    };

    // The lookup both clients use. Call from loop() only.
    bool resolveHost(const String &host, IPAddress &ip);
    void forgetResolvedHost();
    // `url` with its host replaced by `ip`.
    String urlWithAddress(const String &url, const String &host, const IPAddress &ip);
}

#endif
