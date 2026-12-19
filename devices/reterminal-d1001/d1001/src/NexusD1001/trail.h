#pragma once
#include "snapshot.h"
#include <string.h>
namespace nx5 {
// All offsets are decimetres east and north of the first valid fix.
// Only the recorder keeps a geographic origin. V1 messages stay byte identical.
constexpr uint32_t trailQuery=0x3251584e,trailAnswer=0x3253584e;
enum Mode:uint8_t {Idle,Selected,Mapping,Closed,WriteError};
enum Mark:uint8_t {Start,Fix,MT,MC};
struct TrailRequest { uint32_t magic,token,run,next; };
struct TrailPoint {int32_t x,y; int16_t rssi;uint8_t kind,reserved;};
constexpr unsigned batch=48;
struct TrailReply {
 Snapshot base;
 uint32_t version,run,first,total,metres,fixes,mapped,unplaced;
 uint16_t file,count;
 uint8_t mode,located,pad[2];
 TrailPoint points[batch];
};
static_assert(sizeof(TrailPoint)==12&&sizeof(TrailReply)==1028&&sizeof(TrailRequest)==16,"Atlas V2 layout");
inline unsigned length(unsigned count){return sizeof(TrailReply)-(batch-count)*sizeof(TrailPoint);}
inline bool checked(const TrailReply &r,unsigned bytes,uint32_t token){
 if(r.count>batch||bytes!=length(r.count)||!valid(r.base,token)||r.version!=trailAnswer||
    r.mode>WriteError||r.located>1||r.file>9999||r.first>r.total||r.total-r.first<r.count)return false;
 if(r.mode!=Mapping)return !r.count&&!r.located&&!r.run&&!r.total;
 if(!r.run||!r.file||r.base.page!=4||r.base.state!=1||r.mapped>9999||r.unplaced>9999||
    r.mapped+r.unplaced>9999||r.total!=r.fixes+r.mapped||r.total>20000000||
    r.count!=(r.total-r.first<batch?r.total-r.first:batch))return false;
 for(unsigned i=0;i<r.count;i++){
  const TrailPoint &p=r.points[i];
  if(p.kind>MC||p.reserved||p.x< -201000000||p.x>201000000||p.y< -201000000||p.y>201000000||
     p.rssi< -1600||p.rssi>100)return false;
 }
 return true;
}
template<unsigned N> struct Trail {
 TrailPoint points[N]{};
 uint32_t run=0,next=0;
 unsigned size=0;
 bool clipped=false;
 void reset(){run=next=size=0;clipped=false;}
 const TrailPoint &get(unsigned j)const{return points[(next-size+j)%N];}
 void append(TrailPoint p){
  points[next++%N]=p;
  if(size<N)size++;else clipped=true;
 }
 bool ingest(const TrailReply &r){
  if(r.mode!=Mapping){reset();return true;}
  if(r.run!=run){reset();run=r.run;}
  if(r.first<next)return false;
  if(r.first>next){size=0;next=r.first;clipped=true;}
  for(unsigned j=0;j<r.count;++j)append(r.points[j]);
  return true;
 }
};
}
