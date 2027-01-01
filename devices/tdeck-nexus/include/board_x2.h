#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <LovyanGFX.hpp>
#include <RadioLib.h>

// Seeed Studio SenseCAP MeshPager X2 Hardware Pinout
// (ESP32-S3R8, 16MB Flash, 8MB OPI PSRAM, Semtech LR2021, ST7789P3 2.0" 320x240, TCA6424A @ 0x22)
// Pinout verified from meshtastic/firmware variants/esp32s3/seeed_mesh_pager_x2/

#define X2_I2C_SDA        17
#define X2_I2C_SCL        18
#define X2_TCA6424_ADDR   0x22
#define X2_EXP_INT_PIN    2

// Display ST7789P3 on SPI2_HOST (dedicated bus, separate from LoRa)
#define X2_TFT_CS         10
#define X2_TFT_MOSI       11
#define X2_TFT_SCK        12
#define X2_TFT_DC         13
#define X2_TFT_BL         46   // Active-HIGH PWM backlight

// Semtech LR2021 (Wio-LR2021) on SPI3_HOST (Arduino default SPI)
#define X2_LORA_SCK       3
#define X2_LORA_MOSI      4
#define X2_LORA_MISO      5
#define X2_LORA_CS        6
#define X2_LORA_DIO1      7    // IRQ (chip DIO8)
#define X2_LORA_BUSY      8
#define X2_LORA_TCXO      3.0f
#define X2_LORA_IRQ_DIO   8

// Battery ADC & Direct Buttons
#define X2_BAT_ADC        1    // ADC1_CH0, 2:1 divider * 1.045
#define X2_BTN_PWR_GPIO   9    // Active-HIGH power/wake button
#define X2_BTN_RET_GPIO   0    // Active-LOW Return button on production revision

// TCA6424A 24-bit I/O Expander Pin Map (Port 0: 0..7, Port 1: 8..15, Port 2: 16..23)
#define X2_EXP_BTN_UP       0
#define X2_EXP_BTN_DOWN     1
#define X2_EXP_BTN_LEFT     2
#define X2_EXP_BTN_RIGHT    3
#define X2_EXP_BTN_CONFIRM  4
#define X2_EXP_BTN_RETURN   5  // Rev1 only (unconnected/low on production rev -> use GPIO 0)
#define X2_EXP_BTN_PWR      6
#define X2_EXP_SD_DET       7
#define X2_EXP_SEN_EN       12
#define X2_EXP_SD_PWR_EN    13
#define X2_EXP_LCD_PWR_EN   14
#define X2_EXP_GNSS_VRTC_EN 15
#define X2_EXP_GNSS_PWR_EN  16
#define X2_EXP_BAT_ADC_EN   17
#define X2_EXP_PA_PWR_EN    18
#define X2_EXP_PWR_HOLD     20 // CRITICAL: keep HIGH to latch battery power
#define X2_EXP_LCD_RST      21
#define X2_EXP_LORA_RST     22
#define X2_EXP_GNSS_RST     23

// Verified Wio-LR2021 RF switch matrix (from SenseCAP BSP ral_lr20xx_bsp.c / rfswitch.h)
static const uint32_t X2_RFSWITCH_PINS[] = {
  RADIOLIB_LR2021_DIO5, RADIOLIB_LR2021_DIO6, RADIOLIB_NC, RADIOLIB_NC, RADIOLIB_NC
};

static const Module::RfSwitchMode_t X2_RFSWITCH_TABLE[] = {
  {LR2021::MODE_STBY,  {LOW,  LOW}},
  {LR2021::MODE_RX,    {HIGH, HIGH}},
  {LR2021::MODE_TX,    {LOW,  HIGH}},
  {LR2021::MODE_RX_HF, {LOW,  HIGH}},
  {LR2021::MODE_TX_HF, {HIGH, HIGH}},
  END_OF_MODE_TABLE,
};

// Minimal zero-dependency TCA6424A driver (regs: 0x00=IN0, 0x04=OUT0, 0x0C=CFG0)
static uint8_t g_x2ExpOut[3] = {0x00, 0x00, 0x00};
static uint8_t g_x2ExpCfg[3] = {0xFF, 0xFF, 0xFF}; // 1 = input, 0 = output
static bool    g_x2ExpReady  = false;
static bool    g_x2P05IsReturn = false;

static bool x2TcaWritePort(uint8_t baseReg, uint8_t port, uint8_t val) {
  Wire.beginTransmission(X2_TCA6424_ADDR);
  Wire.write(uint8_t(baseReg + port));
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

static bool x2TcaReadPort(uint8_t port, uint8_t& outVal) {
  Wire.beginTransmission(X2_TCA6424_ADDR);
  Wire.write(uint8_t(0x00 + port));
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(uint8_t(X2_TCA6424_ADDR), uint8_t(1)) != 1) return false;
  outVal = Wire.read();
  return true;
}

static void x2ExpConfigOutput(uint8_t pin, bool high) {
  uint8_t port = pin >> 3;
  uint8_t mask = uint8_t(1u << (pin & 7));
  if (high) g_x2ExpOut[port] |=  mask;
  else      g_x2ExpOut[port] &= ~mask;
  g_x2ExpCfg[port] &= ~mask;
  x2TcaWritePort(0x04, port, g_x2ExpOut[port]);
  x2TcaWritePort(0x0C, port, g_x2ExpCfg[port]);
}

static void x2ExpWrite(uint8_t pin, bool high) {
  uint8_t port = pin >> 3;
  uint8_t mask = uint8_t(1u << (pin & 7));
  if (high) g_x2ExpOut[port] |=  mask;
  else      g_x2ExpOut[port] &= ~mask;
  x2TcaWritePort(0x04, port, g_x2ExpOut[port]);
}

static void x2ResetRadio() {
  if (!g_x2ExpReady) return;
  x2ExpConfigOutput(X2_EXP_LORA_RST, true);
  x2ExpWrite(X2_EXP_LORA_RST, false);
  delay(10);
  x2ExpWrite(X2_EXP_LORA_RST, true);
  delay(15);
}

static void x2PowerOff() {
  if (!g_x2ExpReady) return;
  x2ExpWrite(X2_EXP_LCD_PWR_EN, false);
  x2ExpWrite(X2_EXP_PA_PWR_EN, false);
  x2ExpWrite(X2_EXP_PWR_HOLD, false);
  delay(100);
}

static void x2BoardEarlyInit() {
  pinMode(X2_BTN_PWR_GPIO, INPUT);
  pinMode(X2_BTN_RET_GPIO, INPUT_PULLUP);
  pinMode(X2_EXP_INT_PIN, INPUT_PULLUP);

  Wire.begin(X2_I2C_SDA, X2_I2C_SCL, 100000);
  Wire.setTimeOut(20);
  delay(15);

  Wire.beginTransmission(X2_TCA6424_ADDR);
  g_x2ExpReady = (Wire.endTransmission() == 0);
  if (!g_x2ExpReady) return;

  // 1. Immediately latch PWR_HOLD high so battery power stays on
  x2ExpConfigOutput(X2_EXP_PWR_HOLD, true);

  // 2. Port 0 buttons stay inputs; detect whether P05 is a Rev1 active-low Return button (idles HIGH)
  uint8_t p0 = 0xFF;
  if (x2TcaReadPort(0, p0)) {
    g_x2P05IsReturn = ((p0 & (1u << X2_EXP_BTN_RETURN)) != 0);
  }

  // 3. Stagger peripheral power rails to limit inrush
  x2ExpConfigOutput(X2_EXP_BAT_ADC_EN, true);
  delay(10);
  x2ExpConfigOutput(X2_EXP_PA_PWR_EN, false);
  x2ExpConfigOutput(X2_EXP_LORA_RST, true);

  // 4. Power on ST7789P3 LCD and pulse reset
  x2ExpConfigOutput(X2_EXP_LCD_PWR_EN, true);
  delay(20);
  x2ExpConfigOutput(X2_EXP_LCD_RST, false);
  delay(20);
  x2ExpWrite(X2_EXP_LCD_RST, true);
  delay(120);

  // 5. Reset Wio-LR2021 radio via expander pin 22
  x2ResetRadio();
}

static float x2ReadBatteryVolts() {
  uint32_t mv = analogReadMilliVolts(X2_BAT_ADC);
  return (mv * 2.0f * 1.045f) / 1000.0f;
}

// LovyanGFX ST7789P3 2.0" 320x240 landscape on dedicated SPI2_HOST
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
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk    = X2_TFT_SCK;
      cfg.pin_mosi    = X2_TFT_MOSI;
      cfg.pin_miso    = -1;
      cfg.pin_dc      = X2_TFT_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl      = X2_TFT_BL;
      cfg.invert      = false;
      cfg.freq        = 5000;
      cfg.pwm_channel = 0;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs           = X2_TFT_CS;
      cfg.pin_rst          = -1;
      cfg.pin_busy         = -1;
      cfg.panel_width      = 240;
      cfg.panel_height     = 320;
      cfg.memory_width     = 240;
      cfg.memory_height    = 320;
      cfg.offset_x         = 0;
      cfg.offset_y         = 0;
      cfg.offset_rotation  = 1; // Landscape with setRotation(0)
      cfg.invert           = true;
      cfg.rgb_order        = false; // ST7789P3 uses standard RGB (MADCTL bit3=0)
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = false;
      _panel.config(cfg);
    }
    setPanel(&_panel);
  }
};

// Poll MeshPager X2 physical D-pad (TCA6424A Port 0) + Return (GPIO 0 / P05).
// Returns handleNavEvent code: 1=UP, 2=DOWN, 3=LEFT, 4=RIGHT, 5=CONFIRM, 7=RETURN, 0=none.
static uint8_t x2PollNavButton() {
  static uint8_t prevMask = 0;
  static uint32_t lastPollMs = 0;
  static uint32_t lastFireMs = 0;
  uint32_t now = millis();
  if ((now - lastPollMs) < 20u) return 0;
  lastPollMs = now;

  uint8_t curMask = 0;
  if (g_x2ExpReady) {
    uint8_t p0 = 0xFF;
    if (x2TcaReadPort(0, p0)) {
      // Active-low buttons on Port 0 bits 0..4 (and 5 on Rev1)
      if ((p0 & (1u << X2_EXP_BTN_UP))      == 0) curMask |= (1u << 0);
      if ((p0 & (1u << X2_EXP_BTN_DOWN))    == 0) curMask |= (1u << 1);
      if ((p0 & (1u << X2_EXP_BTN_LEFT))    == 0) curMask |= (1u << 2);
      if ((p0 & (1u << X2_EXP_BTN_RIGHT))   == 0) curMask |= (1u << 3);
      if ((p0 & (1u << X2_EXP_BTN_CONFIRM)) == 0) curMask |= (1u << 4);
      if (g_x2P05IsReturn && (p0 & (1u << X2_EXP_BTN_RETURN)) == 0) curMask |= (1u << 5);
    }
  }
  if (digitalRead(X2_BTN_RET_GPIO) == LOW) curMask |= (1u << 5);

  uint8_t rising = uint8_t(curMask & ~prevMask);
  prevMask = curMask;
  if (!rising || (now - lastFireMs) < 110u) return 0;
  lastFireMs = now;

  if (rising & (1u << 0)) return 1; // UP
  if (rising & (1u << 1)) return 2; // DOWN
  if (rising & (1u << 2)) return 3; // LEFT
  if (rising & (1u << 3)) return 4; // RIGHT
  if (rising & (1u << 4)) return 5; // CONFIRM
  if (rising & (1u << 5)) return 7; // RETURN / BACK
  return 0;
}
