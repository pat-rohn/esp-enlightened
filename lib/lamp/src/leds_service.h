#ifndef LED_SERVICE_H
#define LED_SERVICE_H

#include <Arduino.h>

#include "domain/light_handoff.h"
#include "ledstrip.h"

class CLEDService
{
public:
    explicit CLEDService(LedStrip *ledStrip);

    // Any task.
    bool request(const String &body, String &answer) { return m_Handoff.request(body, answer); }
    LightValues current() { return m_Handoff.current(); }

    // loop() only, on every pass: applies a waiting request to the strip, then
    // publishes what the strip is doing.
    void update();

private:
    LightValues readStrip() const;

    LedStrip *m_LedStrip;
    LightHandoff m_Handoff;
};

#endif
