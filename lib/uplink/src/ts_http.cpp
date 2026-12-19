

#include "ts_http.h"
#include "timeseries.h"

using namespace timeseries;

namespace ts_http
{
    CTimeseriesHttp::CTimeseriesHttp(const String &timeseriesAddress, CTimeHelper *timehelper)
        : CTimeseries(timeseriesAddress, timehelper)
    {
    }

    void CTimeseriesHttp::newValue(const String &name, const double &value)
    {
        if (m_Offline)
        {
            keepOffline(name, value);
            return;
        }
        if (m_Data.find(name) == m_Data.end())
        {
            m_Data.insert(std::pair<String, CTimeseriesData>(name, CTimeseriesData(name)));
        }
        m_Data.at(name).addValue(value, m_TimeHelper->getTimestamp());
    }

    bool CTimeseriesHttp::sendData()
    {
        if (m_Offline && m_Data.empty())
        {
            // Back online once sendBacklog() got everything through.
            m_Offline = !m_Backlog.empty();
            return !m_Offline;
        }
        std::vector<ingest::Series> series;
        for (auto const &ts : m_Data)
        {
            ingest::Series entry;
            entry.Tag = ts.first;
            for (auto const &val : ts.second.m_DataSeries)
            {
                entry.Points.push_back({val.Timestamp, val.Value});
            }
            series.push_back(entry);
        }
        const String body = ingest::encodeUpload(series);
        Serial.println(body);
        if (postData(body, "/timeseries/save"))
        {
            m_Data.clear();
            m_Offline = false;
            return true;
        }
        m_Offline = true;
        return false;
    }
}
