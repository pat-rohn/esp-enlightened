#ifndef DISPLAY_DISPLAY_POLICY_H
#define DISPLAY_DISPLAY_POLICY_H

#include <cstdint>

// What the display should look like right now, as pure functions of the
// time, the settings and the sunrise. No Arduino, so the host tests cover it.
namespace display_policy
{
    // Minutes since midnight.
    int minutesOfDay(int hours, int minutes);

    // True when `now` lies in [from, to). The window may wrap midnight
    // (22:00..07:00). from == to means no night at all.
    bool isNight(int now, int from, int to);

    // Backlight while a night-time tap has woken a screen set to 0 %.
    constexpr int kWakeBrightness = 10;

    struct BrightnessInput
    {
        int dayBrightness;
        int nightBrightness;
        // False until NTP has set the clock: without a time there is no
        // night, so the screen stays at day brightness rather than going dark.
        bool timeKnown;
        int nowMinutes;
        int nightFrom;
        int nightTo;
        // 0..1 while a sunrise runs and the screen follows it, else < 0.
        double sunriseProgress;
        // A tap woke the screen at night.
        bool woken;
    };

    // Backlight in percent, 0..100.
    int brightness(const BrightnessInput &input);

    struct Rgb
    {
        uint8_t r;
        uint8_t g;
        uint8_t b;
    };

    // Background during a sunrise: black, warm orange, then warm white,
    // matching the LED ramp. `progress` is clamped to 0..1.
    Rgb sunriseColor(double progress);

    uint16_t toRgb565(const Rgb &color);

    struct Theme
    {
        uint16_t background;
        uint16_t foreground;
        uint16_t accent;
        uint16_t muted;
    };

    // Night uses dark red on black, which keeps the clock readable without
    // lighting the room, and is all the dimming an unmodified board has.
    Theme theme(bool night);
}

#endif
