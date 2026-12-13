#ifndef LOGGER_H
#define LOGGER_H

#include <Arduino.h>
#include "timehelper.h"

namespace logging
{
    // Values match the server's log levels.
    enum class Level : int
    {
        Debug = 0,
        Info = 1,
        Warning = 2,
        Error = 3
    };

    class CLogger
    {

    public:
        CLogger(const String& timeseriesAddress, const String& deviceID);
        virtual ~CLogger(){};

        // True when the server stored it; false offline or on failure.
        bool logMessage(const String &msg, Level level = Level::Info);
        // Sent as "Authorization: Bearer" with every request; empty sends none.
        void setIngestToken(const String &token) { m_IngestToken = token; }

    public:
        bool m_IsOnline = false;

    private:
        // No server set: log to Serial only.
        bool m_HasServer;
        String m_ServerAddress;
        String m_DeviceID;
        String m_IngestToken;

    };
}

#endif