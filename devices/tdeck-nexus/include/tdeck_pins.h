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

// Exact LilyGO T-Deck Plus 2.8" IPS ST7789V init registers (matches stock Deck.nx)
class Panel_TDeckST7789 : public lgfx::Panel_ST7789 {
protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t list0[] = {
      CMD_PORCTRL,    5, 0x0C, 0x0C, 0x00, 0x33, 0x33,
      CMD_GCTRL,      1, 0x75,
      CMD_VCOMS,      1, 0x1A,
      CMD_LCMCTRL,    1, 0x2C,
      CMD_VDVVRHEN,   1, 0x01,
      CMD_VRHS,       1, 0x13,
      CMD_VDVSET,     1, 0x20,
      CMD_FRCTR2,     1, 0x0F,
      CMD_PWCTRL1,    2, 0xA4, 0xA1,
      CMD_PVGAMCTRL, 14, 0xD0, 0x09, 0x0F, 0x08, 0x07, 0x14, 0x37,
                         0x44, 0x4D, 0x38, 0x15, 0x16, 0x2C, 0x3E,
      CMD_NVGAMCTRL, 14, 0xD0, 0x0D, 0x14, 0x0D, 0x0D, 0x09, 0x38,
                         0x44, 0x4E, 0x3A, 0x17, 0x18, 0x2F, 0x30,
      CMD_SLPOUT,     0 + CMD_INIT_DELAY, 120,
      CMD_IDMOFF,     0,
      CMD_DISPON,     0,
      0xFF, 0xFF,
    };
    return (listno == 0) ? list0 : nullptr;
  }
};

class LGFX_TDeck : public lgfx::LGFX_Device {
  lgfx::Bus_SPI      _bus;
  Panel_TDeckST7789  _panel;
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
      cfg.rgb_order        = true;
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = true;
      _panel.config(cfg);
    }
    setPanel(&_panel);
  }
};

// Official LilyGO T-Deck 16-step single-wire backlight controller (AW9364/SGM31323 on GPIO42)
// Holding solid HIGH after reset = true 100% hardware brightness (no LEDC PWM dimming glitches).
static inline void tdeckSetBacklightLevel(uint8_t idx0to3) {
  static constexpr uint8_t STEPS[4] = {3, 7, 11, 16};
  uint8_t step = STEPS[idx0to3 & 3];
  pinMode(TDECK_TFT_BL, OUTPUT);
  // Reset controller (>= 2.5 ms LOW)
  digitalWrite(TDECK_TFT_BL, LOW);
  delay(3);
  // Enter max brightness (step 16)
  digitalWrite(TDECK_TFT_BL, HIGH);
  delayMicroseconds(30);
  // Step down (16 - step) times; Level 4 sends 0 pulses -> solid HIGH 100% max
  uint8_t pulses = 16 - step;
  for (uint8_t i = 0; i < pulses; ++i) {
    digitalWrite(TDECK_TFT_BL, LOW);
    delayMicroseconds(2);
    digitalWrite(TDECK_TFT_BL, HIGH);
    delayMicroseconds(2);
  }
}
