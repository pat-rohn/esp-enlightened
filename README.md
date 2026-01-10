# ESP32 / ESP8266 Project for using sensors and LED-Strips (WS28xx)
Small platform.io project reading out multiple sensors or controlling LED's using WS28xx.
Sensor data can be sent using http-request, MQTT, or **LoRaWAN**. A simple backend written in Go exists:
[go-iotserver](https://github.com/pat-rohn/go-iotedge)

## Features

- **Multiple Sensor Support**: DHT22, BME280, SCD30, SCD40, DS18B20, water sensors, wind sensors, and more
- **LED Control**: WS28xx LED strips with multiple modes and MQTT integration
- **Data Transmission**:
  - HTTP to custom backend
  - MQTT for real-time control and monitoring
  - **LoRaWAN for long-range, low-power IoT connectivity** ✨ NEW
- **Web Configuration**: Easy setup via web interface
- **Deep Sleep**: Power-saving mode for battery operation


## Get Started
This project is using Platform IO. To build project, first run commands described in lib/README.md to get dependencies

## Configure Device
- Access point will be created and device will have IP 192.168.4.1
- Connect to http://192.168.4.1 and change configuration to your needs (JSON)
- To stay connected (on Android) configure static IP (e.g. 192.168.4.5/16 - 255.255.0.0) and use DNS1 0.0.0.0
- Device will reboot

## LoRaWAN Configuration

**NEW**: Send sensor data via LoRaWAN (Long Range Wide Area Network)!

For detailed LoRaWAN setup instructions, see [LORAWAN_CONFIG.md](LORAWAN_CONFIG.md).

### Quick Start

1. Obtain LoRaWAN credentials from The Things Network or your network provider
2. Configure these parameters in your device:
   - `UseLoRaWAN`: `true`
   - `LoRaWANDevEUI`, `LoRaWANAppEUI`, `LoRaWANAppKey`
   - Pin configuration for your LoRa module (NSS, RST, DIO0, DIO1, DIO2)
   - `LoRaWANFrequencyPlan`: "EU868", "US915", or "AU915"
3. Device will automatically join the network and transmit sensor data

Data is encoded using Cayenne LPP format for easy integration with most LoRaWAN platforms.

## Example Wemos with DHT22
![alt text](https://raw.githubusercontent.com/pat-rohn/wemos-d1-lite/main/wemosd1dht22.png)

- 
