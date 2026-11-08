#ifndef LIGHT_COMMAND_H
#define LIGHT_COMMAND_H

#include <ArduinoJson.h>

// A Home Assistant JSON light command, for example
// {"state":"ON","brightness":40,"color":{"r":140,"g":249,"b":255}}.
// Anything absent stays as it is on the strip. Numbers are clamped: a
// Home Assistant set up without brightness_scale: 100 sends up to 255.
struct LightCommand
{
    bool hasState = false;
    bool on = false;
    bool hasBrightness = false;
    int brightness = 0;
    bool hasColor = false;
    int red = 0;
    int green = 0;
    int blue = 0;
};

namespace light_command_detail
{
    inline int clamped(JsonVariantConst value, int max)
    {
        const double number = value.as<double>();
        return number < 0.0 ? 0 : number > max ? max : static_cast<int>(number);
    }
}

// False for anything that is not a JSON object, or that asks for nothing.
inline bool parseLightCommand(const char *payload, LightCommand &command)
{
    JsonDocument doc;
    if (deserializeJson(doc, payload) != DeserializationError::Ok || !doc.is<JsonObject>())
    {
        return false;
    }
    command = LightCommand();
    const char *state = doc["state"].as<const char *>();
    if (state != nullptr && (strcmp(state, "ON") == 0 || strcmp(state, "OFF") == 0))
    {
        command.hasState = true;
        command.on = strcmp(state, "ON") == 0;
    }
    if (doc["brightness"].is<double>())
    {
        command.hasBrightness = true;
        command.brightness = light_command_detail::clamped(doc["brightness"], 100);
    }
    const JsonVariantConst color = doc["color"];
    if (color["r"].is<double>() && color["g"].is<double>() && color["b"].is<double>())
    {
        command.hasColor = true;
        command.red = light_command_detail::clamped(color["r"], 255);
        command.green = light_command_detail::clamped(color["g"], 255);
        command.blue = light_command_detail::clamped(color["b"], 255);
    }
    return command.hasState || command.hasBrightness || command.hasColor;
}

#endif
