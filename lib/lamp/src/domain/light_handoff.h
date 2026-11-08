#ifndef LIGHT_HANDOFF_H
#define LIGHT_HANDOFF_H

#include <Arduino.h>
#include "task_lock.h"

// The light as the web task sees it. Web handlers must not touch the strip or
// the MQTT client, which belong to loop(): they validate a request and leave it
// here, and loop() applies it on its next pass. loop() also publishes what the
// strip is doing, so a handler can answer without reading the strip.
struct LightValues
{
    int red = 0;
    int green = 0;
    int blue = 0;
    double brightness = 0.0; // percent
    int mode = 0;
    const char *owner = "";
};

int brightnessPercent(double brightness);

class LightHandoff
{
public:
    // A request is always the user's, so it carries `requestOwner` once applied.
    LightHandoff(int minMode, int maxMode, const char *requestOwner);

    // Any task. Merges a partial request onto the request still waiting, or else
    // onto the published state. `answer` is a complete light with a Message: the
    // requested state, or the unchanged one with the reason for a refusal.
    bool request(const String &body, String &answer);
    // Any task. What the light is, or is about to be.
    LightValues current();

    // loop() only. Hands over the waiting request, if any.
    bool take(LightValues &values);
    // loop() only. What the strip is doing now. Ignored while a request waits,
    // so a read does not go back to the old state in between.
    void publish(const LightValues &values);

private:
    String answerFor(const LightValues &values, const String &message) const;

    const int m_MinMode;
    const int m_MaxMode;
    const char *const m_RequestOwner;
    TaskMutex m_Mutex;
    LightValues m_Published;
    LightValues m_Pending;
    bool m_HasPending = false;
};

#endif
