#include <Arduino.h>
#include "esp32-hal-hosted.h"
#include "driver/gpio.h"
#include <Preferences.h>
#include "board.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_random.h>
#include <WiFiClient.h>
#include <sys/socket.h>
#include "transport.h"
#include "display.h"
#if !CONFIG_IDF_TARGET_ESP32P4
#error Select ESP32-P4, PSRAM enabled
#endif
namespace {
ui::Screen screen(nullptr);
nxr::Panel panelUI{screen};
nxr::Remote remote;
nxr::Direct direct;
uint32_t retryAt=0;
bool active=false;
nx5::Feed feed;
nx5::Snapshot sample=ui::example();
WiFiUDP socket5;
uint32_t attempt=0,pollAt=0,painted=0;
bool joined=false,bound=false,extended=false;
uint32_t probes=0;
int strength=0;
bool wifiReady=false;
bool requestUpdate(uint32_t now){
 bool refresh=false;
 bool up=WiFi.status()==WL_CONNECTED&&uint32_t(WiFi.localIP())!=0;
 if(joined!=up){
  joined=up;refresh=true;screen.clearLive();extended=false;probes=0;feed.pending=0;feed.seen=false;bound=false;socket5.stop();pollAt=now-500;
 }
 if(!up){
  if(!attempt||now-attempt>=15000){
   WiFi.disconnect(false,false);WiFi.begin(nxr::config.nano,nxr::config.nanoKey,6);attempt=now?now:1;
  }
  return refresh;
 }
 if(!bound)bound=socket5.begin(nx5::port+1);
 if(!bound)return refresh;
 IPAddress host=WiFi.gatewayIP();
 for(int i=0;i<3;++i){
  int n=socket5.parsePacket();if(n<=0)break;
  static nx5::TrailReply r;
  bool match=socket5.remoteIP()==host&&socket5.remotePort()==nx5::port;
  int bytes=socket5.read((uint8_t*)&r,sizeof r);
  socket5.clear();
  if(!match||bytes!=n)continue;
  if(extended&&n>=int(nx5::length(0))&&nx5::checked(r,n,feed.pending)){
    if(feed.receive(r.base,now)){
      if(!screen.accept(r))screen.clearLive();
      refresh=true;
    }
  }else if(!extended&&n==sizeof(r.base)&&feed.receive(r.base,now)){
    screen.clearLive();refresh=true;
  }
 }
 if(now-pollAt>=500){
  pollAt=now;strength=WiFi.RSSI();feed.sent=now;feed.pending=esp_random()|1u;
  // Alternate probes with V1 reads on older Nanos. V2 includes a V1 overview.
  extended=(screen.hasAtlas&&feed.fresh(now))||((probes++&1)==0);
  nx5::TrailRequest r{extended?nx5::trailQuery:nx5::query,feed.pending,screen.route.run,screen.route.next};
  if(socket5.beginPacket(host,nx5::port)){
    socket5.write((uint8_t*)&r,extended?sizeof r:sizeof(nx5::Request));socket5.endPacket();
  }
 }
 return refresh;
}
nx::TouchMap mapTouch{};
nx::Calibration draft{};

bool lcdReady=false,touchReady=false,calibrated=false,dirty=true;
int step=-1;
uint32_t lastDraw=0,lastSample=0,started=0,lastBeacon=0,lastTouch=0;
void capture(int a,int b,uint32_t now){
  dirty=true;lastTouch=now;
  if(step==-1&&!calibrated){step=0;return;}
  if(step>=0){
    if(step<3){draft.p[step++]={a,b};if(step==3&&!draft.ok())step=0;return;}
    int x,y;
    if(!draft.project(a,b,x,y)||abs(x-640)>110||abs(y-550)>90){step=0;return;}
    mapTouch.cal=draft;mapTouch.at180=screen.flipped;calibrated=true;step=-1;
    Preferences cfg;
    if(cfg.begin("nxd1",false)){cfg.putBytes("touch1",&mapTouch,sizeof mapTouch);cfg.end();}
    return;
  }
  int x,y;
  if(!mapTouch.project(a,b,screen.flipped,x,y))return;
  if(panelUI.mode<nxr::ATLAS||y>=720){
    if(!remote.outstanding||!remote.r.action)panelUI.tap(x,y,now);
    ledcWrite(14,(screen.light+1)*256);
    return;
  }
  if(panelUI.mode==nxr::DEMO&&screen.tab==6&&x>=675&&y>=354&&y<=432){panelUI.select(nxr::HOME);return;}
  if(screen.tab==6&&x>=675&&x<=1223&&y>=516&&y<588){
    screen.flipped=!screen.flipped;
    screen.rotationSaved=false;
    Preferences cfg;
    if(cfg.begin("nxd1",false)){
      screen.rotationSaved=cfg.putBool("flip180",screen.flipped)==1;
      cfg.end();
    }
    return;
  }
  screen.touch(x,y,screen.preview||feed.fresh(now));
  ledcWrite(14,(screen.light+1)*256);
}
// Seeed green key on GPIO3 is active high. Ignore a key held through startup.
bool sleepDisplay(uint32_t now){
  static uint32_t edge=0;
  static bool pending=false,down=false,armed=false,dark=false,off=false;
  if(off)return true;
  bool high=digitalRead(3)==HIGH;
  if(high!=pending){pending=high;edge=now;}
  if(now-edge<40)return dark;
  if(!high){
    if(armed&&down){
      dark=!dark;
      ledcWrite(14,dark?0:(screen.light+1)*256);
      dirty=true;
    }
    down=false;armed=true;
  }else if(armed){
    down=true;
    if(now-edge>=3200){
      ledcWrite(14,0);
      board::pin(board::bl,false);board::pin(board::modem,false);
      delay(500);
      board::pin(board::hold,false);
      off=true;return true;
    }
  }
  return dark;
}
void pollTouch(uint32_t now){
  static int count=0,empty=0;static uint32_t down=0;static bool held=false;
  if(step>=0&&now-lastTouch>30000){step=-1;dirty=true;}
  if(!touchReady||now-lastSample<20)return;
  lastSample=now;
  int a,b;
  if(!board::sample(a,b)){if(++empty>=3){empty=3;count=0;held=false;}return;}
  empty=0;
  if(count==0)down=now;
  if(count<3)++count;
  if(count==2)capture(a,b,now);
  if(!held&&now-down>=4000){held=true;step=0;lastTouch=now;dirty=true;}
}
}
void setup(){
  Serial.begin(115200);
  if(!board::init())return;
  screen.p=(uint16_t*)heap_caps_malloc(1280*800*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!screen.p){board::stage="CANVAS";return;}
  Preferences cfg;
  if(cfg.begin("nxd1",true)){
    screen.flipped=cfg.getBool("flip180",true);
    if(cfg.getBytesLength("touch1")==sizeof mapTouch)
      calibrated=cfg.getBytes("touch1",&mapTouch,sizeof mapTouch)==sizeof mapTouch&&mapTouch.ok();
    if(!calibrated){
      mapTouch.at180=0;
      calibrated=cfg.getBytesLength("cal")==sizeof mapTouch.cal&&
        cfg.getBytes("cal",&mapTouch.cal,sizeof mapTouch.cal)==sizeof mapTouch.cal&&mapTouch.ok();
    }
    cfg.end();
  }
  lcdReady=true;screen.splash(0);board::show(screen.p,screen.flipped);
  touchReady=board::startTouch();

  started=millis();
  while(millis()-started<1800){
    screen.splash(millis()-started);board::show(screen.p,screen.flipped);delay(32);
  }
  nxr::loadConfig();panelUI.home();
  board::show(screen.p,screen.flipped);
  // Seeed BSP and factory sdkconfig. Default P4 pin 14 is the backlight on this board.
  if(!hostedSetPins(11,6,7,8,9,10,13)){
    Serial.println("MESH-D1001 ATLAS / C6 pin setup failed");return;
  }
  for(int i=6;i<=11;i++)gpio_set_drive_capability((gpio_num_t)i,GPIO_DRIVE_CAP_1);
  WiFi.persistent(false);
  wifiReady=true;
}
void loop(){
 uint32_t now=millis();
 if(now-lastBeacon>=5000){
   lastBeacon=now;
   Serial.printf("MESH-D1001 ATLAS %s TOUCH=%d C6=%d WIFI=%d FRESH=%d PREVIEW=%d\n",
     board::stage,touchReady,wifiReady,joined,feed.fresh(now),screen.preview);
 }
 if(!lcdReady){delay(100);return;}
 bool dark=sleepDisplay(now);
 if(!dark)pollTouch(now);
 auto &p=panelUI;auto &c=nxr::config;
 if(p.change){
  bool picking=p.view==3;p.change=false;active=false;dirty=true;remote.stop();direct.reset(p);if(picking)p.view=3;
  socket5.stop();joined=bound=extended=false;feed={};attempt=probes=0;
  if(wifiReady){WiFi.disconnect(false,false);WiFi.mode(WIFI_OFF);}

  if(p.mode&&p.mode!=nxr::DEMO){
   if(!wifiReady)p.say("Check the C6 link.");
   else if(p.mode==nxr::L2){
    if(*c.ap&&strlen(c.key)==64){
     active=WiFi.mode(WIFI_AP)&&WiFi.softAP(c.ap,c.psk,6,0,1);
     p.say(active?"Waiting for L2 Pro with matching remote firmware.":"C6 hotspot unavailable. Check hosted firmware.");
    }else p.say("Run setup.py to create a matched L2 profile.");
   }else if(p.mode==nxr::ATLAS){
    if(*c.nano)active=WiFi.mode(WIFI_STA);
   }else if(p.mode==nxr::DIRECT&&p.view==3){}
   else if(!*c.ssid||!(p.mode==nxr::DIRECT?(*c.mt&&*c.mc):p.mode==nxr::DESKTOP?*c.pc:*c.pi))p.say("Profile missing. Run setup.py with the correct IP addresses.");
   else {
    active=WiFi.mode(WIFI_STA);
    if(active){WiFi.setAutoReconnect(false);WiFi.begin(c.ssid,c.pass);retryAt=now;}
    p.say(active?"Waiting for Wi-Fi and the selected device.":"Cannot start Wi-Fi.");
   }
  }
 }
 if(active&&p.mode==nxr::ATLAS&&requestUpdate(now))dirty=true;
 if(active&&p.mode>0&&p.mode<nxr::ATLAS&&p.view!=3){
  bool up=p.mode==nxr::L2||(WiFi.status()==WL_CONNECTED&&uint32_t(WiFi.localIP()));
  if(!up){
   if(p.live||remote.outstanding){direct.reset(p);remote.stop();p.say("Waiting for Wi-Fi. Recheck both links.");dirty=true;}
   if(now-retryAt>=15000){WiFi.disconnect(false,false);WiFi.begin(c.ssid,c.pass);retryAt=now;}
  }else if(p.mode==nxr::DIRECT){
   if(!p.live)p.say("Waiting for both XIAO radio APIs. Verify IP addresses and firmware.");
   direct.run(p,c,now);if(p.s.ready==3&&!strncmp(p.note,"Waiting",7))p.say("Both radios connected. Verify channels before enabling.");
  }else remote.run(p,now);
 }
 p.record(millis());
 if(feed.seen&&!feed.fresh(now)){feed.seen=false;screen.clearLive();dirty=true;}
 if(!dark&&(dirty||now-lastDraw>=1000)){
    if(step>=0)screen.calibrate(step);
    else if(!calibrated){screen.box(0,0,1280,800,ui::bg);screen.text(640,400,ft::head,"Tap to calibrate the touchscreen",ui::ink,2);}
    else if(panelUI.mode<nxr::ATLAS)panelUI.render();
    else {
      screen.render(screen.preview?sample:feed.data,screen.preview||feed.fresh(now),joined,strength);
      panelUI.atlasBar();
      if(panelUI.mode==nxr::ATLAS&&!active)screen.text(640,589,ft::mono,"Load the original .nxkey with setup.py",ui::gold,2);
    }
    board::show(screen.p,screen.flipped);lastDraw=now;dirty=false;
 }
 delay(8);
}
