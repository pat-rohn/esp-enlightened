#include "offline_backlog.h"

#include <new>
#include <string.h>
#include <time.h>

#include "ingest_codec.h"

namespace timeseries
{
    int COfflineBacklog::tagIndex(const String &tag)
    {
        for (size_t i = 0; i < m_Tags.size(); i++)
        {
            if (strcmp(m_Tags[i].c_str(), tag.c_str()) == 0)
            {
                return static_cast<int>(i);
            }
        }
        if (m_Tags.size() >= kMaxTags)
        {
            return -1;
        }
        m_Tags.push_back(tag);
        m_LastAdded.push_back(0);
        return static_cast<int>(m_Tags.size() - 1);
    }

    bool COfflineBacklog::add(const String &tag, double value, uint32_t utc)
    {
        const int index = tagIndex(tag);
        if (index < 0)
        {
            return false;
        }
        const uint32_t last = m_LastAdded[index];
        if (last != 0 && utc >= last && utc - last < kSpacingSeconds)
        {
            return false;
        }
        if (m_Entries == nullptr)
        {
            m_Entries = new (std::nothrow) Entry[kCapacity];
            if (m_Entries == nullptr)
            {
                return false;
            }
        }
        if (m_Count == kCapacity)
        {
            m_First = (m_First + 1) % kCapacity;
            m_Count--;
            m_Dropped++;
        }
        Entry &entry = m_Entries[(m_First + m_Count) % kCapacity];
        entry.time = utc;
        entry.value = static_cast<float>(value);
        entry.tag = static_cast<uint8_t>(index);
        m_Count++;
        m_LastAdded[index] = utc;
        return true;
    }

    String COfflineBacklog::uploadBody(size_t max) const
    {
        const size_t count = max < m_Count ? max : m_Count;
        std::vector<ingest::Series> series;
        std::vector<int> seriesOfTag(m_Tags.size(), -1);
        for (size_t i = 0; i < count; i++)
        {
            const Entry &entry = at(i);
            int &slot = seriesOfTag[entry.tag];
            if (slot < 0)
            {
                slot = static_cast<int>(series.size());
                ingest::Series s;
                s.Tag = m_Tags[entry.tag];
                series.push_back(s);
            }
            series[slot].Points.push_back({isoUtc(entry.time), entry.value});
        }
        return ingest::encodeUpload(series);
    }

    void COfflineBacklog::drop(size_t count)
    {
        if (count > m_Count)
        {
            count = m_Count;
        }
        if (m_Count > 0)
        {
            m_First = (m_First + count) % kCapacity;
        }
        m_Count -= count;
    }

    String isoUtc(uint32_t utc)
    {
        const time_t t = static_cast<time_t>(utc);
        struct tm tm = {};
        gmtime_r(&t, &tm);
        char text[32];
        strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%S.000Z", &tm);
        return String(text);
    }
}
