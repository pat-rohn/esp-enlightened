#ifndef UPLINK_HTTP_POST_H
#define UPLINK_HTTP_POST_H

#include <Arduino.h>

namespace uplink
{
    // POSTs `body` to `url`, with "Authorization: Bearer <token>" when a token
    // is set. True on a 2xx answer. Blocks until the server answers or the
    // client gives up (3 s). Does nothing and returns false when the URL has
    // no host, and while backing off after a transport error (5 s doubling
    // to 1 min, shared by all posts since they go to the same server).
    bool postJson(const String &url, const String &body, const String &ingestToken);
}

#endif
