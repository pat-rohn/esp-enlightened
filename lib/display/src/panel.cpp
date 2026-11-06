#include "panel.h"

#if ENABLE_DISPLAY

namespace display
{
    CPanel::CPanel(const configuration::DisplaySettings &settings)
    {
        auto bus = m_Bus.config();
#if CONFIG_IDF_TARGET_ESP32
        bus.spi_host = VSPI_HOST;
#else
        bus.spi_host = SPI2_HOST;
#endif
        bus.spi_mode = 0;
        // 40 MHz is within the ILI9341 write timing; drop to 27 MHz if long
        // wires show garbage.
        bus.freq_write = 40000000;
        bus.freq_read = 16000000;
        bus.spi_3wire = false;
        bus.use_lock = true;
        bus.dma_channel = SPI_DMA_CH_AUTO;
        bus.pin_sclk = settings.SCK;
        bus.pin_mosi = settings.MOSI;
        bus.pin_miso = -1;
        bus.pin_dc = settings.DC;
        m_Bus.config(bus);
        m_Panel.setBus(&m_Bus);

        auto panel = m_Panel.config();
        panel.pin_cs = settings.CS;
        panel.pin_rst = -1;
        panel.pin_busy = -1;
        panel.panel_width = 240;
        panel.panel_height = 320;
        panel.offset_x = 0;
        panel.offset_y = 0;
        panel.offset_rotation = 0;
        panel.readable = false;
        panel.invert = false;
        panel.rgb_order = false;
        panel.dlen_16bit = false;
        panel.bus_shared = false;
        m_Panel.config(panel);

        setPanel(&m_Panel);
    }
}

#endif
