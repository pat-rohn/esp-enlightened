#ifndef BUILD_FEATURES_H
#define BUILD_FEATURES_H

// What this build of the WiFi firmware contains. The ESP8266 is a simple
// sensor node: sensors, upload, the device page and the sensor colour on the
// strip. The lamp (presets, buttons, sunrise alarm, HA light control) and OTA
// are ESP32 only, as is the display.
//
// The display is off unless an env sets -D ENABLE_DISPLAY=1, which only the
// ESP32-S3 envs do. On the older chips (ESP32, ESP8266) with 4 MB flash, the
// default 1.25 MB app partition does not hold it (101 % on the ESP32); a
// Feather that needs it also needs a larger partition, e.g. min_spiffs.csv.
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
