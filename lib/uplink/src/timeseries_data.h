#ifndef TIMESERIES_DATA_H
#define TIMESERIES_DATA_H

#include <stddef.h>
#include <vector>
#include <Arduino.h>

namespace timeseries
{
    // Readings of one series waiting for upload. Holds at most
    // kMaxPoints; when the server stays away the oldest are dropped, so
    // the buffer (and the upload body built from it) cannot fill the heap.
    class CTimeseriesData
    {
        struct DataPoint
        {
            String Timestamp;
            double Value;
            DataPoint(String timestamp, const double &value) : Timestamp(timestamp), Value(value)
            {
            }
        };

    public:
        // About 2 KB per series on the ESP8266, and well above the
        // default BufferedValues (3).
        static constexpr size_t kMaxPoints = 30;

        CTimeseriesData(const String &name)
        {
            m_Name = name;
        };

        void addValue(const double &value, String timestamp)
        {
            if (timestamp.isEmpty())
            {
                return;
            }
            if (m_DataSeries.size() >= kMaxPoints)
            {
                m_DataSeries.erase(m_DataSeries.begin());
            }
            m_DataSeries.emplace_back(DataPoint(timestamp, value));
        }

        std::vector<DataPoint> m_DataSeries;
        String m_Name;
    };
}

#endif
