#include "http_post.h"

#include "domain/ingest_auth.h"
#include "domain/retry_backoff.h"
#include "host_lookup.h"
#include "timeseries.h"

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
    namespace
    {
        constexpr uint16_t kTimeoutMs = 3000;
        timing::RetryBackoff backoff(5000, 60000);
        bool noServerLogged = false;
    }

    bool postJson(const String &url, const String &body, const String &ingestToken)
    {
        const String host = timeseries::brokerHost(url);
        if (host.length() == 0)
        {
            if (!noServerLogged)
            {
                noServerLogged = true;
                Serial.println("HTTP: no server address set, not sending");
            }
            return false;
        }
        // No WiFi is not the server's fault: no request, no backoff.
        if (WiFi.status() != WL_CONNECTED || !backoff.ready(millis()))
        {
            return false;
        }

        IPAddress address;
        if (!resolveHost(host, address))
        {
            return false;
        }

        WiFiClient client;
        HTTPClient http;
        Serial.println(url);

        http.begin(client, urlWithAddress(url, host, address).c_str());
        http.setTimeout(kTimeoutMs);
#ifdef ESP32
        http.setConnectTimeout(kTimeoutMs);
#endif
        const String authorization = ingest_auth::authorizationHeader(ingestToken);
        if (authorization.length() > 0)
        {
            http.addHeader("Authorization", authorization);
        }
        Serial.println("Post data");
        const int httpResponseCode = http.POST(body.c_str());
        // Negative codes are transport errors (no connection, timeout); any
        // answer, even an error status, means the server is there.
        if (httpResponseCode < 0)
        {
            forgetResolvedHost();
            backoff.fail(millis());
            Serial.printf("HTTP: %s, next try in %lu s\n", HTTPClient::errorToString(httpResponseCode).c_str(),
                          static_cast<unsigned long>(backoff.delayMs() / 1000));
            http.end();
            return false;
        }
        backoff.succeed();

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
