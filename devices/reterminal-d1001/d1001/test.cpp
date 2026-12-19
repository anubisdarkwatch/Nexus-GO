#include <cassert>
#include <vector>
#include <cstdio>
#define NX_HOST
#include "NexusD1001/direct.h"
using namespace nxr;
void save(Panel &p,const char*name){
 p.render();auto f=fopen(name,"wb");assert(f);fprintf(f,"P6\n1280 800\n255\n");
 for(int i=0;i<1280*800;i++){unsigned c=p.f.p[i];putc((c>>11)*255/31,f);putc((c>>5&63)*255/63,f);putc((c&31)*255/31,f);}
 fclose(f);
}
int main(){
 std::vector<uint16_t> pixels(1280*800);Screen f(pixels.data());Panel p{f};
 save(p,"connections.ppm");
 for(int m=1;m<=6;m++){
  p.tap(144+(m-1)%3*411,280+(m-1)/3*239,2);
  assert(p.mode==m);
  if(m<ATLAS){p.tap(1110,50,3);assert(!p.mode);}
  else p.select(HOME);
 }
 p.select(DIRECT);p.tap(202,360,1);p.tap(380,505,2);assert(p.channels[0]==1&&p.channels[1]==2);save(p,"direct.ppm");p.tap(600,701,10);assert(!p.view);p.tap(610,712,11);assert(!p.view);
 p.select(DESKTOP);p.s.ready=3;p.s.sim=p.s.controls=p.live=true;p.s.mt=1;p.s.mc=2;
 p.s.received[0]=24;p.s.received[1]=12;
 log(p.s,"MC RX    Field team   /   Ready to start");log(p.s,"MT RX    Base   /   Radio check");
 save(p,"remote.ppm");
 p.record(100);for(int i=1;i<30;i++){p.s.received[0]+=i%4;p.s.received[1]+=i%3;p.record(100+i*2000);}
 p.tap(100,201,2);assert(p.view==2);save(p,"stats.ppm");p.tap(159,711,3);assert(!p.view);
 p.tap(610,712,80);assert(p.view==1);p.tap(1040,155,81);p.tap(660,545,84);p.tap(946,444,90);assert(!strcmp(p.draft,"hi"));
 save(p,"keyboard.ppm");p.tap(1130,685,92);assert(p.confirm==BOTH);save(p,"review.ppm");
 p.s.mt=4;p.tap(940,663,94);assert(!p.pending);p.tap(122,710,95);p.tap(998,660,24000);assert(!p.pending);
 p.tap(122,710,25000);p.tap(998,660,25100);assert(p.pending==ENABLE);
 p.lose();assert(!p.s.ready&&!p.pending&&!p.confirm&&!p.live&&!*p.draft);
 Wire w;w.textMT("hi",2);auto packet=Fields{w.data,w.n}.sub(1);
 assert(packet.num(2,5)==0xffffffff&&packet.num(3)==2&&packet.sub(4).num(1)==1&&packet.sub(4).sub(2).size==2);
 Parser rx;for(uint8_t c:{0x94,0xc3,0,1})assert(!rx.push(c,false));assert(rx.push(5,false)==1);
 for(uint8_t c:{62,1,0})assert(!rx.push(c,true));
 assert(rx.push(10,true)==1);rx.push(62,true);rx.push(255,true);assert(rx.push(255,true)<0);
 Protect g;assert(g.allow(0,"one",100));assert(!g.allow(0,"one",9000));assert(!g.allow(1,"X: [NEXUS MT] one",9200));assert(g.allow(1,"two",9300));
 nxr::Request r{};r.mt=1;r.action=BOTH;put(r.message,101,"hello");assert(valid(r));r.message[100]=2;assert(!valid(r));
 puts("PASS six modes, channels, compose, confirmations, stale sessions, framing and duplicates");
}
