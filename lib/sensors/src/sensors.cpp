#include "sensors.h"
#include "domain/co2_calibration.h"
#include "domain/sht30_decode.h"
#include "domain/mhz19_reading.h"
#include <algorithm>
#ifdef ESP32
#include <esp_system.h>
#endif
#ifdef ESP8266
extern "C"
{
#include <user_interface.h>
}
#endif
// #include <M5Core2.h>
#include <Adafruit_Sensor.h>

#include "DHT.h"
#include <Wire.h>
#include <SPI.h>
#include <set>
// #include "Adafruit_SGP30.h"
// #include <WEMOS_SHT3X.h>
#include "configman.h"
#include "watersensor.h"
#include "windsensor.h"
#include <SoftwareSerial.h>
#include "one_wire.h"

// unfortunately some ESP32 (e.g. firebeetle esp32-e)

#if ENABLE_SCD40
#include <SensirionI2CScd4x.h>
#endif

#if USE_ALL_SENSORS
#include <MHZ19.h>
#include <Adafruit_BME280.h>
#include <Adafruit_BMP280.h>
#endif
#include <SparkFun_SCD30_Arduino_Library.h>

int waterSensorPin = -1;
// Read once at boot: a lower factor while running would make Home Assistant's
// total_increasing Rain drop, which it counts as a new cycle.
double rainMmPerClick = 0.0;
int windSensorPin = -1;
int analogSensorPin0 = -1;
int analogSensorPin1 = -1;
int rx = -1;
int tx = -1;

#if ENABLE_SCD40
SensirionI2CScd4x scd4x;
#endif

namespace sensor
{

    std::set<SensorType> m_SensorTypes;
    String m_Description = "";
    std::vector<String> m_SensorNames;

    // A reference, not a copy: a copy is made during static initialisation,
    // possibly before the core's Wire object is constructed, and then has a
    // zero buffer size (allocateWireBuffer fails, the touch controller is
    // never found). Sharing Wire is also what i2cBus() promises.
    TwoWire &MyWire = Wire;

    SCD30 airSensor;
    Co2Calibration co2Calibration;

    // The sensors report 0 and below as well, so 0 cannot mean "no reading".
    constexpr float kNoTemperatureBelow = -40.0F;

    void addSensorName(const char *name)
    {
        if (std::find(m_SensorNames.begin(), m_SensorNames.end(), name) == m_SensorNames.end())
        {
            m_SensorNames.push_back(name);
        }
    }

    bool isPowerOnBoot()
    {
#ifdef ESP32
        return esp_reset_reason() == ESP_RST_POWERON;
#else
        return ESP.getResetInfoPtr()->reason == REASON_DEFAULT_RST;
#endif
    }
#if USE_ALL_SENSORS
    MHZ19 myMHZ19;
    Adafruit_BME280 bme; // I2C
    Adafruit_BMP280 bmp = Adafruit_BMP280(&MyWire);
    Adafruit_Sensor *bmp_temp = bmp.getTemperatureSensor();
    Adafruit_Sensor *bmp_pressure = bmp.getPressureSensor();
    // SHT3X sht30(0x44);
#endif

    DHTSensor *dhtSensor;

    // Adafruit_SGP30 sgp;

    SoftwareSerial MySerial;

    TwoWire &i2cBus()
    {
        return MyWire;
    }

    bool sensorsInit(int serialRX, int serialTX, int oneWirePin)
    {
        Serial.println("Sensors init.");
        // The config in RAM, not a fresh read: readConfig() would replace it
        // with the file and write defaults over an unreadable one.
        const configman::Configuration &config = configman::getConfig();

        // Every search starts over, or a retry would append to the last one.
        m_SensorTypes.clear();
        m_SensorNames.clear();
        m_Description = "";
        if (config.DhtPin >= 0)
        {
            if (dhtSensor != nullptr)
            {
                delete dhtSensor;
            }
            dhtSensor = new DHTSensor(config.DhtPin);

            if (dhtSensor->init())
            {
                m_SensorTypes.insert(SensorType::dht22);
                m_Description = m_Description + "DHT22;";
                m_SensorNames.push_back("Temperature");
                m_SensorNames.push_back("Humidity");
            }
        }
        if (serialRX >= 0 && serialTX >= 0)
        {
            rx = serialRX;
            tx = serialTX;
            Serial.printf("Serial pins set to %d and %d\n", rx, tx);
        }
        else
        {
            Serial.println("No serial pins configured");
        }
        findAndInitSensors();
        if (config.RainfallSensorPin >= 0)
        {
            m_SensorTypes.insert(SensorType::watersensor);
            watersensor::start(config.RainfallSensorPin);
            rainMmPerClick = config.RainMmPerClick;
            m_Description = m_Description + "Rain;";
            m_SensorNames.push_back("WaterClicks");
            m_SensorNames.push_back("Rain");
        }
        if (config.WindSensorPin >= 0)
        {
            m_SensorTypes.insert(SensorType::windsensor);
            windsensor::start(config.WindSensorPin);
            m_Description = m_Description + "Wind;";
            m_SensorNames.push_back("WindClicks");
            m_SensorNames.push_back("WindSpeed");
            m_SensorNames.push_back("WindPeak");
        }

        if (oneWirePin > 0)
        {
            if (one_wire::init(oneWirePin))
            {
                m_SensorTypes.insert(SensorType::ds18b20);
                m_Description = m_Description + "Temperature;";
                m_SensorNames.push_back("Temperature0");
            }
        }

        if (config.AnalogSensorPin0 >= 0)
        {
            analogSensorPin0 = config.AnalogSensorPin0;
            pinMode(analogSensorPin0, INPUT);
            m_SensorTypes.insert(SensorType::analogSensor);
            m_Description = m_Description + "AnalogSensor;";
            m_SensorNames.push_back("Analog0");
        }
        if (config.AnalogSensorPin1 >= 0)
        {
            analogSensorPin1 = config.AnalogSensorPin1;
            pinMode(analogSensorPin1, INPUT);
            m_SensorTypes.insert(SensorType::analogSensor);
            if (config.AnalogSensorPin0 < 0)
            {
                m_Description = m_Description + "AnalogSensor;";
            }
            m_SensorNames.push_back("Analog1");
        }

        if (m_SensorTypes.empty())
        {
            // MyWire.begin(32, 33);
            Serial.println("Change Wire since nothing found.");
            return false;
        }
        return true;
    }

    void findAndInitSensors()
    {
        Serial.println("Find and init i2c sensors");
        byte count = 0;
        MyWire.begin(SDA, SCL);
        bool hasSCD40 = false;
#if ENABLE_SCD40
        hasSCD40 = initSCD40();
#endif
        if (!hasSCD40) // so far only this i2c device alone supported
        {
            for (byte i = 8; i < 120; i++)
            {
                MyWire.beginTransmission(i);
                if (MyWire.endTransmission() == 0)
                {
                    Serial.print("Found address: ");
                    Serial.print(i, DEC);
                    Serial.print(" (0x");
                    Serial.print(i, HEX);
                    Serial.println(")");
                    count++;
                    delay(100);
                    initI2CSensor(i);
                }
            }
        }

        Serial.println();

#if USE_ALL_SENSORS
        findAndInitMHZ19();
#endif
    }

#if USE_ALL_SENSORS
    void findAndInitMHZ19()
    {
        Serial.println("Find and init MHZ19 sensor");
        if (rx < 0 || tx < 0)
        {
            Serial.printf("rx and tx pins not configured %d, %d\n ", rx, tx);
            return;
        }
        MySerial.begin(9600, SWSERIAL_8N1, rx, tx);
        myMHZ19.begin(MySerial);
        myMHZ19.verify();
        delay(500);

        char version[5] = {};
        myMHZ19.getVersion(version);
        Serial.println(version);
        Serial.print("\nFirmware Version: ");
        String v = "";
        for (byte i = 0; i < 4; i++)
        {
            v += version[i];

            if (i == 1)
            {
                v += ".";
            }
        }
        Serial.println(v);
        if (v == "04.43" || v == "05.02") // Todo: Find generic way
        {
            Serial.println("Found sensor");
            m_SensorTypes.insert(SensorType::mhz19);
            m_Description = m_Description + "MHZ19(" + v + ");";
            m_SensorNames.push_back("CO2");
            myMHZ19.autoCalibration();
            return;
        }
    }
#endif

    std::map<String, SensorData> getValues()
    {
        if (m_SensorTypes.empty())
        {
            Serial.println("No Sensors detected?");
        }
        std::map<String, SensorData> res;

        if (m_SensorTypes.find(SensorType::dht22) != m_SensorTypes.end())
        {
            for (const auto &val : getDHT22())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
        if (m_SensorTypes.find(SensorType::scd30) != m_SensorTypes.end())
        {
            for (const auto &val : getSCD30())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
#if USE_ALL_SENSORS
        if (m_SensorTypes.find(SensorType::bme280) != m_SensorTypes.end())
        {
            for (const auto &val : getBME280())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
        if (m_SensorTypes.find(SensorType::bmp280) != m_SensorTypes.end())
        {
            for (const auto &val : getEnv())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
        if (m_SensorTypes.find(SensorType::sht30) != m_SensorTypes.end())
        {
            for (const auto &val : getSHT30())
            {
                if (val.isValid)
                {
                    // Next to a BMP280 (the ENV shield) its temperature stays
                    // the BMP280's, as it has always been.
                    res.emplace(val.name, val);
                }
            }
        }
        if (m_SensorTypes.find(SensorType::mhz19) != m_SensorTypes.end())
        {
            for (const auto &val : getMHZ19())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
#endif

        if (m_SensorTypes.find(SensorType::scd40) != m_SensorTypes.end())
        {
            for (const auto &val : getSCD40())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }

        if (m_SensorTypes.find(SensorType::watersensor) != m_SensorTypes.end())
        {
            for (const auto &val : getWaterValues())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
        if (m_SensorTypes.find(SensorType::windsensor) != m_SensorTypes.end())
        {
            for (const auto &val : getWindValues())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
        if (m_SensorTypes.find(SensorType::ds18b20) != m_SensorTypes.end())
        {
            for (const auto &val : getDS18B20Values())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
        if (m_SensorTypes.find(SensorType::analogSensor) != m_SensorTypes.end())
        {
            for (const auto &val : getAnalogValues())
            {
                if (val.isValid)
                {
                    res[val.name] = val;
                }
            }
        }
#if ENABLE_DUMMY_SENSOR
        // A synthetic CO2 reading, so the sensor strip, the /api/status
        // Sensors block and setCO2Color() can all be exercised on a device
        // with no sensors wired. Sweeps 450-1600 ppm over ten minutes, which
        // crosses every colour threshold the policy cares about.
        {
            const double phase = (millis() % 600000UL) / 600000.0;
            SensorData dummy;
            dummy.name = "CO2";
            dummy.value = 450.0 + 1150.0 * (phase < 0.5 ? phase * 2.0 : (1.0 - phase) * 2.0);
            dummy.unit = "ppm";
            dummy.isValid = true;
            res[dummy.name] = dummy;
        }
#endif

        return res;
    }

    std::array<SensorData, 3> getDHT22()
    {
        std::array<SensorData, 3> sensorData;
        sensorData.fill(SensorData());
        std::pair<float, float> values = dhtSensor->read();

        if (!isnan(values.first))
        {
            sensorData[0].isValid = true;
            sensorData[0].value = values.first;
            sensorData[0].unit = "*C";
            sensorData[0].name = "Temperature";
            Serial.print(sensorData[0].name);
            Serial.print(": ");
            Serial.print(sensorData[0].value);
            Serial.println(sensorData[0].unit);
        }
        else
        {
            Serial.print("DHT no valid result:");
            Serial.println(values.first);
        }
        if (!isnan(values.second))
        {
            sensorData[1].isValid = true;
            sensorData[1].value = values.second;
            sensorData[1].unit = "%";
            sensorData[1].name = "Humidity";

            Serial.print(sensorData[1].name);
            Serial.print(": ");
            Serial.print(sensorData[1].value);
            Serial.println(sensorData[1].unit);
        }
        return sensorData;
    }

#if USE_ALL_SENSORS
    // Raw BME280 registers, printed when a read fails: ctrl_hum (F2),
    // status (F3), ctrl_meas (F4, low 2 bits = mode: 0 sleep, 3 normal),
    // config (F5) and the data F7..FE (0x80000 = measurement skipped).
    static void printBME280Registers(uint8_t address)
    {
        Serial.printf("BME280 registers at 0x%02X:", address);
        MyWire.beginTransmission(address);
        MyWire.write(0xF2);
        if (MyWire.endTransmission(false) != 0 || MyWire.requestFrom(address, (uint8_t)13) != 13)
        {
            Serial.println(" read failed");
            return;
        }
        for (uint8_t reg = 0xF2; reg <= 0xFE; reg++)
        {
            Serial.printf(" %02X=%02X", reg, MyWire.read());
        }
        Serial.println();
    }

    std::array<SensorData, 3> getBME280()
    {
        std::array<SensorData, 3> sensorData;
        float temperature = bme.readTemperature();
        float pressure = bme.readPressure() / 100.0F; // Pa to mbar, like the BMP280
        float humidity = bme.readHumidity();

        if (isnan(temperature) || isnan(pressure) || isnan(humidity))
        {
            Serial.printf("Couldn't read value from BME280 (T=%.2f P=%.2f H=%.2f)\n",
                          temperature, pressure, humidity);
            printBME280Registers(0x76);
            return sensorData;
        }

        if (pressure < 100)
        {
            Serial.println("No BME Connection");
            return sensorData;
        }
        sensorData[0].isValid = true;
        sensorData[0].value = temperature;
        sensorData[0].unit = "*C";
        sensorData[0].name = "Temperature";

        sensorData[1].isValid = true;
        sensorData[1].value = pressure;
        sensorData[1].unit = "mbar";
        sensorData[1].name = "Pressure";

        sensorData[2].isValid = true;
        sensorData[2].value = humidity;
        sensorData[2].unit = "%";
        sensorData[2].name = "Humidity";

        return sensorData;
    }

    std::array<SensorData, 3> getEnv()
    {
        std::array<SensorData, 3> sensorData;
        sensorData.fill(SensorData());
        // Set up once in initI2CSensor(). Calling begin() here would take time
        // on every read and reset the sampling chosen there.
        MyWire.beginTransmission(0x76);
        if (MyWire.endTransmission() != 0)
        {
            Serial.println(F("BMP280 does not answer, check wiring"));
            return sensorData;
        }
        sensors_event_t temp_event, pressure_event;
        bmp_temp->getEvent(&temp_event);
        bmp_pressure->getEvent(&pressure_event);
        sensorData[0].isValid = true;
        sensorData[0].value = temp_event.temperature;
        sensorData[0].unit = "*C";
        sensorData[0].name = "Temperature";
        sensorData[1].isValid = true;
        sensorData[1].value = pressure_event.pressure;
        sensorData[1].unit = "mbar";
        sensorData[1].name = "Pressure";

        return sensorData;
    }

    std::array<SensorData, 2> getSHT30()
    {
        std::array<SensorData, 2> sensorData;
        sensorData.fill(SensorData());

        MyWire.beginTransmission(0x44);
        // Single shot, high repeatability, clock stretching.
        MyWire.write(0x2C);
        MyWire.write(0x06);
        if (MyWire.endTransmission() != 0)
        {
            return sensorData;
        }

        // A high-repeatability measurement takes at most 15 ms.
        delay(20);

        if (MyWire.requestFrom(0x44, 6) != 6)
        {
            Serial.println("SHT30: short read");
            return sensorData;
        }
        uint8_t data[6];
        for (uint8_t &value : data)
        {
            value = MyWire.read();
        }

        double temperature = 0.0;
        double humidity = 0.0;
        if (!sht30::decode(data, temperature, humidity))
        {
            Serial.println("SHT30: bad CRC");
            return sensorData;
        }
        sensorData[0].isValid = true;
        sensorData[0].value = temperature;
        sensorData[0].unit = "*C";
        sensorData[0].name = "Temperature";
        sensorData[1].isValid = true;
        sensorData[1].value = humidity;
        sensorData[1].unit = "%";
        sensorData[1].name = "Humidity";
        return sensorData;
    }

    std::array<SensorData, 3> getMHZ19()
    {
        std::array<SensorData, 3> sensorData;
        sensorData.fill(SensorData());
        int CO2 = myMHZ19.getCO2();
        const bool readOk = myMHZ19.errorCode == RESULT_OK;

        Serial.printf("CO2 (ppm): %d%s\n", CO2, readOk ? "" : " (read failed)");

        if (mhz19::isMeasurement(readOk, CO2))
        {
            sensorData[0].isValid = true;
            sensorData[0].value = CO2;
            sensorData[0].unit = "ppm";
            sensorData[0].name = "CO2";
        }

        return sensorData;
    }
#endif

    std::array<SensorData, 3> getSCD40()
    {
        std::array<SensorData, 3> sensorData;
        Serial.print("Fetch SCD40 ");
#if ENABLE_SCD40
        uint16_t error;
        char errorMessage[256];
        uint16_t co2 = 0;
        float temperature = 0.0f;
        float humidity = 0.0f;
        bool isDataReady = false;
        error = scd4x.getDataReadyFlag(isDataReady);
        if (error)
        {
            Serial.print("Error trying to execute getDataReadyFlag(): ");
            errorToString(error, errorMessage, 256);
            Serial.println(errorMessage);
            return sensorData;
        }
        if (!isDataReady)
        {
            return sensorData;
        }
        error = scd4x.readMeasurement(co2, temperature, humidity);
        if (error)
        {
            Serial.print("Error trying to execute readMeasurement(): ");
            errorToString(error, errorMessage, 256);
            Serial.println(errorMessage);
            return sensorData;
        }
        else if (co2 == 0)
        {
            Serial.println("Invalid sample detected, skipping.");
            return sensorData;
        }
        if (co2 > 0)
        {
            sensorData[0].isValid = true;
            sensorData[0].value = co2;
            sensorData[0].unit = "ppm";
            sensorData[0].name = "CO2";
        }
        if (temperature > kNoTemperatureBelow)
        {
            sensorData[1].isValid = true;
            sensorData[1].value = temperature;
            sensorData[1].unit = "*C";
            sensorData[1].name = "Temperature";
        }
        if (humidity > 0)
        {
            sensorData[2].isValid = true;
            sensorData[2].value = humidity;
            sensorData[2].unit = "%";
            sensorData[2].name = "Humidity";
        }
        Serial.printf("CO2: %d\n", co2);
#endif
        return sensorData;
    }

    std::array<SensorData, 3> getSCD30()
    {
        std::array<SensorData, 3> sensorData;
        if (!airSensor.dataAvailable())
        {
            Serial.println("SCD30: Data not available.");
            return sensorData;
        }
        sensorData.fill(SensorData());
        float CO2 = airSensor.getCO2();
        float temperature = airSensor.getTemperature();
        float humidity = airSensor.getHumidity();

        Serial.print("CO2 (ppm): ");
        Serial.println(CO2);
        Serial.print("Temperature (°C): ");
        Serial.println(temperature);
        Serial.print("Humidity (%): ");
        Serial.println(humidity);

        if (CO2 > 0)
        {
            sensorData[0].isValid = true;
            sensorData[0].value = CO2;
            sensorData[0].unit = "ppm";
            sensorData[0].name = "CO2";
            if (CO2 < 400)
            {
                sensorData[0].value = 400;
            }
        }
        if (temperature > kNoTemperatureBelow)
        {
            sensorData[1].isValid = true;
            sensorData[1].value = temperature;
            sensorData[1].unit = "*C";
            sensorData[1].name = "Temperature";
        }
        if (humidity > 0)
        {
            sensorData[2].isValid = true;
            sensorData[2].value = humidity;
            sensorData[2].unit = "%";
            sensorData[2].name = "Humidity";
        }

        return sensorData;
    }

    std::array<SensorData, 3> getWaterValues()
    {
        std::array<SensorData, 3> sensorData;
        sensorData.fill(SensorData());

        float clicks = watersensor::getClicks();
        Serial.print("Clicks: ");
        Serial.println(clicks);
        sensorData[0].isValid = true;
        sensorData[0].value = clicks;
        sensorData[0].unit = "1";
        sensorData[0].name = "WaterClicks";

        // Running total in mm since boot, for Home Assistant's
        // total_increasing sensor; the server keeps summing WaterClicks.
        sensorData[1].isValid = true;
        sensorData[1].value = watersensor::getTotalClicks() * rainMmPerClick;
        sensorData[1].unit = "mm";
        sensorData[1].name = "Rain";

        return sensorData;
    }

    std::array<SensorData, 3> getWindValues()
    {
        std::array<SensorData, 3> sensorData;
        sensorData.fill(SensorData());

        float clicks = windsensor::getClicks();
        Serial.print("Clicks: ");
        Serial.println(clicks);
        sensorData[0].isValid = true;
        sensorData[0].value = clicks;
        sensorData[0].unit = "1";
        sensorData[0].name = "WindClicks";

        std::pair<double, double> speed = windsensor::getSpeed();
        Serial.print("Speed: ");
        Serial.println(speed.first, 9);
        sensorData[1].isValid = true;
        sensorData[1].value = speed.first;
        sensorData[1].unit = "m/s";
        sensorData[1].name = "WindSpeed";

        double peak = speed.second;
        Serial.print("Peak: ");
        Serial.println(peak, 9);
        sensorData[2].isValid = true;
        sensorData[2].value = peak;
        sensorData[2].unit = "m/s";
        sensorData[2].name = "WindPeak";

        return sensorData;
    }

    std::array<SensorData, 3> getDS18B20Values()
    {
        std::array<SensorData, 3> sensorData;
        sensorData.fill(SensorData());

        auto temps = one_wire::getTemperatures();
        int counter = 0;
        for (auto temp : temps)
        {
            if (counter > 2)
            {
                Serial.printf("Only 3 allowed");
                break;
            }
            Serial.print("Temperature: ");
            Serial.println(temp);
            // A disconnected probe reads -127; the sensor's range starts at -55.
            sensorData[counter].isValid = temp >= -55.0F;
            sensorData[counter].value = temp;
            sensorData[counter].unit = "*C";
            sensorData[counter].name = "Temperature" + String(counter);
            counter++;
        }
        return sensorData;
    }

    std::array<SensorData, 3> getAnalogValues()
    {
        std::array<SensorData, 3> sensorData;
        sensorData.fill(SensorData());
        constexpr int analogSampleCount = 3;

        const auto readAveragedAnalog = [](int pin)
        {
            long total = 0;
            for (int sampleIndex = 0; sampleIndex < analogSampleCount; sampleIndex++)
            {
                total += analogRead(pin);
            }
            return static_cast<int>(total / analogSampleCount);
        };

        if (analogSensorPin0 < 0 && analogSensorPin1 < 0)
        {
            return sensorData;
        }

        if (analogSensorPin0 >= 0)
        {
            int value = readAveragedAnalog(analogSensorPin0);
            Serial.print("Analog0: ");
            Serial.println(value);

            sensorData[0].isValid = true;
            sensorData[0].value = value;
            sensorData[0].unit = "1";
            sensorData[0].name = "Analog0";
        }

        if (analogSensorPin1 >= 0)
        {
            int value = readAveragedAnalog(analogSensorPin1);
            Serial.print("Analog1: ");
            Serial.println(value);

            sensorData[1].isValid = true;
            sensorData[1].value = value;
            sensorData[1].unit = "1";
            sensorData[1].name = "Analog1";
        }

        return sensorData;
    }

    void initI2CSensor(uint8_t address)
    {
        Serial.print("Init Sensor: ");
        Serial.println(address);
        delay(1.0);
        if (address == 0x76)
        {
#if USE_ALL_SENSORS
            unsigned status;
            status = bme.begin(address, &MyWire);
            if (!status)
            {
                Serial.print("SensorID was: 0x");
                Serial.println(bme.sensorID(), 16);

                if (!bmp.begin(0x76))
                {
                    Serial.println(F("Could not find a valid BMP280 sensor, check wiring or "
                                     "try a different address!"));
                    return;
                }
                bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,     /* Operating Mode. */
                                Adafruit_BMP280::SAMPLING_X2,     /* Temp. oversampling */
                                Adafruit_BMP280::SAMPLING_X16,    /* Pressure oversampling */
                                Adafruit_BMP280::FILTER_X16,      /* Filtering. */
                                Adafruit_BMP280::STANDBY_MS_500); /* Standby time. */
                bmp_temp->printSensorDetails();
                m_SensorTypes.insert(SensorType::bmp280);
                m_Description = m_Description + "BMP280;";
                addSensorName("Temperature");
                addSensorName("Pressure");
            }
            else
            {
                m_SensorTypes.insert(SensorType::bme280);
                m_Description = m_Description + "BME280;";
                m_SensorNames.push_back("Temperature");
                m_SensorNames.push_back("Humidity");
                m_SensorNames.push_back("Pressure");
            }
        }
        else if (address == 0x44)
        {
            Serial.println("Sensor SHT30.");
            m_SensorTypes.insert(SensorType::sht30);
            m_Description = m_Description + "SHT30;";
            addSensorName("Temperature");
            addSensorName("Humidity");

#endif
        }
        else if (address == 0x61)
        {
            Serial.println("Sensor SCD30.");
            initSCD30();
        }
    }

    void calibrateSCD30(int referencePpm)
    {
        const bool accepted = airSensor.setForcedRecalibrationFactor(referencePpm);
        Serial.printf("SCD30: calibration to %d ppm %s\n", referencePpm, accepted ? "done" : "failed");
    }

    void serviceCo2Calibration()
    {
        if (!co2Calibration.isFound() || !co2Calibration.isSettled(millis()))
        {
            return;
        }
        setCo2CalibrationState(Co2CalibrationState::ready);
        if (co2Calibration.replugDue(millis()) && airSensor.dataAvailable())
        {
            const double co2 = airSensor.getCO2();
            if (co2Calibration.replugReading(co2) == Co2Calibration::Decision::calibrate)
            {
                Serial.printf("SCD30: replugged, reads %.0f ppm\n", co2);
                calibrateSCD30(Co2Calibration::kFreshAirPpm);
            }
            else
            {
                Serial.printf("SCD30: replugged, but %.0f ppm is not fresh air: not calibrating\n", co2);
            }
        }
        const int requested = takeRequestedCo2Ppm();
        if (requested != 0)
        {
            calibrateSCD30(requested);
        }
    }

    void initSCD30()
    {
        if (airSensor.begin(MyWire, false) && airSensor.isConnected())
        {
            Serial.println("Found SCD30 (CO2)");

            m_SensorTypes.insert(SensorType::scd30);
            m_Description = m_Description + "SCD30;";
            m_SensorNames.push_back("CO2");
            m_SensorNames.push_back("Temperature");
            m_SensorNames.push_back("Humidity");
            const bool poweredOn = isPowerOnBoot();
            co2Calibration.sensorFound(poweredOn, millis());
            setCo2CalibrationState(Co2CalibrationState::settling);
            if (poweredOn)
            {
                Serial.printf("SCD30: powered on, calibrating to %d ppm in %lu s if the air is fresh\n",
                              Co2Calibration::kFreshAirPpm,
                              static_cast<unsigned long>(Co2Calibration::kSettleMs / 1000));
            }
            return;
        }
        Serial.println("SCD sensor not detected.");
        uint16_t fwVer;
        airSensor.getFirmwareVersion(&fwVer);
        Serial.println(fwVer, HEX);

        delay(300);
    }

    const String &getDescription()
    {
        Serial.println(m_Description);
        return m_Description;
    }

    std::vector<String> getSensorNames()
    {
        return m_SensorNames;
    }
#if ENABLE_SCD40
    bool initSCD40()
    {

        uint16_t error;
        char errorMessage[256];

        scd4x.begin(MyWire);

        // stop potentially previously started measurement
        error = scd4x.stopPeriodicMeasurement();
        if (error)
        {
            Serial.print("Error trying to execute stopPeriodicMeasurement(): ");
            errorToString(error, errorMessage, 256);
            Serial.println(errorMessage);
            return false;
        }

        uint16_t serial0;
        uint16_t serial1;
        uint16_t serial2;
        error = scd4x.getSerialNumber(serial0, serial1, serial2);
        if (error)
        {
            Serial.print("Error trying to execute getSerialNumber(): ");
            errorToString(error, errorMessage, 256);
            Serial.println(errorMessage);
            return false;
        }
        scd40printSerialNumber(serial0, serial1, serial2);

        Serial.println("Found SCD40 (CO2)");

        error = scd4x.startPeriodicMeasurement();
        if (error)
        {
            Serial.print("Error trying to execute startPeriodicMeasurement(): ");
            errorToString(error, errorMessage, 256);
            Serial.println(errorMessage);
            return false;
        }

        m_SensorTypes.insert(SensorType::scd40);
        m_Description = m_Description + "SCD40;";
        m_SensorNames.push_back("CO2");
        m_SensorNames.push_back("Temperature");
        m_SensorNames.push_back("Humidity");
        return true;
    }

    void scd40printUint16Hex(uint16_t value)
    {
        Serial.print(value < 4096 ? "0" : "");
        Serial.print(value < 256 ? "0" : "");
        Serial.print(value < 16 ? "0" : "");
        Serial.print(value, HEX);
    }

    void scd40printSerialNumber(uint16_t serial0, uint16_t serial1, uint16_t serial2)
    {
        Serial.print("Serial: 0x");
        scd40printUint16Hex(serial0);
        scd40printUint16Hex(serial1);
        scd40printUint16Hex(serial2);
        Serial.println();
    }
#endif

}; // namespace sensor