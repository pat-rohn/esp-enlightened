#include "button_inputs.h"
#include "domain/deadline.h"

namespace button_inputs
{
    // Not armed at start: a button counts only after it has been seen released
    // (HIGH) once. A pin that reads LOW while the board boots -- pull-up not
    // settled, or nothing pulling it up -- used to count as a press, so every
    // restart dimmed the light (button 1) and toggled the relay (button 2).
    Button button1 = {-1, false, 0, false, false};
    Button button2 = {-1, false, 0, false, false};

    // Polled instead of edge-interrupt driven: a press is only accepted when the
    // pin reads LOW on every sample for stableTime. Any HIGH sample restarts the
    // timer, so short EMI spikes are ignored.
    static void poll(Button &b, unsigned long now)
    {
        if (b.pin <= 0)
        {
            return;
        }
        if (digitalRead(b.pin) != LOW)
        {
            b.lowActive = false;
            b.armed = true;
            return;
        }
        if (!b.lowActive)
        {
            b.lowActive = true;
            b.lowSince = now;
            return;
        }
        if (b.armed && !b.pressed && now - b.lowSince >= stableTime)
        {
            b.pressed = true;
            b.armed = false; // must be released before the next press
        }
    }

    void update()
    {
        unsigned long now = millis();
        poll(button1, now);
        poll(button2, now);
    }

    void start()
    {
        Serial.printf("Button 1: %d  -  Button 2: %d \n", button1.pin, button2.pin);
        for (Button *b : {&button1, &button2})
        {
            b->pressed = false;
            b->lowActive = false;
            b->armed = false;
        }
        if (button1.pin > 0)
        {
            pinMode(button1.pin, INPUT);
        }
        if (button2.pin > 0)
        {
            pinMode(button2.pin, INPUT);
        }
    }
}
