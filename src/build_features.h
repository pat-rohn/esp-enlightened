#ifndef BUILD_FEATURES_H
#define BUILD_FEATURES_H

// What this build of the WiFi firmware contains. The ESP8266 is a simple
// sensor node: sensors, upload, the device page and the sensor colour on the
// strip. The lamp (presets, buttons, sunrise alarm, HA light control) and OTA
// are ESP32 only, as is the display (ENABLE_DISPLAY, set per env).
#ifdef ESP32
#define HAS_LAMP 1
#define HAS_OTA 1
#else
#define HAS_LAMP 0
#define HAS_OTA 0
#endif

#ifndef ENABLE_DISPLAY
#define ENABLE_DISPLAY 0
#endif

#endif
