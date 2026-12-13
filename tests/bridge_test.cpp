#include "bridge_engine.h"
#include <cassert>
#include <iostream>
using namespace nexus;
int main(){
 Bridge b; Message m{Net::MT,"mt-lab","1","Anubis","hello"},out;
 assert(!b.ingest(m,0)); assert(!b.enable());
 assert(b.configure({"mt-lab","mc-lab"}));assert(b.enable());
 assert(!b.ingest({Net::MT,"other","2","Anubis","hello"},0));
 assert(b.ingest(m,0));assert(!b.ingest(m,1));
 assert(b.take(0,out));assert(out.net==Net::MC&&out.channel=="mc-lab"&&out.text=="[NEXUS MT] Anubis: hello");
 assert(!b.ingest({Net::MC,"mc-lab","3","Relay",out.text},1));
 assert(b.ingest({Net::MC,"mc-lab","4","Tester","reply"},1));
 assert(!b.take(4999,out));assert(b.take(5000,out));assert(out.net==Net::MT);
 assert(b.ingest({Net::MT,"mt-lab","5","Tester","pending"},5001));
 b.pause();assert(b.pending()==0);assert(!b.take(10000,out));
 assert(b.enable());assert(!b.ingest({Net::MT,"mt-lab","6","[bad]","x"},10000));
 for(int i=0;i<8;i++)assert(b.ingest({Net::MT,"mt-lab",std::to_string(100+i),"Test","x"},10000));
 assert(!b.ingest({Net::MT,"mt-lab","999","Test","x"},10000));
 assert(b.stats().overflow==1);assert(b.stats().duplicates==1);assert(b.stats().loops==1);
 std::cout<<"Bridge simulation assertions passed\n";
}
