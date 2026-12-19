#pragma once
#include <stdint.h>
#include <string.h>
namespace nxr {
enum Mode { HOME,L2,DIRECT,DESKTOP,PIHOST,ATLAS,DEMO };
enum Action { POLL,ENABLE,PAUSE,MT,MC,BOTH };
struct Config {
 char marker[20],ap[33],psk[64],key[65],ssid[33],pass[64],pc[16],pi[16],mt[16],mc[16],nano[12],nanoKey[33];
};
static_assert(sizeof(Config)==388);
struct Request {
 uint8_t id[16],proof[16],mode,action,mt,mc,sim,controls;
 char message[101];
};
struct State {
 uint8_t id[16],proof[16],mode,ready,enabled,mt,mc,sim,controls,reserved;
 uint32_t received[2],forwarded[2],seconds;
 char note[64],lines[5][128];
};
static_assert(sizeof(Request)==139 && sizeof(State)==764);
constexpr int port=49731;
inline bool current(const Request &r,const State &s){
 uint8_t diff=0;for(unsigned i=0;i<16;i++)diff|=r.proof[i]^s.proof[i];
 return !diff&&r.mode==s.mode&&r.mt==s.mt&&r.mc==s.mc&&r.sim==s.sim&&s.controls;
}
inline bool valid(const Request&r){
 if(r.action>BOTH||r.mt>7||r.mc>7||r.message[100])return false;
 if(r.action<MT)return true;
 bool text=false;
 for(int i=0;r.message[i];i++){
  if(r.message[i]<32||r.message[i]>126)return false;
  if(r.message[i]!=' ')text=true;
 }
 return text && !strstr(r.message,"[NEXUS");
}
}
#ifndef NX_HOST
#include <mbedtls/gcm.h>
#include <esp_random.h>
namespace nxr {
template<typename T>struct Packet {uint8_t iv[12],tag[16],body[sizeof(T)];};
template<typename T>bool crypt(Packet<T>&pkt,T&v,const char*secret,bool encrypt){
 if(strlen(secret)!=64)return false;
 uint8_t bytes[32];
 for(int i=0;i<32;i++){
  int x=0;
  for(int j=0;j<2;j++){
   char c=secret[2*i+j];
   int n=c>='a'&&c<='f'?c-'a'+10:c>='0'&&c<='9'?c-'0':-1;
   if(n<0)return false;
   x=x*16+n;
  }bytes[i]=x;
 }
 mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
 int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,bytes,256);
 const uint8_t aad[]={'N','X','3',uint8_t(sizeof(v)==sizeof(Request)?'Q':'R')};
 if(rc==0&&encrypt){
  esp_fill_random(pkt.iv,12);
  rc=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,sizeof(v),pkt.iv,12,aad,4,(const uint8_t*)&v,pkt.body,16,pkt.tag);
 }else if(!rc)rc=mbedtls_gcm_auth_decrypt(&ctx,sizeof(v),pkt.iv,12,aad,4,pkt.tag,16,pkt.body,(uint8_t*)&v);
 mbedtls_gcm_free(&ctx);return !rc;
}
}
#endif
