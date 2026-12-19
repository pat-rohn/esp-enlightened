#include <Arduino.h>
#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <time.h>
#include <utility>
#include "build_features.h"
#include "logging.h"
#include "chip_info.h"
#include "reset_history.h"
#include "version.h"

bool ledState = false;


#ifdef ESP8266
#include <ESP8266WiFi.h>

// The built-in LED is active low on the D1 mini.
constexpr uint8_t kLEDON = 0x0;
constexpr uint8_t kLEDOFF = 0x1;

#endif /* ESP8266 */

#ifdef ESP32
#include "WiFi.h"

constexpr uint8_t kLEDON = 0x1;
constexpr uint8_t kLEDOFF = 0x0;

#endif /* ESP32 */

#include "ts_http.h"
#include "ts_mqtt.h"
#include "wifi_link.h"
#include "domain/retry_backoff.h"
#include "mqtt_session.h"

#include "configman.h"

#include "sensors.h"
#include "ledstrip.h"
#include "sensor_color_policy.h"
#include "webpage.h"
#if HAS_LAMP
#include "button_inputs.h"
#include "handle_buttons.h"
#include "leds_service.h"
#include "mqtt_events.h"
#include "ha_bridge.h"
#include "sunrise_alarm.h"
#include "wake_light_service.h"
#endif
#if HAS_OTA
#include "ota_update.h"
#endif
#include "serial_console.h"
#if ENABLE_DISPLAY
#include "display_service.h"
#endif

namespace
{
  // Arduino's ESP32 toolchain still defaults to C++11, which predates
  // std::make_unique.
  template <typename T, typename... Args>
  std::unique_ptr<T> make_unique(Args &&...args)
  {
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
  }
}

std::unique_ptr<CTimeHelper> timeHelper = make_unique<CTimeHelper>();

std::unique_ptr<timeseries::CTimeseries> timeSeries;
std::unique_ptr<LedStrip> ledStrip;
#if HAS_LAMP
std::unique_ptr<CLEDService> ledService;
#endif
std::unique_ptr<webpage::CWebPage> webPage;
#if HAS_LAMP
std::unique_ptr<sunrise::CSunriseAlarm> sunriseAlarm;
std::unique_ptr<CWakeLight> wakeLight;
#endif
std::unique_ptr<logging::CLogger> logger;
#if ENABLE_DISPLAY
std::unique_ptr<display::CDisplayService> displayService;
#endif

struct RuntimeCommands
{
  std::atomic<bool> restartTriggered{false};
  std::atomic<bool> buttonPressed1{false};
  std::atomic<bool> buttonPressed2{false};
};

RuntimeCommands runtimeCommands;

std::unique_ptr<uplink::CMqttSession> mqtt;
// The MQTT uplink, when it is the one in use: Home Assistant discovery of the
// measurements and health.
ts_mqtt::CTimeseriesMQTT *mqttSeries = nullptr;
#if HAS_LAMP
std::unique_ptr<CHaBridge> haBridge;
#endif
// Home Assistant sent its birth message: announce again from loop().
bool haOnlineAgain = false;

bool hasSensors = false;
// A failed sensor search blocks for seconds (the SCD4x probe), so retries
// are spaced out, and the server hears about it once, not every time.
timing::RetryBackoff sensorRetry(10000, 300000);
bool noSensorsReported = false;

wifi_link::CWifiLink wifiLink;

unsigned long lastUpdate = millis();
int valueCounter = 0;
String bootID;
unsigned long lastHealthReport = 0;
constexpr unsigned long healthReportIntervalMs = 60000;
// Set once go-iotedge accepted /init-device; retried with the health report.
bool deviceRegistered = false;
bool networkServicesStarted = false;

void reportDeviceHealth()
{
  // No uplink in offline mode, so this covers it too.
  if (timeSeries == nullptr)
  {
    return;
  }
  timeseries::DeviceHealth health;
  health.Device = configman::getConfig().SensorID;
  health.BootID = bootID;
  health.FirmwareVersion = getFirmwareVersion();
  health.UptimeSeconds = millis() / 1000;
  health.FreeHeapBytes = ESP.getFreeHeap();
  health.WiFiRSSI = wifiLink.status().rssi;
  health.TimeSynced = timeHelper->isTimeSet();
  health.SensorAgeSeconds = sensor::getCachedValuesAgeSeconds();
  if (!timeSeries->reportHealth(health))
  {
    Serial.println("Health report failed");
  }
}

// "EnlightenedDevice-" and the last three bytes of the chip's MAC address, so
// every new device gets a name (and access point) of its own.
String generatedSensorID()
{
#ifdef ESP32
  const uint64_t mac = ESP.getEfuseMac(); // byte 0 of the MAC is the lowest byte
  const uint32_t suffix = ((mac >> 24) & 0xff) << 16 | ((mac >> 32) & 0xff) << 8 | ((mac >> 40) & 0xff);
#else
  const uint32_t suffix = ESP.getChipId(); // the last three MAC bytes
#endif
  char id[32];
  snprintf(id, sizeof(id), "%s-%06lX", configuration::kDefaultSensorID,
           static_cast<unsigned long>(suffix & 0xffffff));
  return String(id);
}

// The device's own access point is named after the device, not after the
// home WiFi it joins as a station.
String accessPointName()
{
  const String &id = configman::getConfig().SensorID;
  return id.isEmpty() ? generatedSensorID() : id;
}

// Station connect with the LED blinking while it waits. A device with a
// button keeps its LED as the button light.
bool connectWifi()
{
  const auto &config = configman::getConfig();
  const bool connected = wifiLink.connect(
      config.WiFiName, config.WiFiPassword, config.SensorID, config.DeepSleepTime > 0,
      []()
      {
        digitalWrite(LED_BUILTIN, ledState ? kLEDON : kLEDOFF);
        ledState = !ledState;
      });
  logger->m_IsOnline = connected;
  if (connected && config.Button1 < 0)
  {
    digitalWrite(LED_BUILTIN, kLEDOFF);
  }
  return connected;
}

// One sensor search. `report` sends the first failure to the server; setup
// passes false because the device is usually not online yet.
void findSensors(bool report)
{
  hasSensors = sensor::sensorsInit(
      configman::getConfig().SerialRX, configman::getConfig().SerialTX,
      configman::getConfig().OneWirePin);
  if (hasSensors)
  {
    sensorRetry.succeed();
    if (noSensorsReported)
    {
      noSensorsReported = false;
      logger->logMessage("Sensors found: " + sensor::getDescription(), logging::Level::Info);
      // Register again so the server learns the sensor names.
      deviceRegistered = false;
    }
    return;
  }
  sensorRetry.fail(millis());
  if (report && !noSensorsReported && logger != nullptr)
  {
    noSensorsReported = true;
    logger->logMessage("No sensors found, retrying in the background", logging::Level::Warning);
  }
  Serial.printf("No sensors found, next search in %lu s\n",
                static_cast<unsigned long>(sensorRetry.delayMs() / 1000));
}

// "ESP32;fw:...;ip:...[;sensors]" for /init-device and the setup log line.
String deviceDescription()
{
  String desc = "";
#ifdef ESP8266
  desc += "ESP8266;";
#endif
#ifdef ESP32
  desc += "ESP32;";
#endif
  desc += "fw:" + getFirmwareVersion();
  desc += ";ip:" + wifiLink.ip().toString();
  if (hasSensors)
  {
    desc += ";" + sensor::getDescription();
  }
  return desc;
}

// Tells go-iotedge about the device. Needs WiFi; a failure is retried with
// the next health report.
void registerDevice()
{
  if (!configman::getConfig().IsConfigured || timeSeries == nullptr || !wifiLink.connected())
  {
    return;
  }
  Serial.println("Device Information:");
  timeseries::DeviceDesc deviceDesc(configman::getConfig().SensorID, deviceDescription());
  if (hasSensors)
  {
    deviceDesc.Sensors = sensor::getSensorNames();
  }
  deviceRegistered = timeSeries->initDevice(deviceDesc);
}

// Registers the device if that has not worked yet, then reports health.
// Runs every healthReportIntervalMs and whenever WiFi comes up.
void healthTick()
{
  if (!deviceRegistered)
  {
    registerDevice();
  }
  reportDeviceHealth();
  lastHealthReport = millis();
}

// What needs the network: OTA, device registration, the first health
// report. Runs when WiFi comes up, at boot or later.
void startNetworkServices()
{
  if (!networkServicesStarted)
  {
    networkServicesStarted = true;
#if HAS_OTA
    ota_update::begin(configman::getConfig());
#endif
  }
#if ENABLE_DISPLAY
  if (displayService != nullptr)
  {
    displayService->setStatusText(wifiLink.ip().toString());
  }
#endif
  healthTick();
}

void startLedControl()
{
  if (configman::getConfig().NumberOfLEDs <= 0)
  {
    return;
  }
  Serial.println("startLedControl");
#if HAS_LAMP
  ledStrip->beginPixels(!configman::getConfig().AlarmSettings.IsActivated);
  if (configman::getConfig().AlarmSettings.IsActivated)
  {
    Serial.println("Is Alarm Clock");
  }
#else
  ledStrip->beginPixels(true);
#endif
}

// The device page in Home Assistant: board, chip, firmware, "Visit" link.
ha::DeviceInfo haDeviceInfo()
{
  ha::DeviceInfo info;
  info.id = configman::getConfig().SensorID;
  info.swVersion = getFirmwareVersion();
#ifdef ARDUINO_BOARD
  info.model = ARDUINO_BOARD;
#endif
#ifdef ESP32
  info.hwVersion = String(ESP.getChipModel()) + " rev" + String(ESP.getChipRevision());
#else
  info.hwVersion = "ESP8266";
#endif
  if (wifiLink.connected())
  {
    info.ip = wifiLink.ip().toString();
  }
  info.mac = WiFi.macAddress();
  return info;
}

// After a new MQTT connection and when Home Assistant comes back online:
// everything HA needs, again (F3).
void announceToHomeAssistant()
{
  const ha::DeviceInfo info = haDeviceInfo();
  if (mqttSeries != nullptr)
  {
    mqttSeries->setDeviceInfo(info);
    mqttSeries->rediscover();
  }
#if HAS_LAMP
  if (haBridge != nullptr)
  {
    haBridge->setDeviceInfo(info);
    haBridge->announce();
  }
  if (configman::getConfig().NumberOfLEDs > 0)
  {
    mqtt_events::publishStrip(ledStrip.get());
  }
#endif
}

// How long a reading stays valid in Home Assistant: three intervals, the
// sleep included on a deep-sleep node (F4).
int haExpireAfterSeconds()
{
  const auto &config = configman::getConfig();
  int interval = config.MeasureInterval;
  if (config.DeepSleepTime > 0)
  {
    interval += config.DeepSleepTime;
  }
  return std::max(60, 3 * interval);
}

void configureDevice()
{
  // Runs once, from setup(); everything below is still empty.
  Serial.println("configureDevice");
  {
    const auto &config = configman::getConfig();
    uplink::CMqttSession::Settings settings;
    settings.enabled = config.UseMQTT;
    settings.serverAddress = config.ServerAddress;
    settings.port = config.MQTTPort;
    settings.deviceID = config.SensorID;
    settings.ingestToken = config.IngestToken;
    mqtt = make_unique<uplink::CMqttSession>(settings, logger.get());
  }

  if (!configman::getConfig().IsOfflineMode)
  {
    // Connects in the loop: a slow broker or name lookup must not hold up the
    // first reading and the web server.
#if HAS_LAMP
    mqtt_events::setup(mqtt->client(), configman::getConfig().MQTTTopic);
    mqtt->router().add(configman::getConfig().MQTTTopic + "json/set",
                       [](const String &, const String &payload)
                       { mqtt_events::onCommand(payload); });
#endif
    const auto &config = configman::getConfig();
    if (config.UseMQTT)
    {
      auto series = make_unique<ts_mqtt::CTimeseriesMQTT>(config.MQTTTopic, config.ServerAddress, timeHelper.get(),
                                                          mqtt->client(), config.SensorID);
      series->setExpireAfter(haExpireAfterSeconds());
      mqttSeries = series.get();
      timeSeries = std::move(series);
      // Home Assistant's birth message: it lost the retained discovery.
      // Only a flag: loop() does the work, outside the MQTT poll.
      mqtt->router().add("homeassistant/status", [](const String &, const String &payload)
                         {
                           if (payload == "online")
                           {
                             haOnlineAgain = true;
                           } });
    }
    else
    {
      timeSeries = make_unique<ts_http::CTimeseriesHttp>(config.ServerAddress, timeHelper.get());
    }
    timeSeries->setIngestToken(config.IngestToken);
  }

  ledStrip = make_unique<LedStrip>(configman::getConfig().LEDPin, configman::getConfig().NumberOfLEDs);
#if HAS_LAMP
  ledService = make_unique<CLEDService>(ledStrip.get());
  // always created so alarm settings can be activated at runtime via config save
  sunriseAlarm = make_unique<sunrise::CSunriseAlarm>(ledStrip.get(), timeHelper.get());
  sunriseAlarm->applySettings(configman::getConfig().AlarmSettings);
  wakeLight = make_unique<CWakeLight>(ledStrip.get(), timeHelper.get());
  wakeLight->applySettings(configman::getConfig().WakeLight);
  if (configman::getConfig().AlarmSettings.IsActivated)
  {
    Serial.println("Sunrise Activated");
  }
#if ENABLE_DISPLAY
  if (configman::getConfig().Display.Type != configuration::DisplayNone)
  {
    displayService = make_unique<display::CDisplayService>(
        timeHelper.get(),
        []() {
          display::SunriseState state;
          if (sunriseAlarm != nullptr)
          {
            state.running = sunriseAlarm->isRunning();
            state.progress = sunriseAlarm->progress();
          }
          return state;
        },
        []() { handleButton1(sunriseAlarm.get(), ledStrip.get()); });
    if (!displayService->begin(configman::getConfig().Display, sensor::i2cBus()))
    {
      displayService.reset();
    }
    else
    {
      displayService->setLinkStatusSource([]() {
        const wifi_link::Status wifi = wifiLink.status();
        display::LinkStatus link;
        link.accessPoint = wifi.accessPoint;
        link.connected = wifi.connected;
        link.network = wifi.network;
        link.rssi = wifi.rssi;
        link.ip = wifi.ip;
        link.mac = wifi.mac;
        link.mqttEnabled = configman::getConfig().UseMQTT;
        link.mqttConnected = mqtt != nullptr && mqtt->connected();
        return link;
      });
    }
  }
#endif
  button_inputs::button1.pin = configman::getConfig().Button1;
  button_inputs::button2.pin = configman::getConfig().Button2;
  button_inputs::start();
#endif
  webPage = make_unique<webpage::CWebPage>();
  runtimeCommands.restartTriggered.store(false);
  runtimeCommands.buttonPressed1.store(false);
  runtimeCommands.buttonPressed2.store(false);
  webPage->setLedStrip(ledStrip.get());
  webPage->setTimeHelper(timeHelper.get());
#if HAS_LAMP
  webPage->setLEDService(ledService.get());
  webPage->setSunriseAlarm(sunriseAlarm.get());
  webPage->setWakeLight(wakeLight.get());
  if (mqttSeries != nullptr)
  {
    CHaBridge::Parts parts;
    parts.client = mqtt->client();
    parts.sunrise = sunriseAlarm.get();
    parts.wakeLight = wakeLight.get();
    parts.timeHelper = timeHelper.get();
    parts.restartTriggered = &runtimeCommands.restartTriggered;
    haBridge = make_unique<CHaBridge>(parts, configman::getConfig().SensorID);
    haBridge->attach(mqtt->router());
    setButtonListener([](int button)
                      {
                        if (haBridge != nullptr)
                        {
                          haBridge->buttonPressed(button);
                        } });
  }
#endif
  webPage->setTriggerFlag(&runtimeCommands.restartTriggered);
  webPage->setButtonsPressed(&runtimeCommands.buttonPressed1, &runtimeCommands.buttonPressed2);
}

String getDeepSleepWakeMessage(unsigned long deepSleepSeconds)
{
  if (!timeHelper->isTimeSet())
  {
    return "Going to sleep";
  }

  time_t wakeTime = time(nullptr) + deepSleepSeconds;
  struct tm wakeTimeInfo;
  localtime_r(&wakeTime, &wakeTimeInfo);

  char wakeTimeBuffer[64];
  strftime(wakeTimeBuffer, sizeof(wakeTimeBuffer), "Going to sleep until %Y-%m-%d %H:%M:%S %Z", &wakeTimeInfo);
  return String(wakeTimeBuffer);
}

#ifdef ESP32
// After a reading went out: says when it wakes up, closes MQTT and WiFi
// and sleeps for DeepSleepTime seconds (the timer is armed in setup()).
void goToDeepSleep()
{
  const int seconds = configman::getConfig().DeepSleepTime;
  const String sleepMessage = getDeepSleepWakeMessage(seconds);
  Serial.printf("%s (%d seconds)\n", sleepMessage.c_str(), seconds);
  logger->logMessage(sleepMessage + " (" + String(seconds) + " seconds)");
  mqtt->stop();
  wifiLink.shutdown();
  Serial.flush();
  esp_deep_sleep_start();
}
#endif

bool measureAndSendSensorData()
{
  if (millis() - lastUpdate < (unsigned long)configman::getConfig().MeasureInterval * 1000)
  {
    return false;
  }

  lastUpdate = millis();
  auto values = sensor::getValues();
  // Hand the readings to the cache the HTTP task reads from; see sensors.h.
  sensor::cacheValues(values);

  if (configman::getConfig().NumberOfLEDs > 0 && !(HAS_LAMP && configman::getConfig().AlarmSettings.IsActivated))
  {
    led::applySensorColor(*ledStrip, values);
  }
  else
  {
    digitalWrite(LED_BUILTIN, ledState ? kLEDON : kLEDOFF);
    ledState = !ledState;
  }

  if (values.empty())
  {
    Serial.println("No Values");
    return false;
  }
  if (configman::getConfig().IsOfflineMode)
  {
    return true;
  }
  // No clock, no upload: the server would get 1970 timestamps. Returning
  // false also keeps a deep-sleep node awake until it can send.
  if (!timeHelper->isTimeSet())
  {
    return false;
  }
  if (timeSeries != nullptr)
  {
    for (const auto &entry : values)
    {
      const sensor::SensorData &reading = entry.second;
      if (reading.isValid)
      {
        timeSeries->newValue(configman::getConfig().SensorID + reading.name, reading.value);
      }
    }
  }

  valueCounter++;
  if (valueCounter >= configman::getConfig().BufferedValues)
  {
    if (timeSeries != nullptr)
    {
      timeSeries->sendData();
    }
    valueCounter = 0;
    return true;
  }
  return false;
}

void setup()
{
  Serial.begin(115200);
  Serial.println("setup");
  reset_history::begin();
  randomSeed(micros() ^ ESP.getFreeHeap());
#ifdef ESP32
  bootID = String(static_cast<uint32_t>(ESP.getEfuseMac()), HEX);
#else
  bootID = String(ESP.getChipId(), HEX);
#endif
  bootID += "-" + String(random(0x7fffffff), HEX);
  configman::begin(generatedSensorID());
  configman::readConfig();
  logger = make_unique<logging::CLogger>(configman::getConfig().ServerAddress, configman::getConfig().SensorID);
  logger->setIngestToken(configman::getConfig().IngestToken);

  pinMode(LED_BUILTIN, OUTPUT);

  if (!configman::getConfig().IsOfflineMode)
  {
    // A configured device without WiFi carries on (sensors, LEDs, display)
    // and the loop keeps retrying; only an unconfigured one opens the AP.
    if (!connectWifi() && !configman::getConfig().IsConfigured)
    {
      wifiLink.openAccessPoint(accessPointName(), configman::getConfig().WiFiPassword);
      Serial.println("Created access point");
    }
  }
  else
  {
    wifiLink.openAccessPoint(accessPointName(), configman::getConfig().WiFiPassword);
  }

  configureDevice();
  startLedControl();

  if (configman::getConfig().FindSensors)
  {
    findSensors(false);
  }
#if ENABLE_DUMMY_SENSOR
  // The dummy reading is produced inside getValues(), which the loop only
  // reaches when the device believes it has sensors. Nothing is wired here by
  // definition, so say so explicitly.
  hasSensors = true;
#endif

  if (hasSensors)
  {
    // MeasureInterval is in seconds: back-date by a whole interval so the
    // first reading comes right away, not one interval after boot.
    lastUpdate = millis() - static_cast<unsigned long>(configman::getConfig().MeasureInterval) * 1000UL;
    // For the display and /api/status: a failed name lookup below, or a slow
    // broker in the loop, can take seconds. The loop takes the first reading
    // to upload.
    const auto firstValues = sensor::getValues();
    if (!firstValues.empty())
    {
      sensor::cacheValues(firstValues);
    }
  }

  // Before anything that can wait for the network, so the device answers.
  webPage->beginServer();

  if (wifiLink.connected())
  {
    startNetworkServices();
  }

#if ENABLE_DISPLAY
  if (displayService != nullptr)
  {
    // Until NTP sets the clock the face shows where to reach the device.
    displayService->setStatusText(
        wifiLink.isAccessPoint() ? "Wi-Fi " + accessPointName() + "  " + wifiLink.ip().toString()
                      : wifiLink.ip().toString());
  }
#endif

  digitalWrite(LED_BUILTIN, kLEDOFF);
  if (configman::getConfig().NumberOfLEDs > 0)
  {
    ledStrip->m_LEDMode = LedStrip::LEDModes::off;
    ledStrip->m_Factor = 0.5;
    ledStrip->applyModeAndColor();
    ledStrip->setColor(configman::getConfig().LightHigh.Red,
                       configman::getConfig().LightHigh.Green,
                       configman::getConfig().LightHigh.Blue);

#if HAS_LAMP
    mqtt_events::publishStrip(ledStrip.get());
#endif
  }
  Serial.println("Succesfully set up");
  Serial.println(wifiLink.ip());
  String initMsg = "IoT Device setup: ";
  initMsg += getChipInfo();
  initMsg += " - FW: " + getFirmwareVersion();
  initMsg += " - IP: " + wifiLink.ip().toString();
  initMsg += " - Reset: " + reset_history::currentReason();
  if (hasSensors)
  {
    initMsg += " - Sensors: " + sensor::getDescription();
  }
  logger->logMessage(initMsg, logging::Level::Info);
#ifdef ESP32
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER)
  {
    logger->logMessage("Woke up from deep sleep", logging::Level::Info);
  }
#endif

#ifdef ESP32
  if (configman::getConfig().DeepSleepTime > 0)
  {
    uint64_t deepSleepInUS = static_cast<uint64_t>(configman::getConfig().DeepSleepTime) * 1000000ULL;
    Serial.printf("Set deepsleep to %d seconds\n", configman::getConfig().DeepSleepTime);
    esp_sleep_enable_timer_wakeup(deepSleepInUS);
  }
#else
  Serial.println("Deep sleep not supported.");
#endif
}

#if HAS_LAMP
// Applies a light command from MQTT. True when it did: the caller publishes
// the state once ledService has the new light, so a client that reads
// /api/status after json/status sees the same light.
bool handleMQTT()
{
  LightCommand command;
  if (configman::getConfig().NumberOfLEDs > 0 && mqtt_events::poll(command))
  {
    if (command.hasColor)
    {
      ledStrip->setColor(command.red, command.green, command.blue);
    }
    // "ON" with a brightness keeps a running effect; see light_effect.
    ledStrip->m_LEDMode = static_cast<LedStrip::LEDModes>(light_effect::nextMode(
        static_cast<int>(ledStrip->m_LEDMode), command.hasState, command.on,
        command.hasEffect, command.effectMode));
    if (command.hasBrightness)
    {
      ledStrip->m_Factor = command.brightness / 100.0;
    }
    ledStrip->m_Owner = LedStrip::LEDOwner::mqtt;
    ledStrip->applyModeAndColor();
    return true;
  }
  return false;
}
#endif

void checkWebpageTriggers()
{
  // Apply a staged config before handling the restart flag, so a config
  // POSTed together with a restart request is persisted first.
  if (configman::applyStagedConfig())
  {
    Serial.println("----------------------------- CONFIG CHANGED -----------------------------\n\n");
#if HAS_LAMP
    if (sunriseAlarm != nullptr)
    {
      sunriseAlarm->applySettings(configman::getConfig().AlarmSettings);
    }
    if (wakeLight != nullptr)
    {
      wakeLight->applySettings(configman::getConfig().WakeLight);
    }
#endif
  }
  // A config saved together with the restart must reach flash first; while
  // its save is being retried, the restart waits.
  if (runtimeCommands.restartTriggered.load() && !configman::hasStagedConfig())
  {
    Serial.println("----------------------------- RESTART -----------------------------\n\n");
    if (mqtt != nullptr)
    {
      mqtt->publishAvailability("offline");
    }

#ifdef ESP32
    vTaskDelay(pdMS_TO_TICKS(50));
#endif
    ESP.restart();
  }
#if HAS_LAMP
  if (sunriseAlarm != nullptr)
  {
    sunriseAlarm->startRequestedTest();
  }
  if (runtimeCommands.buttonPressed1.load())
  {
    Serial.println("----------------------------- BUTTON1 PRESSED -----------------------------\n\n");
    handleButton1(sunriseAlarm.get(), ledStrip.get());
    runtimeCommands.buttonPressed1.store(false);
  }
  if (runtimeCommands.buttonPressed2.load())
  {
    Serial.println("----------------------------- BUTTON2 PRESSED -----------------------------\n\n");
    handleButton2();
    runtimeCommands.buttonPressed2.store(false);
  }
#endif
}

unsigned long lastLoopTime = 0;
unsigned long loopTime = 500;
unsigned long nextInterval = 500;

void loop()
{
#if HAS_OTA
  ota_update::handle();
#endif
#ifdef ESP32
  // if button is pressed, the watchdog seems not to be triggered in the empty loop anymore.
  // maybe the related to this? https://github.com/espressif/arduino-esp32/issues/2493
  vTaskDelay(pdMS_TO_TICKS(1));
#endif
#if HAS_LAMP
  handleButtons(sunriseAlarm.get(), ledStrip.get());
#endif
#if ENABLE_DISPLAY
  // Before the interval gate: touch must answer as fast as a button.
  if (displayService != nullptr)
  {
    displayService->loop();
  }
#endif
  // A web-triggered press must land as fast as a physical one. This used to sit
  // below the interval gate, so /api/buttonN answered 200 and the light only
  // changed on the next slow tick -- half a second normally, ten seconds while
  // sensor discovery is backing off. Anything reading the light straight after
  // the call got the state from before the press. Restart and staged config
  // are handled here too and were just as late; applyStagedConfig() is an
  // atomic exchange that returns immediately when nothing is staged, so this
  // is cheap enough to run every iteration.
  // Stages like a web write, so checkWebpageTriggers() applies it below.
  serial_console::poll(&runtimeCommands.restartTriggered);
  checkWebpageTriggers();
  sensor::serviceCo2Calibration();
  if (mqtt != nullptr)
  {
    mqtt->poll();
  }
  if (haOnlineAgain)
  {
    haOnlineAgain = false;
    Serial.println("HA: online again, announcing");
    announceToHomeAssistant();
  }
#if HAS_LAMP
  const bool lightFromMqtt = handleMQTT();
  ledService->update();
  if (lightFromMqtt)
  {
    mqtt_events::publishStrip(ledStrip.get());
  }
  if (haBridge != nullptr)
  {
    haBridge->loop();
  }
#endif

  if (millis() - lastLoopTime < nextInterval)
  {
    return;
  }
  lastLoopTime = millis();
  nextInterval = loopTime;
  if (configman::getConfig().FindSensors && !hasSensors && sensorRetry.ready(millis()))
  {
    findSensors(true);
  }
  if (!configman::getConfig().IsConfigured)
  {
    nextInterval = 15000;
    Serial.println("Device not configured yet...");
    if (wifiLink.isAccessPoint())
    {
      Serial.print("Connect to access point and configure device:\nAccess point: ");
      Serial.print(accessPointName());
      Serial.print("\nWiFiPassword: ");
      Serial.println(configman::getConfig().WiFiPassword);

      Serial.print("\nSubnet: 24");
      // Serial.println(WiFi.subnetCIDR());
      Serial.print("\ngatewayIP: ");
      Serial.println(WiFi.gatewayIP().toString());
      Serial.print("\nTo stay connected configure static IP (e.g. 192.168.4.5) and use DNS1 0.0.0.0 ");
      Serial.println(WiFi.gatewayIP().toString());
    }
    Serial.print("\nIP Address: ");
    Serial.println(wifiLink.ip());
    // [D5] Do not dump the full config (WiFi password included) to Serial on
    // every tick; the AP-credentials hint above is enough to get connected.
    Serial.println("--------------------------------");
    return;
  }
  wifiLink.loop();

  if (!wifiLink.isAccessPoint() && !configman::getConfig().IsOfflineMode)
  {
    // Without WiFi the rest of the loop runs on; poll() retries in the
    // background and is true once per new connection.
    if (wifiLink.poll())
    {
      startNetworkServices();
    }
    logger->m_IsOnline = wifiLink.connected();
    if (logger->m_IsOnline)
    {
      // Resets while offline (brownouts, a loose plug) are sent once online.
      reset_history::report([](const String &text, int level) {
        return logger->logMessage(text, static_cast<logging::Level>(level));
      });
      // connect() is true only for a new connection, and waits between
      // failed attempts, so an absent broker costs nothing here.
      if (mqtt->connect())
      {
        announceToHomeAssistant();
      }
      // Measuring and the LEDs go on without a clock; only the upload
      // waits for it (see measureAndSendSensorData()).
      timeHelper->startSync();
      // Readings kept while the server was out of reach (Wi-Fi off at night).
      if (timeSeries != nullptr)
      {
        timeSeries->sendBacklog();
      }
    }
    static bool timeSetLogged = false;
    if (!timeSetLogged && timeHelper->isTimeSet())
    {
      timeSetLogged = true;
      Serial.println("Time: clock set");
    }
  }

  if (millis() - lastHealthReport >= healthReportIntervalMs)
  {
    healthTick();
  }

  if (hasSensors && measureAndSendSensorData())
  {
#ifdef ESP32
    if (configman::getConfig().DeepSleepTime > 0)
    {
      goToDeepSleep();
    }
#endif
  }

  // The sunrise owns the strip while the schedule is armed, and also while a
  // test sunrise [F11] is playing -- which can happen with the schedule off.
  // Note the armed-but-idle case still skips runModeAction(), as before: a
  // leftover animated mode must not play while waiting for the alarm.
#if HAS_LAMP
  // Before the sunrise may return: the wake light runs whoever owns the rest.
  if (wakeLight != nullptr)
  {
    wakeLight->run();
  }
  const bool sunriseOwnsStrip =
      sunriseAlarm != nullptr &&
      (configman::getConfig().AlarmSettings.IsActivated || sunriseAlarm->isRunning());
  if (sunriseOwnsStrip)
  {
    sunriseAlarm->run();
    return;
  }
#endif
  loopTime = ledStrip->runModeAction();
}
