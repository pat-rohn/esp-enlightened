#ifndef MHZ19_READING_H
#define MHZ19_READING_H

namespace mhz19
{
    // While it warms up after power-on, the MH-Z19 answers with full scale
    // (10000 ppm) and then 0 for about two minutes. Neither is a measurement.
    constexpr int kFullScalePpm = 10000;

    inline bool isMeasurement(bool readOk, int ppm)
    {
        return readOk && ppm > 0 && ppm < kFullScalePpm;
    }
}

#endif
