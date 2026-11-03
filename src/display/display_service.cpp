#include "display_service.h"

#if ENABLE_DISPLAY

#include <WiFi.h>
#include <time.h>

#include "backlight.h"
#include "config.h"
#include "display_policy.h"
#include "panel.h"
#include "sensors/sensors.h"
#include "touch_ar1021.h"
#include "version.h"

namespace display
{
    namespace
    {
        constexpr unsigned long kTouchPollMs = 40;
        constexpr unsigned long kTickMs = 250;
        constexpr unsigned long kAutoSwitchMs = 10000;
        constexpr unsigned long kWakeMs = 10000;
        // Repainting the whole panel takes ~30 ms; the sunrise colour moves
        // slowly enough that once a second is smooth.
        constexpr unsigned long kSunriseRepaintMs = 1000;
        constexpr size_t kMaxSensorTiles = 6;
        // Values in the line under the clock; more do not fit the width.
        constexpr size_t kMaxClockSensors = 3;
        // The info screen goes back on its own, and refreshes the live values
        // (signal, uptime) while it is shown.
        constexpr unsigned long kInfoMs = 30000;
        constexpr unsigned long kInfoRepaintMs = 2000;

        const char *const kWeekdays[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};

        bool reached(unsigned long now, unsigned long deadline)
        {
            return static_cast<long>(now - deadline) >= 0;
        }

        String twoDigits(int value)
        {
            return value < 10 ? "0" + String(value) : String(value);
        }

        String clockText(int hours, int minutes)
        {
            return twoDigits(hours) + ":" + twoDigits(minutes);
        }

        // Sensor units as stored ("*C") are not what a person reads.
        String unitText(const String &unit)
        {
            if (unit == "*C")
            {
                return "C";
            }
            if (unit == "1")
            {
                return "";
            }
            return unit;
        }

        String valueText(double value)
        {
            if (value >= 1000.0 || value <= -1000.0)
            {
                return String(static_cast<long>(value));
            }
            return String(value, 1);
        }

        // Readings older than three measure intervals are shown greyed out.
        bool sensorsStale(long age)
        {
            const long interval = configman::getConfig().MeasureInterval;
            return age < 0 || age > 3 * (interval > 0 ? interval : 30);
        }

        std::vector<const sensor::SensorData *> validSensors(size_t limit)
        {
            std::vector<const sensor::SensorData *> shown;
            for (const auto &entry : sensor::getCachedValues())
            {
                if (entry.second.isValid && shown.size() < limit)
                {
                    shown.push_back(&entry.second);
                }
            }
            return shown;
        }
    }

    CDisplayService::CDisplayService(CTimeHelper *timeHelper, sunrise::CSunriseAlarm *sunriseAlarm,
                                     std::function<void()> onButton)
        : m_TimeHelper(timeHelper),
          m_SunriseAlarm(sunriseAlarm),
          m_OnButton(onButton),
          m_HasTouch(false),
          m_Screen(Screen::Clock),
          m_UserScreen(Screen::Clock),
          m_LastTouchPoll(0),
          m_LastTick(0),
          m_LastAutoSwitch(0),
          m_WokenUntil(0),
          m_LastSunriseRepaint(0),
          m_InfoSince(0),
          m_LastInfoRepaint(0),
          m_Brightness(-1),
          m_Mode(-1),
          m_DrawnMinute(-1),
          m_DrawnNight(false),
          m_DrawnSensorAge(-1),
          m_DrawnStale(false),
          m_DrawnSunriseColor(0)
    {
    }

    CDisplayService::~CDisplayService() = default;

    bool CDisplayService::begin(const configuration::DisplaySettings &settings)
    {
        if (settings.Type == configuration::DisplayModLcd28RevC)
        {
            Serial.println("Display: MOD-LCD2.8RTP Rev C+ (NS2009 touch) is not supported yet, touch disabled");
        }
        if (settings.SCK < 0 || settings.MOSI < 0 || settings.CS < 0 || settings.DC < 0)
        {
            Serial.println("Display: DisplaySCK/MOSI/CS/DC not configured");
            return false;
        }

        m_Backlight.reset(new CBacklight(settings.Backlight));
        m_Backlight->begin();

        m_Panel.reset(new CPanel(settings));
        if (!m_Panel->init())
        {
            Serial.println("Display: panel init failed");
            m_Panel.reset();
            return false;
        }
        m_Panel->setRotation(settings.Rotation);
        m_Panel->fillScreen(display_policy::theme(false).background);

        if (settings.Type == configuration::DisplayModLcd28RevB)
        {
            m_Touch.reset(new CTouchAr1021(sensor::i2cBus()));
            m_Touch->setRotation(settings.Rotation);
            m_HasTouch = m_Touch->begin();
        }
        Serial.printf("Display: %dx%d, rotation %d, backlight %s, touch %s\n",
                      m_Panel->width(), m_Panel->height(), settings.Rotation,
                      m_Backlight->isDimmable() ? "dimmable" : "always on",
                      m_HasTouch ? "yes" : "no");
        draw(true);
        updateBrightness();
        return true;
    }

    void CDisplayService::setStatusText(const String &text)
    {
        m_StatusText = text;
    }

    void CDisplayService::setLinkStatusSource(std::function<LinkStatus()> source)
    {
        m_LinkStatus = source;
    }

    void CDisplayService::loop()
    {
        if (m_Panel == nullptr)
        {
            return;
        }
        const unsigned long now = millis();
        if (m_HasTouch && now - m_LastTouchPoll >= kTouchPollMs)
        {
            m_LastTouchPoll = now;
            handleTouch();
        }
        if (now - m_LastTick < kTickMs)
        {
            return;
        }
        m_LastTick = now;
        updateBrightness();
        draw(false);
    }

    bool CDisplayService::isNight() const
    {
        if (m_TimeHelper == nullptr || !m_TimeHelper->isTimeSet())
        {
            return false;
        }
        const configuration::DisplaySettings &settings = configman::getConfig().Display;
        const auto time = m_TimeHelper->getHoursAndMinutes();
        return display_policy::isNight(
            display_policy::minutesOfDay(time.first, time.second),
            display_policy::minutesOfDay(settings.NightFrom.Hours, settings.NightFrom.Minutes),
            display_policy::minutesOfDay(settings.NightTo.Hours, settings.NightTo.Minutes));
    }

    void CDisplayService::handleTouch()
    {
        const CTouchAr1021::Gesture gesture = m_Touch->poll();
        if (gesture == CTouchAr1021::Gesture::None)
        {
            return;
        }
        const bool sunriseRunning = m_SunriseAlarm != nullptr && m_SunriseAlarm->isRunning();
        // Waking up is clumsy: any touch during the sunrise stops it.
        if (sunriseRunning || gesture == CTouchAr1021::Gesture::LongPress)
        {
            Serial.println("Display: touch acts as button 1");
            if (m_OnButton)
            {
                m_OnButton();
            }
            return;
        }
        // A dark screen is woken by the first tap; it does not also switch.
        if (m_Backlight->isDimmable() && m_Brightness == 0)
        {
            m_WokenUntil = millis() + kWakeMs;
            updateBrightness();
            return;
        }
        if (static_cast<long>(m_WokenUntil - millis()) > 0)
        {
            m_WokenUntil = millis() + kWakeMs;
        }
        // Clock -> sensors -> info -> clock.
        if (m_UserScreen == Screen::Clock)
        {
            m_UserScreen = Screen::Sensors;
        }
        else if (m_UserScreen == Screen::Sensors)
        {
            m_UserScreen = Screen::Info;
            m_InfoSince = millis();
        }
        else
        {
            m_UserScreen = Screen::Clock;
        }
        m_LastAutoSwitch = millis();
        draw(false);
    }

    void CDisplayService::updateBrightness()
    {
        const configuration::DisplaySettings &settings = configman::getConfig().Display;
        display_policy::BrightnessInput input{};
        input.dayBrightness = settings.Brightness;
        input.nightBrightness = settings.NightBrightness;
        input.timeKnown = m_TimeHelper != nullptr && m_TimeHelper->isTimeSet();
        if (input.timeKnown)
        {
            const auto time = m_TimeHelper->getHoursAndMinutes();
            input.nowMinutes = display_policy::minutesOfDay(time.first, time.second);
        }
        input.nightFrom = display_policy::minutesOfDay(settings.NightFrom.Hours, settings.NightFrom.Minutes);
        input.nightTo = display_policy::minutesOfDay(settings.NightTo.Hours, settings.NightTo.Minutes);
        input.sunriseProgress = settings.FollowSunrise && m_SunriseAlarm != nullptr
                                    ? m_SunriseAlarm->progress()
                                    : -1.0;
        input.woken = !reached(millis(), m_WokenUntil);
        m_Brightness = display_policy::brightness(input);
        m_Backlight->set(m_Brightness);
    }

    CDisplayService::Screen CDisplayService::wantedScreen()
    {
        const configuration::DisplaySettings &settings = configman::getConfig().Display;
        if (settings.FollowSunrise && m_SunriseAlarm != nullptr && m_SunriseAlarm->isRunning())
        {
            return Screen::Sunrise;
        }
        if (settings.Mode != m_Mode)
        {
            m_Mode = settings.Mode;
            m_UserScreen = modeScreen();
            m_LastAutoSwitch = millis();
        }
        if (m_UserScreen == Screen::Info)
        {
            if (millis() - m_InfoSince >= kInfoMs)
            {
                m_UserScreen = modeScreen();
                m_LastAutoSwitch = millis();
            }
            return m_UserScreen;
        }
        if (m_Mode == configuration::DisplayModeAuto && millis() - m_LastAutoSwitch >= kAutoSwitchMs)
        {
            m_UserScreen = m_UserScreen == Screen::Clock ? Screen::Sensors : Screen::Clock;
            m_LastAutoSwitch = millis();
        }
        return m_UserScreen;
    }

    CDisplayService::Screen CDisplayService::modeScreen() const
    {
        return m_Mode == configuration::DisplayModeSensors ? Screen::Sensors : Screen::Clock;
    }

    void CDisplayService::draw(bool force)
    {
        const Screen screen = wantedScreen();
        const bool night = isNight();
        if (screen != m_Screen || night != m_DrawnNight)
        {
            force = true;
        }
        m_Screen = screen;
        m_DrawnNight = night;
        switch (screen)
        {
        case Screen::Clock:
            drawClock(force);
            break;
        case Screen::Sensors:
            drawSensors(force);
            break;
        case Screen::Info:
            drawInfo(force);
            break;
        case Screen::Sunrise:
            drawSunrise(force);
            break;
        }
    }

    void CDisplayService::drawClock(bool force)
    {
        const bool timeKnown = m_TimeHelper != nullptr && m_TimeHelper->isTimeSet();
        int minuteOfDay = -2;
        struct tm local = {};
        if (timeKnown)
        {
            const time_t now = time(nullptr);
            localtime_r(&now, &local);
            minuteOfDay = local.tm_hour * 60 + local.tm_min;
        }
        const long age = sensor::getCachedValuesAgeSeconds();
        const bool stale = sensorsStale(age);
        // A fresh measurement resets the age.
        const bool fresh = age >= 0 && (m_DrawnSensorAge < 0 || age < m_DrawnSensorAge);
        m_DrawnSensorAge = age;
        if (!force && !fresh && stale == m_DrawnStale && minuteOfDay == m_DrawnMinute &&
            m_StatusText == m_DrawnStatus)
        {
            return;
        }
        m_DrawnMinute = minuteOfDay;
        m_DrawnStatus = m_StatusText;
        m_DrawnStale = stale;

        CPanel &panel = *m_Panel;
        const display_policy::Theme theme = display_policy::theme(m_DrawnNight);
        const int width = panel.width();
        const int height = panel.height();
        panel.startWrite();
        if (force)
        {
            panel.fillScreen(theme.background);
        }

        // Time: seven-segment digits scaled to 90 % of the width.
        panel.setFont(&fonts::Font7);
        panel.setTextSize(1);
        const float scale = (width * 0.9f) / panel.textWidth("88:88");
        panel.setTextSize(scale);
        panel.setTextDatum(textdatum_t::middle_center);
        panel.setTextColor(theme.foreground, theme.background);
        panel.setTextPadding(width);
        panel.drawString(timeKnown ? clockText(local.tm_hour, local.tm_min) : String("--:--"),
                         width / 2, height * 2 / 5);

        panel.setTextSize(1);
        panel.setFont(&fonts::FreeSans12pt7b);
        panel.setTextColor(theme.muted, theme.background);
        String date = "";
        if (timeKnown)
        {
            date = String(kWeekdays[(local.tm_wday + 6) % 7]) + " " + twoDigits(local.tm_mday) + "." +
                   twoDigits(local.tm_mon + 1) + "." + String(local.tm_year + 1900);
        }
        panel.drawString(date, width / 2, height * 7 / 10);

        // Next alarm, from the live schedule.
        panel.setFont(&fonts::FreeSans9pt7b);
        String alarm = "";
        const configuration::SunriseSettings &alarmSettings = configman::getConfig().AlarmSettings;
        if (timeKnown && alarmSettings.IsActivated)
        {
            bool active[7];
            int minutes[7];
            for (int day = configuration::Monday; day <= configuration::Sunday; ++day)
            {
                const configuration::AlarmWeekday &setting =
                    alarmSettings.DaySettings.at(static_cast<configuration::weekday_t>(day));
                active[day] = setting.IsActive;
                minutes[day] = display_policy::minutesOfDay(setting.AlarmTime.Hours, setting.AlarmTime.Minutes);
            }
            const display_policy::NextAlarm next = display_policy::nextAlarm(
                active, minutes, (local.tm_wday + 6) % 7, minuteOfDay);
            if (next.exists)
            {
                alarm = String("Alarm ") + (next.daysAhead == 0 ? "today" : next.daysAhead == 1 ? "tomorrow" : kWeekdays[next.weekday]) +
                        " " + clockText(next.minutes / 60, next.minutes % 60);
            }
        }
        // Status (address, setup hints) only matters until the clock runs,
        // so it takes the alarm's line, which is empty without a time.
        if (timeKnown)
        {
            panel.setTextColor(theme.accent, theme.background);
            panel.drawString(alarm, width / 2, height * 17 / 20);
        }
        else
        {
            panel.setTextColor(theme.muted, theme.background);
            panel.drawString(m_StatusText, width / 2, height * 17 / 20);
        }

        drawSensorLine(height - 12, stale);
        panel.setTextPadding(0);
        panel.endWrite();
    }

    // The device's own readings in one line at the bottom of the clock, so
    // they are always in view when there is a sensor.
    void CDisplayService::drawSensorLine(int y, bool stale)
    {
        CPanel &panel = *m_Panel;
        const display_policy::Theme theme = display_policy::theme(m_DrawnNight);
        const int width = panel.width();
        panel.setTextSize(1);
        panel.setFont(&fonts::FreeSans9pt7b);
        panel.fillRect(0, y - 11, width, 22, theme.background);

        const std::vector<const sensor::SensorData *> shown = validSensors(kMaxClockSensors);
        if (shown.empty())
        {
            return;
        }
        constexpr int kGap = 18;
        constexpr int kUnitSpace = 3;
        std::vector<String> values;
        std::vector<String> units;
        int total = 0;
        for (const sensor::SensorData *data : shown)
        {
            values.push_back(valueText(data->value));
            units.push_back(unitText(data->unit));
            // The fonts are ASCII only, so the degree sign is a drawn circle.
            const int degree = data->unit == "*C" ? 6 : 0;
            total += panel.textWidth(values.back()) + kUnitSpace + degree + panel.textWidth(units.back());
        }
        total += kGap * (static_cast<int>(shown.size()) - 1);

        const uint16_t color = stale ? theme.muted : theme.foreground;
        panel.setTextColor(color, theme.background);
        panel.setTextDatum(textdatum_t::middle_left);
        int x = (width - total) / 2;
        for (size_t i = 0; i < shown.size(); ++i)
        {
            panel.drawString(values[i], x, y);
            x += panel.textWidth(values[i]) + kUnitSpace;
            if (shown[i]->unit == "*C")
            {
                panel.drawCircle(x + 2, y - 5, 2, color);
                x += 6;
            }
            panel.drawString(units[i], x, y);
            x += panel.textWidth(units[i]) + kGap;
        }
        panel.setTextDatum(textdatum_t::middle_center);
    }

    void CDisplayService::drawSensors(bool force)
    {
        const long age = sensor::getCachedValuesAgeSeconds();
        const bool stale = sensorsStale(age);
        // A fresh measurement resets the age.
        const bool fresh = age >= 0 && (m_DrawnSensorAge < 0 || age < m_DrawnSensorAge);
        m_DrawnSensorAge = age;
        if (!force && !fresh && stale == m_DrawnStale)
        {
            return;
        }
        m_DrawnStale = stale;

        CPanel &panel = *m_Panel;
        const display_policy::Theme theme = display_policy::theme(m_DrawnNight);
        const int width = panel.width();
        const int height = panel.height();
        panel.startWrite();
        panel.fillScreen(theme.background);
        panel.setTextSize(1);
        panel.setTextDatum(textdatum_t::middle_center);

        const std::vector<const sensor::SensorData *> shown = validSensors(kMaxSensorTiles);
        if (shown.empty())
        {
            panel.setFont(&fonts::FreeSans12pt7b);
            panel.setTextColor(theme.muted, theme.background);
            panel.drawString(age < 0 ? "No readings yet" : "No valid readings", width / 2, height / 2);
            panel.endWrite();
            return;
        }

        // Two columns, up to three rows.
        const int columns = shown.size() == 1 ? 1 : 2;
        const int rows = (shown.size() + columns - 1) / columns;
        const int tileWidth = width / columns;
        const int tileHeight = height / rows;
        const uint16_t valueColor = stale ? theme.muted : theme.foreground;
        for (size_t i = 0; i < shown.size(); ++i)
        {
            const int x = (i % columns) * tileWidth + tileWidth / 2;
            const int y = (i / columns) * tileHeight;
            panel.setFont(&fonts::FreeSans9pt7b);
            panel.setTextColor(theme.accent, theme.background);
            panel.drawString(shown[i]->name, x, y + tileHeight / 4);

            const String unit = unitText(shown[i]->unit);
            const String value = valueText(shown[i]->value);
            panel.setFont(&fonts::FreeSansBold18pt7b);
            panel.setTextColor(valueColor, theme.background);
            const int valueWidth = panel.textWidth(value);
            panel.setFont(&fonts::FreeSans9pt7b);
            const int unitWidth = panel.textWidth(unit) + (shown[i]->unit == "*C" ? 6 : 0);
            const int left = x - (valueWidth + 4 + unitWidth) / 2;
            const int valueY = y + tileHeight * 3 / 5;

            panel.setTextDatum(textdatum_t::middle_left);
            panel.setFont(&fonts::FreeSansBold18pt7b);
            panel.drawString(value, left, valueY);
            panel.setFont(&fonts::FreeSans9pt7b);
            int unitX = left + valueWidth + 4;
            if (shown[i]->unit == "*C")
            {
                // The fonts are ASCII only, so the degree sign is drawn.
                panel.drawCircle(unitX + 2, valueY - 8, 2, valueColor);
                unitX += 6;
            }
            panel.drawString(unit, unitX, valueY);
            panel.setTextDatum(textdatum_t::middle_center);
        }
        panel.endWrite();
    }

    void CDisplayService::drawInfo(bool force)
    {
        if (!force && millis() - m_LastInfoRepaint < kInfoRepaintMs)
        {
            return;
        }
        m_LastInfoRepaint = millis();

        const configuration::Configuration &config = configman::getConfig();
        const LinkStatus link = m_LinkStatus ? m_LinkStatus() : LinkStatus{false, config.UseMQTT, false};
        const bool connected = !link.accessPoint && WiFi.status() == WL_CONNECTED;
        const int rssi = connected ? WiFi.RSSI() : 0;
        const int quality = display_policy::wifiQuality(rssi);
        const display_policy::Uptime up = display_policy::uptime(millis() / 1000);

        String wifi;
        String signal = "-";
        if (link.accessPoint)
        {
            wifi = "Access point " + config.WiFiName;
        }
        else if (connected)
        {
            wifi = WiFi.SSID();
            signal = String(rssi) + " dBm  " + String(quality) + " %";
        }
        else
        {
            wifi = "not connected";
        }
        String uptime = String(up.days) + "d " + twoDigits(up.hours) + ":" + twoDigits(up.minutes) + ":" +
                        twoDigits(up.seconds);
        const char *mqtt = !link.mqttEnabled ? "off" : link.mqttConnected ? "connected" : "not connected";
        const IPAddress ip = link.accessPoint ? WiFi.softAPIP() : WiFi.localIP();

        const String rows[][2] = {
            {"Name", config.SensorID},
            {"Host", config.SensorID + ".local"},
            {"IP", ip.toString()},
            {"Wi-Fi", wifi},
            {"Signal", signal},
            {"MAC", WiFi.macAddress()},
            {"MQTT", mqtt},
            {"Time", m_TimeHelper != nullptr && m_TimeHelper->isTimeSet() ? "synced" : "not synced"},
            {"Uptime", uptime},
            {"Firmware", getFirmwareVersion()},
            {"Free heap", String(ESP.getFreeHeap() / 1024) + " kB"},
        };
        const int rowCount = sizeof(rows) / sizeof(rows[0]);

        CPanel &panel = *m_Panel;
        const display_policy::Theme theme = display_policy::theme(m_DrawnNight);
        const int width = panel.width();
        const int height = panel.height();
        const int rowHeight = height / rowCount;
        const int valueX = 92;
        panel.startWrite();
        if (force)
        {
            panel.fillScreen(theme.background);
        }
        panel.setTextSize(1);
        panel.setFont(&fonts::FreeSans9pt7b);
        panel.setTextDatum(textdatum_t::middle_left);
        for (int i = 0; i < rowCount; ++i)
        {
            const int y = i * rowHeight + rowHeight / 2;
            if (force)
            {
                panel.setTextColor(theme.accent, theme.background);
                panel.drawString(rows[i][0], 6, y);
            }
            panel.setTextColor(theme.foreground, theme.background);
            // Padding clears what a longer value left behind.
            panel.setTextPadding(width - valueX);
            panel.drawString(rows[i][1], valueX, y);
            panel.setTextPadding(0);
        }

        // Signal bars at the right of the signal row.
        const int bars = display_policy::wifiBars(quality);
        const int barsY = 4 * rowHeight + rowHeight / 2 + 7;
        for (int bar = 0; bar < 4; ++bar)
        {
            const int barHeight = 4 + bar * 4;
            const int x = width - 34 + bar * 7;
            panel.fillRect(x, barsY - barHeight, 5, barHeight, bar < bars ? theme.accent : theme.muted);
        }
        panel.setTextDatum(textdatum_t::middle_center);
        panel.endWrite();
    }

    void CDisplayService::drawSunrise(bool force)
    {
        if (!force && millis() - m_LastSunriseRepaint < kSunriseRepaintMs)
        {
            return;
        }
        const double progress = m_SunriseAlarm->progress();
        const uint16_t background = display_policy::toRgb565(display_policy::sunriseColor(progress));
        if (!force && background == m_DrawnSunriseColor)
        {
            return;
        }
        m_LastSunriseRepaint = millis();
        m_DrawnSunriseColor = background;

        CPanel &panel = *m_Panel;
        const int width = panel.width();
        const int height = panel.height();
        // Dark text once the background is bright enough to carry it.
        const uint16_t text = progress < 0.35
                                  ? display_policy::toRgb565({255, 120, 30})
                                  : display_policy::toRgb565({40, 20, 0});
        panel.startWrite();
        panel.fillScreen(background);
        panel.setTextDatum(textdatum_t::middle_center);
        if (m_TimeHelper != nullptr && m_TimeHelper->isTimeSet())
        {
            const auto time = m_TimeHelper->getHoursAndMinutes();
            panel.setFont(&fonts::Font7);
            panel.setTextSize(1);
            panel.setTextSize((width * 0.9f) / panel.textWidth("88:88"));
            panel.setTextColor(text);
            panel.drawString(clockText(time.first, time.second), width / 2, height * 2 / 5);
        }
        panel.setTextSize(1);
        panel.setFont(&fonts::FreeSans12pt7b);
        panel.setTextColor(text);
        panel.drawString("Tap to stop", width / 2, height * 4 / 5);
        panel.endWrite();
    }
}

#endif
