#ifndef WIND_PEAK_H
#define WIND_PEAK_H

#include <stdint.h>

namespace windsensor
{
    constexpr uint32_t kClicksPerPeakSample = 3;
    constexpr uint32_t kNoPeakInterval = UINT32_MAX;

    // The interrupt only keeps the shortest time taken by kClicksPerPeakSample
    // clicks; floating point has no place there. This turns it into a speed.
    inline double peakSpeed(uint32_t shortestIntervalMs, double metresPerClick)
    {
        if (shortestIntervalMs == kNoPeakInterval || shortestIntervalMs == 0)
        {
            return 0.0;
        }
        return kClicksPerPeakSample * metresPerClick * 1000.0 / shortestIntervalMs;
    }
}

#endif
