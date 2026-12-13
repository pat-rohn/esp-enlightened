#ifndef SERIAL_CONSOLE_H
#define SERIAL_CONSOLE_H

#include <Arduino.h>
#include <atomic>

// Configuration over the USB serial port, for a device that is offline or
// cannot reach the network. One command per line:
//
//   config          print the configuration (secrets redacted)
//   config {...}    merge a JSON object, validated like PUT /api/config
//   resets          print the reset log (reason of the last boots)
//   resets clear    empty the reset log
//   restart         restart the device
//
// Serial means physical access, so there is no token check.
namespace serial_console
{
    // Call from loop(). The staged config is applied by applyStagedConfig()
    // like a web write; `restart` sets `restartTriggered`.
    void poll(std::atomic<bool> *restartTriggered);
}

#endif
