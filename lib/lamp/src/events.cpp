#include "events.h"

#ifdef ESP8266
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#endif /* ESP8266 */

#ifdef ESP32
#include "WiFi.h"
#include <HTTPClient.h>
#endif /* ESP32 */

constexpr uint16_t kEventTimeoutMs = 3000;

void CallEvent(String serverPath)
{
    if (serverPath.length() == 0 || WiFi.status() != WL_CONNECTED)
    {
        Serial.println("Button event not sent: no URL or no WiFi");
        return;
    }
    WiFiClient client = WiFiClient();
    HTTPClient http;

    Serial.println(serverPath);

    http.begin(client, serverPath.c_str());
    http.setTimeout(kEventTimeoutMs);
#ifdef ESP32
    http.setConnectTimeout(kEventTimeoutMs);
#endif
    Serial.println("Post data");
    int httpResponseCode = http.GET();

    if (httpResponseCode > 0)
    {
        Serial.print("HTTP Response code: ");
        Serial.println(httpResponseCode);
        String payload = http.getString();
        Serial.println(payload);
        http.end();
    }
    else
    {
        Serial.print("Error code: ");
        Serial.println(httpResponseCode);
        http.end();
    }
}
