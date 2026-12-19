#pragma once
#include <stdint.h>
#include <string.h>
namespace nx {
struct Packet {
 uint32_t up=0,flags=1,status[2]={1,1},rx[2]={},sent[2]={},blocked=0,submitted=0,queued=0;
 int32_t rf[4]={9999,9999,9999,9999};
 uint32_t bins[2][12]={};
};
struct Demo {
 Packet data{};
 bool automatic=true;
 uint32_t origin=0,slot=0,next=0,lastTx=0,clock=0;
 unsigned lastRadio=0,reason=0;
 uint32_t seed=3128;
 uint32_t randomValue(){seed=1664525U*seed+1013904223U;return seed>>8;}
 void event(unsigned radio,bool duplicate=false){
  if(radio>1)return;
  data.rx[radio]++;data.bins[radio][11]++;lastRadio=radio;
  data.rf[radio*2]=-(radio?920:635)-int(randomValue()%270);
  data.rf[radio*2+1]=(radio?-80:20)+int(randomValue()%110);
  if(duplicate){++data.blocked;reason=3;return;}
  if(!data.flags){reason=2;return;}
  if(clock-lastTx<5000){++data.blocked;reason=4;return;}
  data.submitted++;data.sent[radio]++;data.bins[1-radio][11]++;
  lastTx=clock;reason=1;
 }
 void tick(uint32_t now){
  clock=now;data.up=(now-origin)/1000;
  uint32_t shift=(now-slot)/5000;
  if(shift){
   slot+=5000*shift;
   for(auto&v:data.bins){
    if(shift>=12)memset(v,0,sizeof v);
    else{memmove(v,v+shift,(12-shift)*4);memset(v+12-shift,0,shift*4);}
   }
  }
  if(automatic&&int32_t(now-next)>=0){
   event(randomValue()%2);next=now+1000+randomValue()%3800;
  }
 }
 void reset(uint32_t now,bool seedHistory=false){
  *this=Demo{};origin=slot=clock=now;next=now+1800;lastTx=now-6000;
  if(!seedHistory){automatic=false;return;}
  // Generate one minute of simulated history, then continue in real time.
  origin=slot=next=now-60000; lastTx=origin-6000;
  for(uint32_t i=0;i<=60000;i+=250)tick(origin+i);
 }
 void action(int key,uint32_t now){
  tick(now);
  switch(key){
   case 0:event(0);break;
   case 1:event(1);break;
   case 2:data.flags^=1;reason=0;break;
   case 3:automatic=!automatic;next=now+1800;break;
   case 4:if(data.rx[0]||data.rx[1])event(lastRadio,true);break;
   case 5:reset(now);break;
  }
 }
};
struct Point {int a,b;};
struct Calibration {
 Point p[3];
 int det()const{return (p[1].a-p[0].a)*(p[2].b-p[0].b)-(p[1].b-p[0].b)*(p[2].a-p[0].a);}
 bool ok()const{
  for(auto v:p)if((unsigned)v.a>4095||(unsigned)v.b>4095)return false;
  return det()>50000||det()< -50000;
 }
 bool project(int a,int b,int &x,int &y)const{
  if(!ok())return false;
  a-=p[0].a;b-=p[0].b;
  x=100+int(1080LL*(a*(p[2].b-p[0].b)-b*(p[2].a-p[0].a))/det());
  y=100+int(600LL*(b*(p[1].a-p[0].a)-a*(p[1].b-p[0].b))/det());
  return x>=-40&&x<=1320&&y>=-40&&y<=840;
 }
};
}
