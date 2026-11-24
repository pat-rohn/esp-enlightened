

#ifndef CHIPINFO_H
#define CHIPINFO_H
#include <Arduino.h>

inline const String getChipInfo()
{
#ifdef ESP32
    String chipInfo = "Chip: ";

    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);

    chipInfo += ESP.getChipModel();
    chipInfo += " Rev" + String(chip_info.revision);
    chipInfo += ", " + String(chip_info.cores) + " cores";
    chipInfo += ", WiFi" + String((chip_info.features & CHIP_FEATURE_BT) ? "/BT" : "");
    chipInfo += ", " + String(ESP.getFlashChipSize() / (1024 * 1024)) + "MB Flash";

    Serial.println(chipInfo);

    return chipInfo;
#endif
    return "ESP8266";
}

// Why the chip last started, for the boot log: a watchdog or a panic there
// explains a restart nobody asked for.
inline const String getResetReason()
{
#ifdef ESP32
    switch (esp_reset_reason())
    {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_EXT: return "external pin";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "task watchdog";
    case ESP_RST_WDT: return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_SDIO: return "SDIO";
    default: return "unknown (" + String(static_cast<int>(esp_reset_reason())) + ")";
    }
#else
    return ESP.getResetReason();
#endif
}

#endif