#include "readings.h"
#include "domain/co2_calibration.h"
#include "task_lock.h"

#include <atomic>

namespace sensor
{
    namespace
    {
        std::map<String, SensorData> cachedValues;
        unsigned long cachedAt = 0;
        bool hasCachedValues = false;
        TaskMutex cacheMutex;
        std::atomic<int> co2State{static_cast<int>(Co2CalibrationState::none)};
        std::atomic<int> requestedCo2Ppm{0};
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

    Co2CalibrationState co2CalibrationState()
    {
        return static_cast<Co2CalibrationState>(co2State.load());
    }

    bool requestCo2Calibration(int referencePpm)
    {
        if (co2CalibrationState() != Co2CalibrationState::ready ||
            !Co2Calibration::isValidReference(referencePpm))
        {
            return false;
        }
        requestedCo2Ppm = referencePpm;
        return true;
    }

    void setCo2CalibrationState(Co2CalibrationState state)
    {
        co2State = static_cast<int>(state);
    }

    int takeRequestedCo2Ppm()
    {
        // Not exchange(): the ESP8266 toolchain has no __atomic_exchange_4.
        const int requested = requestedCo2Ppm.load();
        if (requested != 0)
        {
            requestedCo2Ppm = 0;
        }
        return requested;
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
