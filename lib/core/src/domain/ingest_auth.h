#ifndef INGEST_AUTH_H
#define INGEST_AUTH_H

#include <Arduino.h>

namespace ingest_auth
{
    // Authorization header value for go-iotedge, or "" when no ingest token
    // is configured (the server then accepts the request unless it enforces).
    inline String authorizationHeader(const String &token)
    {
        return token.length() > 0 ? "Bearer " + token : String("");
    }
}

#endif
