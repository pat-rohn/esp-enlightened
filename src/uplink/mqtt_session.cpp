#include "mqtt_session.h"

#include "timeseries/timeseries.h"

namespace uplink
{
    CMqttSession::CMqttSession(const Settings &settings, logging::CLogger *logger)
        : m_Settings(settings), m_Logger(logger), m_Client(m_WifiClient)
    {
    }

    void CMqttSession::publishAvailability(const char *state)
    {
        if (!m_Client.connected())
        {
            return;
        }
        m_Client.beginMessage("iotedge/" + m_Settings.deviceID + "/availability", true);
        m_Client.print(state);
        m_Client.endMessage();
    }

    void CMqttSession::connect()
    {
        if (!m_Settings.enabled || m_Client.connected())
        {
            return;
        }
        if (!WiFi.isConnected())
        {
            Serial.println("MQTT: No WiFi");
            return;
        }
        const String broker = timeseries::brokerHost(m_Settings.serverAddress);

        Serial.printf("MQTT: Try connecting to %s:%d\n", broker.c_str(), m_Settings.port);
        // Last Will keeps Home Assistant's availability correct after power loss.
        const String availabilityTopic = "iotedge/" + m_Settings.deviceID + "/availability";
        m_Client.beginWill(availabilityTopic, 7, true, 1);
        m_Client.print("offline");
        m_Client.endWill();
        // go-iotedge checks the ingest token as MQTT password (any username).
        if (m_Settings.ingestToken.length() > 0)
        {
            m_Client.setUsernamePassword(m_Settings.deviceID, m_Settings.ingestToken);
        }
        if (!m_Client.connect(broker.c_str(), m_Settings.port))
        {
            Serial.print("MQTT connection failed! Error code = ");
            Serial.println(m_Client.connectError());
            if (m_Logger != nullptr && (m_LastFailLog == 0 || millis() - m_LastFailLog > 300000UL))
            {
                m_LastFailLog = millis();
                m_Logger->logMessage("MQTT connection to " + broker + " failed, error " + String(m_Client.connectError()),
                                     logging::Level::Warning);
            }
            return;
        }
        Serial.printf("MQTT: Connected to %s:%d\n", broker.c_str(), m_Settings.port);
        publishAvailability("online");
    }

    void CMqttSession::stop()
    {
        if (m_Client.connected())
        {
            publishAvailability("offline");
            m_Client.stop();
        }
    }
}
