#include "host_lookup.h"

#ifdef ESP8266
#include <ESP8266WiFi.h>
#endif
#ifdef ESP32
#include <WiFi.h>
#endif

namespace uplink
{
    namespace
    {
        bool lookUp(const char *host, uint32_t &ip)
        {
            IPAddress address;
            if (!WiFi.hostByName(host, address))
            {
                return false;
            }
            ip = static_cast<uint32_t>(address);
            return true;
        }

        HostLookup lookup(lookUp, 15000UL, 300000UL);
    }

    bool resolveHost(const String &host, IPAddress &ip)
    {
        uint32_t address = 0;
        if (!lookup.resolve(host, millis(), address))
        {
            return false;
        }
        ip = IPAddress(address);
        return true;
    }

    void forgetResolvedHost()
    {
        lookup.forget();
    }

    String urlWithAddress(const String &url, const String &host, const IPAddress &ip)
    {
        const int start = url.indexOf(host);
        if (start < 0)
        {
            return url;
        }
        return url.substring(0, start) + ip.toString() + url.substring(start + host.length());
    }
}
