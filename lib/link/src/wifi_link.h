#ifndef LINK_WIFI_LINK_H
#define LINK_WIFI_LINK_H

#include <Arduino.h>
#include <functional>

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
        // Connects in station mode. Restarts the device after 30 s without a
        // connection, as the firmware always has. `whileWaiting` runs about
        // once a second (the caller blinks the LED). False when no SSID is set.
        bool connect(const String &ssid, const String &password, const String &hostname,
                     bool powerSave, std::function<void()> whileWaiting);
        // Opens the setup access point at 192.168.4.1. Restarts on failure.
        void openAccessPoint(const String &name, const String &password);
        // Call from loop(); pumps the ESP8266 mDNS responder.
        void loop();
        // Station connection lost (never true in access-point mode).
        bool lost() const;
        void shutdown();

        bool isAccessPoint() const { return m_AccessPoint; }
        // The address that applies to the current mode.
        IPAddress ip() const;
        Status status() const;

    private:
        void startMdns(const String &hostname);

        bool m_AccessPoint = false;
        bool m_MdnsStarted = false;
        String m_ApName;
    };
}

#endif
