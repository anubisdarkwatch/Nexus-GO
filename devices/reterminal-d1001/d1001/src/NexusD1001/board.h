#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "esp_lcd_jd9365_8.h"
#include "esp_lcd_panel_ops.h"
#include "esp_ldo_regulator.h"
#include "esp_cache.h"
#include "touch_fw.h"
#include "orientation.h"

namespace board {
using Pixel=uint16_t;
TwoWire expander(1);
esp_lcd_panel_handle_t panel;
esp_ldo_channel_handle_t supply;
Pixel *frames[2]={};
int active=0;
const char *stage="BOOT";
uint16_t levels=0;
constexpr uint16_t hold=1<<8, lcd=1, reset=4, bl=1<<7, touch=1<<12, modem=1<<15;
bool send(TwoWire&bus,uint8_t addr,uint8_t reg,uint32_t value,int n){
  bus.beginTransmission(addr);bus.write(reg);
  for(int i=0;i<n;i++)bus.write((uint8_t)(value>>(8*i)));
  return bus.endTransmission()==0;
}
bool readBytes(TwoWire&bus,uint8_t addr,uint8_t reg,uint8_t *data,size_t n){
  bus.beginTransmission(addr);bus.write(reg);
  if(bus.endTransmission(false)!=0||bus.requestFrom(addr,n)!=n)return false;
  for(size_t i=0;i<n;i++)data[i]=bus.read();
  return true;
}
bool pin(uint16_t mask,bool on){
  levels=on?levels|mask:levels&~mask;
  return send(expander,0x20,2,levels,2);
}
bool init(){
  stage="POWER";pinMode(3,INPUT);
  if(!expander.begin(20,21,400000))return false;
  uint8_t old[2],dirs[2];
  if(!readBytes(expander,32,2,old,2)||!readBytes(expander,32,6,dirs,2))return false;
  constexpr uint16_t used=hold|lcd|reset|bl|touch|modem;
  levels=((old[0]|(old[1]<<8))&~used)|hold|lcd|reset|touch;
  if(!pin(hold,true)||!send(expander,32,6,(dirs[0]|(dirs[1]<<8))&~used,2))return false;
  delay(50);
  stage="PSRAM";
  if(!psramFound())return false;
  stage="PHY";
  esp_ldo_channel_config_t reg={};reg.chan_id=3;reg.voltage_mv=2500;
  if(esp_ldo_acquire_channel(&reg,&supply)!=ESP_OK)return false;
  esp_lcd_dsi_bus_handle_t bus=nullptr;
  esp_lcd_dsi_bus_config_t cfg={};cfg.num_data_lanes=2;cfg.phy_clk_src=MIPI_DSI_PHY_CLK_SRC_DEFAULT;cfg.lane_bit_rate_mbps=1000;
  if(esp_lcd_new_dsi_bus(&cfg,&bus)!=ESP_OK)return false;
  stage="DBI";
  esp_lcd_dbi_io_config_t db={};db.lcd_cmd_bits=8;db.lcd_param_bits=8;
  esp_lcd_panel_io_handle_t io=nullptr;
  if(esp_lcd_new_panel_io_dbi(bus,&db,&io)!=ESP_OK)return false;
  stage="DPI";
  esp_lcd_dpi_panel_config_t dpi={};dpi.dpi_clk_src=MIPI_DSI_DPI_CLK_SRC_DEFAULT;
  dpi.dpi_clock_freq_mhz=60;dpi.pixel_format=LCD_COLOR_PIXEL_FORMAT_RGB565;dpi.num_fbs=2;
  auto &v=dpi.video_timing;v.h_size=800;v.v_size=1280;v.hsync_back_porch=20;v.hsync_pulse_width=20;v.hsync_front_porch=40;
  v.vsync_back_porch=30;v.vsync_pulse_width=4;v.vsync_front_porch=30;
  jd9365_8_vendor_config_t vendor={};vendor.mipi_config.dsi_bus=bus;vendor.mipi_config.dpi_config=&dpi;vendor.mipi_config.lane_num=2;
  esp_lcd_panel_dev_config_t dev={};dev.reset_gpio_num=-1;dev.rgb_ele_order=LCD_RGB_ELEMENT_ORDER_RGB;dev.bits_per_pixel=16;dev.vendor_config=&vendor;
  if(esp_lcd_new_panel_jd9365_8(io,&dev,&panel)!=ESP_OK)return false;
  stage="PANEL";
  if(!pin(reset,true))return false;
  delay(5);if(!pin(reset,false))return false;
  delay(10);if(!pin(reset,true))return false;
  delay(120);
  if(esp_lcd_panel_init(panel)!=ESP_OK||esp_lcd_panel_disp_on_off(panel,true)!=ESP_OK)return false;
  void *a=nullptr,*b=nullptr;
  if(esp_lcd_dpi_panel_get_frame_buffer(panel,2,&a,&b)!=ESP_OK)return false;
  frames[0]=(Pixel*)a;frames[1]=(Pixel*)b;
  stage="LIGHT";if(!ledcAttach(14,5000,10))return false;
  ledcWrite(14,768);if(!pin(bl,true))return false;
  stage="OK";return true;
}
void show(const Pixel*src,bool flipped){
  // Rotate in small tiles to keep source and destination bursts cache friendly.
  Pixel *dst=frames[active^1];
  nx::blitLandscape(dst,src,flipped);
  esp_cache_msync(dst,800*1280*2,ESP_CACHE_MSYNC_FLAG_DIR_C2M);
  if(esp_lcd_panel_draw_bitmap(panel,0,0,800,1280,dst)==ESP_OK)active^=1;
}
bool pulse(){
  if(!pin(touch,false))return false;
  delay(20);if(!pin(touch,true))return false;
  delay(30);return true;
}
bool reg(uint8_t a,uint32_t v,int n=1){return send(Wire,0x40,a,v,n);}
bool resetTouch(){
  if(!pulse()||!reg(0xe4,4))return false;
  delay(10);if(!reg(0xbc,0,4))return false;
  delay(10);return true;
}
bool startTouch(){
  if(!Wire.begin(37,38,400000)||!pulse())return false;
  delay(50);
  if(!reg(0x88,1))return false;
  delay(10);if(!reg(0xe4,4))return false;
  delay(10);if(!reg(0xe0,0))return false;
  delay(20);if(!resetTouch())return false;
  unsigned i=0;
  for(auto &e:touchFW){
    if(!reg(e.reg,e.data,4))return false;
    if(++i%256==0)delay(1);
  }
  if(!reg(0xe0,0))return false;
  delay(12);if(!resetTouch()||!reg(0xe0,0))return false;
  delay(50);uint8_t check[4];
  return readBytes(Wire,64,0xb0,check,4)&&check[0]==90&&check[1]==90&&check[2]==90&&check[3]==90;
}
bool sample(int &a,int &b){
  uint8_t d[8];
  if(!readBytes(Wire,64,128,d,sizeof d)||d[0]!=1)return false;
  a=((d[7]&15)<<8)|d[6];b=((d[5]&15)<<8)|d[4];
  return a||b;
}
}
