// Included inside Screen. All distances in the transport use tenths of a metre.
Trail<4096> route;
TrailReply live{};
bool hasAtlas=false,expanded=false,signalLayer=false,follow=false;
int network=0;
void clearLive(){hasAtlas=false;route.reset();live=TrailReply{};}
bool accept(const TrailReply &r){
 if(!route.ingest(r))return false;
 live=r;hasAtlas=true;return true;
}
void mapTouch(int x,int y){
 int base=expanded?648:553;
 if(y<base||y>base+60)return;
 if(x>=38&&x<380)network=(x-38)/114;
 else if(x>=399&&x<541)signalLayer=!signalLayer;
 else if(x>=553&&x<705)follow=!follow;
 else if(x>=717&&x<869)expanded=!expanded;
}
void circle(int x,int y,int radius,C color){
 for(int j=-radius;j<=radius;++j){
  int d=int(sqrtf(float(radius*radius-j*j)));
  box(x-d,y+j,d*2+1,1,color);
 }
}
C signal(int rssi){return rssi>=-800?mt:rssi>=-1000?gold:red;}
void mapButton(int x,int y,int a,const char*label,bool selected,C c=mc){
 card(x,y,a,54,selected?c:grid,selected?mix(panel,c,5):panel);
 text(x+a/2,y+35,ft::mono,label,selected?c:ink,2);
}
static Trail<256>& simulated(){
 static Trail<256> trail;
 if(!trail.size){
  const int v[][2]={{0,0},{35,16},{52,59},{91,75},{132,50},{176,85},{221,77},{250,38},{311,19},{353,52},{375,108},{347,144},{289,152},{237,124},{206,154},{165,178},{110,152},{62,173},{13,148},{-9,115},{10,81}};
  unsigned packet=0;
  for(unsigned i=0;i<=160;i++){
   unsigned j=i==160?19:i/8;
   double k=(i-j*8)/8.;
   int x=lround(10*(v[j][0]*(1-k)+v[j+1][0]*k));
   int y=lround(10*(v[j][1]*(1-k)+v[j+1][1]*k));
   trail.append({x,y,0,uint8_t(i?Fix:Start),0});
   if(i&&packet<74&&i*74/160>packet){
    bool mc=((packet+1)*42/74>packet*42/74);
    int r=-620-(x+100)/9-int(i*41%160);
    if(packet==72)r=-320;
    if(packet==73)r=-920;
    trail.append({x,y,int16_t(r),uint8_t(mc?MC:MT),0});++packet;
   }
  }
 }
 return trail;
}
template<unsigned N>
void plot(const Trail<N>&data,int x,int y,int a,int b,bool located){
 auto left=data.get(0).x,right=left,bottom=data.get(0).y,top=bottom;
 int lx=left,ly=bottom;
 for(unsigned i=0;i<data.size;++i){
   auto q=data.get(i);
   if(q.x<left)left=q.x;
   if(q.x>right)right=q.x;
   if(q.y<bottom)bottom=q.y;
   if(q.y>top)top=q.y;
   if(q.kind<=Fix){lx=q.x;ly=q.y;}
 }
 double cx=follow?lx:(left+right)*.5,cy=follow?ly:(bottom+top)*.5;
 double k=follow?b/1000.:fmin((a-115.)/fmax(250.,right-left),(b-76.)/fmax(250.,top-bottom));
 auto X=[&](int u){return x+a/2+int(lround((u-cx)*k));};
 auto Y=[&](int v){return y+b/2-int(lround((v-cy)*k));};
 auto inside=[&](int u,int v){return u>=x+10&&u<x+a-10&&v>=y+10&&v<y+b-10;};
 double unit=pow(10.,floor(log10(60./k)));
 if(unit*k<60)unit*=unit*k>=30?2:unit*k>=12?5:10;
 double step=unit*k;
 for(double u=x+fmod(X(0)-x,step);u<x+a;u+=step)if(u>=x)box(int(u),y,1,b,rgb(0x1b2d41));
 for(double v=y+fmod(Y(0)-y,step);v<y+b;v+=step)if(v>=y)box(x,int(v),a,1,rgb(0x1b2d41));
 int px=0,py=0;
 bool have=false;
 for(unsigned i=0;i<data.size;++i){
   auto q=data.get(i);if(q.kind>Fix)continue;
   int u=X(q.x),v=Y(q.y);
   if(q.kind==Fix&&have){
     // Clip a segment before rasterizing, especially when following a long route.
     double lo=0,hi=1,du=double(u)-px,dv=double(v)-py;
     auto clip=[&](double d,double margin){
       if(d==0)return margin>=0;
       double k=margin/d;
       if(d<0)lo=fmax(lo,k);else hi=fmin(hi,k);
       return lo<=hi;
     };
     if(clip(-du,px-x-3)&&clip(du,x+a-4-px)&&clip(-dv,py-y-3)&&clip(dv,y+b-4-py))
      line(int(px+lo*du),int(py+lo*dv),int(px+hi*du),int(py+hi*dv),rgb(0x9fbed9),3);
   }
   if(q.kind==Start&&inside(u,v)){circle(u,v,7,ink);circle(u,v,4,bg);}
   px=u;py=v;have=true;
 }
 for(unsigned i=0;i<data.size;++i){
   auto q=data.get(i);
   if(q.kind<MT||(network&&network!=q.kind-1))continue;
   int u=X(q.x),v=Y(q.y);if(!inside(u,v))continue;
   C c=signalLayer?signal(q.rssi):q.kind==MT?mt:mc;
   if(q.kind==MT){circle(u,v,7,bg);circle(u,v,5,c);}
   else{box(u-6,v-6,13,13,bg);box(u-4,v-4,9,9,c);}
 }
 if(have&&inside(px,py)){
   circle(px,py,11,bg);circle(px,py,9,located?ink:gold);circle(px,py,6,bg);circle(px,py,3,located?red:gold);
 }
 text(x+26,y+30,ft::label,"N",ink,2);
 line(x+26,y+38,x+26,y+62,ink,2);line(x+26,y+38,x+19,y+50,ink,2);line(x+26,y+38,x+33,y+50,ink,2);
 int bar=int(step);if(bar>a/2){bar/=2;unit/=2;}
 box(x+15,y+b-18,bar,2,dim);box(x+15,y+b-25,2,9,dim);box(x+15+bar,y+b-25,2,9,dim);
 text(x+15,y+b-32,ft::label,unit>=10000?fmt("%g km",unit/10000.):fmt("%g m",unit/10.),dim);
 if(!preview&&data.next<live.total)text(x+a-15,y+27,ft::label,"SYNCING TRAIL",gold,1);
 else if(data.clipped)text(x+a-15,y+27,ft::label,"RECENT ONLY",gold,1);
}
void atlasView(const Snapshot &s){
 bool recording=preview||live.mode==Mapping;
 bool positioned=preview||live.located;
 int y=expanded?0:114,bar=expanded?648:553,x=expanded?0:24,a=expanded?w:861;
 unsigned id=preview?12:live.file;
 unsigned mapped=preview?74:live.mapped,total=preview?74:live.mapped+live.unplaced;
 unsigned dist=preview?1004:live.metres;
 if(expanded)box(0,0,w,h,bg);
 card(x,y,a,bar-y-12,grid,rgb(0x0a1321));
 text(x+21,y+41,ft::head,"Atlas",ink);
 text(x+127,y+39,ft::mono,preview?"DEMO":recording?fmt("REC A%04u",id):"STANDBY",preview?gold:recording?red:dim);
 if(recording)text(x+310,y+39,ft::mono,positioned?"GPS OK":"NO GPS",positioned?mt:gold);
 if(expanded&&recording){
   text(554,39,ft::mono,elapsed(s.duration));
   text(746,39,ft::mono,fmt("%.2f km",dist*.001));
   text(940,39,ft::mono,fmt("%u/%u mapped",mapped,total),mt);
 }
 if(!expanded){
   if(signalLayer){
    text(x+a-362,y+38,ft::label,">= -80",mt);
    text(x+a-254,y+38,ft::label,"-100 to -80",gold);
    text(x+a-20,y+38,ft::label,"< -100",red,1);
   }else{
    circle(x+a-300,y+32,6,mt);text(x+a-284,y+39,ft::label,"Meshtastic",mt);
    box(x+a-153,y+26,12,12,mc);text(x+a-131,y+39,ft::label,"MeshCore",mc);
   }
 }
 box(x+1,y+59,a-2,1,grid);
 if(preview)plot(simulated(),x+2,y+61,a-4,bar-y-76,true);
 else if(recording&&route.size)plot(route,x+2,y+61,a-4,bar-y-76,positioned);
 else{
   const char* message=!hasAtlas?"Update Nano Vision to 0.7.0":live.mode==WriteError?"Atlas SD write error":
    recording?"Waiting for W10 location":live.mode==Closed?fmt("Route A%04u saved",id):
    live.mode==Selected?"Ready to map":s.page!=4?"Select SPLIT on Nano Vision":s.state==1?"Packet recording only":"Start a route on Nano Vision";
   const char* hint=!hasAtlas?"Overview still works with your current Nano.":live.mode==WriteError?"Stop the session and check the Nano card.":
     recording?"Keep recording. A fresh GPS fix starts the trail.":live.mode==Closed?"Open the A file in the offline viewer.":live.mode==Selected?"Tap Map REC on the Nano to begin.":
     s.page!=4?"On the idle Nano, tap AIR RX to switch modes.":s.state==1?"Stop recording first, then tap the Nano chart.":"Tap the chart below the cards, then Map REC.";
   text(x+a/2,y+(bar-y)/2+8,ft::head,message,ink,2);
   text(x+a/2,y+(bar-y)/2+56,ft::ui,hint,dim,2);
 }
 for(int i=0;i<3;i++)mapButton(38+114*i,bar,108,i==0?"Both":i==1?"MT":"MC",network==i,i==1?mt:mc);
 mapButton(399,bar,142,signalLayer?"RSSI":"Radio",signalLayer,gold);
 mapButton(553,bar,152,follow?"Follow":"Fit",follow,mt);
 mapButton(717,bar,152,expanded?"Back":"Expand",expanded);
 if(expanded){
   if(signalLayer){text(900,bar+34,ft::label,">= -80",mt);text(994,bar+34,ft::label,"-100 to -80",gold);text(1160,bar+34,ft::label,"< -100",red);}
   else{text(922,bar+34,ft::mono,"Meshtastic",mt);text(1115,bar+34,ft::mono,"MeshCore",mc);}
   return;
 }
 card(901,114,355,499);
 text(923,158,ft::ui,"Field log",ink);
 text(1233,157,ft::label,preview?"SIMULATED":recording?"LIVE":"NANO",preview?gold:recording?mt:dim,1);
 box(923,177,310,1,grid);
 text(923,212,ft::label,"DISTANCE",dim);
 text(923,272,ft::num,recording?(dist<1000?fmt("%u m",dist):fmt("%.2f km",dist*.001)):"--",ink);
 row(923,322,310,"Elapsed",recording?elapsed(s.duration):"--");
 row(923,365,310,"Mapped",recording?fmt("%u/%u",mapped,total):"--",mt);
 row(923,408,310,"W10 sats",s.sats<0?"--":fmt("%d",s.sats),s.fix?mt:gold);
 box(923,432,310,1,grid);
 text(923,468,ft::label,"LATEST RSSI / dBm",dim);
 for(int i=0;i<2;i++){
   auto &n=s.net[i];row(923,517+49*i,310,i?"MeshCore":"Meshtastic",n.count?fmt("%.1f",n.rssi*.1):"--",i?mc:mt);
 }
}
