#pragma once
#ifndef NX5_SNAPSHOT_HEADER
#define NX5_SNAPSHOT_HEADER
#include <stdint.h>
namespace nx5 {
// Little endian with explicit layout. All 32-bit fields aligned on both targets.
constexpr uint16_t port=49716;
constexpr uint32_t query=0x3151584e, answer=0x3153584e;
struct Request {uint32_t magic,token;};
struct Network {
 uint32_t count,bytes,tagged,repeats;
 int16_t rssi,snr,avg,avgSnr,low,high,history[30];
 uint16_t bins[30];
};
struct Snapshot {
 uint32_t magic,token,uptime,span,duration,rows,untagged,filtered;
 uint32_t types[14];
 Network net[2];
 uint16_t session,mv,capacity;
 int16_t temperature,humidity,sats;
 uint8_t page,state,link[2],quality[2],deckMode,deckInfo,labInfo,fix,env,sd,armed,radioReady,source,pad;
};
static_assert(sizeof(Snapshot)==412 && sizeof(Request)==8,"wire layout");
inline bool valid(const Snapshot &s,uint32_t token){
 if(!token||s.magic!=answer||s.token!=token||s.page>4||s.source>4||s.state>8||s.session>9999)return false;
 for(unsigned i=0;i<2;++i){
   auto &n=s.net[i];
   if(s.link[i]>4||s.quality[i]>100||n.repeats>n.tagged||n.tagged>n.count)return false;
   if(n.count&&(n.rssi>100||n.rssi< -1600||n.snr>400||n.snr< -400))return false;
 }
 return true;
}
struct Feed {
 Snapshot data{};
 uint32_t pending=0,last=0,sent=0;
 bool seen=false;
 bool fresh(uint32_t now)const{return seen&&now-last<3000;}
 bool receive(const Snapshot &s,uint32_t now){
   if(now-sent>=1500||!valid(s,pending))return false;
   pending=0;last=now;seen=true;data=s;return true;
 }
};
}
#endif
