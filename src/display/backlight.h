#ifndef DISPLAY_BACKLIGHT_H
#define DISPLAY_BACKLIGHT_H

#include <Arduino.h>

namespace display
{
    // Backlight of a MOD-LCD2.8RTP with SJ2 moved to 2-3: the GPIO on UEXT
    // pin 3 drives the gate of a P-channel FET, so LOW is on and the PWM is
    // inverted. R12 keeps the backlight off while the pin floats.
    class CBacklight
    {
    public:
        // pin < 0: unmodified board, backlight always on, set() does nothing.
        explicit CBacklight(int pin);
        void begin();
        // 0..100 %.
        void set(int percent);
        bool isDimmable() const { return m_Pin >= 0; }

    private:
        int m_Pin;
        int m_Percent;
    };
}

#endif
