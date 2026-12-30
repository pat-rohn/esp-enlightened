#include "wifi_link.h"

#include "version.h"

#ifdef ESP8266
#include <ESP8266mDNS.h>
#endif
#ifdef ESP32
#include <ESPmDNS.h>
#include <esp_wifi.h>
#endif

namespace wifi_link
{
    namespace
    {
        const IPAddress kApAddress(192, 168, 4, 1);
        // The ESP32 core refuses an AP netmask wider than /24 and softAPConfig()
        // fails, which restarts the device in a loop.
        const IPAddress kApSubnet(255, 255, 255, 0);
        constexpr unsigned long kConnectWaitMs = 30000;

        const char *statusName(wl_status_t status)
        {
            switch (status)
            {
            case WL_CONNECTED:
                return "connected";
            case WL_NO_SSID_AVAIL:
                return "network not found";
            case WL_CONNECT_FAILED:
                return "connection failed";
            case WL_CONNECTION_LOST:
                return "connection lost";
            case WL_DISCONNECTED:
                return "not connected";
            case WL_IDLE_STATUS:
                return "idle";
            default:
                return "unknown";
            }
        }
    }

    bool CWifiLink::connect(const String &ssid, const String &password, const String &hostname,
                            bool powerSave, std::function<void()> whileWaiting)
    {
        if (ssid.isEmpty() || ssid == "null")
        {
            Serial.println("No WiFi configured ");
            return false;
        }
        Serial.printf("Try connecting to: %s\n", ssid.c_str());
        m_Ssid = ssid;
        m_Password = password;
        m_Hostname = hostname;
        m_PowerSave = powerSave;

#ifdef ESP8266
        WiFi.hostname(hostname);
#endif
#ifdef ESP32
        WiFi.setHostname(hostname.c_str());
        // The default fast scan joins the first access point with this name,
        // not the strongest. Must be set before WiFi.begin().
        WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
        WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
#endif

        WiFi.begin(ssid.c_str(), password.c_str());

        const unsigned long startTime = millis();
        unsigned long nextWifiLoopTime = millis();
        while (WiFi.status() != WL_CONNECTED)
        {
            if (millis() - nextWifiLoopTime >= 1000)
            {
                Serial.printf("Waiting for connection: %s (%s)\n", ssid.c_str(), statusName(WiFi.status()));
                nextWifiLoopTime = millis();
                if (whileWaiting)
                {
                    whileWaiting();
                }
                delay(500);
            }
            if (millis() - startTime >= kConnectWaitMs)
            {
                Serial.printf("WiFi: %s after %lu s, running without WiFi and retrying\n",
                              statusName(WiFi.status()), kConnectWaitMs / 1000);
                m_Retry.fail(millis());
                return false;
            }
            delay(100);
        }
        onConnected();
        return true;
    }

    void CWifiLink::onConnected()
    {
        m_Up = true;
        m_Retry.succeed();
        Serial.print("\nConnected to WiFi network with IP Address: ");
        Serial.println(WiFi.localIP());
        Serial.printf("WiFi access point: %s, %d dBm\n", WiFi.BSSIDstr().c_str(), static_cast<int>(WiFi.RSSI()));
        if (!m_MdnsStarted)
        {
            startMdns(m_Hostname);
        }
        WiFi.setAutoReconnect(true);
        WiFi.persistent(true);
#ifdef ESP32
        if (m_PowerSave)
        {
            esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
        }
#endif
    }

    bool CWifiLink::poll()
    {
        if (m_AccessPoint || m_Ssid.isEmpty())
        {
            return false;
        }
        if (WiFi.status() == WL_CONNECTED)
        {
            if (m_Up)
            {
                return false;
            }
            onConnected();
            return true;
        }
        if (m_Up)
        {
            m_Up = false;
            Serial.printf("WiFi: %s\n", statusName(WiFi.status()));
            // Let the stack's own auto-reconnect try first.
            m_Retry.fail(millis());
            return false;
        }
        if (!m_Retry.ready(millis()))
        {
            return false;
        }
        // WiFi.begin() returns at once; the result shows on a later poll().
        WiFi.begin(m_Ssid.c_str(), m_Password.c_str());
        m_Retry.fail(millis());
        Serial.printf("WiFi: %s, trying %s again (next in %lu s)\n", statusName(WiFi.status()), m_Ssid.c_str(),
                      static_cast<unsigned long>(m_Retry.delayMs() / 1000));
        return false;
    }

    bool CWifiLink::connected() const
    {
        return !m_AccessPoint && WiFi.status() == WL_CONNECTED;
    }

    void CWifiLink::openAccessPoint(const String &name, const String &password)
    {
        WiFi.disconnect();
        if (!WiFi.mode(WIFI_AP))
        {
            Serial.print("mode failed.");
        }
        // [M2] AP-mode addressing must use the AP-specific API, not the
        // station-mode WiFi.config(): softAPConfig() sets the address the AP
        // actually serves, and WiFi.localIP() would report 0.0.0.0 here.
        if (!WiFi.softAPConfig(kApAddress, kApAddress, kApSubnet))
        {
            Serial.println("AP failed to configure");
            ESP.restart();
        }
        if (!WiFi.softAP(name.c_str(), password.c_str()))
        {
            Serial.print("softAP failed.");
            ESP.restart();
        }
        // Only mark the AP as up once softAP() actually succeeded.
        m_AccessPoint = true;
        m_ApName = name;
        Serial.print("Has access point:");
        Serial.println(WiFi.softAPIP());
    }

    // Announce the device on the local network [F2].
    //
    // Without this, finding a device is the user's problem: the app can only ask
    // for an IP address, which means reading it off a router admin page. With it
    // the device answers to <SensorID>.local and advertises an _enlightened._tcp
    // service that a client can browse for.
    void CWifiLink::startMdns(const String &hostname)
    {
        if (hostname.isEmpty())
        {
            return;
        }
        if (!MDNS.begin(hostname.c_str()))
        {
            Serial.println("mDNS failed to start");
            return;
        }
        m_MdnsStarted = true;
        // The generic HTTP service keeps the device visible to ordinary network
        // browsers; the specific one lets a client find only Enlightened devices.
        MDNS.addService("http", "tcp", 80);
        MDNS.addService("enlightened", "tcp", 80);
        MDNS.addServiceTxt("enlightened", "tcp", "version", getFirmwareVersion());
        Serial.printf("mDNS: %s.local advertising _enlightened._tcp\n", hostname.c_str());
    }

    void CWifiLink::loop()
    {
#ifdef ESP8266
        // The ESP8266 responder is cooperative and answers nothing unless pumped.
        if (m_MdnsStarted)
        {
            MDNS.update();
        }
#endif
    }

    void CWifiLink::shutdown()
    {
#ifdef ESP32
        WiFi.disconnect(true, false);
#else
        WiFi.disconnect(true);
#endif
        WiFi.mode(WIFI_OFF);
    }

    IPAddress CWifiLink::ip() const
    {
        // [M2] Station IP is meaningless in AP mode (reports 0.0.0.0) and vice versa.
        return m_AccessPoint ? WiFi.softAPIP() : WiFi.localIP();
    }

    Status CWifiLink::status() const
    {
        Status status;
        status.accessPoint = m_AccessPoint;
        status.connected = !m_AccessPoint && WiFi.status() == WL_CONNECTED;
        status.network = m_AccessPoint ? m_ApName : (status.connected ? WiFi.SSID() : String(""));
        status.rssi = status.connected ? WiFi.RSSI() : 0;
        status.ip = ip().toString();
        status.mac = WiFi.macAddress();
        return status;
    }
}
