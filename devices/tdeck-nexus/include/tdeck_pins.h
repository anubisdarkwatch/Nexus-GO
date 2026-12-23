#pragma once

#include <LovyanGFX.hpp>

// Official LilyGO T-Deck / T-Deck Plus Pinout
#define TDECK_POWERON   10   // MUST be set HIGH at boot (powers TFT, KB, LoRa, GPS)
#define TDECK_SPI_SCK   40
#define TDECK_SPI_MISO  38
#define TDECK_SPI_MOSI  41

// Shared SPI2 Chip Select pins (ALL HIGH before SPI.begin!)
#define TDECK_TFT_CS    12
#define TDECK_TFT_DC    11
#define TDECK_TFT_BL    42
#define TDECK_SD_CS     39
#define TDECK_LORA_CS    9

// Semtech SX1262 LoRa Radio
#define TDECK_LORA_BUSY 13
#define TDECK_LORA_RST  17
#define TDECK_LORA_DIO1 45
#define TDECK_LORA_TCXO 1.8f

// Shared I2C Bus (ESP32-C3 QWERTY Keyboard @ 0x55 + GT911 Touch @ 0x5D/0x14)
#define TDECK_I2C_SDA   18
#define TDECK_I2C_SCL    8
#define TDECK_KB_ADDR   0x55

// Hall-effect Trackball + Center Click (GPIO0)
#define TDECK_TB_UP      3
#define TDECK_TB_DOWN   15
#define TDECK_TB_LEFT    1
#define TDECK_TB_RIGHT   2
#define TDECK_TB_CLICK   0

// Battery ADC
#define TDECK_BAT_ADC    4

class LGFX_TDeck : public lgfx::LGFX_Device {
  lgfx::Bus_SPI      _bus;
  lgfx::Light_PWM    _light;
  lgfx::Panel_ST7789 _panel;
public:
  LGFX_TDeck() {
    {
      auto cfg = _bus.config();
      cfg.spi_host    = SPI2_HOST;
      cfg.spi_mode    = 0;
      cfg.freq_write  = 40000000;
      cfg.freq_read   = 16000000;
      cfg.spi_3wire   = false;
      cfg.use_lock    = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk    = TDECK_SPI_SCK;
      cfg.pin_mosi    = TDECK_SPI_MOSI;
      cfg.pin_miso    = TDECK_SPI_MISO;
      cfg.pin_dc      = TDECK_TFT_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl      = TDECK_TFT_BL;
      cfg.invert      = false;
      cfg.freq        = 12000;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs           = TDECK_TFT_CS;
      cfg.pin_rst          = -1;
      cfg.pin_busy         = -1;
      cfg.panel_width      = 240;
      cfg.panel_height     = 320;
      cfg.memory_width     = 240;
      cfg.memory_height    = 320;
      cfg.offset_x         = 0;
      cfg.offset_y         = 0;
      cfg.offset_rotation  = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = true;
      cfg.invert           = true;
      cfg.rgb_order        = false;
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = true;
      _panel.config(cfg);
    }
    setPanel(&_panel);
  }
};
