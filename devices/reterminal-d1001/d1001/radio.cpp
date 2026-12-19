#include <sys/socket.h>
#include <cassert>
#include <cstdio>
#include <vector>
#include <algorithm>
#define NX_HOST
#include "NexusD1001/command.h"
#undef NX_HOST
uint32_t clockVal=100;
uint32_t millis(){return clockVal;}
uint32_t esp_random(){return 26;}
struct IPAddress {bool fromString(const char*){return true;}};
struct WiFiClient {
 bool up=false;
 std::vector<uint8_t> in,out;
 bool connected(){return up;}
 bool connect(IPAddress,int,int){up=true;return true;}
 void setNoDelay(bool){}
 void setSocketOption(int,int,const void*,size_t){}
 int available(){return in.size();}
 int read(uint8_t*b,int count){
  count=std::min({count,int(in.size()),3});
  memcpy(b,in.data(),count);in.erase(in.begin(),in.begin()+count);return count;
 }
 size_t write(const uint8_t*b,int n){out.assign(b,b+n);return n;}
 void stop(){up=false;in.clear();}
 void feed(bool mc,const std::vector<uint8_t>&v){
  if(mc)in.insert(in.end(),{62,uint8_t(v.size()),0});
  else in.insert(in.end(),{148,195,0,uint8_t(v.size())});
  in.insert(in.end(),v.begin(),v.end());
 }
};
#include "NexusD1001/direct.h"
int main(){
 using namespace nxr;
 std::vector<uint16_t> pixels(1280*800);Screen f(pixels.data());Panel p{f};
 p.select(DIRECT);p.view=0;p.channels[0]=1;p.channels[1]=2;
 Direct bridge;Config cfg{};
 auto tick=[&](){bridge.run(p,cfg,clockVal);clockVal+=100;};
 auto &mtc=bridge.sock[0],&mcc=bridge.sock[1];
 tick();assert(mtc.out[4]==24 && mcc.out[3]==1);
 mtc.feed(false,{26,2,8,8,56,27});
 mcc.feed(true,{5,0,0,0,0,0,0,0});mcc.feed(true,{13});
 mcc.feed(true,{9,10,20,30,40});
 std::vector<uint8_t> mcmsg={17,1,0,0,2,0,0,10,20,30,40,'A',':',' ','h','i'};
 mcc.feed(true,mcmsg);mcc.feed(true,{10});tick();
 assert(p.s.ready==3 && !p.s.enabled && !p.s.received[1]);
 p.pending=ENABLE;tick();assert(p.s.enabled);
 std::vector<uint8_t> mtmsg={18,20,13,12,0,0,0,21,255,255,255,255,24,1,34,6,8,1,18,2,'o','k'};
 auto dm=mtmsg;dm[8]=4;
 auto other=mtmsg;other[13]=2;
 auto own=mtmsg;own[3]=8;
 for(auto v:{dm,other,own})mtc.feed(false,v);
 tick();assert(!p.s.received[0]);
 mtc.feed(false,mtmsg);tick();
 assert(p.s.forwarded[0]==1 && mcc.out[0]=='<' && mcc.out[3]==3 && mcc.out[5]==2);
 assert(!memcmp(mcc.out.data()+10,"[NEXUS MT] ok",13));
 clockVal+=5100;mtc.feed(false,mtmsg);tick();assert(p.s.forwarded[0]==1);
 mcc.feed(true,mcmsg);tick();assert(p.s.forwarded[1]==1);
 auto packet=Fields{mtc.out.data()+4,int(mtc.out.size())-4}.sub(1);
 auto txt=packet.sub(4).sub(2);
 assert(packet.num(3)==1 && txt.size==16 && !memcmp(txt.buf,"[NEXUS MC] A: hi",16));
 p.pending=PAUSE;tick();assert(!p.s.enabled);
 clockVal+=5100;
 strcpy(p.draft,"hardware rehearsal");p.pending=BOTH;tick();
 assert(strstr(p.note,"MT submitted") && strstr(p.note,"MC submitted"));
 p.pending=ENABLE;tick();assert(p.s.enabled);
 mtc.stop();p.pending=BOTH;tick();
 assert(!p.s.enabled && !p.pending && !(p.s.ready&1));
 puts("PASS fragmented TCP handshakes, queue drain, both relay directions, private message exclusion, own packet, channel, duplicate, direct manual send, disconnect");
}
