#include <cstdio>
#include <vector>
#include <cassert>
#include "NexusD1001/display.h"
void save(ui::Screen &f,const char*path){
 f.foot(true,-42,true,true);FILE*out=fopen(path,"wb");assert(out);fprintf(out,"P6\n1280 800\n255\n");
 for(int i=0;i<1280*800;i++){unsigned c=f.p[i];putc((c>>11)*255/31,out);putc((c>>5&63)*255/63,out);putc((c&31)*255/31,out);}
 fclose(out);
}
int main(){
 using namespace nx5;
 std::vector<uint16_t> pixels(1280*800);
 ui::Screen f(pixels.data());
 auto s=ui::example();
 assert(valid(s,1));
 f.render(s,false,false,0);
 f.touch(618,505,false);assert(f.preview);
 for(int i=0;i<7;i++){f.touch(91+183*i,665,true);assert(f.tab==i);f.render(s,true,false,0);save(f,ui::fmt("view%d.ppm",i));}
 f.touch(730,280,true);assert(f.light==0);
 f.touch(995,685,true);assert(f.tab==5);
 f.touch(447,580,true);assert(f.signalLayer);f.render(s,true,false,0);save(f,"signal.ppm");
 f.touch(805,580,true);assert(f.expanded);f.render(s,true,false,0);save(f,"expanded.ppm");
 f.touch(272,670,true);assert(f.network==2);f.touch(600,668,true);assert(f.follow);f.render(s,true,false,0);save(f,"follow.ppm");
 f.touch(184,667,true);assert(f.network==1);f.touch(805,667,true);assert(!f.expanded);
 f.touch(1190,660,true);f.touch(830,390,true);assert(!f.preview&&f.tab==0);
 f.touch(994,658,true);f.render(s,true,true,-42);save(f,"old.ppm");
 TrailReply r{};r.base=s;r.version=trailAnswer;r.run=52;r.mode=Mapping;r.file=23;
 assert(checked(r,length(0),1)&&f.accept(r));
 f.render(s,true,true,-42);save(f,"pending.ppm");
 r.total=2;r.fixes=1;r.count=2;r.mapped=1;r.located=1;r.points[0]={0,0,0,Start,0};r.points[1]={0,0,-445,MC,0};
 assert(checked(r,length(2),1)&&f.accept(r));assert(!f.accept(r));f.render(s,true,true,-42);
 f.touch(805,580,true);f.clearLive();f.render(s,false,false,0);
 assert(!f.expanded&&!f.hasAtlas&&!f.route.size);
 puts("PASS seven tabs, simulated route, filters, brightness, fit/follow, full screen, stale display and replayed batch rejection");
}
