#include "touch_ar1021.h"

// Only built for boards with a display (ESP32 family, see platformio-examples.ini).
#if ENABLE_DISPLAY

namespace display
{
    namespace
    {
        constexpr unsigned long kLongPressMs = 800;
        // Shorter contacts are bounce of the resistive film.
        constexpr unsigned long kMinTapMs = 30;
    }

    CTouchAr1021::CTouchAr1021(TwoWire &wire) : m_Wire(wire),
                                                 m_Calibration(touch::kDefaultCalibration),
                                                 m_Rotation(1),
                                                 m_PenDown(false),
                                                 m_LongPressSent(false),
                                                 m_PenDownSince(0),
                                                 m_LastPoint{0, 0}
    {
    }

    bool CTouchAr1021::begin()
    {
        // The sensors may not have started the bus (FindSensors off). Same
        // object, so a later begin() from the sensor scan is harmless.
        m_Wire.begin(SDA, SCL);
        m_Wire.beginTransmission(touch::kAr1021Address);
        const bool found = m_Wire.endTransmission() == 0;
        Serial.printf("Touch AR1021 at 0x%02X: %s\n", touch::kAr1021Address, found ? "found" : "not found");
        return found;
    }

    CTouchAr1021::Gesture CTouchAr1021::poll()
    {
        uint8_t bytes[touch::kReportLength];
        const size_t received = m_Wire.requestFrom(touch::kAr1021Address, static_cast<uint8_t>(touch::kReportLength));
        size_t count = 0;
        while (m_Wire.available() && count < sizeof(bytes))
        {
            bytes[count++] = m_Wire.read();
        }
        touch::RawTouch raw{};
        if (received != touch::kReportLength || !touch::decodeReport(bytes, count, raw))
        {
            return Gesture::None;
        }

        const unsigned long now = millis();
        if (raw.penDown)
        {
            m_LastPoint = touch::mapToScreen(raw, m_Calibration, m_Rotation);
            if (!m_PenDown)
            {
                m_PenDown = true;
                m_LongPressSent = false;
                m_PenDownSince = now;
                Serial.printf("Touch raw %u/%u -> %d/%d\n", raw.x, raw.y, m_LastPoint.x, m_LastPoint.y);
            }
            else if (!m_LongPressSent && now - m_PenDownSince >= kLongPressMs)
            {
                m_LongPressSent = true;
                return Gesture::LongPress;
            }
            return Gesture::None;
        }

        if (!m_PenDown)
        {
            return Gesture::None;
        }
        m_PenDown = false;
        if (m_LongPressSent || now - m_PenDownSince < kMinTapMs)
        {
            return Gesture::None;
        }
        return Gesture::Tap;
    }
}

#endif
