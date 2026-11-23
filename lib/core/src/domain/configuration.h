#ifndef DOMAIN_CONFIGURATION_H
#define DOMAIN_CONFIGURATION_H

#include <Arduino.h>
#include <map>
#include <vector>

namespace configuration
{
    // A new device is named this plus an ID from its chip (see
    // configman::begin), which also names its access point.
    constexpr const char kDefaultSensorID[] = "EnlightenedDevice";

    struct Time
    {
        int Hours;
        int Minutes;
        Time() : Hours(8), Minutes(30) {}
        Time(int hours, int minutes) : Hours(hours), Minutes(minutes) {}
    };

    struct Light
    {
        int Red;
        int Green;
        int Blue;
        Light() : Red(128), Green(128), Blue(128) {}
        Light(int red, int green, int blue) : Red(red), Green(green), Blue(blue) {}
    };

    enum weekday_t
    {
        Monday,
        Tuesday,
        Wednesday,
        Thursday,
        Friday,
        Saturday,
        Sunday
    };

    struct AlarmWeekday
    {
        bool IsActive;
        Time AlarmTime;
        AlarmWeekday() : IsActive(false), AlarmTime() {}
    };

    struct SunriseSettings
    {
        bool IsActivated;
        double SunriseLightTime;
        std::map<weekday_t, AlarmWeekday> DaySettings;

        SunriseSettings() : IsActivated(false), SunriseLightTime(20.0)
        {
            for (int weekDay = Monday; weekDay <= Sunday; weekDay++)
            {
                DaySettings[static_cast<weekday_t>(weekDay)] = AlarmWeekday();
            }
        }

        SunriseSettings(const SunriseSettings *settings) : SunriseSettings(*settings) {}
    };

    // Olimex MOD-LCD2.8RTP on UEXT (doc/mod-lcd2.8rtp). Stored as flat
    // Display* keys so the web page and the app can show them like any other
    // field.
    enum DisplayType
    {
        DisplayNone = 0,
        // Rev B: AR1021 touch controller.
        DisplayModLcd28RevB = 1,
        // Rev C and later: NS2009 touch controller (not supported yet).
        DisplayModLcd28RevC = 2,
    };

    enum DisplayMode
    {
        DisplayModeClock = 0,
        DisplayModeSensors = 1,
        // Clock and sensors take turns.
        DisplayModeAuto = 2,
    };

    struct DisplaySettings
    {
        int Type;
        int SCK;
        int MOSI;
        int CS;
        int DC;
        // GPIO wired to UEXT pin 3 after the SJ2 change; low = backlight on.
        // -1 means the board is unmodified and the backlight is always on.
        int Backlight;
        int Rotation;
        int Mode;
        // Percent, 0..100.
        int Brightness;
        int NightBrightness;
        Time NightFrom;
        Time NightTo;
        // Screen brightens along with the LED sunrise.
        bool FollowSunrise;

        DisplaySettings() : Type(DisplayNone),
                            SCK(-1),
                            MOSI(-1),
                            CS(-1),
                            DC(-1),
                            Backlight(-1),
                            Rotation(1),
                            Mode(DisplayModeClock),
                            Brightness(80),
                            NightBrightness(5),
                            NightFrom(22, 0),
                            NightTo(7, 0),
                            FollowSunrise(true)
        {
        }
    };

    // OK-to-wake light for a child: the last pixels of the strip say whether
    // the child may get up. Drawn over every light mode (see LedStrip).
    enum WakeState
    {
        WakeOff = 0,
        WakeRed = 1,
        WakeOrange = 2,
        WakeGreen = 3,
    };

    // From `At` on, every day, the light is `State`. The fade from the
    // previous state ends at `At`, so the full colour means what it says.
    struct WakeSwitch
    {
        Time At;
        int State;
        int FadeMinutes;
        WakeSwitch() : At(), State(WakeOff), FadeMinutes(0) {}
        WakeSwitch(Time at, int state, int fadeMinutes)
            : At(at), State(state), FadeMinutes(fadeMinutes) {}
    };

    constexpr int kWakeSwitchesMax = 8;
    constexpr int kWakeFadeMinutesMax = 120;

    struct WakeLightSettings
    {
        // Pixels at the end of the strip; 0 turns the wake light off.
        int Leds;
        // The colours shown, brightness included: a dim red at night.
        Light Red;
        Light Orange;
        Light Green;
        std::vector<WakeSwitch> Schedule;

        WakeLightSettings() : Leds(0),
                              Red(24, 0, 0),
                              Orange(64, 24, 0),
                              Green(0, 48, 0),
                              Schedule{WakeSwitch(Time(7, 30), WakeGreen, 15),
                                       WakeSwitch(Time(19, 30), WakeRed, 15)}
        {
        }
    };

    // Limits for numeric settings, enforced when a config is parsed.
    constexpr int kPinNone = -1;
    constexpr int kPinMax = 48; // ESP32-S3 has the highest GPIO number
    constexpr int kLedsNone = -1;
    constexpr int kLedsMax = 500;
    constexpr int kDeepSleepOff = -1;
    constexpr int kDeepSleepMax = 86400;
    constexpr int kBufferedValuesMax = 30; // the upload buffer keeps 30 per series
    constexpr int kMeasureIntervalMax = 7199; // below 2 hours
    // Calibration of the rain gauge: 0.2 l poured into its 110 x 55 mm funnel
    // gave 200 clicks, so 0.2 l / 0.00605 m2 / 200 = 0.165 mm per click.
    constexpr double kDefaultRainMmPerClick = 0.165;
    constexpr double kRainMmPerClickMax = 10.0;

    struct Configuration
    {
        bool IsConfigured;
        String ServerAddress;
        String WiFiName;
        String WiFiPassword;
        String ApiToken;
        // Shared go-iotedge ingest token: HTTP bearer and MQTT password.
        String IngestToken;
        bool FindSensors;
        bool IsOfflineMode;
        String SensorID;
        int NumberOfLEDs;
        int DhtPin;
        int SerialRX;
        int SerialTX;
        int AnalogSensorPin0;
        int AnalogSensorPin1;
        int WindSensorPin;
        int RainfallSensorPin;
        double RainMmPerClick;
        int LEDPin;
        int OneWirePin;
        int Button1;
        int Button2;
        String Button2GetURL;
        bool ShowWebpage;
        bool UseMQTT;
        String MQTTTopic;
        int MQTTPort;
        SunriseSettings AlarmSettings;
        Light LightLow;
        Light LightMedium;
        Light LightHigh;
        int DeepSleepTime;
        int BufferedValues;
        int MeasureInterval;
        DisplaySettings Display;
        WakeLightSettings WakeLight;

        Configuration() : IsConfigured(false),
                          ServerAddress(""),
                          WiFiName("Enlighted"),
                          WiFiPassword("enlighten-me"),
                          ApiToken(""),
                          IngestToken(""),
                          FindSensors(false),
                          IsOfflineMode(true),
                          SensorID(kDefaultSensorID),
                          NumberOfLEDs(-1),
                          DhtPin(-1),
                          SerialRX(-1),
                          SerialTX(-1),
                          AnalogSensorPin0(-1),
                          AnalogSensorPin1(-1),
                          WindSensorPin(-1),
                          RainfallSensorPin(-1),
                          RainMmPerClick(kDefaultRainMmPerClick),
                          LEDPin(-1),
                          OneWirePin(-1),
                          Button1(-1),
                          Button2(-1),
                          Button2GetURL("http://192.168.1.125/relay/0?turn=toggle"),
                          ShowWebpage(true),
                          UseMQTT(false),
                          MQTTTopic(""),
                          MQTTPort(1883),
                          AlarmSettings(),
                          LightLow(16, 4, 0),
                          LightMedium(64, 32, 4),
                          LightHigh(128, 64, 24),
                          DeepSleepTime(-1),
                          BufferedValues(3),
                          MeasureInterval(30),
                          Display(),
                          WakeLight()
        {
        }

        Configuration(const Configuration *configuration) : Configuration(*configuration) {}
    };
}

#endif
