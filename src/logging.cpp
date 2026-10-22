

#include <ArduinoJson.h>
#include <logging.h>
#include "domain/ingest_auth.h"

#ifdef ESP8266
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#endif /* ESP8266 */

#ifdef ESP32
#include "WiFi.h"
#include <HTTPClient.h>
#endif /* ESP32 */

namespace logging
{
    CLogger::CLogger(const String &serverAddress, const String &deviceID) : m_ServerAddress(serverAddress),
                                                                            m_DeviceID(deviceID)
    {
        Serial.printf("[INFO] Server address %s\n", m_ServerAddress.c_str());
    }

    void CLogger::logMessage(const String &msg, Level level)
    {
        if (!m_IsOnline)
        {
            Serial.printf("[OFFLINE] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
            return;
        }
        Serial.printf("[LOG] %s: %s\n", m_DeviceID.c_str(), msg.c_str());

#ifdef ESP32
        try
        {
#endif                        /* ESP32 */
            JsonDocument doc; // Fixed size for better memory management
            auto tsEntry = doc.to<JsonObject>();

            tsEntry["Device"] = m_DeviceID;
            tsEntry["Text"] = msg;
            tsEntry["Level"] = static_cast<int>(level);

            String jsonString;
            serializeJson(doc, jsonString);

            if (postData(jsonString, "/api/log"))
            {
                Serial.printf("[SUCCESS] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
            }
            else
            {
                Serial.printf("[FAILED] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
            }
#ifdef ESP32
        }
        catch (const std::exception &e)
        {
            Serial.printf("[ERROR] Logging failed: %s\n", e.what());
        }
#endif
    }

    bool CLogger::postData(const String &root, const String &url)
    {
        WiFiClient client = WiFiClient();
        HTTPClient http;
        // ServerAddress normally carries its scheme (http or https); only a bare host:port gets http://.
        String serverPath = m_ServerAddress.indexOf("://") >= 0 ? m_ServerAddress + url
                                                                 : "http://" + m_ServerAddress + url;
        Serial.printf("[LOG] Send message from %s to %s\n", m_DeviceID.c_str(), serverPath.c_str());

        http.begin(client, serverPath.c_str());
        const String authorization = ingest_auth::authorizationHeader(m_IngestToken);
        if (authorization.length() > 0)
        {
            http.addHeader("Authorization", authorization);
        }
        Serial.println("Post data");
        int httpResponseCode = http.POST(root.c_str());

        if (httpResponseCode >= 200 && httpResponseCode < 300)
        {
            Serial.print("HTTP Response code: ");
            Serial.println(httpResponseCode);
            String payload = http.getString();
            Serial.println(payload);
            http.end();
            return true;
        }
        Serial.print("Error code: ");
        Serial.println(httpResponseCode);
        http.end();
        return false;
    }
}