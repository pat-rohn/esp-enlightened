#include "watersensor.h"
#include <Arduino.h>
/*



*/

namespace watersensor
{
    // Written by the interrupt; each is one aligned 32-bit word.
    volatile uint32_t clickCounter = 0;
    volatile uint32_t lastClickTime = 0;

    uint32_t lastClickCount = 0;

    double getClicks()
    {
        const uint32_t count = clickCounter;
        double clicks = count - lastClickCount;
        lastClickCount = count;
        return clicks;
    }

    // No Serial in here: it can crash the ESP32, for instance when a click
    // arrives during a flash write.
    IRAM_ATTR void detectRainClick()
    {
        const uint32_t now = millis();
        if (now - lastClickTime < 250)
        {
            return;
        }
        lastClickTime = now;
        clickCounter = clickCounter + 1;
    }

    void start(uint8_t pin)
    {
        Serial.print("Water Sensor on pin: ");
        Serial.println(pin);
        pinMode(pin, INPUT);
        attachInterrupt(digitalPinToInterrupt(pin), detectRainClick, RISING);
    }

    double getFactor()
    {
        double areaX = 0.110;
        double areaY = 0.055;
        double testVolume = 0.2;
        double clicks = 200; // test1 188
        return 1.0 / (clicks / testVolume / (areaX * areaY));
    }

};
