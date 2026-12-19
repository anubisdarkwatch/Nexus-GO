#pragma once
#include "command.h"
namespace nxr {
// Only the public channel-text fields from the Meshtastic protobuf are used.
struct Fields {
 const uint8_t*buf; int size;
 static bool var(const uint8_t*&p,const uint8_t*end,uint32_t&v){
  v=0;for(int k=0;k<5&&p<end;k++){uint8_t c=*p++;if(k==4&&c>15)return false;v|=uint32_t(c&127)<<(7*k);if(!(c&128))return true;}return false;
 }
 bool get(int field,int type,uint32_t&n,Fields&out)const{
  auto p=buf,e=p+size;
  while(p<e){
   uint32_t tag,v=0;if(!var(p,e,tag)||!tag)return false;
   uint32_t len=0;
   switch(tag&7){
    case 0:if(!var(p,e,v))return false;break;
    case 1:len=8;break;
    case 2:if(!var(p,e,len))return false;break;
    case 5:len=4;break;
    default:return false;
   }
   if(len>size_t(e-p))return false;
   if(tag==unsigned(field*8+type)){
    if(type==5)memcpy(&v,p,4);
    n=v;out={p,int(len)};return true;
   }
   p+=len;
  }
  return false;
 }
 uint32_t num(int id,int type=0,uint32_t otherwise=0)const{
  Fields out{};uint32_t v;return get(id,type,v,out)?v:otherwise;
 }
 Fields sub(int id)const{Fields out{buf,0};uint32_t v;get(id,2,v,out);return out;}
};
struct Wire {
 uint8_t data[512];int n=0;
 void add(uint8_t b){if(n<512)data[n++]=b;}
 void var(uint32_t x){while(x>127){add(x|128);x>>=7;}add(x);}
 void raw(const void*p,int size){if(size<=512-n){memcpy(data+n,p,size);n+=size;}}
 void field(int tag,const void*p,int len){var(tag*8+2);var(len);raw(p,len);}
 void textMT(const char*t,uint8_t ch){
  Wire payload,packet;payload.add(8);payload.add(1);payload.field(2,t,strlen(t));
  packet.add(21);uint32_t dest=0xffffffff;packet.raw(&dest,4);packet.add(24);packet.add(ch);
  packet.field(4,payload.data,payload.n);
  field(1,packet.data,packet.n);
 }
};
struct Parser {
 uint8_t b[1028];int n=0;
 int push(uint8_t x,bool mc){
  if(!n&&x!=(mc?'>' :0x94))return 0;
  if(!mc&&n==1&&x!=0xc3){n=(x==0x94);return 0;}
  b[n++]=x;int h=mc?3:4;if(n<h)return 0;
  int len=mc?b[1]+256*b[2]:256*b[2]+b[3];
  if(!len||len>1024){n=0;return -1;}
  if(n==len+h){n=0;return len;}return 0;
 }
};
struct Protect {
 uint32_t ids[32]{},at[32]{},index=0,last=0;
 bool allow(int src,const char*t,uint32_t now){
  if(strstr(t,"[NEXUS")||!t[0]||strlen(t)>135)return false;
  uint32_t id=2166136261u+src;
  for(auto p=t;*p;++p)id=(id^uint8_t(*p))*16777619u;
  for(int i=0;i<32;i++)if(ids[i]==id&&now-at[i]<90000)return false;
  ids[index%32]=id;at[index++%32]=now;
  if(last&&now-last<5000)return false;
  last=now;return true;
 }
};
#ifndef NX_HOST
struct Direct {
 WiFiClient sock[2];Parser parser[2];Protect guard;
 uint32_t tries[2]{},want=0,own=0,lastMC=0,clockMC=0,check=0,openAt[2]{},since=0;
 bool app=false,sync=false;
 void reset(Panel&p){
  for(auto&c:sock)c.stop();
  tries[0]=tries[1]=own=want=lastMC=check=0;app=sync=false;
  parser[0].n=parser[1].n=0;p.lose();since=millis();
 }
 bool write(int i,const uint8_t*b,int n){
  uint8_t frame[516]={0x94,0xc3,uint8_t(n>>8),uint8_t(n)};int h=4;
  if(i){frame[0]='<';frame[1]=n;frame[2]=n>>8;h=3;}
  if(n>512||n<1||!sock[i].connected())return false;
  memcpy(frame+h,b,n);bool ok=sock[i].write(frame,h+n)==size_t(h+n);
  if(!ok)sock[i].stop();
  return ok;
 }
 void cmd(uint8_t v){write(1,&v,1);}
 bool tx(int dest,const char*t,State&s){
  if(s.ready!=3||!sock[0].connected()||!sock[1].connected())return false;
  Wire w;
  if(dest){
   w.add(3);w.add(0);w.add(s.mc);uint32_t ts=clockMC+(millis()-lastMC)/1000;
   w.raw(&ts,4);w.raw(t,strlen(t));
  }else w.textMT(t,s.mt);
  return write(dest,w.data,w.n);
 }
 void received(Panel&p,int from,const uint8_t*data,int len){
  State&s=p.s;if(len<1||len>230||memchr(data,0,len))return;
  char t[245]{};memcpy(t,data,len);s.received[from]++;
  char line[128];snprintf(line,sizeof line,"%s RX   %.110s",from?"MC":"MT",t);log(s,line);
  if(!s.enabled||!guard.allow(from,t,millis()))return;
  char msg[160];snprintf(msg,sizeof msg,"[NEXUS %s] %.135s",from?"MC":"MT",t);
  if(tx(!from,msg,s)){s.forwarded[from]++;p.say("Submitted to socket. Verify delivery on another radio.");}
  else{p.say("Write failed. Forwarding paused.");s.enabled=0;}
 }
 void frame(Panel&p,int i,uint8_t*b,int n){
  State&s=p.s;
  if(!i){
   Fields f{b,n};
   if(f.num(8)){sock[0].stop();return;}
   if(f.sub(3).size)own=f.sub(3).num(1);
   if(own&&want&&f.num(7)==want)s.ready|=1;
   auto pkt=f.sub(2),data=pkt.sub(4),txt=data.sub(2);
   if((s.ready&1)&&pkt.num(1,5)&&pkt.num(1,5)!=own&&pkt.num(2,5)==0xffffffff&&
      pkt.num(3)==s.mt&&data.num(1)==1)received(p,0,txt.buf,txt.size);
   return;
  }
  if(b[0]==5&&n>=8){app=true;uint8_t q[]={22,3};write(1,q,2);}
  if(b[0]==13&&app){cmd(5);cmd(10);}
  if(b[0]==9&&n>=5){memcpy(&clockMC,b+1,4);lastMC=millis();}
  if(b[0]==10&&app)sync=true;
  if(sync&&lastMC)s.ready|=2;
  if(b[0]==0x83||b[0]==7||b[0]==16)cmd(10);
  if(b[0]==1){s.enabled=0;p.say("MeshCore reported an error. Check channel and radio.");}
  if(b[0]==17||b[0]==8){
   int start=b[0]==17?4:1;
   if(sync&&n>start+7&&b[start]==s.mc&&b[start+2]==0)received(p,1,b+start+7,n-start-7);
   cmd(10);
  }
 }
 void run(Panel&p,const Config&cfg,uint32_t now){
  State&s=p.s;s.mt=p.channels[0];s.mc=p.channels[1];s.controls=1;s.seconds=(now-since)/1000;
  for(int i=0;i<2;i++){
   auto&c=sock[i];
   if(!c.connected()){
    if(s.ready&(1<<i)){p.draft[0]=0;p.say("Link lost. Forwarding paused.");p.confirm=0;p.pending=0;p.view=0;}
    s.ready&=~(1<<i);s.enabled=0;
    if(tries[i]&&now-tries[i]<6000)continue;
    tries[i]=now;parser[i].n=0;c.stop();IPAddress ip;
    if(!ip.fromString(i?cfg.mc:cfg.mt)||!c.connect(ip,i?5000:4403,320))continue;
    openAt[i]=now;c.setNoDelay(true);
    if(!i){
     int on=1;c.setSocketOption(SOL_SOCKET,SO_KEEPALIVE,&on,sizeof(on));
     own=0;want=esp_random()|1;Wire q;q.add(24);q.var(want);write(0,q.data,q.n);
    }else{
     app=sync=false;lastMC=0;uint8_t init[13]={1,0,0,0,0,0,0,0,'N','e','x','u','s'};
     write(1,init,13);
    }
   }
   int budget=4096;
   while(budget>0&&c.available()){
    uint8_t buf[256];int n=c.read(buf,sizeof buf);if(n<=0)break;budget-=n;
    for(int j=0;j<n;j++){
     int len=parser[i].push(buf[j],i);if(len<0){c.stop();s.enabled=0;return;}
     if(len)frame(p,i,parser[i].b+(i?3:4),len);
    }
   }
   if((!(s.ready&(1<<i))&&now-openAt[i]>40000)||(i&&lastMC&&millis()-lastMC>35000)){
    c.stop();s.enabled=0;s.ready&=~(1<<i);p.confirm=p.pending=p.view=0;p.draft[0]=0;p.say("Radio timed out. Forwarding paused.");
   }
  }
  if(now-check>12000){check=now;if(s.ready&2)cmd(5);if(s.ready&1){uint8_t hb[]={58,0};write(0,hb,2);}}
  p.live=true;
  if(!p.pending)return;
  int a=p.pending;p.pending=0;
  if(a==PAUSE){s.enabled=0;p.say("Bridge paused.");return;}
  if(s.ready!=3){p.say("Check the Wi-Fi interfaces on both XIAOs.");return;}
  if(a==ENABLE){s.enabled=1;p.say("Forwarding enabled. Only selected broadcast channels are relayed.");return;}
  if(guard.last&&millis()-guard.last<5000){p.say("Wait five seconds and review again.");return;}
  if(strstr(p.draft,"[NEXUS")){p.say("Reserved prefix. Change the message.");return;}
  guard.last=now;
  char msg[122];snprintf(msg,sizeof msg,"[NEXUS LOCAL] %s",p.draft);
  bool m=a!=MC&&tx(0,msg,s),c=a!=MT&&tx(1,msg,s);
  p.say(fmt("MT %s / MC %s   -   verify on receiving radios",a==MC?"skipped":m?"submitted":"failed",a==MT?"skipped":c?"submitted":"failed"));
  p.draft[0]=0;
 }
};
#endif
}
