#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <LovyanGFX.hpp>
#include <RadioLib.h>

#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_timer.h>
#include <esp_cache.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>

// ============================================================================
// Elecrow CrowPanel Advanced 5-inch ESP32-P4 HMI AI Display (Hardware v1.0/v1.2)
// SoC: ESP32-P4NRW32 (Dual-core 400 MHz RISC-V, 32 MB PSRAM, 16 MB Flash)
// Co-processors: ESP32-C6-MINI-1 (SDIO Wi-Fi 6) + STC8H1KXX (I2C Backlight/PMU)
// Display: 800x480 16-bit RGB565 IPS + GT911 Capacitive Touch
// Addon Slot: Semtech SX1262 LoRa Module (3.3V TCXO, rear DIP switch = Wireless)
// ============================================================================

#define P45_LCD_W             800
#define P45_LCD_H             480
#define P45_MAIN_W            640   // 320x240 scaled 2x2 integer pixels
#define P45_SIDE_W            160   // 160x480 native P4 Command Rail

// Shared I2C Bus (GT911 Touch + STC8H1KXX Co-MCU)
#define P45_I2C_SDA           45
#define P45_I2C_SCL           46
#define P45_STC8_ADDR         0x2F

// GT911 Capacitive Touch
#define P45_TOUCH_RST         36
#define P45_TOUCH_INT         42

// Wireless Module Slot (SX1262 LoRa Addon, V1.0 / V1.2)
#define P45_LORA_SCK          26
#define P45_LORA_MISO         47
#define P45_LORA_MOSI         48
#define P45_LORA_CS           30
#define P45_LORA_DIO1         31
#define P45_LORA_RST          32
#define P45_LORA_BUSY         29
#define P45_LORA_TCXO         3.3f

// Onboard ESP32-C6 Companion SDIO Wi-Fi 6 Pins (V1.0 / V1.2)
#define P45_C6_SDIO_CLK       53
#define P45_C6_SDIO_CMD       54
#define P45_C6_SDIO_D0        52
#define P45_C6_SDIO_D1        51
#define P45_C6_SDIO_D2        50
#define P45_C6_SDIO_D3        49
#define P45_C6_SDIO_RST       20

// RGB565 Parallel Display Pins (ST7262 / ST7265 800x480 IPS)
#define P45_RGB_PCLK_HZ       (18 * 1000 * 1000)
#define P45_RGB_HSYNC         40
#define P45_RGB_VSYNC         41
#define P45_RGB_DE            2
#define P45_RGB_PCLK          3

// STC8H1KXX Co-MCU Registers
#define P45_STC8_REG_BAT      0x00
#define P45_STC8_REG_GET_GPIO 0x10  // +0 = SW_SPI_UART (1 = Wireless/SPI, 0 = UART1)
#define P45_STC8_REG_SET_GPIO 0x18  // +0 = TP_RST
#define P45_STC8_REG_SET_PWM  0x20  // +0 = LCD_BL_EN (0..100%)

static bool g_p45Stc8Present = false;
static uint8_t g_p45Gt911Addr = 0;
static esp_lcd_panel_handle_t g_p45RgbPanel = nullptr;
static uint16_t* g_p45RgbFb = nullptr;

static bool p45Stc8Write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(P45_STC8_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

static bool p45Stc8Read(uint8_t reg, uint8_t* out) {
  Wire.beginTransmission(P45_STC8_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(uint8_t(P45_STC8_ADDR), uint8_t(1)) != 1) return false;
  *out = Wire.read();
  return true;
}

// Brightness 0..255 -> STC8 PWM 0..100%
static void p45SetBacklight(uint8_t level255) {
  if (!g_p45Stc8Present) return;
  uint8_t duty = (level255 == 0) ? 0 : uint8_t(max<uint32_t>(8u, (uint32_t(level255) * 100u + 127u) / 255u));
  if (duty > 100) duty = 100;
  p45Stc8Write(P45_STC8_REG_SET_PWM + 0, duty);
}

// True when the rear DIP switch is set to Wireless Module (SPI), false when set to UART1
static bool p45IsWirelessSwitchOn() {
  static bool cached = true;
  static uint32_t lastMs = 0;
  uint32_t now = millis();
  if (lastMs && (now - lastMs) < 1500u) return cached;
  lastMs = now;
  if (!g_p45Stc8Present) { cached = true; return true; }
  uint8_t lv = 1;
  if (p45Stc8Read(P45_STC8_REG_GET_GPIO + 0, &lv)) cached = (lv == 1);
  return cached;
}

struct P45BatStatus {
  float volts;
  uint8_t pct;
  uint8_t state; // 1=charging, 2=full
  bool usbOnly;
};

static P45BatStatus p45ReadBatteryStatus() {
  static P45BatStatus cached = {5.00f, 100, 0, true};
  static uint32_t lastMs = 0;
  uint32_t now = millis();
  if (lastMs && (now - lastMs) < 3000u) return cached;
  lastMs = now;
  if (!g_p45Stc8Present) return cached;

  uint8_t raw[11] = {0};
  for (int i = 0; i < 11; ++i) {
    if (!p45Stc8Read(uint8_t(P45_STC8_REG_BAT + i), &raw[i])) return cached;
  }
  uint32_t batMv = uint32_t(raw[4]) | (uint32_t(raw[5]) << 8) |
                   (uint32_t(raw[6]) << 16) | (uint32_t(raw[7]) << 24);
  if (batMv >= 2600u && batMv <= 4550u) {
    cached.volts = float(batMv) / 1000.0f;
    cached.pct = (raw[8] <= 100) ? raw[8] : 100;
    cached.state = raw[9];
    cached.usbOnly = false;
  } else {
    cached.volts = 5.00f;
    cached.pct = 100;
    cached.state = 0;
    cached.usbOnly = true;
  }
  return cached;
}

static float p45ReadBatteryVolts() {
  return p45ReadBatteryStatus().volts;
}

static void p45ClearGt911() {
  if (!g_p45Gt911Addr) return;
  Wire.beginTransmission(g_p45Gt911Addr);
  Wire.write(0x81);
  Wire.write(0x4E);
  Wire.write(0x00);
  Wire.endTransmission();
}

static void p45BoardEarlyInit() {
  // Route ESP-Hosted SDIO Wi-Fi 6 to the onboard ESP32-C6 before any WiFi API runs
  // (generic esp32p4 defaults to GPIO 14..19, which are RGB LCD data lines on CrowPanel 5").
  WiFi.setPins(P45_C6_SDIO_CLK, P45_C6_SDIO_CMD,
               P45_C6_SDIO_D0,  P45_C6_SDIO_D1,
               P45_C6_SDIO_D2,  P45_C6_SDIO_D3,
               P45_C6_SDIO_RST);

  // Initialize shared I2C bus (also triggers LDO_VO4 3.3V IO bank for GPIO 39..48)
  Wire.begin(P45_I2C_SDA, P45_I2C_SCL, 400000);
  delay(20);

  Wire.beginTransmission(P45_STC8_ADDR);
  g_p45Stc8Present = (Wire.endTransmission() == 0);

  // Keep backlight off while RGB timing & frame buffer initialize so startup never flashes white
  p45SetBacklight(0);

  // Reset GT911 touch with TP_INT low -> selects I2C address 0x5D (fallback probe 0x14)
  pinMode(P45_TOUCH_INT, OUTPUT);
  digitalWrite(P45_TOUCH_INT, LOW);
  pinMode(P45_TOUCH_RST, OUTPUT);
  digitalWrite(P45_TOUCH_RST, LOW);
  if (g_p45Stc8Present) p45Stc8Write(P45_STC8_REG_SET_GPIO + 0, 0);
  delay(15);
  digitalWrite(P45_TOUCH_RST, HIGH);
  if (g_p45Stc8Present) p45Stc8Write(P45_STC8_REG_SET_GPIO + 0, 1);
  delay(65);
  pinMode(P45_TOUCH_INT, INPUT);

  for (uint8_t addr : {(uint8_t)0x5D, (uint8_t)0x14}) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      g_p45Gt911Addr = addr;
      p45ClearGt911();
      break;
    }
  }
}

static bool p45PollTouchRaw(int& rx, int& ry) {
  if (!g_p45Gt911Addr) return false;
  // Throttle I2C polling to ~70 Hz (14 ms) so shared GT911 + STC8 I2C bus never stalls
  static uint32_t s_lastPollMs = 0;
  static bool s_held = false;
  static int s_lastX = 0, s_lastY = 0;
  uint32_t now = millis();
  if ((now - s_lastPollMs) < 14u) {
    if (s_held) { rx = s_lastX; ry = s_lastY; }
    return s_held;
  }
  s_lastPollMs = now;

  Wire.beginTransmission(g_p45Gt911Addr);
  Wire.write(0x81);
  Wire.write(0x4E);
  if (Wire.endTransmission() != 0) { s_held = false; return false; }
  if (Wire.requestFrom(g_p45Gt911Addr, uint8_t(1)) != 1) { s_held = false; return false; }
  uint8_t status = Wire.read();
  if ((status & 0x80) == 0) { s_held = false; return false; }

  uint8_t pts = status & 0x0F;
  bool got = false;
  if (pts > 0) {
    Wire.beginTransmission(g_p45Gt911Addr);
    Wire.write(0x81);
    Wire.write(0x50);
    if (Wire.endTransmission() == 0 && Wire.requestFrom(g_p45Gt911Addr, uint8_t(4)) == 4) {
      uint16_t rawX = Wire.read() | (uint16_t(Wire.read()) << 8);
      uint16_t rawY = Wire.read() | (uint16_t(Wire.read()) << 8);
      rx = constrain(int(rawX), 0, P45_LCD_W - 1);
      ry = constrain(int(rawY), 0, P45_LCD_H - 1);
      s_lastX = rx;
      s_lastY = ry;
      got = true;
    }
  }
  p45ClearGt911();
  s_held = got;
  return got;
}

static inline void p45SyncFramebuffer() {
  if (g_p45RgbFb) {
    esp_cache_msync(g_p45RgbFb, P45_LCD_W * P45_LCD_H * sizeof(uint16_t),
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
  }
}

// STC8 Backlight wrapper for LovyanGFX
class CrowPanelP4_Light : public lgfx::v1::ILight {
  uint8_t _bright = 255;
public:
  bool init(uint8_t brightness) override {
    _bright = brightness;
    p45SetBacklight(brightness);
    return true;
  }
  void setBrightness(uint8_t brightness) override {
    _bright = brightness;
    p45SetBacklight(brightness);
  }
  uint8_t getBrightness() const { return _bright; }
};

// Direct ESP-IDF RGB565 PSRAM Framebuffer Panel for LovyanGFX on ESP32-P4
class Panel_CrowPanelP4 : public lgfx::v1::Panel_FrameBufferBase {
public:
  Panel_CrowPanelP4() {
    _cfg.panel_width  = P45_LCD_W;
    _cfg.panel_height = P45_LCD_H;
    _cfg.memory_width = P45_LCD_W;
    _cfg.memory_height = P45_LCD_H;
  }

  lgfx::color_depth_t setColorDepth(lgfx::color_depth_t) override {
    _write_depth = lgfx::color_depth_t::rgb565_nonswapped;
    _read_depth  = lgfx::color_depth_t::rgb565_nonswapped;
    return lgfx::color_depth_t::rgb565_nonswapped;
  }

  bool init(bool use_reset) override {
    if (_lines_buffer != nullptr) return true;
    setColorDepth(lgfx::color_depth_t::rgb565_nonswapped);
    if (!Panel_FrameBufferBase::init(use_reset)) return false;

    esp_lcd_rgb_panel_config_t cfg = {};
    cfg.clk_src = LCD_CLK_SRC_DEFAULT;
    cfg.timings.pclk_hz = P45_RGB_PCLK_HZ;
    cfg.timings.h_res = P45_LCD_W;
    cfg.timings.v_res = P45_LCD_H;
    cfg.timings.hsync_pulse_width = 4;
    cfg.timings.hsync_back_porch  = 8;
    cfg.timings.hsync_front_porch = 8;
    cfg.timings.vsync_pulse_width = 4;
    cfg.timings.vsync_back_porch  = 16;
    cfg.timings.vsync_front_porch = 16;
    cfg.timings.flags.pclk_active_neg = 1;

    cfg.data_width = 16;
    cfg.bits_per_pixel = 16;
    cfg.num_fbs = 1;
    cfg.bounce_buffer_size_px = P45_LCD_W * 10;
    cfg.dma_burst_size = 64;
    cfg.hsync_gpio_num = P45_RGB_HSYNC;
    cfg.vsync_gpio_num = P45_RGB_VSYNC;
    cfg.de_gpio_num    = P45_RGB_DE;
    cfg.pclk_gpio_num  = P45_RGB_PCLK;
    cfg.disp_gpio_num  = -1;

    // Exact CrowPanel 5" P4 v1.0/v1.2 RGB565 data bus: B0..B4, G0..G5, R0..R4
    const int pins[16] = { 8, 7, 6, 5, 4, 14, 13, 12, 11, 10, 9, 19, 18, 17, 16, 15 };
    for (int i = 0; i < 16; ++i) cfg.data_gpio_nums[i] = pins[i];
    cfg.flags.fb_in_psram = 1;

    if (esp_lcd_new_rgb_panel(&cfg, &g_p45RgbPanel) != ESP_OK) return false;
    if (esp_lcd_panel_reset(g_p45RgbPanel) != ESP_OK) return false;
    if (esp_lcd_panel_init(g_p45RgbPanel) != ESP_OK) return false;

    void* fb = nullptr;
    if (esp_lcd_rgb_panel_get_frame_buffer(g_p45RgbPanel, 1, &fb) != ESP_OK || !fb) return false;
    g_p45RgbFb = static_cast<uint16_t*>(fb);
    memset(g_p45RgbFb, 0, P45_LCD_W * P45_LCD_H * sizeof(uint16_t));
    p45SyncFramebuffer();

    uint8_t** lineArray = static_cast<uint8_t**>(
        heap_caps_calloc(P45_LCD_H, sizeof(uint8_t*), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!lineArray) return false;
    uint8_t* ptr = reinterpret_cast<uint8_t*>(g_p45RgbFb);
    const size_t stride = P45_LCD_W * sizeof(uint16_t);
    for (int y = 0; y < P45_LCD_H; ++y) {
      lineArray[y] = ptr + y * stride;
    }
    _lines_buffer = lineArray;
    return true;
  }

  void display(uint_fast16_t x, uint_fast16_t y, uint_fast16_t w, uint_fast16_t h) override {
    Panel_FrameBufferBase::display(x, y, w, h);
    p45SyncFramebuffer();
  }
};

class LGFX_Board : public lgfx::LGFX_Device {
  Panel_CrowPanelP4 _panel;
  CrowPanelP4_Light _light;
public:
  LGFX_Board() {
    _panel.setLight(&_light);
    setPanel(&_panel);
  }
};

// Blit 320x240 main sprite (scaled 2x2 -> 640x480) + 160x480 Command Rail -> 800x480 RGB565 DMA FB
static void p45PresentFrame(LGFX_Sprite& mainSpr, LGFX_Sprite* sideSpr) {
  if (!g_p45RgbFb) return;
  const uint16_t* srcMain = static_cast<const uint16_t*>(mainSpr.getBuffer());
  const uint16_t* srcSide = (sideSpr && sideSpr->getBuffer())
                          ? static_cast<const uint16_t*>(sideSpr->getBuffer())
                          : nullptr;
  if (!srcMain) return;

  for (int y = 0; y < 240; ++y) {
    const uint16_t* srow = srcMain + y * 320;
    uint32_t* drow0 = reinterpret_cast<uint32_t*>(g_p45RgbFb + (y * 2) * P45_LCD_W);
    uint32_t* drow1 = reinterpret_cast<uint32_t*>(g_p45RgbFb + (y * 2 + 1) * P45_LCD_W);
    for (int x = 0; x < 320; ++x) {
      uint16_t px = __builtin_bswap16(srow[x]); // swap565_t -> native LE rgb565_t
      uint32_t pair = uint32_t(px) | (uint32_t(px) << 16);
      drow0[x] = pair;
      drow1[x] = pair;
    }
  }

  if (srcSide) {
    for (int y = 0; y < P45_LCD_H; ++y) {
      const uint16_t* srow = srcSide + y * P45_SIDE_W;
      uint16_t* drow = g_p45RgbFb + y * P45_LCD_W + P45_MAIN_W;
      for (int x = 0; x < P45_SIDE_W; ++x) {
        drow[x] = __builtin_bswap16(srow[x]);
      }
    }
  }
  p45SyncFramebuffer();
}

// Center 320x240 boot splash at 2x2 (640x480 centered at x=80..719) on black 800x480 canvas
static void p45PresentSplash(LGFX_Sprite& mainSpr) {
  if (!g_p45RgbFb) return;
  const uint16_t* src = static_cast<const uint16_t*>(mainSpr.getBuffer());
  if (!src) return;
  for (int y = 0; y < 240; ++y) {
    const uint16_t* srow = src + y * 320;
    uint16_t* r0 = g_p45RgbFb + (y * 2) * P45_LCD_W;
    uint16_t* r1 = g_p45RgbFb + (y * 2 + 1) * P45_LCD_W;
    memset(r0, 0, 80 * sizeof(uint16_t));
    memset(r1, 0, 80 * sizeof(uint16_t));
    uint32_t* d0 = reinterpret_cast<uint32_t*>(r0 + 80);
    uint32_t* d1 = reinterpret_cast<uint32_t*>(r1 + 80);
    for (int x = 0; x < 320; ++x) {
      uint16_t px = __builtin_bswap16(srow[x]);
      uint32_t pair = uint32_t(px) | (uint32_t(px) << 16);
      d0[x] = pair;
      d1[x] = pair;
    }
    memset(r0 + 720, 0, 80 * sizeof(uint16_t));
    memset(r1 + 720, 0, 80 * sizeof(uint16_t));
  }
  p45SyncFramebuffer();
}

// Native ESP-IDF SPI2 RadioLib HAL for ESP32-P4 wireless slot (SCK=26, MISO=47, MOSI=48)
// IMPORTANT on ESP32-P4: uses SPI_DMA_DISABLED (64-byte hardware CPU FIFO) + 64B-aligned
// member buffers so SPI transfers NEVER trigger GDMA L1 D-cache invalidation on the task stack,
// and uses standard cache-safe GPIO ISR thunking (no UB void(*)(void)->void(*)(void*) cast).
class P45RadioHal : public RadioLibHal {
  spi_device_handle_t _spi = nullptr;
  bool _spiReady = false;
  bool _isrInstalled = false;
  alignas(64) uint8_t _txBuf[64] = {0};
  alignas(64) uint8_t _rxBuf[64] = {0};

  static void IRAM_ATTR _gpioIsrThunk(void* arg) {
    auto fn = reinterpret_cast<void (*)(void)>(arg);
    if (fn) fn();
  }
public:
  P45RadioHal()
      : RadioLibHal(GPIO_MODE_INPUT, GPIO_MODE_OUTPUT, 0, 1, GPIO_INTR_POSEDGE, GPIO_INTR_NEGEDGE) {}

  void pinMode(uint32_t pin, uint32_t mode) override {
    if (pin == RADIOLIB_NC) return;
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = (1ULL << pin);
    cfg.mode = static_cast<gpio_mode_t>(mode);
    cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&cfg);
  }

  void digitalWrite(uint32_t pin, uint32_t value) override {
    if (pin == RADIOLIB_NC) return;
    gpio_set_level(static_cast<gpio_num_t>(pin), value ? 1 : 0);
  }

  uint32_t digitalRead(uint32_t pin) override {
    if (pin == RADIOLIB_NC) return 0;
    return uint32_t(gpio_get_level(static_cast<gpio_num_t>(pin)));
  }

  void attachInterrupt(uint32_t interruptNum, void (*interruptCb)(void), uint32_t mode) override {
    if (interruptNum == RADIOLIB_NC) return;
    if (!_isrInstalled) {
      esp_err_t err = gpio_install_isr_service(0);
      if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) _isrInstalled = true;
    }
    gpio_num_t gp = static_cast<gpio_num_t>(interruptNum);
    gpio_isr_handler_remove(gp);
    gpio_set_intr_type(gp, static_cast<gpio_int_type_t>(mode & 0x7));
    gpio_isr_handler_add(gp, &_gpioIsrThunk, reinterpret_cast<void*>(interruptCb));
  }

  void detachInterrupt(uint32_t interruptNum) override {
    if (interruptNum == RADIOLIB_NC) return;
    gpio_num_t gp = static_cast<gpio_num_t>(interruptNum);
    gpio_isr_handler_remove(gp);
    gpio_set_intr_type(gp, GPIO_INTR_DISABLE);
  }

  void delay(RadioLibTime_t ms) override {
    TickType_t ticks = (ms > 0) ? pdMS_TO_TICKS(ms) : 1;
    vTaskDelay(ticks > 0 ? ticks : 1);
  }

  void delayMicroseconds(RadioLibTime_t us) override {
    uint64_t end = esp_timer_get_time() + us;
    while (uint64_t(esp_timer_get_time()) < end) {}
  }

  RadioLibTime_t millis() override {
    return RadioLibTime_t(esp_timer_get_time() / 1000ULL);
  }

  RadioLibTime_t micros() override {
    return RadioLibTime_t(esp_timer_get_time());
  }

  long pulseIn(uint32_t pin, uint32_t state, RadioLibTime_t timeout) override {
    if (pin == RADIOLIB_NC) return 0;
    RadioLibTime_t start = micros();
    while (digitalRead(pin) != state) {
      if (micros() - start > timeout) return 0;
    }
    RadioLibTime_t p0 = micros();
    while (digitalRead(pin) == state) {
      if (micros() - start > timeout) return 0;
    }
    return long(micros() - p0);
  }

  void spiBegin() override {
    if (_spiReady) return;
    spi_bus_config_t bus = {};
    bus.mosi_io_num = P45_LORA_MOSI;
    bus.miso_io_num = P45_LORA_MISO;
    bus.sclk_io_num = P45_LORA_SCK;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = 64;

    spi_device_interface_config_t dev = {};
    dev.mode = 0;
    dev.clock_speed_hz = 8000000;
    dev.spics_io_num = -1;
    dev.queue_size = 2;

    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED) == ESP_OK &&
        spi_bus_add_device(SPI2_HOST, &dev, &_spi) == ESP_OK) {
      _spiReady = true;
    }
  }

  void spiBeginTransaction() override {}

  void spiTransfer(uint8_t* out, size_t len, uint8_t* in) override {
    if (!_spiReady || len == 0) return;
    size_t off = 0;
    while (off < len) {
      size_t chunk = min<size_t>(sizeof(_txBuf), len - off);
      if (out) memcpy(_txBuf, out + off, chunk);
      else memset(_txBuf, 0x00, chunk);
      spi_transaction_t t = {};
      t.length = chunk * 8;
      t.tx_buffer = _txBuf;
      t.rx_buffer = _rxBuf;
      spi_device_transmit(_spi, &t);
      if (in) memcpy(in + off, _rxBuf, chunk);
      off += chunk;
    }
  }

  void spiEndTransaction() override {}

  void spiEnd() override {
    if (!_spiReady) return;
    spi_bus_remove_device(_spi);
    spi_bus_free(SPI2_HOST);
    _spi = nullptr;
    _spiReady = false;
  }

  void init() override { spiBegin(); }
  void term() override { spiEnd(); }
};
