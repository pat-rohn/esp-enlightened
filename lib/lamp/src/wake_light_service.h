#ifndef WAKE_LIGHT_SERVICE_H
#define WAKE_LIGHT_SERVICE_H

#include <Arduino.h>
#include <atomic>
#include "ledstrip.h"
#include "timehelper.h"
#include "configman.h"
#include "domain/wake_light.h"

// Drives the OK-to-wake light: the last pixels of the strip, red, orange or
// green by the time of day, over whatever the rest of the strip shows.
// run() and applySettings() belong to loop(); state() and fading() may be
// read from the web task.
class CWakeLight
{
public:
    CWakeLight(LedStrip *ledStrip, CTimeHelper *timeHelper);

    void applySettings(const configman::WakeLightSettings &settings);
    // Cheap to call on every pass: it works once a second.
    void run();

    wake_light::Status state() const { return m_State.load(); }
    bool fading() const { return m_Fading.load(); }

private:
    void update();

    LedStrip *m_LedStrip;
    CTimeHelper *m_TimeHelper;
    configman::WakeLightSettings m_Settings;
    unsigned long m_LastRunMs = 0;
    bool m_HasRun = false;
    std::atomic<wake_light::Status> m_State{wake_light::Status::Disabled};
    std::atomic<bool> m_Fading{false};
};

#endif
