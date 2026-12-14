#pragma once
#include <stdint.h>
namespace nexus {
enum class RxState { Home, Peek, Lock };
enum class RxAction { None, StartPeek, StartHome };
class RxScheduler {
 RxState state_=RxState::Home;
 uint32_t start_=0,busyStart_=0,busyMs_=0;
 bool headerSeen_=false,preambleSeen_=false;
public:
 static constexpr uint32_t HomeMs=180, PeekMs=60, AcquireMs=220, PreambleMs=350, PacketMs=4000;
 RxState state() const{return state_;}
 void reset(uint32_t now){state_=RxState::Home;start_=now;busyMs_=0;headerSeen_=preambleSeen_=false;}
 void preamble(uint32_t now){
   if(state_==RxState::Peek||headerSeen_||preambleSeen_)return;
   preambleSeen_=true;busyStart_=now;busyMs_=PreambleMs;
 }
 void header(uint32_t now){
   if(state_==RxState::Peek||headerSeen_)return;
   headerSeen_=true;busyStart_=now;busyMs_=PacketMs;
 }
 void finished(){busyMs_=0;headerSeen_=preambleSeen_=false;}
 RxAction tick(uint32_t now){
   if(state_==RxState::Home){
     if(busyMs_&&uint32_t(now-busyStart_)<busyMs_)return RxAction::None;
     if(uint32_t(now-start_)>=HomeMs){state_=RxState::Peek;start_=now;busyMs_=0;headerSeen_=preambleSeen_=false;return RxAction::StartPeek;}
   }else{
     uint32_t limit=state_==RxState::Peek?PeekMs:AcquireMs;
     bool expired=state_==RxState::Lock&&busyMs_?uint32_t(now-busyStart_)>=busyMs_:uint32_t(now-start_)>=limit;
     if(expired){reset(now);return RxAction::StartHome;}
   }
   return RxAction::None;
 }
 RxAction cadResult(bool detected,uint32_t now){
   if(state_!=RxState::Peek)return RxAction::None;
   if(detected){state_=RxState::Lock;start_=now;busyMs_=0;headerSeen_=preambleSeen_=false;return RxAction::None;}
   reset(now);return RxAction::StartHome;
 }
 RxAction peekFinished(uint32_t now){if(state_==RxState::Home)return RxAction::None;reset(now);return RxAction::StartHome;}
};
}
