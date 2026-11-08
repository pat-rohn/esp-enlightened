#ifndef ALARM_TRIGGER_H
#define ALARM_TRIGGER_H

// Decides when a scheduled alarm fires: once in its minute. A sunrise stopped
// by the button, or one shorter than a minute, would otherwise start again on
// the next pass until the minute is over.
class AlarmTrigger
{
public:
    // Call on every pass with the time now. `alarmDue` means the alarm is
    // active today and its time is this minute.
    bool shouldFire(int weekday, int hours, int minutes, bool alarmDue)
    {
        const int minuteOfWeek = weekday * 24 * 60 + hours * 60 + minutes;
        if (minuteOfWeek != m_Minute)
        {
            m_Minute = minuteOfWeek;
            m_FiredThisMinute = false;
        }
        if (!alarmDue || m_FiredThisMinute)
        {
            return false;
        }
        m_FiredThisMinute = true;
        return true;
    }

private:
    int m_Minute = -1;
    bool m_FiredThisMinute = false;
};

#endif
