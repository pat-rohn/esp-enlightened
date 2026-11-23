#ifndef TIMEHELPER_H
#define TIMEHELPER_H

#include <Arduino.h>

class CTimeHelper
{

public:
    CTimeHelper();
    virtual ~CTimeHelper(){};
    // True once the system clock holds a real date (set by SNTP, or kept
    // across deep sleep on the ESP32).
    bool isTimeSet();
    // Starts SNTP in the background and sets the time zone. Returns at
    // once; later calls do nothing. SNTP keeps retrying and resyncing on
    // its own, so a missing NTP server never blocks the loop.
    void startSync();
    String getTimestamp();

    String fillUpZeros(int number);

    std::pair<long, long> getHoursAndMinutes();
    int getWeekDay();
    // Local seconds since midnight, or -1 while the clock is not set.
    long secondOfDay();

private:
    bool m_SyncStarted = false;
};

#endif