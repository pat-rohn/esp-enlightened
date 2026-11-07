#ifndef LINK_WIFI_LINK_H
#define LINK_WIFI_LINK_H

#include <Arduino.h>
#include <functional>

#include "domain/retry_backoff.h"

#ifdef ESP8266
#include <ESP8266WiFi.h>
#endif
#ifdef ESP32
#include <WiFi.h>
#endif

// The device's WiFi: station connect, the setup access point and mDNS.
namespace wifi_link
{
    struct Status
    {
        bool accessPoint = false;
        bool connected = false;
        // SSID in station mode, the AP name in access-point mode.
        String network;
        int rssi = 0;
        String ip;
        String mac;
    };

    class CWifiLink
    {
    public:
        // Connects in station mode and waits up to 30 s. `whileWaiting` runs
        // about once a second (the caller blinks the LED). False when no SSID
        // is set or the network did not answer in time; poll() then keeps
        // trying, so the device runs on without WiFi instead of restarting.
        bool connect(const String &ssid, const String &password, const String &hostname,
                     bool powerSave, std::function<void()> whileWaiting);
        // Call from loop(). Retries the station connection in the background
        // (10 s doubling to 2 min) and logs the WiFi status. True once for each
        // new connection, so the caller can start what needs the network.
        bool poll();
        bool connected() const;
        // Opens the setup access point at 192.168.4.1. Restarts on failure.
        void openAccessPoint(const String &name, const String &password);
        // Call from loop(); pumps the ESP8266 mDNS responder.
        void loop();
        void shutdown();

        bool isAccessPoint() const { return m_AccessPoint; }
        // The address that applies to the current mode.
        IPAddress ip() const;
        Status status() const;

    private:
        void startMdns(const String &hostname);
        void onConnected();

        bool m_AccessPoint = false;
        bool m_MdnsStarted = false;
        bool m_Up = false;
        bool m_PowerSave = false;
        String m_ApName;
        String m_Ssid;
        String m_Password;
        String m_Hostname;
        timing::RetryBackoff m_Retry{10000, 120000};
    };
}

#endif
