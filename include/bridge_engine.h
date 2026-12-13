#pragma once
#include <stdint.h>
#include <string>
#include <deque>
#include <algorithm>
namespace nexus {
enum class Net { MT, MC };
struct Message { Net net; std::string channel, id, sender, text; };
struct Mapping { std::string mt, mc; };
struct Stats { unsigned queued=0, blocked=0, duplicates=0, loops=0, overflow=0, dispatched=0; };
class Bridge {
  bool enabled_=false;
  Mapping mapping_;
  struct Seen { Net net; std::string channel,id; uint32_t at; };
  std::deque<Seen> seen_;
  std::deque<Message> queue_;
  uint32_t last_=0;
  bool sent_=false;
  Stats stats_;
public:
  const Stats& stats() const {return stats_;}
  size_t pending() const {return queue_.size();}
  void pause(){enabled_=false;queue_.clear();}
  bool configure(Mapping m){pause(); mapping_=m;return !m.mt.empty()&&!m.mc.empty();}
  bool enable(){enabled_=!mapping_.mt.empty()&&!mapping_.mc.empty();return enabled_;}
  bool ingest(const Message& m,uint32_t now){
    if(!enabled_ || (m.net!=Net::MT&&m.net!=Net::MC) || m.channel!=(m.net==Net::MT?mapping_.mt:mapping_.mc) || m.id.empty() || m.id.size()>128 || m.sender.empty() || m.sender.size()>48 || m.text.empty() || m.text.size()>120){++stats_.blocked;return false;}
    if(m.text.find("[NEXUS ")!=std::string::npos){++stats_.loops;return false;}
    while(!seen_.empty()&&uint32_t(now-seen_.front().at)>=600000)seen_.pop_front();
    for(const auto& s:seen_)if(s.net==m.net&&s.channel==m.channel&&s.id==m.id){++stats_.duplicates;return false;}
    if(queue_.size()>=8 || seen_.size()>=128){++stats_.overflow;return false;}
    // Refuse control characters and marker injection in sender names.
    for(unsigned char c:m.sender)if(c<32||c==127||c=='['||c==']'){++stats_.blocked;return false;}
    for(unsigned char c:m.text)if(c<32||c==127){++stats_.blocked;return false;}
    std::string body=std::string(m.net==Net::MT?"[NEXUS MT] ":"[NEXUS MC] ")+m.sender+": "+m.text;
    if(body.size()>160){++stats_.blocked;return false;}
    seen_.push_back({m.net,m.channel,m.id,now});
    queue_.push_back({m.net==Net::MT?Net::MC:Net::MT,m.net==Net::MT?mapping_.mc:mapping_.mt,m.id,m.sender,body});
    ++stats_.queued;return true;
  }
  // Dispatch to an eventual radio adapter. This does NOT imply RF transmission or delivery.
  bool take(uint32_t now,Message& out){
    if(!enabled_||queue_.empty()||(sent_&&uint32_t(now-last_)<5000))return false;
    out=queue_.front();queue_.pop_front();last_=now;sent_=true;++stats_.dispatched;return true;
  }
};
}
