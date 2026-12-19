#pragma once
#include "netkit.h"
#include "display.h"
namespace nxr {
using namespace ui;
inline const char *names[]={"Connections","L2 Remote","Standalone Bridge","Desktop Remote","Pi Remote","Nexus GO Atlas","Demo Mode"};
inline void put(char*dst,size_t n,const char*t){
 snprintf(dst,n,"%s",t);
 for(;*dst;dst++)if(*dst<32||*dst>126)*dst='?';
}
inline void log(State&s,const char*line){
 memmove(s.lines[1],s.lines[0],sizeof(s.lines[0])*4);
 put(s.lines[0],128,line);
}
struct Panel {
 Screen &f;
 State s{};
 uint32_t samples[2][30]{},previous[2]{},bucket=0;
 bool sampled=false;
 void record(uint32_t now){
  if(!live){sampled=false;return;}
  if(!sampled||now-bucket>=60000||s.received[0]<previous[0]||s.received[1]<previous[1]){
   memset(samples,0,sizeof samples);bucket=now;sampled=true;
   memcpy(previous,s.received,sizeof previous);return;
  }
  while(now-bucket>=2000){
   for(auto&row:samples){memmove(row,row+1,29*sizeof(uint32_t));row[29]=0;}
   bucket+=2000;
  }
  for(int i=0;i<2;i++){samples[i][29]+=s.received[i]-previous[i];previous[i]=s.received[i];}
 }
 int mode=HOME,view=0,pending=POLL,send=MT,confirm=0;
 bool change=false,live=false,shift=false;
 uint32_t reviewAt=0;
 char draft[101]{},note[86]="";
 uint8_t channels[2]{},reviewMT=0,reviewMC=0,reviewSim=0;
 const char *keys[4]={"1234567890","QWERTYUIOP","ASDFGHJKL.","ZXCVBNM,?!"};
 void select(int v){
  mode=v;sampled=false;change=true;confirm=pending=0;view=v==DIRECT?3:0;live=false;s={};s.mode=v;
  draft[0]=note[0]=0;shift=false;send=MT;
  f.clearLive();f.tab=0;f.preview=v==DEMO;
 }
 void say(const char*t){put(note,sizeof note,t);}
 void lose(){sampled=live=false;s={};s.mode=mode;pending=confirm=view=0;draft[0]=0;}
 void btn(int x,int y,int wid,const char*name,C color=ink,bool active=false){
  f.card(x,y,wid,66,active?color:grid,active?f.mix(bg,color,5):panel);
  f.text(x+wid/2,y+42,ft::ui,name,color,2);
 }
 void textfit(int x,int y,int width,const char*t,C col){
  char b[132];put(b,sizeof b,t);int n=strlen(b);
  while(n&&f.width(ft::mono,b)>width)b[--n]=0;
  if(n>=3&&strlen(t)>unsigned(n))memcpy(b+n-3,"...",3);
  f.text(x,y,ft::mono,b,col);
 }
 void heading(){
  f.box(0,0,w,h,bg);f.logo(30,15,84);
  f.text(137,42,ft::label,"ANUBIS DARKWATCH",dim);
  f.text(135,87,ft::brand,"MESH",red);
  f.text(145+f.width(ft::brand,"MESH"),87,ft::brand,"NEXUS",ink);
  f.box(512,25,2,61,grid);
  f.text(541,71,ft::head,mode?names[mode]:"Command Center");
  f.box(0,115,w,2,grid);
  if(mode)btn(1020,23,230,"Connections",red);
  else f.text(1238,68,ft::mono,"D1001   /   0.3.0",dim,1);
 }
 void home(){
  heading();f.text(36,173,ft::head,"Choose a connection");
  f.text(1240,170,ft::label,"SEEED STUDIO   /   FIELD KIT",mt,1);
  const char *a[]={"Wio Tracker L2 Pro","2 x XIAO S3 + Wio SX1262","Windows / Linux / Mac","Raspberry Pi 5","Nano Vision 1.47 in","No radios required"};
  const char *b[]={"Private Wi-Fi + BLE peer","Wi-Fi radio APIs","Local bridge companion","USB or Whisplay bridge","Wireless recorder + GPS","Simulated activity"};
  const char *c[]={"L2 SOURCE BUILD REQUIRED","TCP   /   4403 + 5000","ENCRYPTED   /   LAN","ENCRYPTED   /   LAN","READ ONLY   /   NXKEY","OFFLINE   /   NO TX"};
  for(int i=0;i<6;i++){
   int x=32+(i%3)*411,y=207+(i/3)*239;C accent=i<2?mt:i<4?mc:i==4?gold:purple;
   f.card(x,y,392,218,f.mix(grid,accent,9),panel);
   f.box(x+21,y+19,4,23,accent);f.text(x+39,y+38,ft::label,fmt("0%d    /    %s",i+1,i==0?"PORTABLE":i==1?"DIRECT":i==4?"RECORDER":i==5?"PREVIEW":"REMOTE"),accent);
   f.icon(x+333,y+19,(i+3)%7,accent);
   f.text(x+20,y+88,ft::head,names[i+1]);
   textfit(x+20,y+126,350,a[i],ink);textfit(x+20,y+155,350,b[i],dim);
   f.text(x+20,y+197,ft::label,c[i],accent);
  }
  f.text(36,733,ft::mono,"Bridge controls start locked until a link is verified.",dim);
  f.text(36,769,ft::mono,"Choose Demo Mode to test the display without connecting.",dim);
  btn(1011,710,231,"Brightness",gold);
 }
 void atlasBar(){
  f.box(0,720,1280,80,bg);btn(25,727,230,"Connections",red);
  f.text(650,771,ft::mono,mode==DEMO?"OFFLINE DEMO   /   NO RADIO":f.preview?"ATLAS PREVIEW":"NANO VISION   /   READ ONLY",dim,2);
  btn(1018,727,230,"Brightness",gold);
 }
 void render(){
  if(!mode){home();return;}
  heading();
  if(view==3){
   f.text(40,186,ft::head,"Two Seeed XIAO ESP32-S3 + Wio SX1262 gateways");
   f.text(42,235,ft::ui,"Select the private channel slot on each radio. Verify both in the native apps.",dim);
   for(int j=0;j<2;j++){
    int y=275+j*150;C color=j?mc:mt;
    f.text(43,y+26,ft::ui,j?"MeshCore Wi-Fi Companion  /  TCP 5000":"Meshtastic Wi-Fi  /  TCP 4403",color);
    for(int i=0;i<8;i++)btn(40+i*151,y+46,133,fmt("%d",i),color,channels[j]==i);
   }
   f.text(42,609,ft::mono,"Slot 0 can be public. Use an isolated LAN. Close any other bridge first.",gold);
   btn(40,663,1194,"Connect both gateways   /   Start paused",mt,true);
   return;
  }
  if(confirm){
   f.text(42,191,ft::head,confirm==ENABLE?"Enable forwarding?":"Review this transmission");
   f.text(42,253,ft::ui,fmt("MT channel %u   /   MC channel %u   /   %s",reviewMT,reviewMC,reviewSim?"SIMULATION":"LIVE RADIOS"),reviewSim?gold:mt);
   f.card(40,298,1200,210);
   f.text(69,352,ft::ui,confirm==ENABLE?"Two-way relay on these channels":confirm==MT?"Send to Meshtastic":confirm==MC?"Send to MeshCore":"Send once to each network");
   if(confirm!=ENABLE){
    f.text(69,411,ft::mono,fmt("[NEXUS LOCAL] %.60s",draft),ink);
    if(strlen(draft)>60)f.text(69,450,ft::mono,draft+60);
   }
   f.text(40,560,ft::mono,"Use opt-in channels only. A local submission cannot prove on-air delivery.",dim);
   btn(40,641,580,"Cancel",dim);btn(651,641,589,confirm==ENABLE?"Confirm bridge":"Confirm send",red,true);return;
  }
  if(view==1){
   for(int i=0;i<3;i++)btn(34+i*408,143,393,i==0?"Meshtastic":i==1?"MeshCore":"Both networks",i==0?mt:i==1?mc:gold,send==MT+i);
   f.card(34,227,1210,94,grid,panel);
   f.text(55,264,ft::mono,*draft?fmt("%.65s",draft):"Type a channel message",*draft?ink:dim);
   if(strlen(draft)>65)f.text(55,299,ft::mono,draft+65);
   f.text(1220,299,ft::label,fmt("%u / 100",unsigned(strlen(draft))),dim,1);
   for(int j=0;j<4;j++)for(int i=0;i<10;i++){
    char k=keys[j][i];if(!shift&&k>='A'&&k<='Z')k+=32;
    btn(34+i*122,339+j*76,112,fmt("%c",k));
   }
   btn(34,646,170,"Shift",mc,shift);btn(216,646,360,"Space");btn(588,646,180,"Delete");btn(780,646,190,"Back");btn(982,646,262,"Review",mt,true);
   f.text(36,765,ft::mono,"Manual sends can transmit while automatic forwarding is paused.",gold);return;
  }
  C col=live?(s.sim?gold:mt):gold;
  for(int j=0;j<2;j++){
   int x=32+j*415;C c=j?mc:mt;
   f.card(x,142,395,157,grid,panel);f.icon(x+22,163,3,c);
   f.text(x+66,185,ft::ui,j?"MeshCore":"Meshtastic",c);
   f.text(x+22,239,ft::head,live?fmt("%u received",unsigned(s.received[j])):"Waiting",ink);
   f.text(x+22,276,ft::mono,live?fmt("CH %u   /   %s",j?s.mc:s.mt,(s.ready&(1<<j))?"CONNECTED":"NO LINK"):"NO FEED",dim);
  }
  f.card(862,142,385,157,grid,panel);
  f.text(884,185,ft::ui,!live?"Link offline":s.sim?"Simulator":"Bridge",col);
  f.text(884,239,ft::head,!live?"Unknown":s.enabled?"Forwarding":"Paused",s.enabled?mt:dim);
  f.text(884,276,ft::mono,fmt("MT > MC %u   MC > MT %u",unsigned(s.forwarded[0]),unsigned(s.forwarded[1])),dim);
  if(view==2){
   f.text(36,345,ft::label,"RECEIVED   /   2 SECOND INTERVALS",red);
   f.text(1230,345,ft::mono,fmt("Uptime   %uh %um %us",unsigned(s.seconds/3600),unsigned(s.seconds/60%60),unsigned(s.seconds%60)),dim,1);
   uint32_t peak=1;
   for(auto &row:samples)for(auto v:row)if(v>peak)peak=v;
   f.card(36,365,1206,226,grid,panel);
   for(int i=0;i<30;i++)for(int j=0;j<2;j++){
    int h=int(159ull*samples[j][i]/peak);
    if(h)f.box(55+39*i+j*17,541-h,15,h,j?mc:mt);
   }
   f.box(55,542,1167,2,grid);
   f.text(55,574,ft::mono,"-60 s",dim);f.text(640,574,ft::mono,fmt("Peak   %u",unsigned(peak)),dim,2);
   f.text(1220,574,ft::mono,"Now",dim,1);
   btn(32,685,370,"Activity",ink);btn(419,685,380,"Brightness",gold);
   if(s.enabled&&s.controls)btn(819,685,428,"Pause bridge",red);
   return;
  }
  f.text(36,345,ft::label,"ACTIVITY   /   MOST RECENT FIRST",red);
  f.text(1230,345,ft::mono,live?"Tap a card for stats":"",dim,1);
  for(int k=0;k<5;k++){
   f.box(36,365+48*k,1207,1,grid);
   if(live)textfit(44,398+48*k,1187,s.lines[k],k?dim:ink);
  }
  textfit(36,644,1200,*note?note:s.note,col);
  btn(32,685,370,s.enabled?"Pause bridge":"Enable bridge",s.controls?red:dim,s.enabled);
  btn(419,685,380,"Compose",s.controls?mt:dim);btn(819,685,428,"Brightness",gold);
 }
 void tap(int x,int y,uint32_t now){
  if(!mode){
   if(y>=710&&x>=1011)f.light=(f.light+1)%3;
   if(x>=32&&y>=207&&y<665&&(x-32)%411<392&&(x-32)/411<3&&(y-207)%239<218)select(1+(x-32)/411+3*((y-207)/239));
   return;
  }
  if(mode>=ATLAS){
   if(y>=727&&x<=255)select(HOME);
   else if(y>=727&&x>=1018)f.light=(f.light+1)%3;
   return;
  }
  if(y<110&&x>=1020){
   if(live&&s.enabled&&mode!=DIRECT&&s.controls){say("Pause the remote bridge before leaving this screen.");view=confirm=0;return;}
   select(HOME);return;
  }
  if(view==3){
   for(int j=0;j<2;j++)if(y>=321+j*150&&y<387+j*150&&x>=40&&x<1248&&(x-40)%151<133)channels[j]=(x-40)/151;
   if(y>=663&&y<729){view=0;change=true;}return;
  }
  if(confirm){
   if(y>=641&&y<707){
    if(x<620){confirm=0;return;}
    if(x>=651){
     if(now-reviewAt<20000&&live&&s.controls&&s.ready==3&&reviewSim==s.sim&&reviewMT==s.mt&&reviewMC==s.mc)pending=confirm;
     else say("Review expired or link changed. Check both radios.");
     confirm=view=0;
    }
   }return;
  }
  if(view==2){
   if(y>=685&&y<751){
    if(x<402)view=0;
    else if(x<800)f.light=(f.light+1)%3;
    else if(s.controls&&s.enabled){pending=PAUSE;view=0;}
   }
   return;
  }
  if(!view&&live&&y>=142&&y<300){view=2;return;}
  if(view==1){
   if(y>=143&&y<209&&x>=34&&x<1244)send=MT+(x-34)/408;
   size_t n=strlen(draft);char k=0;
   if(y>=339&&y<642&&x>=34&&x<1244&&(y-339)%76<66){
    k=keys[(y-339)/76][(x-34)/122];
    if(!shift&&k>='A'&&k<='Z')k+=32;
   }
   if(y>=646&&y<712){
    if(x<204)shift=!shift;else if(x<576)k=' ';else if(x<768){if(n)draft[n-1]=0;}
    else if(x<970)view=0;else if(*draft&&strspn(draft," ")!=n)confirm=send;
   }
   if(n<100&&k){draft[n]=k;draft[n+1]=0;}
  }else if(y>=685&&y<751){
   if(x>=819)f.light=(f.light+1)%3;
   else if(!live||!s.controls)say("Controls locked. Check the source and its permissions.");
   else if(x<402&&s.enabled)pending=PAUSE;
   else if(s.ready!=3)say("Wait for both links before enabling or sending.");
   else if(x<402)confirm=ENABLE;
   else view=1;
  }
  if(confirm){reviewAt=now;reviewSim=s.sim;reviewMT=s.mt;reviewMC=s.mc;}
 }
};
}
