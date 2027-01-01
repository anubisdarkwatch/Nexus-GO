#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <LovyanGFX.hpp>
#include <RadioLib.h>
#include "driver/gpio.h"
#include "soc/usb_serial_jtag_struct.h"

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

// STC8H 37-key QWERTY Keypad (I2C0 on SDA 20/SCL 21, or I2C1 on SDA 7/SCL 6 for V1)
#define M9_I2C_SDA       20
#define M9_I2C_SCL       21
#define M9_I2C1_SDA      7
#define M9_I2C1_SCL      6
#define M9_KB_INT        12   // Idle LOW, rising edge on key press
#define M9_KB_LED        46
#define M9_KB_ADDR_V1    0x6C
#define M9_KB_ADDR_V2    0x6D
#define M9_KB_REG_KEY    0x01 // Pending keycode register (clears on read, 0x00 when idle; V1.0 & V1.1)
#define M9_KB_REG_STATE  0x06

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
static TwoWire* g_m9KbBus = nullptr;
static uint8_t g_m9KbAddr = 0;
static bool g_m9Muted = false;
static uint32_t g_m9KbLightOffMs = 0;
static uint32_t g_m9KbLastProbeMs = 0;
static uint32_t g_m9KbLastPollMs = 0;
static uint32_t g_m9KbLastKeyMs = 0;
static uint8_t g_m9KbLastKey = 0;
static uint8_t g_m9KbErrs = 0;

static void IRAM_ATTR onM9KbInt() { g_m9KbIrq = true; }

static void m9BoardEarlyInit() {
  pinMode(M9_VEXT_EN, OUTPUT);
  digitalWrite(M9_VEXT_EN, LOW);
  delay(80);

  pinMode(M9_LORA_CS, OUTPUT); digitalWrite(M9_LORA_CS, HIGH);
  pinMode(M9_SD_CS, OUTPUT);   digitalWrite(M9_SD_CS, HIGH);
  pinMode(M9_TFT_CS, OUTPUT);  digitalWrite(M9_TFT_CS, HIGH);
  pinMode(M9_GPS_SLEEP_INT, OUTPUT); digitalWrite(M9_GPS_SLEEP_INT, HIGH);
  pinMode(M9_BUZZER_PIN, OUTPUT);    digitalWrite(M9_BUZZER_PIN, LOW);
  pinMode(M9_KB_LED, OUTPUT);        digitalWrite(M9_KB_LED, LOW);
  pinMode(M9_KB_INT, INPUT);
  delay(220); // Allow STC8H 8051 keypad MCU to finish power-on reset
}

static bool m9ProbeKeypad() {
  static bool busesInit = false;
  if (!busesInit) {
    // CRITICAL on ESP32-S3 + Arduino-ESP32 2.0 (ESP-IDF 4.4):
    // M9_I2C_SDA is GPIO 20 (native USB D+). Explicitly disable USB Serial/JTAG PHY
    // and its internal D+ pullup so GPIO 20 is released to the I2C peripheral!
    USB_SERIAL_JTAG.conf0.usb_pad_enable = 0;
    USB_SERIAL_JTAG.conf0.pad_pull_override = 1;
    USB_SERIAL_JTAG.conf0.dp_pullup = 0;
    USB_SERIAL_JTAG.conf0.dp_pulldown = 0;
    USB_SERIAL_JTAG.conf0.dm_pullup = 0;
    USB_SERIAL_JTAG.conf0.dm_pulldown = 0;
    gpio_reset_pin(GPIO_NUM_20);
    gpio_reset_pin(GPIO_NUM_21);
    delay(5);
    Wire.begin(M9_I2C_SDA, M9_I2C_SCL, 100000);
    Wire.setTimeOut(20);
    Wire1.begin(M9_I2C1_SDA, M9_I2C1_SCL, 100000);
    Wire1.setTimeOut(20);
    busesInit = true;
    delay(20);
  }
  TwoWire* buses[2] = {&Wire, &Wire1};
  const char* bnames[2] = {"Wire(20/21)", "Wire1(7/6)"};
  for (int b = 0; b < 2; ++b) {
    for (uint8_t a : {(uint8_t)M9_KB_ADDR_V2, (uint8_t)M9_KB_ADDR_V1}) {
      buses[b]->beginTransmission(a);
      if (buses[b]->endTransmission() == 0) {
        g_m9KbBus = buses[b];
        g_m9KbAddr = a;
        // Official Elecrow M9 variant.cpp long-press threshold (700 ms)
        const uint16_t lpMs = 700;
        buses[b]->beginTransmission(a);
        buses[b]->write(uint8_t(0x03));
        buses[b]->write(uint8_t((lpMs >> 8) & 0xFF));
        buses[b]->write(uint8_t(lpMs & 0xFF));
        buses[b]->endTransmission();
        attachInterrupt(digitalPinToInterrupt(M9_KB_INT), onM9KbInt, RISING);
        Serial.printf("M9 STC8H KB ready: addr=0x%02X bus=%s\n", unsigned(a), bnames[b]);
        return true;
      }
    }
  }
  return false;
}

static void m9InitKeypad() {
  if (!m9ProbeKeypad()) {
    // Log full I2C scan once to aid field diagnostics if STC8H is slow to boot
    Serial.print("M9 KB not ready yet; I2C0 scan:");
    for (uint8_t a = 8; a < 120; ++a) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", unsigned(a));
    }
    Serial.print(" | I2C1 scan:");
    for (uint8_t a = 8; a < 120; ++a) {
      Wire1.beginTransmission(a);
      if (Wire1.endTransmission() == 0) Serial.printf(" 0x%02X", unsigned(a));
    }
    Serial.println();
  }
  g_m9KbLastProbeMs = millis();
}

static uint8_t m9ReadKbReg(uint8_t reg) {
  if (!g_m9KbBus || !g_m9KbAddr) return 0xFF;
  g_m9KbBus->beginTransmission(g_m9KbAddr);
  g_m9KbBus->write(reg);
  if (g_m9KbBus->endTransmission(false) == 0 && g_m9KbBus->requestFrom(g_m9KbAddr, uint8_t(1)) == 1) {
    g_m9KbErrs = 0;
    return g_m9KbBus->read();
  }
  // Fallback with explicit STOP before START (some STC8H I2C slaves prefer stop+start)
  g_m9KbBus->beginTransmission(g_m9KbAddr);
  g_m9KbBus->write(reg);
  if (g_m9KbBus->endTransmission(true) != 0) {
    if (++g_m9KbErrs >= 8) {
      g_m9KbErrs = 0;
      g_m9KbAddr = 0;
      g_m9KbBus = nullptr;
    }
    return 0xFF;
  }
  delayMicroseconds(200);
  if (g_m9KbBus->requestFrom(g_m9KbAddr, uint8_t(1)) != 1) {
    if (++g_m9KbErrs >= 8) {
      g_m9KbErrs = 0;
      g_m9KbAddr = 0;
      g_m9KbBus = nullptr;
    }
    return 0xFF;
  }
  g_m9KbErrs = 0;
  return g_m9KbBus->read();
}

static bool m9IsValidKey(uint8_t c) {
  if (c == 0x00 || c == 0xFF) return false;
  if (c >= 0x20 && c <= 0x7E) return true;
  if (c == 0x08 || c == 0x0D || c == 0x0A || c == 0x1B) return true;
  if (c >= 0x81 && c <= 0x89) return true; // includes 0x88 D-pad center
  if (c == 0xA3) return true;              // Enter long-press
  if (c >= 0xB4 && c <= 0xB7) return true; // D-pad Left/Up/Down/Right
  return false;
}

static uint8_t m9PollRawKey() {
  uint32_t now = millis();
  if (g_m9KbLightOffMs && now >= g_m9KbLightOffMs) {
    digitalWrite(M9_KB_LED, LOW);
    g_m9KbLightOffMs = 0;
  }
  if (!g_m9KbAddr) {
    if ((now - g_m9KbLastProbeMs) >= 1000u) {
      g_m9KbLastProbeMs = now;
      m9ProbeKeypad();
    }
    return 0;
  }

  bool fromInt = g_m9KbIrq || (digitalRead(M9_KB_INT) == HIGH);
  bool periodicPoll = ((now - g_m9KbLastPollMs) >= 15u);
  if (!fromInt && !periodicPoll) return 0;
  g_m9KbIrq = false;
  g_m9KbLastPollMs = now;

  // Read pending keycode register 0x01 directly (clears on read, returns 0x00 when idle)
  uint8_t c = m9ReadKbReg(M9_KB_REG_KEY);
  if (!m9IsValidKey(c) && fromInt) {
    // Allow STC8H 2ms to latch keycode after raising KB_INT, then retry 0x01
    delay(2);
    c = m9ReadKbReg(M9_KB_REG_KEY);
  }
  if (!m9IsValidKey(c)) return 0;

  // Suppress rapid bounce if KB_INT stays HIGH while key is briefly held
  if (c == g_m9KbLastKey && (now - g_m9KbLastKeyMs) < 130u) return 0;
  g_m9KbLastKey = c;
  g_m9KbLastKeyMs = now;

  Serial.printf("M9 KEY: 0x%02X\n", unsigned(c));
  digitalWrite(M9_KB_LED, HIGH);
  g_m9KbLightOffMs = now + 4000u;
  return c;
}

static void m9Beep(uint16_t freq, uint16_t ms) {
  if (g_m9Muted) return;
  tone(M9_BUZZER_PIN, freq, ms);
}
