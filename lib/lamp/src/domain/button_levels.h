#ifndef BUTTON_LEVELS_H
#define BUTTON_LEVELS_H

enum class light_level
{
    off = 0,
    low = 1,
    medium = 2,
    high = 3
};

// What a press of button 1 does: off, low, medium, high, off. A press after a
// pause turns a lit strip off rather than stepping up.
inline light_level nextLightLevel(light_level current, bool stripIsOff, bool pauseIsOver)
{
    if (stripIsOff || current == light_level::off)
    {
        return light_level::low;
    }
    if (pauseIsOver)
    {
        return light_level::off;
    }
    switch (current)
    {
    case light_level::low:
        return light_level::medium;
    case light_level::medium:
        return light_level::high;
    default:
        return light_level::off;
    }
}

#endif
