#include "mqtt_session.h"

#include "host_lookup.h"
#include "timeseries.h"

namespace uplink
{
    CMqttSession *CMqttSession::s_Instance = nullptr;

    CMqttSession::CMqttSession(const Settings &settings, logging::CLogger *logger)
        : m_Settings(settings), m_Logger(logger), m_Client(m_WifiClient)
    {
        // The library waits 30 s for the broker's answer, and the loop with it.
        m_Client.setConnectionTimeout(kBrokerAnswerTimeoutMs);
        // The client takes a plain function; there is one session.
        s_Instance = this;
        m_Client.onMessage(onMessage);
    }

    void CMqttSession::onMessage(int messageSize)
    {
        if (s_Instance == nullptr)
        {
            return;
        }
        MqttClient &client = s_Instance->m_Client;
        const String topic = client.messageTopic();
        String payload;
        if (messageSize > 0 && static_cast<size_t>(messageSize) <= MqttRouter::kMaxPayload)
        {
            payload.reserve(messageSize);
        }
        while (client.available())
        {
            const int c = client.read();
            if (c < 0)
            {
                break;
            }
            if (payload.length() <= MqttRouter::kMaxPayload)
            {
                payload += static_cast<char>(c);
            }
        }
        s_Instance->m_Router.enqueue(topic, payload);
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

    bool CMqttSession::connect()
    {
        if (!m_Settings.enabled || m_Client.connected())
        {
            return false;
        }
        const String broker = timeseries::brokerHost(m_Settings.serverAddress);
        if (broker.length() == 0)
        {
            if (!m_NoBrokerLogged)
            {
                m_NoBrokerLogged = true;
                Serial.println("MQTT: no server address set, not connecting");
            }
            return false;
        }
        if (!m_Backoff.ready(millis()))
        {
            return false;
        }
        if (!WiFi.isConnected())
        {
            return false;
        }

        IPAddress brokerIp;
        if (!resolveHost(broker, brokerIp))
        {
            return false;
        }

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
        // As text: on the ESP8266 connect(IPAddress) is ambiguous in this library.
        // A literal address needs no lookup.
        if (!m_Client.connect(brokerIp.toString().c_str(), static_cast<uint16_t>(m_Settings.port)))
        {
            forgetResolvedHost();
            m_Backoff.fail(millis());
            Serial.printf("MQTT connection failed, error %d, next try in %lu s\n", m_Client.connectError(),
                          static_cast<unsigned long>(m_Backoff.delayMs() / 1000));
            if (m_Logger != nullptr && (m_LastFailLog == 0 || millis() - m_LastFailLog > 300000UL))
            {
                m_LastFailLog = millis();
                m_Logger->logMessage("MQTT connection to " + broker + " failed, error " + String(m_Client.connectError()),
                                     logging::Level::Warning);
            }
            return false;
        }
        m_Backoff.succeed();
        Serial.printf("MQTT: Connected to %s:%d\n", broker.c_str(), m_Settings.port);
        publishAvailability("online");
        for (const String &filter : m_Router.filters())
        {
            Serial.printf("MQTT: subscribe %s\n", filter.c_str());
            m_Client.subscribe(filter);
        }
        return true;
    }

    void CMqttSession::poll()
    {
        if (m_Client.connected())
        {
            m_Client.poll();
        }
        m_Router.dispatch();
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
