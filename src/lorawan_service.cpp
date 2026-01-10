#include "lorawan_service.h"
#include <lmic.h>
#include <hal/hal.h>
#include <SPI.h>
#include "logging.h"

namespace lorawan
{
    // LMIC callbacks and variables
    static osjob_t sendjob;
    static LoRaWANState currentState = LoRaWANState::NOT_INITIALIZED;
    static String lastError = "";
    static bool isInitialized = false;

    // Store credentials
    static uint8_t DEVEUI[8];
    static uint8_t APPEUI[8];
    static uint8_t APPKEY[16];

    // Pin mapping
    static lmic_pinmap lmic_pins;

    // Data buffer for sending
    static uint8_t txBuffer[51]; // Max payload for LoRaWAN
    static uint8_t txBufferLen = 0;

    // Helper function to convert hex string to byte array
    static bool hexStringToBytes(const String &hexStr, uint8_t *buffer, size_t bufferSize)
    {
        if (hexStr.length() != bufferSize * 2)
        {
            Serial.printf("Invalid hex string length: %d (expected %d)\n", hexStr.length(), bufferSize * 2);
            return false;
        }

        for (size_t i = 0; i < bufferSize; i++)
        {
            String byteStr = hexStr.substring(i * 2, i * 2 + 2);
            buffer[i] = (uint8_t)strtol(byteStr.c_str(), nullptr, 16);
        }
        return true;
    }

    // LMIC event handler
    void onEvent(ev_t ev)
    {
        Serial.print(os_getTime());
        Serial.print(": ");
        switch (ev)
        {
        case EV_SCAN_TIMEOUT:
            Serial.println(F("EV_SCAN_TIMEOUT"));
            break;
        case EV_BEACON_FOUND:
            Serial.println(F("EV_BEACON_FOUND"));
            break;
        case EV_BEACON_MISSED:
            Serial.println(F("EV_BEACON_MISSED"));
            break;
        case EV_BEACON_TRACKED:
            Serial.println(F("EV_BEACON_TRACKED"));
            break;
        case EV_JOINING:
            Serial.println(F("EV_JOINING"));
            currentState = LoRaWANState::JOINING;
            break;
        case EV_JOINED:
            Serial.println(F("EV_JOINED"));
            currentState = LoRaWANState::JOINED;
            {
                u4_t netid = 0;
                devaddr_t devaddr = 0;
                u1_t nwkKey[16];
                u1_t artKey[16];
                LMIC_getSessionKeys(&netid, &devaddr, nwkKey, artKey);
                Serial.print("netid: ");
                Serial.println(netid, DEC);
                Serial.print("devaddr: ");
                Serial.println(devaddr, HEX);
                Serial.print("AppSKey: ");
                for (size_t i = 0; i < sizeof(artKey); ++i)
                {
                    if (i != 0)
                        Serial.print("-");
                    Serial.print(artKey[i], HEX);
                }
                Serial.println("");
                Serial.print("NwkSKey: ");
                for (size_t i = 0; i < sizeof(nwkKey); ++i)
                {
                    if (i != 0)
                        Serial.print("-");
                    Serial.print(nwkKey[i], HEX);
                }
                Serial.println();
            }
            // Disable link check validation (automatically enabled during join)
            LMIC_setLinkCheckMode(0);
            break;
        case EV_JOIN_FAILED:
            Serial.println(F("EV_JOIN_FAILED"));
            currentState = LoRaWANState::ERROR;
            lastError = "Join failed";
            break;
        case EV_REJOIN_FAILED:
            Serial.println(F("EV_REJOIN_FAILED"));
            currentState = LoRaWANState::ERROR;
            lastError = "Rejoin failed";
            break;
        case EV_TXCOMPLETE:
            Serial.println(F("EV_TXCOMPLETE (includes waiting for RX windows)"));
            if (LMIC.txrxFlags & TXRX_ACK)
                Serial.println(F("Received ack"));
            if (LMIC.dataLen)
            {
                Serial.print(F("Received "));
                Serial.print(LMIC.dataLen);
                Serial.println(F(" bytes of payload"));
            }
            currentState = LoRaWANState::JOINED;
            break;
        case EV_LOST_TSYNC:
            Serial.println(F("EV_LOST_TSYNC"));
            break;
        case EV_RESET:
            Serial.println(F("EV_RESET"));
            break;
        case EV_RXCOMPLETE:
            // data received in ping slot
            Serial.println(F("EV_RXCOMPLETE"));
            break;
        case EV_LINK_DEAD:
            Serial.println(F("EV_LINK_DEAD"));
            currentState = LoRaWANState::ERROR;
            lastError = "Link dead";
            break;
        case EV_LINK_ALIVE:
            Serial.println(F("EV_LINK_ALIVE"));
            break;
        case EV_TXSTART:
            Serial.println(F("EV_TXSTART"));
            currentState = LoRaWANState::SENDING;
            break;
        case EV_TXCANCELED:
            Serial.println(F("EV_TXCANCELED"));
            currentState = LoRaWANState::JOINED;
            break;
        case EV_RXSTART:
            /* do not print anything -- it wrecks timing */
            break;
        case EV_JOIN_TXCOMPLETE:
            Serial.println(F("EV_JOIN_TXCOMPLETE: no JoinAccept"));
            break;
        default:
            Serial.print(F("Unknown event: "));
            Serial.println((unsigned)ev);
            break;
        }
    }

    // LMIC key provisioning - for OTAA
    void os_getArtEui(u1_t *buf) { memcpy_P(buf, APPEUI, 8); }
    void os_getDevEui(u1_t *buf) { memcpy_P(buf, DEVEUI, 8); }
    void os_getDevKey(u1_t *buf) { memcpy_P(buf, APPKEY, 16); }

    bool init(String devEUI, String appEUI, String appKey, String frequencyPlan,
              int nssPin, int rstPin, int dio0Pin, int dio1Pin, int dio2Pin)
    {
        Serial.println("Initializing LoRaWAN...");
        currentState = LoRaWANState::INITIALIZING;

        // Validate credentials
        if (devEUI.isEmpty() || appEUI.isEmpty() || appKey.isEmpty())
        {
            lastError = "Missing credentials";
            currentState = LoRaWANState::ERROR;
            Serial.println("LoRaWAN: Missing credentials");
            return false;
        }

        // Validate pins
        if (nssPin < 0 || rstPin < 0 || dio0Pin < 0)
        {
            lastError = "Invalid pin configuration";
            currentState = LoRaWANState::ERROR;
            Serial.println("LoRaWAN: Invalid pin configuration");
            return false;
        }

        // Parse credentials (LSB format for LMIC)
        // DevEUI and AppEUI need to be in LSB format
        uint8_t devEUITemp[8];
        uint8_t appEUITemp[8];

        if (!hexStringToBytes(devEUI, devEUITemp, 8) ||
            !hexStringToBytes(appEUI, appEUITemp, 8) ||
            !hexStringToBytes(appKey, APPKEY, 16))
        {
            lastError = "Invalid credential format";
            currentState = LoRaWANState::ERROR;
            Serial.println("LoRaWAN: Invalid credential format");
            return false;
        }

        // Reverse DevEUI and AppEUI for LSB format
        for (int i = 0; i < 8; i++)
        {
            DEVEUI[i] = devEUITemp[7 - i];
            APPEUI[i] = appEUITemp[7 - i];
        }

        // Configure pin mapping
        lmic_pins.nss = nssPin;
        lmic_pins.rxtx = LMIC_UNUSED_PIN;
        lmic_pins.rst = rstPin;
        lmic_pins.dio[0] = dio0Pin;
        lmic_pins.dio[1] = (dio1Pin >= 0) ? dio1Pin : LMIC_UNUSED_PIN;
        lmic_pins.dio[2] = (dio2Pin >= 0) ? dio2Pin : LMIC_UNUSED_PIN;

        Serial.printf("LoRaWAN Pin mapping: NSS=%d, RST=%d, DIO0=%d, DIO1=%d, DIO2=%d\n",
                      lmic_pins.nss, lmic_pins.rst, lmic_pins.dio[0], lmic_pins.dio[1], lmic_pins.dio[2]);

        // Initialize LMIC
        os_init_ex(&lmic_pins);

        // Reset MAC state
        LMIC_reset();

        // Set frequency plan
        if (frequencyPlan == "EU868")
        {
            Serial.println("Using EU868 frequency plan");
            // EU868 is default for LMIC
        }
        else if (frequencyPlan == "US915")
        {
            Serial.println("Using US915 frequency plan");
            // For US915, we need to select a sub-band (typically sub-band 2)
            LMIC_selectSubBand(1);
        }
        else if (frequencyPlan == "AU915")
        {
            Serial.println("Using AU915 frequency plan");
            LMIC_selectSubBand(1);
        }
        else
        {
            Serial.printf("Unknown frequency plan: %s, using default EU868\n", frequencyPlan.c_str());
        }

        // Set data rate and transmit power
        LMIC_setDrTxpow(DR_SF7, 14);

        // Disable link check validation
        LMIC_setLinkCheckMode(0);

        // TTN uses SF9 for its RX2 window
        LMIC.dn2Dr = DR_SF9;

        // Set clock error percentage for more reliable join
        LMIC_setClockError(MAX_CLOCK_ERROR * 1 / 100);

        // Start joining
        LMIC_startJoining();

        isInitialized = true;
        Serial.println("LoRaWAN initialization complete, joining network...");

        return true;
    }

    void process()
    {
        if (!isInitialized)
        {
            return;
        }

        // Run LMIC loop
        os_runloop_once();
    }

    bool isJoined()
    {
        return currentState == LoRaWANState::JOINED;
    }

    bool sendSensorData(const std::map<String, sensor::SensorData> &sensorData)
    {
        if (!isInitialized)
        {
            Serial.println("LoRaWAN not initialized");
            return false;
        }

        if (currentState != LoRaWANState::JOINED)
        {
            Serial.printf("LoRaWAN not joined, state: %d\n", (int)currentState);
            return false;
        }

        // Check if previous TX is complete
        if (LMIC.opmode & OP_TXRXPEND)
        {
            Serial.println("OP_TXRXPEND, not sending");
            return false;
        }

        // Prepare payload
        // Format: Cayenne LPP (Low Power Payload) for compatibility
        // Each sensor value is encoded as: channel(1B) + type(1B) + value(varies)
        txBufferLen = 0;
        uint8_t channel = 0;

        for (const auto &entry : sensorData)
        {
            if (txBufferLen >= 40)
            { // Leave some room
                Serial.println("Payload buffer full, truncating");
                break;
            }

            const sensor::SensorData &data = entry.second;
            if (!data.isValid)
            {
                continue;
            }

            // Cayenne LPP type codes
            // Temperature: 0x67 (0.1°C precision)
            // Humidity: 0x68 (0.5% precision)
            // Barometric Pressure: 0x73 (0.1 hPa precision)
            // Analog Input: 0x02 (0.01 precision)

            if (data.name.indexOf("Temp") >= 0 || data.name.indexOf("temp") >= 0)
            {
                // Temperature sensor
                int16_t tempValue = (int16_t)(data.value * 10);
                txBuffer[txBufferLen++] = channel++;
                txBuffer[txBufferLen++] = 0x67; // Temperature
                txBuffer[txBufferLen++] = (tempValue >> 8) & 0xFF;
                txBuffer[txBufferLen++] = tempValue & 0xFF;
            }
            else if (data.name.indexOf("Humi") >= 0 || data.name.indexOf("humi") >= 0)
            {
                // Humidity sensor
                uint8_t humValue = (uint8_t)(data.value * 2);
                txBuffer[txBufferLen++] = channel++;
                txBuffer[txBufferLen++] = 0x68; // Humidity
                txBuffer[txBufferLen++] = humValue;
            }
            else if (data.name.indexOf("Pres") >= 0 || data.name.indexOf("pres") >= 0)
            {
                // Pressure sensor
                uint16_t presValue = (uint16_t)(data.value * 10);
                txBuffer[txBufferLen++] = channel++;
                txBuffer[txBufferLen++] = 0x73; // Barometric Pressure
                txBuffer[txBufferLen++] = (presValue >> 8) & 0xFF;
                txBuffer[txBufferLen++] = presValue & 0xFF;
            }
            else
            {
                // Generic analog value
                int16_t analogValue = (int16_t)(data.value * 100);
                txBuffer[txBufferLen++] = channel++;
                txBuffer[txBufferLen++] = 0x02; // Analog input
                txBuffer[txBufferLen++] = (analogValue >> 8) & 0xFF;
                txBuffer[txBufferLen++] = analogValue & 0xFF;
            }
        }

        if (txBufferLen == 0)
        {
            Serial.println("No valid sensor data to send");
            return false;
        }

        // Send data
        Serial.printf("Sending %d bytes via LoRaWAN\n", txBufferLen);
        LMIC_setTxData2(1, txBuffer, txBufferLen, 0); // Port 1, unconfirmed uplink

        return true;
    }

    LoRaWANState getState()
    {
        return currentState;
    }

    String getLastError()
    {
        return lastError;
    }

    void reset()
    {
        if (isInitialized)
        {
            LMIC_reset();
            currentState = LoRaWANState::NOT_INITIALIZED;
            isInitialized = false;
            Serial.println("LoRaWAN reset");
        }
    }
}
