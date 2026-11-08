#include "config_store.h"

#include <LittleFS.h>

namespace configstore
{
    void begin()
    {
        Serial.println("LittleFS.begin()");
#ifdef ESP8266
        if (!LittleFS.begin())
        {
            Serial.println("Failed to mount LittleFS");
        }
        else
        {
            Serial.println("LittleFS successfully mounted");
        }
#endif
#ifdef ESP32
        if (!LittleFS.begin(false))
        {
            Serial.println("Failed to mount LittleFS");
            if (!LittleFS.begin(true))
            {
                Serial.println("Failed to format LittleFS");
            }
            else
            {
                Serial.println("LittleFS formatted successfully");
            }
        }
        else
        {
            Serial.println("LittleFS successfully mounted");
        }
#endif
    }

    String read(const char *path)
    {
        Serial.printf("Reading file: %s\r\n", path);
        File file = LittleFS.open(path, "r");
        if (!file || file.isDirectory())
        {
            Serial.println("- empty file or failed to open file");
            return String();
        }

        String fileContent;
        fileContent.reserve(file.size());
        while (file.available())
        {
            fileContent += static_cast<char>(file.read());
        }
        return fileContent;
    }

    bool writeJson(const char *path, const JsonDocument &doc)
    {
        Serial.printf("Writing file: %s\r\n", path);
        const String tmpPath = String(path) + ".tmp";
        const size_t expected = measureJsonPretty(doc);
        if (expected == 0)
        {
            Serial.println("- nothing to write");
            return false;
        }
        File file = LittleFS.open(tmpPath.c_str(), "w");
        if (!file)
        {
            Serial.println("- failed to open file for writing");
            return false;
        }
        const size_t written = serializeJsonPretty(doc, file);
        file.close();
        if (written != expected)
        {
            Serial.printf("- write failed (%u of %u bytes)\n", static_cast<unsigned>(written),
                          static_cast<unsigned>(expected));
            LittleFS.remove(tmpPath.c_str());
            return false;
        }
        // LittleFS replaces the target in one step, so a reset during the
        // save leaves either the old or the new file, never a cut one.
        if (!LittleFS.rename(tmpPath.c_str(), path))
        {
            Serial.println("- rename failed");
            LittleFS.remove(tmpPath.c_str());
            return false;
        }
        Serial.println("- file written");
        return true;
    }

    bool rename(const char *from, const char *to)
    {
        return LittleFS.rename(from, to);
    }
}
