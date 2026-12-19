

#include "timeseries.h"
#include "http_post.h"

namespace timeseries
{
    CTimeseries::CTimeseries(const String &timeseriesAddress, CTimeHelper *timehelper)
    {
        Serial.printf("Timeseries Server: %s\n", timeseriesAddress.c_str());
        m_TimeHelper = timehelper;

        m_ServerAddress = ingest::serverUrl(timeseriesAddress);
    };
    

    bool CTimeseries::initDevice(const DeviceDesc &device)
    {
        const String body = ingest::encodeInitDevice(device);
        Serial.print("initDevice: ");
        Serial.println(body);
        return postData(body, "/init-device");
    }

    bool CTimeseries::reportHealth(const DeviceHealth &health)
    {
        return postData(ingest::encodeHealth(health), "/monitoring/health");
    }

    namespace
    {
        constexpr size_t kBacklogBatch = 60;                // readings per POST, ~4 KB body
        constexpr unsigned long kBacklogEveryMs = 2000;
        constexpr unsigned long kBacklogRetryMs = 60000;
    }

    void CTimeseries::keepOffline(const String &name, double value)
    {
        if (!m_TimeHelper->isTimeSet())
        {
            return;
        }
        if (m_Backlog.add(name, value, static_cast<uint32_t>(time(nullptr))))
        {
            Serial.printf("Offline: %u readings kept (%u dropped)\n", static_cast<unsigned>(m_Backlog.size()),
                          static_cast<unsigned>(m_Backlog.dropped()));
        }
    }

    void CTimeseries::sendBacklog()
    {
        if (m_Backlog.empty())
        {
            return;
        }
        const unsigned long now = millis();
        if (now - m_LastBacklogSendMs < (m_BacklogSent ? kBacklogEveryMs : kBacklogRetryMs))
        {
            return;
        }
        m_LastBacklogSendMs = now;
        const size_t count = m_Backlog.size() < kBacklogBatch ? m_Backlog.size() : kBacklogBatch;
        m_BacklogSent = postData(m_Backlog.uploadBody(count), "/timeseries/save");
        if (!m_BacklogSent)
        {
            return;
        }
        m_Backlog.drop(count);
        Serial.printf("Backlog: sent %u, %u left\n", static_cast<unsigned>(count),
                      static_cast<unsigned>(m_Backlog.size()));
    }

    bool CTimeseries::postData(const String &root, const String &url)
    {
        return uplink::postJson(m_ServerAddress + url, root, m_IngestToken);
    }

    String CTimeseries::convertValue(double value)
    {
        return ingest::formatValue(value);
    }

    const String brokerHost(const String &serverAddress)
    {
        int start = serverAddress.indexOf("://");
        start = start >= 0 ? start + 3 : 0;
        int end = serverAddress.length();
        for (int i = start; i < end; i++)
        {
            char c = serverAddress.charAt(i);
            if (c == ':' || c == '/')
            {
                end = i;
                break;
            }
        }
        return serverAddress.substring(start, end);
    }

    const String splitAddress(const String & serverAddressWithPort, int index)
    {
        int found = 0;
        int strIndex[] = {0, -1};
        int maxIndex = serverAddressWithPort.length() - 1;
        char separator = ':';

        for (int i = 0; i <= maxIndex && found <= index; i++)
        {
            {
                if (serverAddressWithPort.charAt(i) == separator || i == maxIndex)
                {
                    found++;
                    strIndex[0] = strIndex[1] + 1;
                    strIndex[1] = (i == maxIndex) ? i + 1 : i;
                }
            }
        }
        return found > index ? serverAddressWithPort.substring(strIndex[0], strIndex[1]) : "";
    }

}
