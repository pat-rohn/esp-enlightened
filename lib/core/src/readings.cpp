#include "readings.h"

namespace sensor
{
    namespace
    {
        std::map<String, SensorData> cachedValues;
        unsigned long cachedAt = 0;
        bool hasCachedValues = false;
    }

    void cacheValues(const std::map<String, SensorData> &values)
    {
        cachedValues = values;
        cachedAt = millis();
        hasCachedValues = true;
    }

    const std::map<String, SensorData> &getCachedValues()
    {
        return cachedValues;
    }

    long getCachedValuesAgeSeconds()
    {
        if (!hasCachedValues)
        {
            return -1;
        }
        // Unsigned subtraction, so this stays correct across the millis()
        // rollover at ~49 days.
        return static_cast<long>((millis() - cachedAt) / 1000);
    }
}
