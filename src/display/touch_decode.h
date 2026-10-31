#ifndef DISPLAY_TOUCH_DECODE_H
#define DISPLAY_TOUCH_DECODE_H

#include <cstddef>
#include <cstdint>

// AR1021 touch reports (doc/mod-lcd2.8rtp/AR1021-Datasheet.pdf, table 7-1).
// Kept free of Arduino so the host tests can cover it.
namespace touch
{
    // 7-bit I2C address; the datasheet gives the 8-bit form 0x9A.
    constexpr uint8_t kAr1021Address = 0x4D;
    constexpr size_t kReportLength = 5;
    constexpr uint16_t kRawMax = 4095;

    struct RawTouch
    {
        bool penDown;
        uint16_t x;
        uint16_t y;
    };

    // Decodes a 5-byte report. Returns false when the bytes are not a report:
    // the IRQ line is not on UEXT, so the controller is polled and a read with
    // nothing pending returns filler that must not turn into a touch.
    bool decodeReport(const uint8_t *bytes, size_t length, RawTouch &out);

    // Native panel frame: portrait, 240 x 320.
    constexpr int kPanelWidth = 240;
    constexpr int kPanelHeight = 320;

    // Raw range and direction of each film axis, in the native portrait
    // frame. Rotation is applied afterwards, so one calibration serves every
    // DisplayRotation.
    struct Calibration
    {
        uint16_t xMin;
        uint16_t xMax;
        uint16_t yMin;
        uint16_t yMax;
        bool invertX;
        bool invertY;
    };

    // From the Olimex demo: it reads 290..7520 but builds the value with <<8
    // instead of the datasheet's <<7, which is about 145..3760 here, and it
    // flips Y. Confirm at bring-up.
    constexpr Calibration kDefaultCalibration = {145, 3760, 145, 3760, false, true};

    struct Point
    {
        int x;
        int y;
    };

    // Pause after a failed read. The AR1021 stretches the clock while it
    // wakes from sleep, a read that hits that times out, and each timeout
    // blocks loop() for about a second. Doubles from 1 s to 10 s; a good
    // read starts over. `current` is the last pause, 0 for none.
    constexpr unsigned long kMinBackoffMs = 1000;
    constexpr unsigned long kMaxBackoffMs = 10000;
    unsigned long nextBackoffMs(unsigned long current);

    // Maps a raw report to screen coordinates for `rotation` 0..3 (the
    // LovyanGFX setRotation() value). Clamped to the screen.
    Point mapToScreen(const RawTouch &raw, const Calibration &calibration, int rotation);
}

#endif
