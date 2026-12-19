#ifndef UPLINK_OFFLINE_BACKLOG_H
#define UPLINK_OFFLINE_BACKLOG_H

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace timeseries
{
    // Readings taken while the server is out of reach (e.g. the Wi-Fi is
    // switched off at night), sent later with their timestamps to
    // POST /timeseries/save. Keeps one reading per sensor and
    // kSpacingSeconds; when full, the oldest is dropped. The memory is
    // allocated the first time something is stored, so a device that never
    // goes offline does not pay for it.
    class COfflineBacklog
    {
    public:
#ifdef ESP8266
        static constexpr size_t kCapacity = 300; // ~3.6 KB: 1.5 h of 3 sensors
#else
        static constexpr size_t kCapacity = 3000; // ~36 KB: 16 h of 3 sensors
#endif
        static constexpr uint32_t kSpacingSeconds = 60;
        static constexpr size_t kMaxTags = 32;

        COfflineBacklog() = default;
        ~COfflineBacklog() { delete[] m_Entries; }
        COfflineBacklog(const COfflineBacklog &) = delete;
        COfflineBacklog &operator=(const COfflineBacklog &) = delete;

        // Stores `value` of `tag` taken at `utc` (seconds since 1970),
        // unless the tag's newest reading is less than kSpacingSeconds
        // older. True when stored.
        bool add(const String &tag, double value, uint32_t utc);
        size_t size() const { return m_Count; }
        bool empty() const { return m_Count == 0; }
        // Overwritten because the backlog was full.
        size_t dropped() const { return m_Dropped; }

        // Body for POST /timeseries/save with the oldest `max` readings.
        String uploadBody(size_t max) const;
        // Removes the oldest `count` readings once the server stored them.
        void drop(size_t count);

    private:
        struct Entry
        {
            uint32_t time;
            float value;
            uint8_t tag;
        };
        const Entry &at(size_t index) const { return m_Entries[(m_First + index) % kCapacity]; }
        int tagIndex(const String &tag);

        Entry *m_Entries = nullptr;
        size_t m_First = 0;
        size_t m_Count = 0;
        size_t m_Dropped = 0;
        std::vector<String> m_Tags;
        std::vector<uint32_t> m_LastAdded; // per tag; 0 = never
    };

    // 1797717600 -> "2026-12-19T22:00:00.000Z", as CTimeHelper::getTimestamp().
    String isoUtc(uint32_t utc);
}

#endif
