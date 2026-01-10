# LoRaWAN Configuration Guide

## Overview

This ESP32 project now supports sending sensor values via LoRaWAN (Long Range Wide Area Network). LoRaWAN is a low-power, long-range wireless protocol ideal for IoT applications.

## Features

- **OTAA (Over-The-Air Activation)**: Secure device activation using DevEUI, AppEUI, and AppKey
- **Multiple Frequency Plans**: Support for EU868, US915, and AU915
- **Cayenne LPP Format**: Sensor data encoded using Cayenne Low Power Payload for compatibility with most LoRaWAN platforms
- **Configurable Transmission Interval**: Control how often data is sent (default: 600 seconds)
- **Automatic Retry**: Network join failures are handled gracefully

## Configuration Parameters

To enable LoRaWAN, you need to configure the following parameters in your device's configuration (via the web interface at the device's IP address):

### Required Credentials

These credentials are provided by your LoRaWAN network provider (e.g., The Things Network, Helium, ChirpStack):

| Parameter | Description | Example | Format |
|-----------|-------------|---------|--------|
| `UseLoRaWAN` | Enable/disable LoRaWAN functionality | `true` | boolean |
| `LoRaWANDevEUI` | Device Extended Unique Identifier | `70B3D57ED005A1B2` | 16 hex characters |
| `LoRaWANAppEUI` | Application Extended Unique Identifier (JoinEUI) | `0000000000000000` | 16 hex characters |
| `LoRaWANAppKey` | Application Key (secret) | `5A6E5F4D3C2B1A0908070605040302A1` | 32 hex characters |

### Hardware Pin Configuration

Configure the SPI pins connected to your LoRaWAN module (e.g., RFM95W, SX1276):

| Parameter | Description | Example | Notes |
|-----------|-------------|---------|-------|
| `LoRaWANNSSPin` | SPI Chip Select (NSS/CS) | `18` | Required |
| `LoRaWANRSTPin` | Reset pin | `14` | Required |
| `LoRaWANDIO0Pin` | DIO0 interrupt pin | `26` | Required |
| `LoRaWANDIO1Pin` | DIO1 interrupt pin | `33` | Optional (-1 to disable) |
| `LoRaWANDIO2Pin` | DIO2 interrupt pin | `32` | Optional (-1 to disable) |

### Network Configuration

| Parameter | Description | Options | Default |
|-----------|-------------|---------|---------|
| `LoRaWANFrequencyPlan` | Regional frequency band | `EU868`, `US915`, `AU915` | `EU868` |
| `LoRaWANTransmitInterval` | Seconds between transmissions | Any positive integer | `600` (10 minutes) |

## Example Configuration (JSON)

Add these fields to your configuration file (`config.json`):

```json
{
  "UseLoRaWAN": true,
  "LoRaWANDevEUI": "70B3D57ED005A1B2",
  "LoRaWANAppEUI": "0000000000000000",
  "LoRaWANAppKey": "5A6E5F4D3C2B1A0908070605040302A1",
  "LoRaWANFrequencyPlan": "EU868",
  "LoRaWANNSSPin": 18,
  "LoRaWANRSTPin": 14,
  "LoRaWANDIO0Pin": 26,
  "LoRaWANDIO1Pin": 33,
  "LoRaWANDIO2Pin": 32,
  "LoRaWANTransmitInterval": 600
}
```

## Getting LoRaWAN Credentials

### The Things Network (TTN) - Free Option

1. Create an account at [The Things Network](https://www.thethingsnetwork.org/)
2. Create an application
3. Register a new device with OTAA activation
4. Copy the DevEUI, AppEUI (JoinEUI), and AppKey from the device page
5. Use the appropriate frequency plan for your region

### Other Networks

- **Helium**: Similar process at [console.helium.com](https://console.helium.com)
- **ChirpStack**: Contact your network administrator for credentials
- **Private Gateway**: Configure your own LoRaWAN gateway with ChirpStack or TTN

## Hardware Requirements

### LoRaWAN Module Options

Common LoRaWAN modules compatible with this code:

- **RFM95W** (SX1276 chip) - EU868 / US915
- **RFM96W** (SX1276 chip) - 433MHz
- **TTGO LoRa32** - ESP32 with integrated SX1276
- **Heltec WiFi LoRa 32** - ESP32 with integrated SX1276

### Wiring Example (RFM95W to ESP32)

```
RFM95W Pin  →  ESP32 Pin
------------------------
VCC         →  3.3V
GND         →  GND
SCK         →  GPIO 5  (default SPI SCK)
MISO        →  GPIO 19 (default SPI MISO)
MOSI        →  GPIO 23 (default SPI MOSI)
NSS/CS      →  GPIO 18 (configurable)
RST         →  GPIO 14 (configurable)
DIO0        →  GPIO 26 (configurable)
DIO1        →  GPIO 33 (configurable)
DIO2        →  GPIO 32 (configurable)
```

**Note**: If using a module with integrated LoRa (like TTGO LoRa32), check the specific pinout for that board.

## Data Format

Sensor data is transmitted using **Cayenne LPP (Low Power Payload)** format, which provides:

- Efficient encoding (small payload size)
- Automatic decoding on most platforms
- Standard data types

### Supported Sensor Types

The following sensor data types are automatically encoded:

| Sensor Name Contains | Cayenne Type | Resolution | Bytes |
|---------------------|--------------|------------|-------|
| "Temp" or "temp" | Temperature (0x67) | 0.1°C | 4 |
| "Humi" or "humi" | Humidity (0x68) | 0.5% | 3 |
| "Pres" or "pres" | Pressure (0x73) | 0.1 hPa | 4 |
| Other | Analog Input (0x02) | 0.01 | 4 |

### Decoding on The Things Network

The payload decoder is built-in for Cayenne LPP. To enable it:

1. Go to your application in the TTN Console
2. Select "Payload Formatters"
3. Choose "Cayenne LPP" as the formatter type

## Transmission Schedule

- The device will join the network automatically on startup
- After successful join, sensor data is sent at the configured interval (`LoRaWANTransmitInterval`)
- Join retries happen automatically if the initial join fails
- Data transmission respects LoRaWAN duty cycle regulations

## Monitoring & Troubleshooting

### Serial Monitor Output

Monitor the device via serial console (115200 baud) to see:

```
Initializing LoRaWAN...
LoRaWAN Pin mapping: NSS=18, RST=14, DIO0=26, DIO1=33, DIO2=32
Using EU868 frequency plan
LoRaWAN initialization complete, joining network...
EV_JOINING
EV_JOINED
netid: 13
devaddr: 260B1234
Sending 12 bytes via LoRaWAN
EV_TXSTART
EV_TXCOMPLETE (includes waiting for RX windows)
```

### Common Issues

**Issue**: `EV_JOIN_FAILED`
- **Solution**: Check your DevEUI, AppEUI, and AppKey are correct
- Verify you're in range of a LoRaWAN gateway
- Check the frequency plan matches your region

**Issue**: `Invalid pin configuration`
- **Solution**: Ensure all required pins (NSS, RST, DIO0) are configured with valid GPIO numbers (≥ 0)

**Issue**: `OP_TXRXPEND, not sending`
- **Solution**: Previous transmission is still in progress, this is normal. The system will send on the next interval.

**Issue**: `No valid sensor data to send`
- **Solution**: Verify sensors are connected and configured properly

## Power Considerations

LoRaWAN transmissions consume significant power. Consider:

- **Transmission Interval**: Longer intervals save battery (recommend 10+ minutes for battery operation)
- **Spreading Factor**: The code uses SF7 by default (fast, shorter range, lower power)
- **Deep Sleep**: Compatible with ESP32 deep sleep between transmissions

## Compliance

- **Duty Cycle**: The LMIC library automatically enforces regional duty cycle limits (e.g., 1% in EU868)
- **Transmit Power**: Default is 14 dBm, adjustable in code if needed
- **Fair Access Policy**: TTN free tier limits to 30 seconds uplink airtime per day per device

## Integration with Existing Features

LoRaWAN works alongside existing features:

- **MQTT**: Can be enabled simultaneously for local network data
- **HTTP**: Works in parallel with LoRaWAN
- **WiFi**: Required for web configuration interface, but LoRaWAN operates independently after configuration
- **Offline Mode**: LoRaWAN can work even in offline mode (no WiFi needed after configuration)

## Advanced Configuration

### Changing Spreading Factor

In [lorawan_service.cpp](src/lorawan_service.cpp), find:

```cpp
LMIC_setDrTxpow(DR_SF7, 14);
```

Change `DR_SF7` to `DR_SF12` for maximum range (slower, higher power).

### Custom Payload Format

If you need a custom payload format instead of Cayenne LPP, modify the `sendSensorData()` function in [lorawan_service.cpp](src/lorawan_service.cpp).

### ABP Activation

The current implementation uses OTAA. For ABP (Activation By Personalization), you'll need to modify the init function to set DevAddr, NwkSKey, and AppSKey directly.

## Support

For issues or questions:
- Check serial monitor output for detailed error messages  
- Verify credentials and network coverage
- Consult LMIC library documentation: [MCCI LoRaWAN LMIC library](https://github.com/mcci-catena/arduino-lmic)
- Check your LoRaWAN network provider's documentation
