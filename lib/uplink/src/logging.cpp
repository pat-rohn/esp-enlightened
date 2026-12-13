#include "logging.h"
#include "http_post.h"
#include "ingest_codec.h"
#include "timeseries.h"

namespace logging
{
    CLogger::CLogger(const String &serverAddress, const String &deviceID)
        : m_HasServer(timeseries::brokerHost(serverAddress).length() > 0),
          m_ServerAddress(ingest::serverUrl(serverAddress)),
          m_DeviceID(deviceID)
    {
        Serial.printf("[INFO] Server address %s\n", m_HasServer ? m_ServerAddress.c_str() : "(none, Serial only)");
    }

    bool CLogger::logMessage(const String &msg, Level level)
    {
        if (!m_IsOnline || !m_HasServer)
        {
            Serial.printf("[OFFLINE] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
            return false;
        }
        Serial.printf("[LOG] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
        const String body = ingest::encodeLog(m_DeviceID, msg, static_cast<int>(level));
        if (uplink::postJson(m_ServerAddress + "/api/log", body, m_IngestToken))
        {
            Serial.printf("[SUCCESS] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
            return true;
        }
        Serial.printf("[FAILED] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
        return false;
    }
}
