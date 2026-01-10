# LoRaWAN Quick Reference

## Minimum Required Configuration

To enable LoRaWAN, add these fields to your device configuration:

```json
{
  "UseLoRaWAN": true,
  "LoRaWANDevEUI": "YOUR_DEVICE_EUI_16_HEX_CHARS",
  "LoRaWANAppEUI": "YOUR_APP_EUI_16_HEX_CHARS",
  "LoRaWANAppKey": "YOUR_APP_KEY_32_HEX_CHARS",
  "LoRaWANFrequencyPlan": "EU868",
  "LoRaWANNSSPin": 18,
  "LoRaWANRSTPin": 14,
  "LoRaWANDIO0Pin": 26,
  "LoRaWANDIO1Pin": 33,
  "LoRaWANDIO2Pin": -1,
  "LoRaWANTransmitInterval": 600
}
```

## Pin Mapping Examples

### TTGO LoRa32 V2.1
```json
"LoRaWANNSSPin": 18,
"LoRaWANRSTPin": 23,
"LoRaWANDIO0Pin": 26,
"LoRaWANDIO1Pin": 33,
"LoRaWANDIO2Pin": 32
```

### Heltec WiFi LoRa 32 (V2)
```json
"LoRaWANNSSPin": 18,
"LoRaWANRSTPin": 14,
"LoRaWANDIO0Pin": 26,
"LoRaWANDIO1Pin": 35,
"LoRaWANDIO2Pin": 34
```

### Custom RFM95W Module
```json
"LoRaWANNSSPin": 18,
"LoRaWANRSTPin": 14,
"LoRaWANDIO0Pin": 26,
"LoRaWANDIO1Pin": 33,
"LoRaWANDIO2Pin": -1
```

## Frequency Plans by Region

| Region | Frequency Plan | Notes |
|--------|----------------|-------|
| Europe | `EU868` | 863-870 MHz |
| North America | `US915` | 902-928 MHz |
| Australia | `AU915` | 915-928 MHz |
| Asia (varies) | `AS923` | Not yet implemented |

## Transmission Intervals

Recommended intervals based on use case:

| Use Case | Interval (seconds) | Notes |
|----------|-------------------|-------|
| Battery powered | 1800-3600 | Every 30-60 minutes |
| Mains powered, low priority | 600-900 | Every 10-15 minutes |
| Mains powered, moderate | 300-600 | Every 5-10 minutes |
| Testing only | 60-120 | Avoid for production |

**Important**: Shorter intervals drain battery faster and may violate duty cycle limits.

## Troubleshooting Checklist

- [ ] DevEUI, AppEUI, AppKey are correct (no spaces, correct length)
- [ ] Credentials are in hexadecimal format
- [ ] Frequency plan matches your region
- [ ] All required pins (NSS, RST, DIO0) have valid GPIO numbers
- [ ] LoRaWAN gateway is within range (~2-10 km urban, up to 15 km rural)
- [ ] Device is registered in your LoRaWAN network
- [ ] Antenna is connected to the LoRa module
- [ ] Power supply provides stable 3.3V

## Serial Monitor Status Messages

### Success
```
Initializing LoRaWAN...
LoRaWAN initialization complete, joining network...
EV_JOINING
EV_JOINED
Sending 12 bytes via LoRaWAN
EV_TXCOMPLETE
```

### Failure Examples
```
EV_JOIN_FAILED          → Check credentials
Invalid pin configuration → Check GPIO pin numbers
Missing credentials     → Fill in DevEUI/AppEUI/AppKey
```

## Getting Credentials - The Things Network (Free)

1. Visit: https://console.thethingsnetwork.org/
2. Create application
3. Register device (OTAA)
4. Copy credentials:
   - DevEUI from device overview
   - AppEUI/JoinEUI from device overview  
   - AppKey from device overview (click eye icon to reveal)

## Payload Decoder (TTN Console)

In The Things Network Console:
1. Go to Application → Payload Formatters
2. Select "Cayenne LPP"
3. Data will be automatically decoded

## Data Format Reference

Your sensor values are sent as:

| Sensor Type | Cayenne Type | Unit | Example Value |
|-------------|--------------|------|---------------|
| Temperature | temperature_1 | °C | 23.5 |
| Humidity | relative_humidity_2 | % | 65.0 |
| Pressure | barometric_pressure_3 | hPa | 1013.2 |
| Other | analog_input_4 | varies | 42.0 |

Numbers (1, 2, 3) are channel identifiers auto-assigned to each sensor.

## See Also

- Full documentation: [LORAWAN_CONFIG.md](LORAWAN_CONFIG.md)
- Configuration example: [config.example.json](config.example.json)
- LMIC library: https://github.com/mcci-catena/arduino-lmic
