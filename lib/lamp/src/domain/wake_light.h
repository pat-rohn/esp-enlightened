#ifndef WAKE_LIGHT_H
#define WAKE_LIGHT_H

#include <algorithm>
#include <cstdint>
#include <vector>

#include "domain/configuration.h"

// What the OK-to-wake light shows at a given time of day. Pure, so the host
// tests can walk a whole day through it.
namespace wake_light
{
    struct Rgb
    {
        uint8_t Red;
        uint8_t Green;
        uint8_t Blue;
        // Constructors, not member initialisers: the ESP32 toolchain is C++11,
        // where those would stop Rgb{r, g, b} from compiling.
        Rgb() : Red(0), Green(0), Blue(0) {}
        Rgb(uint8_t red, uint8_t green, uint8_t blue) : Red(red), Green(green), Blue(blue) {}
        bool operator==(const Rgb &other) const
        {
            return Red == other.Red && Green == other.Green && Blue == other.Blue;
        }
        bool operator!=(const Rgb &other) const { return !(*this == other); }
    };

    enum class Status
    {
        Disabled,
        NoClock,
        Off,
        Red,
        Orange,
        Green,
    };

    inline const char *statusName(Status status)
    {
        switch (status)
        {
        case Status::Disabled: return "disabled";
        case Status::NoClock: return "no-clock";
        case Status::Red: return "red";
        case Status::Orange: return "orange";
        case Status::Green: return "green";
        default: return "off";
        }
    }

    struct Output
    {
        Rgb Color;
        // The state in effect: during a fade, still the one being left.
        Status State = Status::Disabled;
        bool Fading = false;
    };

    constexpr long kSecondsPerDay = 24L * 60 * 60;

    inline Rgb toRgb(const configuration::Light &light)
    {
        const auto channel = [](int value)
        { return static_cast<uint8_t>(std::min(255, std::max(0, value))); };
        return Rgb{channel(light.Red), channel(light.Green), channel(light.Blue)};
    }

    inline Rgb colorOf(const configuration::WakeLightSettings &settings, int state)
    {
        switch (state)
        {
        case configuration::WakeRed: return toRgb(settings.Red);
        case configuration::WakeOrange: return toRgb(settings.Orange);
        case configuration::WakeGreen: return toRgb(settings.Green);
        default: return Rgb{};
        }
    }

    inline Status statusOf(int state)
    {
        switch (state)
        {
        case configuration::WakeRed: return Status::Red;
        case configuration::WakeOrange: return Status::Orange;
        case configuration::WakeGreen: return Status::Green;
        default: return Status::Off;
        }
    }

    inline Rgb mix(const Rgb &from, const Rgb &to, double progress)
    {
        const auto channel = [progress](uint8_t a, uint8_t b)
        { return static_cast<uint8_t>(a + (static_cast<double>(b) - a) * progress + 0.5); };
        return Rgb{channel(from.Red, to.Red), channel(from.Green, to.Green), channel(from.Blue, to.Blue)};
    }

    // `secondOfDay` is local time, 0..86399, or negative when the clock is not
    // set. Without a clock it shows red: a child kept in bed a little longer
    // is the safe mistake, and a red light at noon tells the parents.
    inline Output evaluate(const configuration::WakeLightSettings &settings, long secondOfDay)
    {
        Output out;
        if (settings.Leds <= 0)
        {
            return out;
        }
        if (secondOfDay < 0)
        {
            out.State = Status::NoClock;
            out.Color = colorOf(settings, configuration::WakeRed);
            return out;
        }
        secondOfDay %= kSecondsPerDay;

        // Sorted by time; of two entries at the same minute the later one
        // wins (the codec refuses those, this only keeps evaluate total).
        std::vector<configuration::WakeSwitch> entries = settings.Schedule;
        const auto secondsOf = [](const configuration::WakeSwitch &entry)
        { return static_cast<long>(entry.At.Hours) * 3600 + entry.At.Minutes * 60; };
        std::stable_sort(entries.begin(), entries.end(),
                         [&](const configuration::WakeSwitch &a, const configuration::WakeSwitch &b)
                         { return secondsOf(a) < secondsOf(b); });
        std::vector<configuration::WakeSwitch> unique;
        for (const auto &entry : entries)
        {
            if (!unique.empty() && secondsOf(unique.back()) == secondsOf(entry))
            {
                unique.back() = entry;
            }
            else
            {
                unique.push_back(entry);
            }
        }
        if (unique.empty())
        {
            out.State = Status::Off;
            return out;
        }

        // The entry in effect is the last one at or before now; before the
        // first of the day, it is yesterday's last.
        size_t current = unique.size() - 1;
        for (size_t i = 0; i < unique.size(); ++i)
        {
            if (secondsOf(unique[i]) <= secondOfDay)
            {
                current = i;
            }
        }
        const size_t next = (current + 1) % unique.size();

        const long sinceCurrent = (secondOfDay - secondsOf(unique[current]) + kSecondsPerDay) % kSecondsPerDay;
        long gap = (secondsOf(unique[next]) - secondsOf(unique[current]) + kSecondsPerDay) % kSecondsPerDay;
        if (gap == 0)
        {
            gap = kSecondsPerDay; // a single entry: it holds all day
        }
        // A fade longer than the time since the previous switch starts at that
        // switch, so it never begins from a colour still fading itself.
        const long fade = std::min(static_cast<long>(unique[next].FadeMinutes) * 60, gap);
        const long fadeStart = gap - fade;

        out.State = statusOf(unique[current].State);
        out.Color = colorOf(settings, unique[current].State);
        if (fade > 0 && sinceCurrent >= fadeStart)
        {
            const double progress = static_cast<double>(sinceCurrent - fadeStart) / fade;
            out.Color = mix(out.Color, colorOf(settings, unique[next].State), progress);
            out.Fading = true;
        }
        return out;
    }
}

#endif
