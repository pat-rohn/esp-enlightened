#ifndef DISPLAY_PANEL_H
#define DISPLAY_PANEL_H

#if ENABLE_DISPLAY

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#include "domain/configuration.h"

namespace display
{
    // ILI9341V of the MOD-LCD2.8RTP, set up at runtime from the stored pins
    // so one firmware image serves every wiring. UEXT carries no MISO and no
    // reset line: the panel is write-only and reset by software.
    class CPanel : public lgfx::LGFX_Device
    {
    public:
        explicit CPanel(const configuration::DisplaySettings &settings);

    private:
        lgfx::Panel_ILI9341 m_Panel;
        lgfx::Bus_SPI m_Bus;
    };
}

#endif

#endif
