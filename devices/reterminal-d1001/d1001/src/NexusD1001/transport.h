#pragma once
#include "direct.h"
namespace nxr {
static const volatile Config stored={"NX3CONFIG-D1001"};
static Config config{};
inline void loadConfig(){
 auto src=reinterpret_cast<const volatile unsigned char*>(&stored);
 for(size_t i=0;i<sizeof config;i++)reinterpret_cast<unsigned char*>(&config)[i]=src[i];
}
struct Remote{
 WiFiUDP socket;
 bool listening=false,peer=false,outstanding=false;
 IPAddress host;
 uint32_t sent=0,seen=0;
 Request r{};
 void stop(){socket.stop();peer=listening=outstanding=false;sent=seen=0;}
 void run(Panel&p,uint32_t now){
  if(!listening)listening=socket.begin(port+1);
  if(!listening){p.say("Cannot open dashboard port.");return;}
  if(!peer&&p.mode!=L2)peer=host.fromString(p.mode==PIHOST?config.pi:config.pc);
  for(int i=0;i<4;i++){
   int n=socket.parsePacket();if(n<=0)break;
   IPAddress addr=socket.remoteIP();int sender=socket.remotePort();
   Packet<State>pkt{};int got=socket.read((uint8_t*)&pkt,sizeof pkt);socket.clear();
   if(sender!=port)continue;
   if(p.mode==L2&&n==4&&got==4&&!memcmp(&pkt,"NX3L",4)){
    if(!peer||!p.live){peer=true;host=addr;}continue;
   }
   if(!peer||addr!=host||!outstanding||now-sent>=1450||n!=sizeof pkt||got!=n)continue;
   State v{};
   if(!crypt(pkt,v,config.key,false)||v.mode!=p.mode||memcmp(r.id,v.id,16)||v.mt>7||v.mc>7||v.ready>3)continue;
   for(auto&l:v.lines)l[127]=0;
   v.note[63]=0;
   if(p.live&&(v.sim!=p.s.sim||v.mt!=p.s.mt||v.mc!=p.s.mc||v.ready!=p.s.ready)){p.confirm=p.pending=p.view=0;p.draft[0]=0;}
   if(p.live&&p.s.controls!=v.controls){p.pending=p.confirm=p.view=0;p.draft[0]=0;}
   p.s=v;p.live=true;seen=now;outstanding=false;
   if(r.action||!strncmp(p.note,"Waiting",7))p.note[0]=0;
  }
  if(p.live&&now-seen>=3500){p.lose();p.say("Waiting for a new authenticated reply.");}
  if(outstanding&&now-sent>1450){
   outstanding=false;
   if(r.action){p.lose();p.say("No acknowledgement. Check the other screen before retrying.");}
  }
  if(p.pending&&(!p.live||!p.s.controls||(p.pending!=PAUSE&&p.s.ready!=3)))p.pending=0;
  if(!peer||outstanding||(!p.pending&&now-sent<850))return;
  r={};r.mode=p.mode;r.action=p.pending;r.mt=p.s.mt;r.mc=p.s.mc;r.sim=p.s.sim;
  esp_fill_random(r.id,16);memcpy(r.proof,p.s.proof,16);
  if(r.action>=MT)put(r.message,sizeof r.message,p.draft);
  if(r.action){p.pending=0;p.draft[0]=0;p.say("Waiting for acknowledgement. No automatic retries.");}
  Packet<Request> pkt{};
  if(crypt(pkt,r,config.key,true)&&socket.beginPacket(host,port)){
   socket.write((uint8_t*)&pkt,sizeof pkt);outstanding=socket.endPacket();
  }
  if(!outstanding&&r.action)p.say("Write failed. Check the host before retrying.");
  sent=now;
 }
};
}
