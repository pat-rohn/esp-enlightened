#ifndef DISPLAY_TOUCH_AR1021_H
#define DISPLAY_TOUCH_AR1021_H

#include <Arduino.h>
#include <Wire.h>

#include "domain/retry_backoff.h"
#include "touch_decode.h"

namespace display
{
    // AR1021 on the shared I2C bus. Its IRQ pin is not on UEXT, so it is
    // polled; only loop() may call poll(), like every other bus user.
    class CTouchAr1021
    {
    public:
        enum class Gesture
        {
            None,
            Tap,
            LongPress,
        };

        explicit CTouchAr1021(TwoWire &wire);
        bool begin();
        // Reads one report and turns pen transitions into gestures. A tap is
        // reported on release, a long press as soon as it has lasted long
        // enough, so the user feels it without letting go.
        Gesture poll();
        // Where the last gesture happened, in screen coordinates.
        touch::Point lastPoint() const { return m_LastPoint; }
        void setRotation(int rotation) { m_Rotation = rotation; }

    private:
        TwoWire &m_Wire;
        touch::Calibration m_Calibration;
        int m_Rotation;
        bool m_PenDown;
        bool m_LongPressSent;
        unsigned long m_PenDownSince;
        touch::Point m_LastPoint;
        timing::RetryBackoff m_Backoff;
        unsigned long m_FailedReads;
    };
}

#endif
