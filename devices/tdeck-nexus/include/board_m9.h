#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <LovyanGFX.hpp>
#include <RadioLib.h>

// Elecrow ThinkNode M9 Hardware Pinout (ESP32-S3-R8, 16MB Flash, 8MB OPI PSRAM)
#define M9_VEXT_EN       18   // LOW = power on peripherals
#define M9_SPI_SCK       40
#define M9_SPI_MISO      38
#define M9_SPI_MOSI      47

// Shared SPI Chip Selects (ALL HIGH before SPI.begin!)
#define M9_TFT_CS        16
#define M9_TFT_DC        15
#define M9_TFT_RST       14
#define M9_TFT_BL        17   // Inverted PWM backlight (LOW = on)
#define M9_SD_CS         48
#define M9_LORA_CS       39

// Semtech LR1110 Radio
#define M9_LORA_BUSY     41
#define M9_LORA_DIO1     42
#define M9_LORA_RST      45
#define M9_LORA_TCXO     3.3f

// STC8H 37-key QWERTY Keypad (I2C0)
#define M9_I2C_SDA       20
#define M9_I2C_SCL       21
#define M9_KB_INT        12   // Idle LOW, rising edge on key press
#define M9_KB_LED        46
#define M9_KB_ADDR_V1    0x6C
#define M9_KB_ADDR_V2    0x6D

// Piezo Buzzer & Battery & GPS
#define M9_BUZZER_PIN    9
#define M9_BAT_ADC       13
#define M9_GPS_EN        11
#define M9_GPS_SLEEP_INT 10

static const uint32_t M9_RFSWITCH_PINS[] = {
  RADIOLIB_LR11X0_DIO5, RADIOLIB_LR11X0_DIO6, RADIOLIB_NC, RADIOLIB_NC, RADIOLIB_NC
};

static const Module::RfSwitchMode_t M9_RFSWITCH_TABLE[] = {
  {LR11x0::MODE_STBY,  {LOW,  LOW}},
  {LR11x0::MODE_RX,    {HIGH, LOW}},
  {LR11x0::MODE_TX,    {HIGH, HIGH}},
  {LR11x0::MODE_TX_HP, {LOW,  HIGH}},
  {LR11x0::MODE_TX_HF, {LOW,  LOW}},
  {LR11x0::MODE_GNSS,  {LOW,  LOW}},
  {LR11x0::MODE_WIFI,  {LOW,  LOW}},
  END_OF_MODE_TABLE,
};

// LovyanGFX ST7789 2.4" 320x240 landscape (shares SPI2 with LR1110, DMA=0 for RadioLib safety)
class LGFX_Board : public lgfx::LGFX_Device {
  lgfx::Bus_SPI      _bus;
  lgfx::Light_PWM    _light;
  lgfx::Panel_ST7789 _panel;
public:
  LGFX_Board() {
    {
      auto cfg = _bus.config();
      cfg.spi_host    = SPI2_HOST;
      cfg.spi_mode    = 0;
      cfg.freq_write  = 40000000;
      cfg.freq_read   = 16000000;
      cfg.spi_3wire   = false;
      cfg.use_lock    = true;
      cfg.dma_channel = 0; // CPU/FIFO transfers so shared Arduino SPI2 RadioLib never stalls
      cfg.pin_sclk    = M9_SPI_SCK;
      cfg.pin_mosi    = M9_SPI_MOSI;
      cfg.pin_miso    = M9_SPI_MISO;
      cfg.pin_dc      = M9_TFT_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl      = M9_TFT_BL;
      cfg.invert      = true; // ThinkNode M9 active-low backlight
      cfg.freq        = 44000;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs           = M9_TFT_CS;
      cfg.pin_rst          = M9_TFT_RST;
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

// STC8H I2C Keypad state
static volatile bool g_m9KbIrq = false;
static uint8_t g_m9KbAddr = 0;
static bool g_m9Muted = false;
static uint32_t g_m9KbLightOffMs = 0;

static void IRAM_ATTR onM9KbInt() { g_m9KbIrq = true; }

static void m9BoardEarlyInit() {
  pinMode(M9_VEXT_EN, OUTPUT);
  digitalWrite(M9_VEXT_EN, LOW);
  delay(50);

  pinMode(M9_LORA_CS, OUTPUT); digitalWrite(M9_LORA_CS, HIGH);
  pinMode(M9_SD_CS, OUTPUT);   digitalWrite(M9_SD_CS, HIGH);
  pinMode(M9_TFT_CS, OUTPUT);  digitalWrite(M9_TFT_CS, HIGH);
  pinMode(M9_GPS_SLEEP_INT, OUTPUT); digitalWrite(M9_GPS_SLEEP_INT, HIGH);
  pinMode(M9_BUZZER_PIN, OUTPUT);    digitalWrite(M9_BUZZER_PIN, LOW);
  pinMode(M9_KB_LED, OUTPUT);        digitalWrite(M9_KB_LED, LOW);
  pinMode(M9_KB_INT, INPUT);
  delay(80);
}

static void m9InitKeypad() {
  Wire.begin(M9_I2C_SDA, M9_I2C_SCL, 100000);
  for (uint8_t a : {(uint8_t)M9_KB_ADDR_V2, (uint8_t)M9_KB_ADDR_V1}) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      g_m9KbAddr = a;
      break;
    }
  }
  if (g_m9KbAddr) {
    // Configure long-press threshold (700 ms)
    Wire.beginTransmission(g_m9KbAddr);
    Wire.write(uint8_t(0x03));
    Wire.write(uint8_t((700 >> 8) & 0xFF));
    Wire.write(uint8_t(700 & 0xFF));
    Wire.endTransmission();
    attachInterrupt(digitalPinToInterrupt(M9_KB_INT), onM9KbInt, RISING);
  }
}

static uint8_t m9PollRawKey() {
  if (g_m9KbLightOffMs && millis() >= g_m9KbLightOffMs) {
    digitalWrite(M9_KB_LED, LOW);
    g_m9KbLightOffMs = 0;
  }
  if (!g_m9KbAddr || (!g_m9KbIrq && !digitalRead(M9_KB_INT))) return 0;
  g_m9KbIrq = false;
  Wire.beginTransmission(g_m9KbAddr);
  Wire.write(uint8_t(0x01));
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom(g_m9KbAddr, uint8_t(1)) != 1) return 0;
  uint8_t c = Wire.read();
  if (c == 0 || c == 0xFF || c == 0x88) return 0;
  digitalWrite(M9_KB_LED, HIGH);
  g_m9KbLightOffMs = millis() + 4000u;
  return c;
}

static void m9Beep(uint16_t freq, uint16_t ms) {
  if (g_m9Muted) return;
  tone(M9_BUZZER_PIN, freq, ms);
}
