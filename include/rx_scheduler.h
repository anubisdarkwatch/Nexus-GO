#pragma once
#include <stdint.h>
namespace nexus {
// Hardware-independent receive scheduling contract. All deadlines use elapsed
// unsigned time so millis() wraparound is safe. No RF calls in this module.
enum class RxState { Home, Peek, Lock };
enum class RxAction { None, StartPeek, StartHome };
class RxScheduler {
 RxState state_=RxState::Home;
 uint32_t start_=0, busyStart_=0, busyMs_=0;
public:
 RxState state() const {return state_;}
 void reset(uint32_t now){state_=RxState::Home;start_=now;busyMs_=0;}
 void preamble(uint32_t now){if(state_==RxState::Home){busyStart_=now;busyMs_=250;}}
 void header(uint32_t now){if(state_==RxState::Home){busyStart_=now;busyMs_=4000;}}
 void finished(){busyMs_=0;}
 RxAction tick(uint32_t now){
   if(state_==RxState::Home){
     if(busyMs_&&uint32_t(now-busyStart_)<busyMs_)return RxAction::None;
     busyMs_=0;
     if(uint32_t(now-start_)>=33){state_=RxState::Peek;start_=now;return RxAction::StartPeek;}
   }else if(uint32_t(now-start_) >= (state_==RxState::Peek?60u:4000u)){
     reset(now);return RxAction::StartHome;
   }
   return RxAction::None;
 }
 RxAction cadResult(bool detected,uint32_t now){
   if(state_!=RxState::Peek)return RxAction::None;
   if(detected){state_=RxState::Lock;start_=now;return RxAction::None;}
   reset(now);return RxAction::StartHome;
 }
 RxAction peekFinished(uint32_t now){
   if(state_==RxState::Home)return RxAction::None;
   reset(now);return RxAction::StartHome;
 }
};
}
