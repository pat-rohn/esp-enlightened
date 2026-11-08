#include "readings.h"
#include "task_lock.h"

namespace sensor
{
    namespace
    {
        std::map<String, SensorData> cachedValues;
        unsigned long cachedAt = 0;
        bool hasCachedValues = false;
        TaskMutex cacheMutex;
    }

    void cacheValues(const std::map<String, SensorData> &values)
    {
        // Copy and free outside the lock, so a web request waits for a swap
        // and nothing else.
        std::map<String, SensorData> fresh = values;
        TaskLock lock(cacheMutex);
        cachedValues.swap(fresh);
        cachedAt = millis();
        hasCachedValues = true;
    }

    const std::map<String, SensorData> &getCachedValues()
    {
        return cachedValues;
    }

    std::map<String, SensorData> copyCachedValues()
    {
        TaskLock lock(cacheMutex);
        return cachedValues;
    }

    long getCachedValuesAgeSeconds()
    {
        TaskLock lock(cacheMutex);
        if (!hasCachedValues)
        {
            return -1;
        }
        // Unsigned subtraction, so this stays correct across the millis()
        // rollover at ~49 days.
        return static_cast<long>((millis() - cachedAt) / 1000);
    }
}
