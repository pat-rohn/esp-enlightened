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

    struct NextAlarm
    {
        bool exists;
        // 0 = today, 1 = tomorrow, ...
        int daysAhead;
        // Monday = 0, like configuration::weekday_t.
        int weekday;
        int minutes;
    };

    // The next alarm from `weekday` / `nowMinutes` on, looking at most one
    // week ahead. An alarm at the current minute counts as still to come,
    // because the sunrise starts at that minute. Arrays are indexed by
    // weekday, Monday = 0.
    NextAlarm nextAlarm(const bool active[7], const int minutes[7], int weekday, int nowMinutes);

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

    // Wi-Fi signal from RSSI (dBm) to 0..100 %: -100 dBm and below is 0,
    // -50 dBm and above is 100, linear in between. 0 dBm means no link.
    int wifiQuality(int rssi);

    // Signal bars 0..4 for the info screen, from wifiQuality().
    int wifiBars(int quality);

    // Uptime split into days, hours, minutes and seconds.
    struct Uptime
    {
        long days;
        int hours;
        int minutes;
        int seconds;
    };
    Uptime uptime(unsigned long seconds);

    // Night uses dark red on black, which keeps the clock readable without
    // lighting the room, and is all the dimming an unmodified board has.
    Theme theme(bool night);
}

#endif
