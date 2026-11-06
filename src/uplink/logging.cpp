#include "logging.h"
#include "uplink/http_post.h"
#include "uplink/ingest_codec.h"

namespace logging
{
    CLogger::CLogger(const String &serverAddress, const String &deviceID) : m_ServerAddress(ingest::serverUrl(serverAddress)),
                                                                            m_DeviceID(deviceID)
    {
        Serial.printf("[INFO] Server address %s\n", m_ServerAddress.c_str());
    }

    void CLogger::logMessage(const String &msg, Level level)
    {
        if (!m_IsOnline)
        {
            Serial.printf("[OFFLINE] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
            return;
        }
        Serial.printf("[LOG] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
        const String body = ingest::encodeLog(m_DeviceID, msg, static_cast<int>(level));
        if (uplink::postJson(m_ServerAddress + "/api/log", body, m_IngestToken))
        {
            Serial.printf("[SUCCESS] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
        }
        else
        {
            Serial.printf("[FAILED] %s: %s\n", m_DeviceID.c_str(), msg.c_str());
        }
    }
}
