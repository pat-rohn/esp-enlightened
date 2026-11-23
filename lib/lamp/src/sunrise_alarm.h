
#ifndef SUNRISE_ALARM_H
#define SUNRISE_ALARM_H

#include <Arduino.h>
#include <atomic>
#include "ledstrip.h"
#include "timehelper.h"
#include "configman.h"
#include "domain/alarm_trigger.h"

namespace sunrise
{
    class CSunriseAlarm
    {
    public:
        CSunriseAlarm(LedStrip *ledStrip, CTimeHelper *timelper);
        virtual ~CSunriseAlarm(){};

        void applySettings(const configman::SunriseSettings &settings);
        bool run();
        void interruptAlarm();

        // Runs the sunrise now, over `durationSeconds`, without touching the
        // stored schedule [F11]. Verifying wiring, brightness and colour
        // otherwise means setting an alarm a few minutes ahead and waiting.
        void startTest(double durationSeconds);
        // The same from another task (a web handler): loop() starts it through
        // startRequestedTest(), since the strip is loop()'s.
        void requestTest(double durationSeconds);
        void startRequestedTest();

        // True while a sunrise is playing, scheduled or test. The main loop
        // needs this to know whether the strip is currently the alarm's.
        bool isRunning() const { return m_IsAlarmActive; }
        // For other tasks: also true for a test about to start.
        bool isRunningOrRequested() const { return m_IsAlarmActive || m_RequestedTestMs != 0; }
        // How far the running sunrise is, 0..1, or -1 when none runs. The
        // display ramps its backlight and colours with it.
        double progress() const;
        // About the sunrise running now or the last one, for HA's events: a
        // test, and stopped (button, HA) rather than run to its end.
        bool isTest() const { return m_IsTest; }
        bool wasStopped() const { return m_WasStopped; }

    private:
        void beginSunrise(double durationSeconds, bool test);
        void stopSunrise();

    private:
        LedStrip *m_LedStrip;
        CTimeHelper *m_TimeHelper;
        configman::SunriseSettings m_Settings;
        AlarmTrigger m_Trigger;
        std::atomic<bool> m_IsAlarmActive;
        std::atomic<uint32_t> m_RequestedTestMs{0};
        unsigned long m_AlarmStartTime;
        unsigned long m_AlarmEndTime;
        bool m_IsTest = false;
        bool m_WasStopped = false;
    };

}

#endif