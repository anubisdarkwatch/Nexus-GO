#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include <string.h>
#include "art.h"
#include "type.h"
#include "trail.h"
namespace ui {
using namespace nx5;
using C=uint16_t;
constexpr C rgb(unsigned v){return C(((v>>8)&0xf800)|((v>>5)&0x7e0)|((v>>3)&31));}
constexpr C bg=rgb(0x080d17),panel=rgb(0x101a29),grid=rgb(0x25354a),ink=rgb(0xf1f7ff),dim=rgb(0xadc1da),red=rgb(0xff465b),
 mt=rgb(0x35efbf),mc=rgb(0x77baff),gold=rgb(0xffc469),purple=rgb(0xaf9fff);
constexpr int w=1280,h=800;
inline int clamp(int a,int low,int high){return a<low?low:a>high?high:a;}
inline const char *fmt(const char *pattern,...){
 static char b[8][90];static unsigned i=0;char *s=b[(++i)%8];
 va_list v;va_start(v,pattern);vsnprintf(s,90,pattern,v);va_end(v);return s;
}
inline const char *elapsed(uint32_t ms){return fmt("%02u:%02u:%02u",unsigned(ms/3600000),unsigned(ms/60000%60),unsigned(ms/1000%60));}
inline const char *page(int i){const char *v[]={"DEMO","USB RX","REPLAY","AIR RX","SPLIT"};return v[clamp(i,0,4)];}
inline const char *activity(const Snapshot&s){
 const char *a[]={"MONITOR","REC","VERIFIED","PLAYING","DONE","ERROR","RAM DEMO","READING","PAUSED"};
 return s.armed?"ARMED":a[clamp(s.state,0,8)];
}
inline const char *link(uint8_t n){const char *v[]={"OFF","WAIT","LINKED","LOST","ERROR"};return v[n%5];}
inline const char *deck(const Snapshot&s){
 const char *v[]={"MT LongFast","MC fixed","MT slow","Adaptive CAD"};
 return !s.deckInfo?"Mode pending":!s.radioReady?"Radio fault":v[s.deckMode%4];
}
struct Screen{
 C *p;
 int tab=0; bool preview=false;int light=2;
 explicit Screen(C *pixels):p(pixels){}
 void box(int x,int y,int ww,int hh,C color){
   int end=clamp(x+ww,0,w),bottom=clamp(y+hh,0,h);
   x=clamp(x,0,w);y=clamp(y,0,h);
   for(;y<bottom;++y)for(int j=x;j<end;j++)p[y*w+j]=color;
 }
 C mix(C a,C b,int k){
   return C(((((a&0xf81f)*(32-k)+(b&0xf81f)*k)>>5)&0xf81f)|((((a&0x7e0)*(32-k)+(b&0x7e0)*k)>>5)&0x7e0));
 }
 void dot(int x,int y,C c,int a=32){
  if(unsigned(x)>=w||unsigned(y)>=h)return;
  auto &q=p[y*w+x];q=a==32?c:mix(q,c,a);
 }
 void line(int x,int y,int xx,int yy,C c,int thick=2){
   int dx=abs(xx-x),dy=abs(yy-y),n=dx>dy?dx:dy;if(!n)n=1;
   for(int i=0;i<=n;i++)box(x+(xx-x)*i/n-thick/2,y+(yy-y)*i/n-thick/2,thick,thick,c);
 }
 void card(int x,int y,int a,int b,C edge=grid,C inside=panel){
   for(int j=0;j<b;j++){
    int m=j<8?8-j:j>b-9?j-b+9:0;
    box(x+m,y+j,a-2*m,1,edge);
    if(j&&j<b-1)box(x+m+1,y+j,a-2*m-2,1,inside);
   }
 }
 int width(const ft::Font&f,const char*s){
  int n=0;for(;*s;s++)n+=f.g[clamp(*s,32,126)-32].dx;return n;
 }
 void text(int x,int y,const ft::Font &f,const char*s,C color=ink,int align=0){
   if(align)x-=width(f,s)/align;
   for(;*s;s++){
    auto &g=f.g[clamp(*s,32,126)-32];auto mask=f.mask+g.ofs;
    for(int j=0;j<g.h;j++)for(int i=0;i<g.w;i++){
     int n=j*g.w+i;unsigned a=n&1?mask[n/2]&15:mask[n/2]>>4;
     if(a)dot(x+g.x+i,y+g.y+j,color,a*2+int(a>=8)*2);
    }x+=g.dx;
   }
 }
 void logo(int x,int y,int d){
  for(int j=0;j<d;++j)for(int i=0;i<d;++i)dot(x+i,y+j,bootArt::logo[(j*136/d)*136+i*136/d]);
 }
 void rain(unsigned t){
  for(int x=0;x<40;++x){
   int first=((t*(65+(x*31)%145)/1000+x*433)%1160)-270;
   for(int j=0;j<9;++j){
    int y=first-j*33;if(y< -30||y>=h)continue;
    for(int a=0;a<28;++a)for(int b=0;b<28;++b){
     int k=bootArt::glyphs[(a*16/28)*256+((j*7+x*13)%16)*16+b*16/28];
     dot(2+x*32+b,y+a,red,(k*(10-j))/112);
    }
   }
  }
 }
 void calibrate(int i){
  box(0,0,w,h,bg);
  text(640,315,ft::brand,"TOUCH SETUP",ink,2);
  text(640,390,ft::head,i==3?"Tap the center to confirm":"Tap the red target, then lift your finger",ink,2);
  text(640,447,ft::mono,fmt("STEP  %d / 4",i+1),dim,2);
  int x[]={100,1180,100,640},y[]={100,100,700,550};
  card(x[i]-45,y[i]-45,90,90,red,mix(bg,red,5));
  box(x[i]-28,y[i]-2,56,4,red);box(x[i]-2,y[i]-28,4,56,red);
 }
 bool flipped=true,rotationSaved=true;
 void splash(uint32_t ms){
  box(0,0,w,h,bg);rain(ms);card(353,130,574,460,grid,bg);logo(572,184,136);
  text(640,365,ft::label,"A N U B I S   D A R K W A T C H",dim,2);
  text(640,456,ft::brand,"MESH NEXUS",red,2);
  text(640,514,ft::ui,"Command Center   /   D1001",ink,2);
  box(450,551,380,3,grid);box(450,551,clamp(int(ms)*380/1800,0,380),3,red);
 }
 #include "map_view.h"
 void icon(int x,int y,int i,C c){
   switch(i){
    case 0:for(int j=0;j<4;j++)box(x+j%2*13,y+j/2*13,10,10,c);break;
    case 1:line(x,y+14,x+5,y+14,c,3);line(x+5,y+14,x+10,y+3,c,3);line(x+10,y+3,x+15,y+21,c,3);line(x+15,y+21,x+20,y+10,c,3);line(x+20,y+10,x+25,y+10,c,3);break;
    case 2:for(int j=0;j<3;j++){box(x,y+2+j*8,4,4,c);box(x+8,y+2+j*8,15,4,c);}break;
    case 3:for(int j=0;j<4;++j)box(x+6*j,y+17-5*j,4,5+5*j,c);break;
    case 4:box(x,y,23,23,c);box(x+4,y+3,14,6,panel);box(x+6,y+13,11,10,panel);break;
    case 5:line(x+2,y+18,x+10,y+4,c,3);line(x+10,y+4,x+20,y+16,c,3);box(x,y+15,6,6,c);box(x+7,y+1,6,6,c);box(x+17,y+13,6,6,c);break;
    case 6:for(int j=0;j<3;++j){box(x,y+3+j*8,24,2,c);box(x+4+j%2*11,y+j*8,5,8,c);}break;
   }
 }
 void nav(){
  const char *name[]={"Overview","Activity","Packets","Links","Session","Atlas","System"};
  for(int i=0;i<7;i++){
   int x=i*w/7;bool on=i==tab;
   box(x,631,w/7+1,89,on?rgb(0x341722):panel);box(x,631,w/7,3,on?red:grid);
   int a=x+(w/7-width(ft::ui,name[i])-38)/2;
   icon(a,664,i,on?red:dim);text(a+38,685,ft::ui,name[i],on?ink:dim);
  }
 }
 void heading(const Snapshot&s,bool fresh,bool wifi){
  box(0,0,w,h,bg);logo(23,7,78);
  text(116,31,ft::label,"ANUBIS DARKWATCH",dim);text(114,73,ft::brand,"NEXUS",red);
  text(121+width(ft::brand,"NEXUS"),73,ft::brand,"GO",ink);
  box(397,22,2,48,grid);text(418,56,ft::ui,"Command Center",dim);
  if(fresh){text(862,57,ft::mono,page(s.page),mc,1);text(1021,57,ft::mono,(preview||live.mode==Mapping)?"MAP REC":activity(s),s.state==1?red:dim,1);}
  const char *msg=preview?"DEMO":fresh?"NANO LIVE":wifi?"SYNCING":"OFFLINE";
  C c=preview?gold:fresh?mt:gold;card(1048,21,206,48,c,mix(bg,c,3));box(1069,40,10,10,c);text(1162,53,ft::mono,msg,c,2);
  box(0,93,w,2,grid);box(0,93,246,3,red);
 }
 void bars(int x,int y,int a,int b,const Snapshot &s){
   unsigned peak=1;
   for(int i=0;i<30;i++){unsigned n=s.net[0].bins[i]+s.net[1].bins[i];if(n>peak)peak=n;}
   for(int j=0;j<=3;++j)box(x,y+j*b/3,a,1,grid);
   for(int i=0;i<30;i++){
    int base=y+b;
    for(int n=0;n<2;++n){
     int v=s.net[n].bins[i];if(!v)continue;
     int dy=1+v*(b-2)/peak;base-=dy;
     box(x+i*a/30+3,base,a/30-6,dy,n?mc:mt);
    }
   }
   text(x,y+b+28,ft::label,"-60 s",dim);
   text(x+a/2,y+b+28,ft::label,fmt("2 s intervals    /    peak %u",peak),dim,2);
   text(x+a,y+b+28,ft::label,"0 s",dim,1);
 }
 void row(int x,int y,int a,const char*key,const char *value,C color=ink){
  text(x,y,ft::mono,key,dim);text(x+a,y,ft::mono,value,color,1);
 }
 void track(int x,int y,int a,int percent,C c){
  for(int i=0;i<25;i++)box(x+i*a/25,y,a/25-4,10,i*4<percent?c:grid);
 }
 void home(const Snapshot&s){
  for(int k=0;k<2;++k){
   int x=24+415*k;C c=k?mc:mt;auto &n=s.net[k];
   card(x,114,399,236,mix(grid,c,12),mix(panel,c,2));box(x+19,114,80,4,c);
   text(x+20,162,ft::head,k?"MeshCore":"Meshtastic",c);
   text(x+375,160,ft::label,k?"MC":"MT",dim,1);
   const char *num=fmt("%u",n.count);
   text(x+17,244,width(ft::big,num)<310?ft::big:ft::num,num);
   text(x+376,242,ft::label,"RX",dim,1);box(x+19,265,361,1,grid);
   text(x+20,297,ft::label,"RSSI / dBm",dim);text(x+215,297,ft::label,"SNR / dB",dim);
   text(x+20,331,ft::mono,n.count?fmt("%.1f",n.rssi*.1):"--",c);
   text(x+215,331,ft::mono,n.count?fmt("%+.1f",n.snr*.1):"--",c);
  }
  card(24,366,814,247);text(45,406,ft::ui,"Packet activity");text(814,405,ft::label,"LAST MINUTE",dim,1);bars(46,427,767,134,s);
  card(854,114,402,499);text(878,158,ft::head,"Receiver links");
  for(int i=0;i<2;i++){
   int y=202+75*i;row(878,y,354,i?"W10":"T-Deck",s.link[i]==2?fmt("%u%%",s.quality[i]):link(s.link[i]),s.link[i]==2?(i?mc:mt):dim);
   track(878,y+16,354,s.quality[i],i?mc:mt);
  }
  text(878,333,ft::label,"HEARTBEAT QUALITY",dim);box(878,351,355,1,grid);
  text(878,395,ft::ui,"W10 sensors");
  row(878,443,354,"GPS",s.sats<0?"--":fmt("%s / %d sat",s.fix?"FIX":"NO FIX",s.sats),s.fix?mt:gold);
  row(878,486,354,"Temperature",s.env?fmt("%.1f C",s.temperature*.1):"--");
  row(878,529,354,"Humidity",s.env?fmt("%.1f %%",s.humidity*.1):"--");
  row(878,583,354,"Nano SD",s.sd?fmt("%u GB",s.capacity):"OFF",s.sd?mt:gold);
 }
 void charts(const Snapshot&s){
  card(24,114,1232,228);text(48,155,ft::ui,"Packets per two seconds");text(1208,155,ft::mono,"MeshCore",mc,1);text(1038,155,ft::mono,"Meshtastic",mt,1);bars(49,172,1180,123,s);
  for(int i=0;i<2;i++){
   auto &n=s.net[i];int x=24+624*i;C c=i?mc:mt;
   card(x,358,608,255);text(x+23,401,ft::ui,i?"MeshCore RSSI":"Meshtastic RSSI",c);
   text(x+584,401,ft::mono,n.count?fmt("%.1f dBm",n.rssi*.1):"NO RX",ink,1);
   for(int j=0;j<3;++j){text(x+22,440+64*j,ft::label,fmt("%d",-70*j),dim);box(x+82,434+64*j,500,1,grid);}
   int px=0,py=0,len=n.count<30?n.count:30;
   for(int k=0;k<len;k++){
    int xx=x+582-(len-1-k)*500/29,yy=434+clamp(-n.history[k],0,1400)*128/1400;
    if(k)line(px,py,xx,yy,c,3);
    box(xx-3,yy-3,6,6,c);px=xx;py=yy;
   }
   text(x+82,594,ft::label,"LAST 30 RECEPTIONS",dim);
  }
 }
 void packets(const Snapshot&s){
  const char*labels[]={"Raw","Text","Group","Advertisement","ACK","Direct","Other","Position","Node info","Telemetry","Data","Bad frame","Unknown","Route"};
  uint32_t tagged=s.net[0].tagged+s.net[1].tagged;
  card(24,114,1232,79);text(47,165,ft::head,"Packet classes");
  text(1227,161,ft::mono,fmt("%u tagged    /    %u untagged    /    %u likely repeats",tagged,s.untagged,s.net[0].repeats+s.net[1].repeats),dim,1);
  for(int j=0;j<2;j++){int x=24+j*624;card(x,209,608,404);
   for(int k=0;k<7;++k){int i=j*7+k,y=250+55*k;
    text(x+23,y,ft::ui,labels[i],s.types[i]?ink:dim);
    box(x+245,y-11,198,7,grid);box(x+245,y-11,tagged?int(198ull*s.types[i]/tagged):0,7,j?mc:mt);
    text(x+584,y,ft::mono,fmt("%u",s.types[i]),s.types[i]?ink:dim,1);
   }
  }
 }
 void links(const Snapshot&s){
  for(int i=0;i<2;i++){
   int x=24+i*624;C c=i?mc:mt;
   card(x,114,608,269);text(x+24,166,ft::head,i?"W10 Lab":"T-Deck Plus",c);
   text(x+583,165,ft::mono,link(s.link[i]),s.link[i]==2?c:dim,1);
   row(x+24,218,558,"Profile",i?(s.labInfo?"MC fixed":"--"):deck(s));
   row(x+24,268,558,"Heartbeat",s.link[i]==2?fmt("%u%%",s.quality[i]):"--");
   track(x+24,296,558,s.quality[i],c);
   text(x+24,354,ft::label,"RECENT WIRELESS CONFIRMATIONS",dim);
  }
  card(24,399,1232,214);text(48,449,ft::head,"Environment");
  text(1230,447,ft::mono,s.labInfo?"W10 ONLINE":s.page==4?"WAITING FOR W10":"SPLIT MODE ONLY",s.labInfo?mc:dim,1);
  const char*keys[]={"GPS STATE","SATELLITES","TEMPERATURE","HUMIDITY"};
  const char*values[]={s.sats<0?"--":s.fix?"FIX":"NO FIX",s.sats<0?"--":fmt("%d",s.sats),s.env?fmt("%.1f C",s.temperature*.1):"--",s.env?fmt("%.1f %%",s.humidity*.1):"--"};
  for(int i=0;i<4;i++){text(48+i*302,511,ft::label,keys[i],dim);text(48+i*302,570,ft::num,values[i],!i&&!s.fix?gold:ink);}
 }
 void session(const Snapshot&s){
  card(24,114,410,499);text(49,162,ft::head,"Nano session");
  row(49,216,359,"State",(preview||live.mode==Mapping)?"MAP REC":activity(s),s.state==1?red:mt);
  row(49,258,359,"Source",page(s.source));
  row(49,300,359,s.state==0?"Selected":"Session",s.session?fmt("S%04u",s.session):"--");
  row(49,342,359,"File rows",fmt("%u",s.rows));
  row(49,384,359,"Recording",s.state==1?elapsed(s.duration):"--");
  row(49,426,359,"RX span",elapsed(s.span));
  row(49,468,359,"Card",s.sd?fmt("%u GB",s.capacity):"OFF");
  box(49,505,360,1,grid);text(49,549,ft::ui,"Use Nano Vision to record,",dim);
  text(49,582,ft::ui,"stop or replay a session.",dim);
  card(450,114,806,499);text(474,162,ft::head,"Summary");text(928,162,ft::ui,"Meshtastic",mt,1);text(1228,162,ft::ui,"MeshCore",mc,1);
  const char*names[]={"Receptions","Likely repeats","Bytes","Mean RSSI / dBm","Low / dBm","High / dBm","Mean SNR / dB"};
  for(int j=0;j<7;j++){
   int y=232+j*58;box(474,y-38,754,1,grid);text(474,y,ft::ui,names[j],dim);
   for(int i=0;i<2;i++){
    auto &n=s.net[i];int v[]={0,0,0,n.avg,n.low,n.high,n.avgSnr};
    const char*word=j==0?fmt("%u",n.count):j==1?(n.tagged?fmt("%u",n.repeats):"--"):j==2?fmt("%u",n.bytes):n.count?fmt("%.1f",v[j]*.1):"--";
    text(928+i*300,y,ft::mono,word,i?mc:mt,1);
   }
  }
 }
 void system(const Snapshot&s,bool fresh,bool wifi,int rssi){
  card(24,114,608,499);text(50,167,ft::head,"Dashboard");
  row(50,225,552,"D1001 firmware","0.3.0");
  row(50,276,552,"Nano Wi-Fi",wifi?fmt("%d dBm",rssi):"Offline",wifi?mt:dim);
  row(50,327,552,"Snapshot",preview?"Simulated":fresh?"Current":"Waiting");
  row(50,378,552,"Nano uptime",fresh?elapsed(s.uptime):"--");
  row(50,429,552,"Nano battery",fresh&&s.mv?fmt("~%.2f V",s.mv*.001):"--");
  row(50,480,552,"Split filtered",fresh?fmt("%u",s.filtered):"--");
  text(50,566,ft::label,"LOCAL DISPLAY   /   READ ONLY",dim);
  card(648,114,608,499);text(675,167,ft::head,"Display settings");
  text(675,220,ft::ui,"Brightness",dim);
  const char *v[]={"Low","Medium","High"};
  for(int i=0;i<3;++i){card(675+i*187,244,174,72,i==light?mt:grid,bg);text(762+i*187,289,ft::ui,v[i],i==light?mt:ink,2);}
  card(675,354,548,78,preview?gold:mc,bg);text(948,402,ft::ui,preview?"Leave simulated data":"Show simulated data",preview?gold:mc,2);
  text(675,497,ft::ui,"Hold 4 seconds to calibrate touch.",dim);
  card(675,516,548,72,red,bg);text(948,562,ft::ui,rotationSaved?"Flip screen":"Flipped / not saved",red,2);
 }
 void touch(int x,int y,bool fresh){
  if(x<0||x>=w||y<0||y>=h)return;
  if(tab==5&&expanded&&fresh){mapTouch(x,y);return;}
  if(y>=631){tab=x*7/w;expanded=false;return;}
  if(tab==5&&fresh){mapTouch(x,y);return;}
  if(tab==6){
   if(x>=675&&x<1223&&y>=244&&y<=316)light=(x-675)/187;
   if(x>=675&&x<1223&&y>=354&&y<=432){preview=!preview;tab=0;}
  }else if(!fresh&&x>=451&&x<829&&y>=472&&y<550){preview=true;tab=0;}
  else if(tab==0&&fresh){if(x>854)tab=3;else if(y>=366)tab=1;else if(y>=114)tab=4;}
 }
 void foot(bool wifi,int rssi,bool ready,bool calibrated){
  box(0,720,w,80,bg);box(0,720,w,1,grid);
  text(26,770,ft::mono,"D1001 ATLAS   /   0.3.0",ink);
  text(640,770,ft::mono,preview?"SIMULATED DATA":!ready?"CHECK C6 LINK":wifi?fmt("WI-FI %d dBm",rssi):"WAITING FOR NANO",preview||!ready?gold:wifi?mt:dim,2);
  text(1254,770,ft::mono,calibrated?"READ ONLY":"TAP TO CALIBRATE",calibrated?dim:gold,1);
 }
 void render(const Snapshot&s,bool fresh,bool wifi,int rssi){
  if(!fresh)expanded=false;
  if(tab==5&&fresh&&expanded){atlasView(s);return;}
  heading(s,fresh,wifi);nav();
  if(tab==6){system(s,fresh,wifi,rssi);return;}
  if(!fresh){
   card(160,151,960,431);logo(591,182,98);
   text(640,343,ft::head,wifi?"Waiting for fresh data":"Connecting to Nano Vision",ink,2);
   text(640,402,ft::ui,"Power on your Nano. Atlas needs Nano 0.7.0.",dim,2);
   text(640,440,ft::ui,"Keep other dashboards disconnected.",dim,2);
   card(451,472,378,78,mc,bg);text(640,521,ft::ui,"Preview simulated data",mc,2);return;
  }
  switch(tab){case 0:home(s);break;case 1:charts(s);break;case 2:packets(s);break;case 3:links(s);break;case 4:session(s);break;case 5:atlasView(s);break;}
 }
};
inline Snapshot example(){
 Snapshot s{};s.magic=answer;s.token=1;s.page=s.source=4;s.state=1;s.session=14;
 s.mv=3890;s.duration=166000;s.span=162000;s.uptime=198000;s.sd=1;s.capacity=16;
 s.labInfo=s.env=s.deckInfo=s.radioReady=1;s.fix=1;s.sats=10;s.temperature=295;s.humidity=345;
 for(int k=0;k<2;k++){
   auto &n=s.net[k];s.link[k]=2;s.quality[k]=k?100:92;n.count=n.tagged=k?42:32;n.repeats=k?3:2;
   n.rssi=k?-920:-320;n.snr=k?105:53;n.high=n.rssi+40;n.low=n.rssi-176;
   n.avg=n.rssi-68;n.avgSnr=n.snr-10;n.bytes=n.count*(k?64:27);s.rows+=n.count;
   for(int j=0;j<30;j++){
    n.bins[j]=(j*17+j*j*13+k*23)%11<6?0:(j*3+k)%4+1;
    n.history[j]=j==29?n.rssi:n.low+(j*79+j*j*6+k*47)%207;
   }
 }
 unsigned a[]={0,16,9,13,11,1,4,5,4,8,2,0,1,0};
 for(int i=0;i<14;++i)s.types[i]=a[i];
 return s;
}
}
