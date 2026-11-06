#ifndef UPLINK_HTTP_POST_H
#define UPLINK_HTTP_POST_H

#include <Arduino.h>

namespace uplink
{
    // POSTs `body` to `url`, with "Authorization: Bearer <token>" when a token
    // is set. True on a 2xx answer. Blocks until the server answers or the
    // HTTP client times out.
    bool postJson(const String &url, const String &body, const String &ingestToken);
}

#endif
