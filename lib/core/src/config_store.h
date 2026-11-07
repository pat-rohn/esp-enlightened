#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H

#include <Arduino.h>
#include <ArduinoJson.h>

namespace configstore
{
    void begin();
    String read(const char *path);
    // Writes `doc` to `path` without a buffer the size of the file: it goes
    // to "<path>.tmp" first, is checked for its full length and then
    // replaces `path`. On any failure `path` keeps its old content.
    bool writeJson(const char *path, const JsonDocument &doc);
    bool rename(const char *from, const char *to);
}

#endif
