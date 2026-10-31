#include "touch_decode.h"

namespace touch
{
    namespace
    {
        int scale(uint16_t value, uint16_t low, uint16_t high, int size, bool invert)
        {
            if (high <= low || size <= 0)
            {
                return 0;
            }
            long position = (static_cast<long>(value) - low) * (size - 1) / (high - low);
            if (position < 0)
            {
                position = 0;
            }
            if (position > size - 1)
            {
                position = size - 1;
            }
            return invert ? (size - 1) - static_cast<int>(position) : static_cast<int>(position);
        }
    }

    bool decodeReport(const uint8_t *bytes, size_t length, RawTouch &out)
    {
        if (bytes == nullptr || length < kReportLength)
        {
            return false;
        }
        // Byte 1 carries the sync bit; the data bytes never do, and the high
        // bytes only use their low five bits.
        if ((bytes[0] & 0x80) == 0 || (bytes[1] & 0x80) != 0 || (bytes[2] & 0xE0) != 0 ||
            (bytes[3] & 0x80) != 0 || (bytes[4] & 0xE0) != 0)
        {
            return false;
        }
        out.penDown = (bytes[0] & 0x01) != 0;
        out.x = static_cast<uint16_t>((bytes[2] << 7) | bytes[1]);
        out.y = static_cast<uint16_t>((bytes[4] << 7) | bytes[3]);
        return true;
    }

    unsigned long nextBackoffMs(unsigned long current)
    {
        if (current < kMinBackoffMs)
        {
            return kMinBackoffMs;
        }
        return current >= kMaxBackoffMs / 2 ? kMaxBackoffMs : current * 2;
    }

    Point mapToScreen(const RawTouch &raw, const Calibration &calibration, int rotation)
    {
        const int x = scale(raw.x, calibration.xMin, calibration.xMax, kPanelWidth, calibration.invertX);
        const int y = scale(raw.y, calibration.yMin, calibration.yMax, kPanelHeight, calibration.invertY);
        switch (rotation & 3)
        {
        case 1: // landscape, 320 x 240
            return Point{y, kPanelWidth - 1 - x};
        case 2: // portrait, upside down
            return Point{kPanelWidth - 1 - x, kPanelHeight - 1 - y};
        case 3: // landscape, upside down
            return Point{kPanelHeight - 1 - y, x};
        default:
            return Point{x, y};
        }
    }
}
