#pragma once
#include "demo.h"
namespace nx {
// v0.1.0 used the clockwise panel transform. The opposite landscape is now the default.
constexpr int widthPx=1280, heightPx=800;
inline int panelOffset(int x,int y,bool flipped){
  return flipped ? (widthPx-1-x)*heightPx+y : x*heightPx+(heightPx-1-y);
}
inline void blitLandscape(uint16_t *dst,const uint16_t *src,bool flipped){
  for(int j=0;j<heightPx;j+=32)for(int i=0;i<widthPx;i+=32)
    for(int x=i;x<i+32;x++)for(int y=j;y<j+32;y++)
      dst[panelOffset(x,y,flipped)]=src[y*widthPx+x];
}
// Keep the calibration in the orientation where its targets were touched.
// Old calibration records correspond to the original, unflipped orientation.
struct TouchMap {
  Calibration cal{};
  uint32_t at180=0;
  bool ok() const {return at180<=1 && cal.ok();}
  bool project(int a,int b,bool flipped,int &x,int &y) const{
    if(!cal.project(a,b,x,y))return false;
    if(bool(at180)!=flipped){x=widthPx-1-x;y=heightPx-1-y;}
    return true;
  }
};
constexpr int flipX=674,flipY=570,flipW=552,flipH=97;
inline bool onFlip(int x,int y){
  return x>=flipX&&x<flipX+flipW&&y>=flipY&&y<flipY+flipH;
}
}
