#include "http_post.h"

#include "domain/ingest_auth.h"

#ifdef ESP8266
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#endif /* ESP8266 */

#ifdef ESP32
#include "WiFi.h"
#include <HTTPClient.h>
#endif /* ESP32 */

namespace uplink
{
    bool postJson(const String &url, const String &body, const String &ingestToken)
    {
        WiFiClient client;
        HTTPClient http;
        Serial.println(url);

        http.begin(client, url.c_str());
        const String authorization = ingest_auth::authorizationHeader(ingestToken);
        if (authorization.length() > 0)
        {
            http.addHeader("Authorization", authorization);
        }
        Serial.println("Post data");
        const int httpResponseCode = http.POST(body.c_str());

        if (httpResponseCode >= 200 && httpResponseCode < 300)
        {
            Serial.print("HTTP Response code: ");
            Serial.println(httpResponseCode);
            Serial.println(http.getString());
            http.end();
            return true;
        }
        Serial.print("Error code: ");
        Serial.println(httpResponseCode);
        http.end();
        return false;
    }
}
