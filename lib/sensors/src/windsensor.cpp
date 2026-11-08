#include "windsensor.h"
#include "domain/wind_peak.h"
#include <Arduino.h>
/*



*/

namespace windsensor
{
    // Written by the interrupt. Each is one aligned 32-bit word, so a read is
    // never torn; losing a click to a read-and-reset does not matter here.
    volatile uint32_t clickCounter = 0;
    volatile uint32_t lastClickTime = 0;
    volatile uint32_t clicksSincePeakSample = 0;
    volatile uint32_t lastPeakSampleTime = 0;
    volatile uint32_t shortestPeakInterval = kNoPeakInterval;

    unsigned long lastTime = 0;
    unsigned long lastClickCount = 0;

    double getValue()
    {
        return getFactor() * clickCounter;
    }

    double getClicks()
    {
        return clickCounter;
    }

    std::pair<double, double> getSpeed()
    {
        const uint32_t clicks = clickCounter;
        double diff = (clicks - lastClickCount) * getFactor();
        double diffTime = (millis() - lastTime) / 1000.0;
        lastClickCount = clicks;
        lastTime = millis();
        std::pair<double, double> res = std::make_pair(diff / diffTime, getPeak());
        shortestPeakInterval = kNoPeakInterval;
        return res;
    }

    double getPeak()
    {
        return peakSpeed(shortestPeakInterval, getFactor());
    }

    // No Serial and no floating point in here: either can crash on the ESP32,
    // for instance when a click arrives during a flash write.
    IRAM_ATTR void detectsChange()
    {
        const uint32_t now = millis();
        if (now - lastClickTime < 50)
        {
            return;
        }

        lastClickTime = now;
        clickCounter = clickCounter + 1;
        clicksSincePeakSample = clicksSincePeakSample + 1;
        if (clicksSincePeakSample >= kClicksPerPeakSample)
        {
            const uint32_t interval = now - lastPeakSampleTime;
            if (interval < shortestPeakInterval)
            {
                shortestPeakInterval = interval;
            }
            clicksSincePeakSample = 0;
            lastPeakSampleTime = now;
        }
    }

    void start(uint8_t pin)
    {
        Serial.print("Start windsensor with pin:  ");
        Serial.println(pin);
        pinMode(pin, INPUT);
        lastPeakSampleTime = millis();
        lastTime = millis();
        attachInterrupt(digitalPinToInterrupt(pin), detectsChange, RISING);
    }

    double getFactor()
    {
        return 1 / 50.0;
    }

};
