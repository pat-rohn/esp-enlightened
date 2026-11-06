#ifndef DISPLAY_DISPLAY_SERVICE_H
#define DISPLAY_DISPLAY_SERVICE_H

#include <Arduino.h>
#include <Wire.h>

#if ENABLE_DISPLAY

#include <functional>
#include <memory>

#include "domain/configuration.h"
#include "timehelper.h"

namespace display
{
    class CPanel;
    class CBacklight;
    class CTouchAr1021;

    // The sunrise as the display needs it. `progress` is 0..1 while a
    // sunrise runs and negative otherwise, like CSunriseAlarm::progress().
    struct SunriseState
    {
        bool running = false;
        double progress = -1.0;
    };

    // What the display cannot read itself: the app owns the network link
    // and the MQTT client.
    struct LinkStatus
    {
        bool accessPoint = false;
        bool connected = false;
        // SSID, or the access point's name in access-point mode.
        String network;
        int rssi = 0;
        String ip;
        String mac;
        bool mqttEnabled = false;
        bool mqttConnected = false;
    };

    // Clock, sensor, info and sunrise screens on the MOD-LCD2.8RTP.
    //
    // Everything here touches SPI or I2C, so it runs from loop() only; the
    // web task never draws. Pins and rotation are read once in begin(); mode,
    // brightness and night hours are read from the live configuration on
    // every tick, so a saved change shows without a restart.
    class CDisplayService
    {
    public:
        // `onButton` does what a press of physical button 1 does: stop a
        // running sunrise, otherwise cycle the light presets.
        CDisplayService(CTimeHelper *timeHelper, std::function<SunriseState()> sunrise,
                        std::function<void()> onButton);
        ~CDisplayService();

        // `i2c` is the bus the touch controller sits on. It must be the same
        // TwoWire object the sensors use (see sensor::i2cBus()).
        bool begin(const configuration::DisplaySettings &settings, TwoWire &i2c);
        // Call on every loop() iteration; it paces itself.
        void loop();
        // Shown on the clock face while there is no time yet (e.g. the
        // access point address during setup).
        void setStatusText(const String &text);
        // Source of the access point and MQTT state on the info screen.
        void setLinkStatusSource(std::function<LinkStatus()> source);

    private:
        enum class Screen
        {
            Clock,
            Sensors,
            Info,
            Sunrise,
        };

        void handleTouch();
        void updateBrightness();
        Screen wantedScreen();
        void draw(bool force);
        void drawClock(bool force);
        void drawSensorLine(int y, bool stale);
        void drawSensors(bool force);
        void drawInfo(bool force);
        void drawSunrise(bool force);
        Screen modeScreen() const;
        bool isNight() const;

        CTimeHelper *m_TimeHelper;
        std::function<SunriseState()> m_Sunrise;
        SunriseState sunrise() const;
        std::function<void()> m_OnButton;
        std::unique_ptr<CPanel> m_Panel;
        std::unique_ptr<CBacklight> m_Backlight;
        std::unique_ptr<CTouchAr1021> m_Touch;
        bool m_HasTouch;
        String m_StatusText;
        std::function<LinkStatus()> m_LinkStatus;

        Screen m_Screen;
        // Screen the user picked by tapping, in clock or sensor mode.
        Screen m_UserScreen;
        unsigned long m_LastTouchPoll;
        unsigned long m_LastTick;
        unsigned long m_LastAutoSwitch;
        unsigned long m_WokenUntil;
        unsigned long m_LastSunriseRepaint;
        unsigned long m_InfoSince;
        unsigned long m_LastInfoRepaint;
        int m_Brightness;
        int m_Mode;

        // What is on the panel now, to redraw only on change.
        int m_DrawnMinute;
        bool m_DrawnNight;
        long m_DrawnSensorAge;
        bool m_DrawnStale;
        uint16_t m_DrawnSunriseColor;
        String m_DrawnStatus;
    };
}

#endif

#endif
