#include "display_policy.h"

namespace display_policy
{
    namespace
    {
        int clampPercent(int value)
        {
            return value < 0 ? 0 : (value > 100 ? 100 : value);
        }

        uint8_t blend(uint8_t from, uint8_t to, double t)
        {
            return static_cast<uint8_t>(from + (to - from) * t + 0.5);
        }

        Rgb blend(const Rgb &from, const Rgb &to, double t)
        {
            return Rgb{blend(from.r, to.r, t), blend(from.g, to.g, t), blend(from.b, to.b, t)};
        }
    }

    int minutesOfDay(int hours, int minutes)
    {
        return hours * 60 + minutes;
    }

    bool isNight(int now, int from, int to)
    {
        if (from == to)
        {
            return false;
        }
        if (from < to)
        {
            return now >= from && now < to;
        }
        return now >= from || now < to;
    }

    int brightness(const BrightnessInput &input)
    {
        const bool night = input.timeKnown &&
                           isNight(input.nowMinutes, input.nightFrom, input.nightTo);
        int base = clampPercent(night ? input.nightBrightness : input.dayBrightness);
        if (night && base == 0 && input.woken)
        {
            base = kWakeBrightness;
        }
        if (input.sunriseProgress >= 0.0)
        {
            const double progress = input.sunriseProgress > 1.0 ? 1.0 : input.sunriseProgress;
            return clampPercent(static_cast<int>(base + (100 - base) * progress + 0.5));
        }
        return base;
    }

    NextAlarm nextAlarm(const bool active[7], const int minutes[7], int weekday, int nowMinutes)
    {
        for (int daysAhead = 0; daysAhead <= 7; ++daysAhead)
        {
            const int day = (weekday + daysAhead) % 7;
            if (!active[day])
            {
                continue;
            }
            // Today only counts if the time is still ahead; a week from today
            // only if it has already passed today.
            if (daysAhead == 0 && minutes[day] < nowMinutes)
            {
                continue;
            }
            if (daysAhead == 7 && minutes[day] >= nowMinutes)
            {
                continue;
            }
            return NextAlarm{true, daysAhead, day, minutes[day]};
        }
        return NextAlarm{false, 0, 0, 0};
    }

    Rgb sunriseColor(double progress)
    {
        const Rgb black{0, 0, 0};
        const Rgb orange{255, 90, 0};
        const Rgb warmWhite{255, 230, 180};
        if (progress <= 0.0)
        {
            return black;
        }
        if (progress >= 1.0)
        {
            return warmWhite;
        }
        if (progress < 0.5)
        {
            return blend(black, orange, progress * 2.0);
        }
        return blend(orange, warmWhite, (progress - 0.5) * 2.0);
    }

    uint16_t toRgb565(const Rgb &color)
    {
        return static_cast<uint16_t>(((color.r & 0xF8) << 8) | ((color.g & 0xFC) << 3) | (color.b >> 3));
    }

    int wifiQuality(int rssi)
    {
        if (rssi >= 0 || rssi <= -100)
        {
            return 0;
        }
        if (rssi >= -50)
        {
            return 100;
        }
        return 2 * (rssi + 100);
    }

    int wifiBars(int quality)
    {
        if (quality <= 0)
        {
            return 0;
        }
        if (quality >= 75)
        {
            return 4;
        }
        return quality / 25 + 1;
    }

    Uptime uptime(unsigned long seconds)
    {
        Uptime result{};
        result.days = static_cast<long>(seconds / 86400);
        result.hours = static_cast<int>(seconds / 3600 % 24);
        result.minutes = static_cast<int>(seconds / 60 % 60);
        result.seconds = static_cast<int>(seconds % 60);
        return result;
    }

    Theme theme(bool night)
    {
        if (night)
        {
            return Theme{toRgb565({0, 0, 0}), toRgb565({150, 20, 0}),
                         toRgb565({110, 40, 0}), toRgb565({60, 10, 0})};
        }
        return Theme{toRgb565({0, 0, 0}), toRgb565({235, 235, 235}),
                     toRgb565({255, 150, 40}), toRgb565({110, 110, 110})};
    }
}
