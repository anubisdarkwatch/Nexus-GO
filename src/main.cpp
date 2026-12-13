#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>

// B2B Wio SX1262, not the edge-pin adapter.
SX1262 radio = new Module(41, 39, 42, 40);
struct Profile { const char* name; float freq; float bw; uint8_t sf, cr, sync; uint16_t pre; };
constexpr Profile profiles[] = {
  {"MT LongFast",906.875,250,11,5,0x2B,16},
  {"MC US",910.525,62.5,7,5,0x12,32}
};
volatile bool irq = false;
void IRAM_ATTR onPacket(){irq=true;}
unsigned active=0;
bool ready=false;
uint32_t since=0;
uint32_t count[2]={0,0};
bool tune(unsigned i) {
  radio.standby();
  irq=false;
  const auto &p=profiles[i];
  int16_t s=radio.setFrequency(p.freq);
  if(!s)s=radio.setBandwidth(p.bw);
  if(!s)s=radio.setSpreadingFactor(p.sf);
  if(!s)s=radio.setCodingRate(p.cr);
  if(!s)s=radio.setSyncWord(p.sync);
  if(!s)s=radio.setPreambleLength(p.pre);
  if(!s)s=radio.startReceive();
  Serial.printf("PROFILE %s status=%d\n",p.name,s);
  if(s)return false;
  active=i; since=millis(); return true;
}
void setup(){
  Serial.begin(115200); delay(1500);
  Serial.println("NEXUS GO 0.1.0-dev / RX ONLY / B2B");
  SPI.begin(7,8,9,41);
  pinMode(38,OUTPUT); digitalWrite(38,HIGH);
  int16_t s=radio.begin(906.875,250,11,5,0x2B,10,16,1.8);
  Serial.printf("SX1262 begin=%d\n",s);
  if(s)return;
  radio.setPacketReceivedAction(onPacket);
  ready=tune(0);
  Serial.println("Serial: m = Meshtastic, c = MeshCore, a = alternate (experimental)");
}
bool alternate=false;
void loop(){
  if(!ready){delay(500);return;}
  while(Serial.available()){
    char c=Serial.read();
    if(c=='m'||c=='c'){alternate=false;ready=tune(c=='c');}
    if(c=='a'){alternate=true;since=millis();}
  }
  if(!ready)return;
  if(irq){
    irq=false;
    uint8_t data[255];
    size_t len=radio.getPacketLength();
    int16_t s=len&&len<=sizeof(data)?radio.readData(data,len):-1;
    if(!s){++count[active];Serial.printf("RX %s bytes=%u RSSI=%.1f SNR=%.1f total=%lu\n",profiles[active].name,(unsigned)len,radio.getRSSI(),radio.getSNR(),(unsigned long)count[active]);}
    else Serial.printf("RX error=%d\n",s);
    ready=radio.startReceive()==0;
    since=millis();
  }
  // Slow alternation is a bring-up test, NOT the adaptive CAD scheduler.
  if(ready&&alternate&&millis()-since>=2000)ready=tune(1-active);
  delay(1);
}
