#pragma once

// Board support for the classic yellow CYD, ESP32-2432S028 two-USB
// revision (Martin's two identical Heemol boards, identified from his
// photo 2026-12-18):
//   original ESP32, 4 MB flash, no PSRAM, 2.8" 240x320 display,
//   resistive XPT2046 touch, RGB LED, LDR, speaker amp, microSD.
//   No battery charger, no battery sense: powered from a power bank
//   or phone charger over USB (Martin's choice, 2026-12-18).
//   The USB-C port has no CC resistors: A-to-C cable only.
//
// Display controller on the two-USB revision is usually ST7789, BGR
// colour order, inversion OFF (the CYD community's known-good config
// for this revision; some batches differ). If the bring-up screen
// looks like a photographic negative, flip cfg.invert below; if it
// stays white, the panel is likely ILI9341 and the panel class
// changes.

#include <LovyanGFX.hpp>

namespace board {

// Display (HSPI)
constexpr int PIN_TFT_SCLK = 14;
constexpr int PIN_TFT_MOSI = 13;
constexpr int PIN_TFT_MISO = 12;
constexpr int PIN_TFT_DC = 2;
constexpr int PIN_TFT_CS = 15;
constexpr int PIN_TFT_BL = 21;  // backlight, high = on

// Resistive touch (XPT2046, own pins, bit-banged by LovyanGFX)
constexpr int PIN_TOUCH_CLK = 25;
constexpr int PIN_TOUCH_MOSI = 32;
constexpr int PIN_TOUCH_MISO = 39;
constexpr int PIN_TOUCH_CS = 33;
constexpr int PIN_TOUCH_IRQ = 36;

// Misc on-board bits
constexpr int PIN_LED_R = 4;   // RGB LED, active low
constexpr int PIN_LED_G = 16;
constexpr int PIN_LED_B = 17;
constexpr int PIN_LDR = 34;    // light sensor, input only
constexpr int PIN_SPEAKER = 26;

class Display : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 panel_;
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;
  lgfx::Touch_XPT2046 touch_;

 public:
  Display() {
    {
      auto cfg = bus_.config();
      cfg.spi_host = HSPI_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = PIN_TFT_SCLK;
      cfg.pin_mosi = PIN_TFT_MOSI;
      cfg.pin_miso = PIN_TFT_MISO;
      cfg.pin_dc = PIN_TFT_DC;
      bus_.config(cfg);
      panel_.setBus(&bus_);
    }
    {
      auto cfg = panel_.config();
      cfg.pin_cs = PIN_TFT_CS;
      cfg.pin_rst = -1;  // panel resets with the board
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 320;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 16;  // ST7789 two-USB value
      cfg.dummy_read_bits = 1;
      cfg.readable = true;
      cfg.invert = false;    // two-USB ST7789: inversion off
      cfg.rgb_order = false; // BGR
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      panel_.config(cfg);
    }
    {
      auto cfg = light_.config();
      cfg.pin_bl = PIN_TFT_BL;
      cfg.invert = false;
      cfg.freq = 44100;
      cfg.pwm_channel = 7;
      light_.config(cfg);
      panel_.setLight(&light_);
    }
    {
      auto cfg = touch_.config();
      cfg.x_min = 240;
      cfg.x_max = 3800;
      cfg.y_min = 3700;  // Y raw axis runs opposite on this board
      cfg.y_max = 200;
      cfg.pin_int = PIN_TOUCH_IRQ;
      cfg.bus_shared = false;
      cfg.offset_rotation = 2;  // two-USB touch orientation
      cfg.spi_host = -1;  // own pins, clocked by hand
      cfg.freq = 1000000;
      cfg.pin_sclk = PIN_TOUCH_CLK;
      cfg.pin_mosi = PIN_TOUCH_MOSI;
      cfg.pin_miso = PIN_TOUCH_MISO;
      cfg.pin_cs = PIN_TOUCH_CS;
      touch_.config(cfg);
      panel_.setTouch(&touch_);
    }
    setPanel(&panel_);
  }
};

}  // namespace board
