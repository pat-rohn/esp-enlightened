#ifndef RESET_HISTORY_H
#define RESET_HISTORY_H

#include <Arduino.h>
#include <functional>

// Why the device restarted, for the last boots (see domain/reset_log.h).
// On ESP32 the log lives in NVS, so a reset while offline (a loose power
// plug, a brownout) is still reported once the device is online again.
// ESP8266 has no NVS here: begin() and report() do nothing there, only
// currentReason() works.
namespace reset_history
{
    // Sends one log line; true when the server took it.
    using Sender = std::function<bool(const String &text, int level)>;

    // Call once, early in setup(): records this boot's reset reason.
    void begin();

    // Call from loop() while online: sends entries the server has not got
    // yet, oldest first. Waits after a failed send before trying again.
    void report(const Sender &send);

    // Reason of this boot, e.g. "brownout" (ESP8266: the core's own text).
    String currentReason();

    // For the serial console: one line per boot, newest last.
    void print(Print &out);
    void clear();
}

#endif
