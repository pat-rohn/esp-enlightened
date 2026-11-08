#ifndef CO2_CALIBRATION_H
#define CO2_CALIBRATION_H

#include <stdint.h>

// Forced recalibration of the SCD30, by replugging it next to an open window
// or by request. The sensor needs two minutes of measuring in stable air first
// (Sensirion, SCD30 field calibration).
//
// Only a real power-on counts as a replug: a restart in a room at 900 ppm must
// not tell the sensor that this is fresh air. A power cut looks like a replug,
// so a reading fresh air could not explain is skipped; a sensor that has
// drifted further than that needs the explicit request.
class Co2Calibration
{
public:
    static constexpr uint32_t kSettleMs = 120000;
    static constexpr int kFreshAirPpm = 420;
    static constexpr double kImplausibleAbovePpm = 620.0;
    static constexpr int kMinReferencePpm = 400;
    static constexpr int kMaxReferencePpm = 2000;

    enum class Decision
    {
        calibrate,
        skip,
    };

    static bool isValidReference(double ppm)
    {
        return ppm >= kMinReferencePpm && ppm <= kMaxReferencePpm;
    }

    void sensorFound(bool poweredOn, uint32_t now)
    {
        m_Found = true;
        m_Settled = false;
        m_Since = now;
        m_ReplugPending = poweredOn;
    }

    bool isFound() const { return m_Found; }

    bool isSettled(uint32_t now)
    {
        // Latched, so the millis() rollover does not start it over.
        if (m_Found && !m_Settled && now - m_Since >= kSettleMs)
        {
            m_Settled = true;
        }
        return m_Settled;
    }

    bool replugDue(uint32_t now) { return m_ReplugPending && isSettled(now); }

    // The settled reading decides it, once.
    Decision replugReading(double ppm)
    {
        m_ReplugPending = false;
        return ppm > 0.0 && ppm <= kImplausibleAbovePpm ? Decision::calibrate : Decision::skip;
    }

private:
    bool m_Found = false;
    bool m_Settled = false;
    bool m_ReplugPending = false;
    uint32_t m_Since = 0;
};

#endif
