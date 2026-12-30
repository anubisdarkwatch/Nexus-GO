#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <LovyanGFX.hpp>

// Seeed Studio Wio Tracker L2 Pro Hardware Pinout (ESP32-S3, 16MB Flash, 8MB OPI PSRAM)
#define L2_I2C_SDA       47
#define L2_I2C_SCL       48
#define L2_PCA9555_ADDR  0x21
#define L2_LP5814_ADDR   0x2C
#define L2_ADS1115_ADDR  0x48
#define L2_GT911_ADDR    0x5D

// SX1262 LoRa Radio (SPI2)
#define L2_LORA_SCK      4
#define L2_LORA_MISO     5
#define L2_LORA_MOSI     6
#define L2_LORA_CS       21
#define L2_LORA_RST      7
#define L2_LORA_BUSY     8
#define L2_LORA_DIO1     9
#define L2_LORA_TCXO     3.0f

// PCA9555 Expander Bit Mapping (verified from seeed_wio_tracker_L2/variant.h)
#define L2_EXP_BTN_WAKE   0   // INPUT
#define L2_EXP_I2C_INT    1   // INPUT
#define L2_EXP_SD_DET     2   // INPUT
#define L2_EXP_TP_INT     3
#define L2_EXP_LCD_CS     4
#define L2_EXP_LCD_PWR    5
#define L2_EXP_LCD_RST    6
#define L2_EXP_GROVE_PWR  7
#define L2_EXP_TP_RST     8
#define L2_EXP_GNSS_RST   9
#define L2_EXP_LED_USER   10
#define L2_EXP_OTG_EN     11
#define L2_EXP_PA_PWR     12
#define L2_EXP_GNSS_PWR   13
#define L2_EXP_SD_PWR     14
#define L2_EXP_BAT_ADC_EN 15

static uint16_t g_l2PcaOut = 0x0000;
static uint16_t g_l2PcaDir = 0xFFFF; // 1 = input, 0 = output

static bool l2PcaWriteReg16(uint8_t reg, uint16_t val) {
  Wire.beginTransmission(L2_PCA9555_ADDR);
  Wire.write(reg);
  Wire.write(uint8_t(val & 0xFF));
  Wire.write(uint8_t((val >> 8) & 0xFF));
  return Wire.endTransmission() == 0;
}

static void l2PcaPinMode(uint8_t bit, bool isOutput) {
  if (isOutput) g_l2PcaDir &= ~(1u << bit);
  else          g_l2PcaDir |=  (1u << bit);
  l2PcaWriteReg16(0x06, g_l2PcaDir);
}

static void l2PcaWrite(uint8_t bit, bool high) {
  if (high) g_l2PcaOut |=  (1u << bit);
  else      g_l2PcaOut &= ~(1u << bit);
  l2PcaWriteReg16(0x02, g_l2PcaOut);
}

static bool l2ReadWakeBtnPressed() {
  Wire.beginTransmission(L2_PCA9555_ADDR);
  Wire.write(uint8_t(0x00)); // Input Port 0
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(uint8_t(L2_PCA9555_ADDR), uint8_t(1)) != 1) return false;
  uint8_t p0 = Wire.read();
  return (p0 & (1u << L2_EXP_BTN_WAKE)) == 0; // active-low
}

static void l2BoardEarlyInit() {
  Wire.begin(L2_I2C_SDA, L2_I2C_SCL, 100000);
  delay(20);

  // Configure PCA9555 power rails exactly like seeed_wio_tracker_L2/variant.cpp
  g_l2PcaDir = (1u << L2_EXP_BTN_WAKE) | (1u << L2_EXP_I2C_INT) | (1u << L2_EXP_SD_DET);
  g_l2PcaOut = (1u << L2_EXP_BAT_ADC_EN) | (1u << L2_EXP_GROVE_PWR);
  l2PcaWriteReg16(0x02, g_l2PcaOut);
  l2PcaWriteReg16(0x06, g_l2PcaDir);
  delay(10);

  // Power on LCD and pulse LCD_RST (500ms settle required by NV3031B)
  l2PcaWrite(L2_EXP_LCD_PWR, true);
  delay(50);
  l2PcaWrite(L2_EXP_LCD_RST, true);  delay(5);
  l2PcaWrite(L2_EXP_LCD_RST, false); delay(10);
  l2PcaWrite(L2_EXP_LCD_RST, true);  delay(500);
  l2PcaWrite(L2_EXP_LCD_CS, true);   delay(10);

  // Reset GT911 touch controller with TP_INT low -> I2C address 0x5D
  l2PcaWrite(L2_EXP_TP_RST, false);
  l2PcaWrite(L2_EXP_TP_INT, false);
  delay(10);
  l2PcaWrite(L2_EXP_TP_RST, true);
  delay(60);
  l2PcaPinMode(L2_EXP_TP_INT, false);
}

// LP5814 4-channel I2C LED backlight driver (0x2C)
class Wio_L2_Light : public lgfx::v1::ILight {
  static constexpr uint8_t REG_DEVICE_CONFIG0 = 0x00;
  static constexpr uint8_t REG_MAX_CURRENT    = 0x01;
  static constexpr uint8_t REG_ENABLE_CONTROL = 0x02;
  static constexpr uint8_t REG_DIM_MODE       = 0x04;
  static constexpr uint8_t REG_ENGINE_MODE    = 0x05;
  static constexpr uint8_t REG_UPDATE         = 0x0F;
  static constexpr uint8_t REG_LED0_DC        = 0x14;
  static constexpr uint8_t REG_LED0_PWM       = 0x18;
  uint8_t _bright = 185;

  bool writeReg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(L2_LP5814_ADDR);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
  }
public:
  bool init(uint8_t brightness) override {
    Wire.beginTransmission(L2_LP5814_ADDR);
    if (Wire.endTransmission() != 0) return false;
    writeReg(REG_DEVICE_CONFIG0, 0x01);
    writeReg(REG_MAX_CURRENT,    0x01);
    writeReg(REG_ENABLE_CONTROL, 0x00);
    writeReg(REG_DIM_MODE,       0x4E);
    writeReg(REG_ENGINE_MODE,    0xF0);
    for (uint8_t i = 0; i < 4; ++i) writeReg(REG_LED0_DC + i, 200);
    writeReg(REG_ENABLE_CONTROL, 0x0F);
    writeReg(REG_UPDATE,         0x55);
    delay(5);
    setBrightness(brightness);
    return true;
  }
  void setBrightness(uint8_t brightness) override {
    _bright = brightness;
    for (uint8_t i = 0; i < 4; ++i) writeReg(REG_LED0_PWM + i, brightness);
  }
  uint8_t getBrightness() const { return _bright; }
};

// LovyanGFX NV3031B QSPI + GT911 Touch + LP5814 Backlight
class LGFX_Board : public lgfx::LGFX_Device {
  lgfx::Panel_NV3031B _panel;
  lgfx::Bus_SPI       _bus;
  lgfx::Touch_GT911   _touch;
  Wio_L2_Light        _light;
public:
  LGFX_Board() {
    {
      auto cfg = _bus.config();
      cfg.spi_host   = SPI3_HOST;
      cfg.spi_mode   = 3;
      cfg.freq_write = 75000000;
      cfg.freq_read  = 16000000;
      cfg.pin_sclk   = 42;
      cfg.pin_io0    = 41;
      cfg.pin_io1    = 40;
      cfg.pin_io2    = 39;
      cfg.pin_io3    = 38;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs          = 46;
      cfg.pin_rst         = -1;
      cfg.pin_busy        = -1;
      cfg.panel_width     = 240;
      cfg.panel_height    = 320;
      cfg.memory_width    = 240;
      cfg.memory_height   = 320;
      cfg.offset_x        = 0;
      cfg.offset_y        = 0;
      cfg.offset_rotation = 1; // Landscape with setRotation(0)
      cfg.invert          = true;
      cfg.rgb_order       = true;
      cfg.dlen_16bit      = false;
      cfg.bus_shared      = false;
      _panel.config(cfg);
    }
    {
      auto cfg = _touch.config();
      cfg.pin_cs          = -1;
      cfg.x_min           = 0;
      cfg.x_max           = 239;
      cfg.y_min           = 0;
      cfg.y_max           = 319;
      cfg.pin_int         = -1;
      cfg.offset_rotation = 2;
      cfg.i2c_port        = 0;
      cfg.i2c_addr        = L2_GT911_ADDR;
      cfg.pin_sda         = L2_I2C_SDA;
      cfg.pin_scl         = L2_I2C_SCL;
      cfg.bus_shared      = false;
      cfg.freq            = 100000;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    _panel.setLight(&_light);
    setPanel(&_panel);
  }

  bool init_impl(bool use_reset, bool use_clear) override {
    _light.init(185);
    bool ok = LGFX_Device::init_impl(use_reset, use_clear);
    // Re-open Wire after LGFX GT911 probe so LP5814 / ADS1115 remain responsive
    Wire.end();
    Wire.begin(L2_I2C_SDA, L2_I2C_SCL, 100000);
    return ok;
  }
};

// ADS1115 single-shot battery voltage read (AIN0, +/-4.096V PGA, divider x2)
static float l2ReadBatteryVolts() {
  static float cached = 4.00f;
  static uint32_t lastMs = 0;
  uint32_t now = millis();
  if (lastMs && (now - lastMs) < 3000u) return cached;
  lastMs = now;
  Wire.beginTransmission(L2_ADS1115_ADDR);
  Wire.write(uint8_t(0x01)); // Config register
  Wire.write(uint8_t(0xC3)); // Single-shot, AIN0-GND, +/-4.096V
  Wire.write(uint8_t(0x83)); // 128 SPS
  if (Wire.endTransmission() != 0) return cached;
  delay(10);
  Wire.beginTransmission(L2_ADS1115_ADDR);
  Wire.write(uint8_t(0x00)); // Conversion register
  if (Wire.endTransmission() != 0) return cached;
  if (Wire.requestFrom(uint8_t(L2_ADS1115_ADDR), uint8_t(2)) == 2) {
    int16_t raw = (int16_t(Wire.read()) << 8) | Wire.read();
    float v = (raw * 4.096f / 32768.0f) * 2.0f;
    if (v > 2.5f && v < 5.5f) cached = v;
  }
  return cached;
}
