#include "rx_scheduler.h"
#include <cassert>
#include <iostream>
using namespace nexus;
int main(){
 RxScheduler s;s.reset(0);
 assert(s.tick(179)==RxAction::None);
 assert(s.tick(180)==RxAction::StartPeek);
 assert(s.cadResult(false,200)==RxAction::StartHome);
 s.preamble(350);assert(s.tick(500)==RxAction::None);
 s.header(550);assert(s.tick(4000)==RxAction::None);
 s.finished();assert(s.tick(4001)==RxAction::StartPeek);
 assert(s.cadResult(true,4020)==RxAction::None);
 assert(s.tick(4239)==RxAction::None);
 assert(s.tick(4240)==RxAction::StartHome);
 assert(s.tick(4420)==RxAction::StartPeek);
 s.cadResult(true,4440);s.preamble(4500);s.preamble(4700);
 assert(s.tick(4849)==RxAction::None);
 assert(s.tick(4850)==RxAction::StartHome);
 assert(s.tick(5030)==RxAction::StartPeek);
 s.cadResult(true,5050);s.header(5100);s.preamble(5200);s.header(6000);
 assert(s.tick(9099)==RxAction::None);
 assert(s.tick(9100)==RxAction::StartHome);
 assert(s.tick(9280)==RxAction::StartPeek);
 assert(s.tick(9340)==RxAction::StartHome);
 s.reset(0xfffffff0u);assert(s.tick(163)==RxAction::None);assert(s.tick(164)==RxAction::StartPeek);
 std::cout<<"Scheduler assertions passed\n";
}
