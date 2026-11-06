#ifndef TIMERSERIES_H
#define TIMERSERIES_H

#include <map>
#include <array>
#include <vector>
#include <Arduino.h>
#include "timehelper.h"
#include "uplink/ingest_codec.h"

namespace timeseries
{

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
        CTimeseriesData(const String &name)
        {
            m_Name = name;
        };

        void addValue(const double &value, String timestamp)
        {
            if (!timestamp.isEmpty())
            {
                m_DataSeries.emplace_back(DataPoint(timestamp, value));
            }
        }

        std::vector<DataPoint> m_DataSeries;
        String m_Name;
    };

    using DeviceDesc = ingest::DeviceDesc;
    using DeviceHealth = ingest::DeviceHealth;

    class CTimeseries
    {

    public:
        CTimeseries(const String &timeseriesAddress, CTimeHelper *timehelper);
        virtual ~CTimeseries(){};

    public:
        virtual void newValue(const String &name, const double &value) = 0;
        virtual bool sendData() { return true; };
        virtual bool reportHealth(const DeviceHealth &health);
        // Registers the device over HTTP; MQTT devices use it too, as the server has no MQTT registration.
        virtual bool initDevice(const DeviceDesc &device);
        // Sent as "Authorization: Bearer" with every request; empty sends none.
        void setIngestToken(const String &token) { m_IngestToken = token; }

    protected:
        String convertValue(double value);
        bool postData(const String &root, const String &url);

    protected:
        String m_ServerAddress;
        String m_IngestToken;
        std::map<String, CTimeseriesData> m_Data;
        CTimeHelper *m_TimeHelper;
    };

    // Host part of a server address, without scheme, port or path.
    const String brokerHost(const String &serverAddress);
    const String splitAddress(const String & serverAddressWithPort, int index);
}

#endif
