#include "rx_scheduler.h"
#include <cassert>
#include <iostream>
using namespace nexus;
int main(){
 RxScheduler s;s.reset(0);
 assert(s.tick(32)==RxAction::None);
 assert(s.tick(33)==RxAction::StartPeek);
 assert(s.cadResult(false,50)==RxAction::StartHome);
 s.preamble(70);assert(s.tick(100)==RxAction::None);
 s.header(120);assert(s.tick(3000)==RxAction::None);
 s.finished();assert(s.tick(3001)==RxAction::StartPeek);
 assert(s.cadResult(true,3020)==RxAction::None);
 assert(s.state()==RxState::Lock);
 assert(s.peekFinished(3400)==RxAction::StartHome);
 assert(s.tick(3433)==RxAction::StartPeek);
 assert(s.tick(3493)==RxAction::StartHome);
 assert(s.tick(3526)==RxAction::StartPeek);
 s.cadResult(true,3550);assert(s.tick(7550)==RxAction::StartHome);
 s.reset(0xfffffff0u);assert(s.tick(16)==RxAction::None);
 assert(s.tick(17)==RxAction::StartPeek);
 std::cout<<"Scheduler assertions passed\n";
}
