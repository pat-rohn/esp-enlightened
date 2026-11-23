#include "timehelper.h"
#include <sys/time.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{
    // 2022-04-26; anything earlier is the clock counting from 1970.
    constexpr time_t kFirstValidTime = 1651000000;
}

CTimeHelper::CTimeHelper()
{
}

bool CTimeHelper::isTimeSet()
{
    return time(nullptr) >= kFirstValidTime;
}

void CTimeHelper::startSync()
{
    if (m_SyncStarted)
    {
        return;
    }
    m_SyncStarted = true;
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    // https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    Serial.println("Time: SNTP started");
}

String CTimeHelper::getTimestamp()
{
    struct timeval now;
    char strftime_buf[64];
    struct tm timeinfo;

    gettimeofday(&now, nullptr);
    gmtime_r(&now.tv_sec, &timeinfo);
    strftime(strftime_buf, sizeof(strftime_buf), "%Y-%m-%dT%H:%M:%S.", &timeinfo);
    String timestamp = strftime_buf;
    char buf[10];
    sprintf(buf, "%03lu", static_cast<unsigned long>(now.tv_usec / 1000));

    timestamp += buf;
    timestamp += "Z";

    //Serial.printf("UTC time is: %s\n", timestamp.c_str());
   
    return timestamp;
}

String CTimeHelper::fillUpZeros(int number)
{
    String numberStr = "";
    if (number < 10)
    {
        numberStr += 0;
    }
    numberStr += number;
    return numberStr;
}

std::pair<long, long> CTimeHelper::getHoursAndMinutes()
{
    time_t now;
    struct tm timeinfo;
    time(&now);

    localtime_r(&now, &timeinfo);
    // Serial.printf("Time: %d:%d", timeinfo.tm_hour + 1, timeinfo.tm_min);
    return std::pair<int, int>(timeinfo.tm_hour, timeinfo.tm_min); // todo: timezone
}

long CTimeHelper::secondOfDay()
{
    if (!isTimeSet())
    {
        return -1;
    }
    time_t now;
    struct tm timeinfo;
    time(&now);
    localtime_r(&now, &timeinfo);
    return timeinfo.tm_hour * 3600L + timeinfo.tm_min * 60L + timeinfo.tm_sec;
}

int CTimeHelper::getWeekDay()
{
    time_t now;
    struct tm timeinfo;

    time(&now);

    localtime_r(&now, &timeinfo);
    switch (timeinfo.tm_wday)
    {
    case 0: // Sunday
        // Serial.printf("Weekday: %d", timeinfo.tm_wday);
        return 6;
        break;
    default:
        // Serial.printf("Weekday: %d", timeinfo.tm_wday);
        return timeinfo.tm_wday - 1;
        break;
    }

    return 0;
}