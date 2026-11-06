#include "backlight.h"

// Only built for boards with a display (ESP32 family, see platformio-examples.ini).
#if ENABLE_DISPLAY

namespace display
{
    namespace
    {
        // Last LEDC channel, away from anything else that might claim one.
        constexpr uint8_t kChannel = 7;
        // High enough not to flicker, low enough for the 4.7k gate resistor.
        constexpr uint32_t kFrequency = 5000;
        constexpr uint8_t kResolutionBits = 8;
        constexpr uint32_t kMaxDuty = (1u << kResolutionBits) - 1;
    }

    CBacklight::CBacklight(int pin) : m_Pin(pin), m_Percent(-1)
    {
    }

    void CBacklight::begin()
    {
        if (m_Pin < 0)
        {
            return;
        }
#if ESP_ARDUINO_VERSION_MAJOR >= 3
        ledcAttachChannel(m_Pin, kFrequency, kResolutionBits, kChannel);
#else
        ledcSetup(kChannel, kFrequency, kResolutionBits);
        ledcAttachPin(m_Pin, kChannel);
#endif
        set(0);
    }

    void CBacklight::set(int percent)
    {
        if (m_Pin < 0)
        {
            return;
        }
        percent = constrain(percent, 0, 100);
        if (percent == m_Percent)
        {
            return;
        }
        m_Percent = percent;
        // Inverted: full duty keeps the gate high, which is off.
        const uint32_t onDuty = kMaxDuty * static_cast<uint32_t>(percent) / 100;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
        ledcWrite(m_Pin, kMaxDuty - onDuty);
#else
        ledcWrite(kChannel, kMaxDuty - onDuty);
#endif
    }
}

#endif
