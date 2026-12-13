#ifndef RESET_LOG_H
#define RESET_LOG_H

#include <Arduino.h>
#include <stdint.h>
#include <string.h>

namespace reset_log
{
    // Values of ESP-IDF's esp_reset_reason_t. 11..15 only exist in newer
    // IDF versions; the names below keep working when the core moves up.
    enum Reason : uint8_t
    {
        Unknown = 0,
        PowerOn = 1,
        External = 2,
        Software = 3,
        Panic = 4,
        InterruptWatchdog = 5,
        TaskWatchdog = 6,
        OtherWatchdog = 7,
        DeepSleep = 8,
        Brownout = 9,
        Sdio = 10,
        Usb = 11,
        Jtag = 12,
        Efuse = 13,
        PowerGlitch = 14,
        CpuLockup = 15
    };

    inline const char *reasonName(uint8_t reason)
    {
        switch (reason)
        {
        case PowerOn: return "power-on";
        case External: return "external pin";
        case Software: return "software restart";
        case Panic: return "panic (crash)";
        case InterruptWatchdog: return "interrupt watchdog";
        case TaskWatchdog: return "task watchdog";
        case OtherWatchdog: return "watchdog";
        case DeepSleep: return "deep sleep wake";
        case Brownout: return "brownout";
        case Sdio: return "SDIO";
        case Usb: return "USB";
        case Jtag: return "JTAG";
        case Efuse: return "eFuse error";
        case PowerGlitch: return "power glitch";
        case CpuLockup: return "CPU lockup";
        default: return "unknown";
        }
    }

    // Same numbers as logging::Level, kept here so the domain stays free of
    // the uplink library.
    enum Severity : int
    {
        Info = 1,
        Warning = 2,
        Error = 3
    };

    // Supply problems are warnings (often a loose plug or a weak supply),
    // crashes and watchdogs are errors, everything else is expected.
    inline Severity severity(uint8_t reason)
    {
        switch (reason)
        {
        case Brownout:
        case PowerGlitch:
            return Warning;
        case Panic:
        case InterruptWatchdog:
        case TaskWatchdog:
        case OtherWatchdog:
        case CpuLockup:
            return Error;
        default:
            return Info;
        }
    }

    struct Entry
    {
        uint32_t boot;
        uint8_t reason;
        uint8_t reported;
        uint8_t pad[2];
    };

    // The last kCapacity boots, oldest first. Plain data so it can be stored
    // as one blob; bump kVersion when the layout changes.
    struct History
    {
        static constexpr uint8_t kVersion = 1;
        static constexpr uint8_t kCapacity = 16;

        uint8_t version;
        uint8_t count;
        uint8_t pad[2];
        // Boots since the log was created or cleared.
        uint32_t bootCount;
        Entry entries[kCapacity];

        History() { clear(); }

        void clear()
        {
            memset(this, 0, sizeof(*this));
            version = kVersion;
        }

        // A blob from storage: anything that doesn't look like this layout
        // starts a fresh log instead.
        bool valid() const
        {
            return version == kVersion && count <= kCapacity;
        }

        // Adds this boot and returns its entry.
        const Entry &record(uint8_t reason)
        {
            if (count == kCapacity)
            {
                memmove(&entries[0], &entries[1], sizeof(Entry) * (kCapacity - 1));
                count--;
            }
            bootCount++;
            Entry &entry = entries[count++];
            memset(&entry, 0, sizeof(entry));
            entry.boot = bootCount;
            entry.reason = reason;
            return entry;
        }

        // Oldest entry the server has not got yet, or nullptr.
        const Entry *nextUnreported() const
        {
            for (uint8_t i = 0; i < count; i++)
            {
                if (!entries[i].reported)
                {
                    return &entries[i];
                }
            }
            return nullptr;
        }

        void markReported(uint32_t boot)
        {
            for (uint8_t i = 0; i < count; i++)
            {
                if (entries[i].boot == boot)
                {
                    entries[i].reported = 1;
                }
            }
        }
    };

    // "Reset #12: brownout", plus how many boots later it is reported when it
    // could not be sent at the time (the device was offline).
    inline String describe(const Entry &entry, uint32_t currentBoot)
    {
        String text = "Reset #";
        text += String(static_cast<unsigned long>(entry.boot));
        text += ": ";
        text += reasonName(entry.reason);
        if (currentBoot > entry.boot)
        {
            text += " (reported ";
            text += String(static_cast<unsigned long>(currentBoot - entry.boot));
            text += currentBoot - entry.boot == 1 ? " boot later)" : " boots later)";
        }
        return text;
    }
}

#endif
