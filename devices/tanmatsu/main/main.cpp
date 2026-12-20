#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "driver/uart.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "screen.hpp"
using namespace terminal;
extern const B atlas[] asm("_binary_type_bin_start");
static bool openPort(uart_port_t p, int txPin, int rxPin, int baud) {
  uart_config_t conf{};
  conf.baud_rate = baud;
  conf.data_bits = UART_DATA_8_BITS;
  conf.parity = UART_PARITY_DISABLE;
  conf.stop_bits = UART_STOP_BITS_1;
  conf.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  conf.source_clk = UART_SCLK_DEFAULT;
  return uart_param_config(p, &conf) == ESP_OK &&
         uart_set_pin(p, txPin, rxPin, -1, -1) == ESP_OK &&
         uart_driver_install(p, 8192, 0, 0, nullptr, 0) == ESP_OK;
}
struct Device : Console {
  bool port(bool on) override {
    if (uart_is_driver_installed(UART_NUM_2))
      uart_driver_delete(UART_NUM_2);
    return !on || openPort(UART_NUM_2, 15, 34, 115200);
  }
  bool tx(Net n, const Bytes &s) override {
    return uart_write_bytes(n == Net::MT ? UART_NUM_1 : UART_NUM_2, s.data(),
                            s.size()) == int(s.size());
  }
  U nonce() override { return esp_random(); }
  void readPort(Net n) {
    B buf[512];
    int count = uart_read_bytes(n == Net::MT ? UART_NUM_1 : UART_NUM_2, buf,
                                sizeof buf, 0);
    for (int i = 0; i < count; i++)
      receive(n, buf[i]);
  }
  void input(const bsp_input_event_t &e) {
    if (e.type == INPUT_EVENT_TYPE_KEYBOARD)
      key(e.args_keyboard.ascii);
    if (e.type != INPUT_EVENT_TYPE_NAVIGATION || !e.args_navigation.state)
      return;
    switch (e.args_navigation.key) {
    case BSP_INPUT_NAVIGATION_KEY_F1:
      key(SwitchUI);
      break;
    case BSP_INPUT_NAVIGATION_KEY_F2:
      key(NodeList);
      break;
    case BSP_INPUT_NAVIGATION_KEY_F3:
      key(ChannelList);
      break;
    case BSP_INPUT_NAVIGATION_KEY_ESC:
      key(Esc);
      break;
    case BSP_INPUT_NAVIGATION_KEY_RETURN:
      key(Enter);
      break;
    case BSP_INPUT_NAVIGATION_KEY_LEFT:
      key(Left);
      break;
    case BSP_INPUT_NAVIGATION_KEY_RIGHT:
      key(Right);
      break;
    case BSP_INPUT_NAVIGATION_KEY_UP:
      key(Up);
      break;
    case BSP_INPUT_NAVIGATION_KEY_DOWN:
      key(Down);
      break;
    default:
      break;
    }
  }
};
extern "C" void app_main() {
  // Never erase shared launcher NVS on initialization errors.
  nvs_flash_init();
  bsp_configuration_t config{};
  config.display.requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB;
  config.display.num_fbs = 1;
  ESP_ERROR_CHECK(bsp_device_initialize(&config));
  size_t w, h;
  bsp_display_color_format_t fmt;
  bsp_display_endianness_t endian;
  ESP_ERROR_CHECK(bsp_display_get_parameters(&w, &h, &fmt, &endian));
  if (w != 480 || h != 800 || fmt != BSP_DISPLAY_COLOR_FORMAT_16_565RGB ||
      endian != BSP_DISPLAY_ENDIAN_LITTLE)
    return;
  QueueHandle_t keys = nullptr;
  ESP_ERROR_CHECK(bsp_input_get_queue(&keys));
  auto *pixels = (uint16_t *)heap_caps_aligned_alloc(
      64, w * h * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!pixels)
    return;
  Screen screen(pixels, atlas);
  Device app;
  ESP_ERROR_CHECK(bsp_power_set_radio_state(BSP_POWER_RADIO_STATE_APPLICATION));
  ESP_ERROR_CHECK(openPort(UART_NUM_1, 16, 18, 38400) ? ESP_OK : ESP_FAIL);
  U painted = 0;
  app.started = esp_timer_get_time() / 1000;
  for (;;) {
    app.now = esp_timer_get_time() / 1000;
    app.readPort(Net::MT);
    if (app.wired)
      app.readPort(Net::MC);
    bsp_input_event_t e;
    for (int i = 0; i < 24 && xQueueReceive(keys, &e, 0) == pdTRUE; i++)
      app.input(e);
    if (app.quit) {
      bsp_device_restart_to_launcher();
      return;
    }
    app.tick();
    if (app.now - painted >= (app.dirty ? 60u : 1000u)) {
      screen.draw(app);
      ESP_ERROR_CHECK(bsp_display_blit(0, 0, w, h, pixels));
      painted = app.now;
      app.dirty = false;
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
