#ifndef LIGHT_COMMAND_H
#define LIGHT_COMMAND_H

#include <ArduinoJson.h>
#include <cstring>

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
    // One of the light_effect modes.
    bool hasEffect = false;
    int effectMode = 0;
};

// The strip's animated modes as Home Assistant effects. The numbers are
// LedStrip::LEDModes (mqtt_events.cpp checks they still agree). "solid" is
// the plain light, so HA can leave an animation again. The sunrise is not an
// effect: the alarm runs it.
namespace light_effect
{
    constexpr int kModeOn = 0;
    constexpr int kModeOff = 1;
    constexpr int kModeCampfire = 2;
    constexpr int kModeColorful = 3;
    constexpr int kModeSunrise = 4;
    constexpr int kModePulse = 5;

    struct Effect
    {
        const char *name;
        int mode;
    };
    constexpr Effect kEffects[] = {
        {"solid", kModeOn},
        {"campfire", kModeCampfire},
        {"colorful", kModeColorful},
        {"pulse", kModePulse},
    };

    // nullptr for off and sunrise.
    inline const char *nameOf(int mode)
    {
        for (const Effect &effect : kEffects)
        {
            if (effect.mode == mode)
            {
                return effect.name;
            }
        }
        return nullptr;
    }

    inline bool modeOf(const char *name, int &mode)
    {
        if (name == nullptr)
        {
            return false;
        }
        for (const Effect &effect : kEffects)
        {
            if (strcmp(effect.name, name) == 0)
            {
                mode = effect.mode;
                return true;
            }
        }
        return false;
    }

    // The mode after a command, from the mode now. "ON" alone keeps a running
    // animation (HA sends it with every brightness or colour change) and only
    // turns an off light to solid.
    inline int nextMode(int current, bool hasState, bool on, bool hasEffect, int effectMode)
    {
        if (hasState && !on)
        {
            return kModeOff;
        }
        if (hasEffect)
        {
            return effectMode;
        }
        if (hasState && on && (current == kModeOff || current == kModeSunrise))
        {
            return kModeOn;
        }
        return current;
    }
}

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
    if (light_effect::modeOf(doc["effect"].as<const char *>(), command.effectMode))
    {
        command.hasEffect = true;
    }
    return command.hasState || command.hasBrightness || command.hasColor || command.hasEffect;
}

#endif
