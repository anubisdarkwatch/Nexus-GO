#include <cstdio>
#include <cassert>
#include "NexusD1001/netkit.h"
int main(){
 using namespace nxr;
 char key[65];memset(key,'7',64);key[64]=0;
 Request r{};r.mode=3;esp_fill_random(r.id,16);
 Packet<Request>q{};
 assert(crypt(q,r,key,true));
 assert(fwrite(&q,sizeof q,1,stdout)==1);fflush(stdout);
 Packet<State>reply{};State s{};
 assert(fread(&reply,sizeof reply,1,stdin)==1);
 assert(crypt(reply,s,key,false));
 assert(!memcmp(r.id,s.id,16)&&s.mode==3&&s.sim&&s.ready==3&&!s.controls);
 reply.tag[1]^=1;
 assert(!crypt(reply,s,key,false));
}
