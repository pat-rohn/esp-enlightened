#include "light_handoff.h"

#include <ArduinoJson.h>

int brightnessPercent(double brightness)
{
    return static_cast<int>(brightness + 0.5);
}

LightHandoff::LightHandoff(int minMode, int maxMode, const char *requestOwner)
    : m_MinMode(minMode), m_MaxMode(maxMode), m_RequestOwner(requestOwner)
{
}

String LightHandoff::answerFor(const LightValues &values, const String &message) const
{
    // [M13] Built with ArduinoJson so a Message containing '"' or '\' can't
    // produce invalid JSON.
    JsonDocument doc;
    doc["Red"] = values.red;
    doc["Green"] = values.green;
    doc["Blue"] = values.blue;
    doc["Brightness"] = brightnessPercent(values.brightness);
    doc["Mode"] = values.mode;
    doc["Owner"] = values.owner;
    doc["Message"] = message;
    String result;
    serializeJson(doc, result);
    return result;
}

bool LightHandoff::request(const String &body, String &answer)
{
    LightValues next = current();

    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, body.c_str());
    if (err.code() != DeserializationError::Code::Ok)
    {
        Serial.printf("Failed to parse (%d): %s \n", err.code(), body.c_str());
        answer = answerFor(next, "Error: Failed to parse input");
        return false;
    }
    if (!doc.is<JsonObject>())
    {
        answer = answerFor(next, "Error: body must be a JSON object");
        return false;
    }

    // Partial, like the configuration write: an absent field keeps its value. A
    // brightness slider should not have to restate the colour, and requiring
    // the full set is what made every client hold a complete mirror of the
    // strip's state just to change one number.
    const LightValues unchanged = next;
    struct Field
    {
        const char *name;
        int *target;
    };
    const Field fields[] = {
        {"Mode", &next.mode}, {"Red", &next.red}, {"Green", &next.green}, {"Blue", &next.blue}};
    for (const Field &field : fields)
    {
        const JsonVariantConst value = doc[field.name];
        if (value.isNull())
        {
            continue;
        }
        // is<double>() is true for any JSON number and false for strings and
        // bools, so "abc" is refused rather than quietly becoming 0.
        if (!value.is<double>())
        {
            answer = answerFor(unchanged, String("Error: invalid ") + field.name);
            return false;
        }
        *field.target = value.as<int>();
    }

    const JsonVariantConst brightnessValue = doc["Brightness"];
    if (!brightnessValue.isNull())
    {
        if (!brightnessValue.is<double>())
        {
            answer = answerFor(unchanged, "Error: invalid Brightness");
            return false;
        }
        next.brightness = brightnessValue.as<double>();
    }

    if (next.mode < m_MinMode || next.mode > m_MaxMode)
    {
        answer = answerFor(unchanged, "Error: Mode out of range");
        return false;
    }
    if (next.brightness < 0.0 || next.brightness > 100.0)
    {
        answer = answerFor(unchanged, "Error: Brightness out of range");
        return false;
    }
    if (next.red < 0 || next.red > 255 || next.green < 0 || next.green > 255 ||
        next.blue < 0 || next.blue > 255)
    {
        answer = answerFor(unchanged, "Error: RGB value out of range");
        return false;
    }

    next.owner = m_RequestOwner;
    String message = "Success";
    if (doc["Message"].is<const char *>())
    {
        const String text = doc["Message"].as<const char *>();
        if (!(text == "Success"))
        {
            message = "Success - " + text;
        }
    }
    answer = answerFor(next, message);

    TaskLock lock(m_Mutex);
    m_Pending = next;
    m_HasPending = true;
    return true;
}

LightValues LightHandoff::current()
{
    TaskLock lock(m_Mutex);
    return m_HasPending ? m_Pending : m_Published;
}

bool LightHandoff::take(LightValues &values)
{
    TaskLock lock(m_Mutex);
    if (!m_HasPending)
    {
        return false;
    }
    values = m_Pending;
    m_Published = m_Pending;
    m_HasPending = false;
    return true;
}

void LightHandoff::publish(const LightValues &values)
{
    TaskLock lock(m_Mutex);
    if (!m_HasPending)
    {
        m_Published = values;
    }
}
