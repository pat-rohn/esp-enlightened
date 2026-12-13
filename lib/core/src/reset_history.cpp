#include "reset_history.h"

#ifdef ESP32

#include <Preferences.h>
#include <esp_system.h>

#include "domain/reset_log.h"
#include "domain/retry_backoff.h"

namespace reset_history
{
    namespace
    {
        constexpr const char *kNamespace = "resetlog";
        constexpr const char *kKey = "history";

        reset_log::History history;
        uint32_t currentBoot = 0;
        uint8_t currentReasonCode = reset_log::Unknown;
        timing::RetryBackoff backoff(10000, 300000);

        void save()
        {
            Preferences prefs;
            if (!prefs.begin(kNamespace, false))
            {
                Serial.println("Reset log: NVS not available");
                return;
            }
            prefs.putBytes(kKey, &history, sizeof(history));
            prefs.end();
        }
    }

    void begin()
    {
        Preferences prefs;
        if (prefs.begin(kNamespace, true))
        {
            if (prefs.getBytesLength(kKey) == sizeof(history))
            {
                prefs.getBytes(kKey, &history, sizeof(history));
            }
            prefs.end();
        }
        if (!history.valid())
        {
            history.clear();
        }
        currentReasonCode = static_cast<uint8_t>(esp_reset_reason());
        currentBoot = history.record(currentReasonCode).boot;
        save();
        Serial.printf("Reset reason: %s (boot #%lu)\n", reset_log::reasonName(currentReasonCode),
                      static_cast<unsigned long>(currentBoot));
    }

    void report(const Sender &send)
    {
        if (!backoff.ready(millis()))
        {
            return;
        }
        bool changed = false;
        while (const reset_log::Entry *entry = history.nextUnreported())
        {
            const uint32_t boot = entry->boot;
            if (!send(reset_log::describe(*entry, currentBoot), reset_log::severity(entry->reason)))
            {
                backoff.fail(millis());
                break;
            }
            backoff.succeed();
            history.markReported(boot);
            changed = true;
        }
        if (changed)
        {
            save();
        }
    }

    String currentReason()
    {
        return reset_log::reasonName(currentReasonCode);
    }

    void print(Print &out)
    {
        out.printf("reset log, %u of the last %u boots (total %lu):\n", history.count,
                   reset_log::History::kCapacity, static_cast<unsigned long>(history.bootCount));
        for (uint8_t i = 0; i < history.count; i++)
        {
            const reset_log::Entry &entry = history.entries[i];
            out.printf("  #%lu %s%s%s\n", static_cast<unsigned long>(entry.boot),
                       reset_log::reasonName(entry.reason),
                       entry.boot == currentBoot ? " (this boot)" : "",
                       entry.reported ? "" : " [not sent yet]");
        }
    }

    void clear()
    {
        // This boot is always the newest entry.
        const bool currentSent = history.count > 0 && history.entries[history.count - 1].reported;
        history.clear();
        // Keep this boot, so the list is never empty and it isn't sent twice.
        currentBoot = history.record(currentReasonCode).boot;
        if (currentSent)
        {
            history.markReported(currentBoot);
        }
        save();
    }
}

#else

namespace reset_history
{
    void begin() {}
    void report(const Sender &) {}
    String currentReason() { return ESP.getResetReason(); }
    void print(Print &out) { out.println("reset log: not supported on this chip"); }
    void clear() {}
}

#endif
