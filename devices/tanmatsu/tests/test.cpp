#include "screen.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
using namespace terminal;
struct Fake : Console {
  Bytes mtOut, mcOut;
  bool on = false;
  bool port(bool enabled) override {
    on = enabled;
    return true;
  }
  bool tx(Net n, const Bytes &s) override {
    (n == Net::MT ? mtOut : mcOut) = s;
    return true;
  }
  U nonce() override { return 123; }
  void fromMT(Bytes data) {
    for (B c : frame(data))
      receive(Net::MT, c);
  }
  void fromMC(Bytes data) {
    Bytes s = wrap(data);
    s[0] = '>';
    for (B c : s)
      receive(Net::MC, c);
  }
};
Bytes hex(const Bytes &s) {
  Bytes b;
  for (size_t i = 0; i < s.size(); i += 2)
    b += char(std::stoi(s.substr(i, 2), nullptr, 16));
  return b;
}
int main() {
  Fake s;
  std::ifstream in("main/type.bin", std::ios::binary);
  std::vector<B> face((std::istreambuf_iterator<char>(in)), {});
  assert(!face.empty());
  std::vector<uint16_t> fb(480 * 800);
  Screen view(fb.data(), face.data());
  auto draw = [&](Bytes name) {
    view.draw(s);
    std::ofstream f(name + ".ppm", std::ios::binary);
    f << "P6\n800 480\n255\n";
    for (int y = 0; y < 480; y++)
      for (int x = 0; x < 800; x++) {
        auto p = fb[x * 480 + 479 - y];
        f.put(p >> 11 << 3);
        f.put(p >> 5 << 2);
        f.put(p << 3);
      }
  };
  s.now = 2100;
  s.tick();
  assert(!s.live && !s.on && s.mtOut == hex("94c30002187b"));
  s.key('b');
  s.key(Enter);
  assert(!s.live);
  s.fromMT(hex("1a020864"));
  s.fromMT(blob(10, blob(2, blob(3, "Field")) + hex("1801")));
  s.fromMT(blob(10, hex("0801") + blob(2, blob(3, "Test")) + hex("1802")));
  s.fromMT(blob(4, hex("08ab04") + blob(2, blob(2, "Field station"))));
  assert(s.labelFor(hexid(555)) == "Field station   !0000022b");
  s.fromMT(hex("387b"));
  assert(s.mt.ready);
  s.key('m');
  for (char c : Bytes("Test!"))
    s.key(c);
  s.key(SwitchUI);
  assert(s.view == View::Chat && s.mtDraft == "Test!");
  s.key(8);
  s.key(SwitchUI);
  assert(s.view == View::Nexus && s.page == Write && s.editor() == "Test");
  s.key(Enter);
  assert(s.mtOut.find("Test") != Bytes::npos && s.submitted == 1);
  s.key('w');
  draw("attach");
  assert(!s.on);
  s.key(SwitchUI);
  s.key(SwitchUI);
  s.key(Enter);
  assert(!s.on && s.page == Home);
  s.key('w');
  s.key(Enter);
  assert(s.on && s.mcOut == hex("3c02001603"));
  s.fromMC(hex("0d0e3208"));
  s.fromMC(char(5) + Bytes(50, 0));
  s.fromMC(hex("1200") + "Field" + Bytes(43, 0));
  s.fromMC(hex("0901000067"));
  auto mcText = hex("1100000000ff0002000067") + "Field team: Copy";
  s.fromMC(mcText);
  assert(!s.mc.ready && !s.mcCount);
  s.fromMC(hex("0a"));
  assert(s.both() && !s.live);
  s.key('b');
  draw("arm");
  s.key(Esc);
  assert(!s.live);
  s.key('b');
  s.key(Enter);
  assert(!s.live && s.arming);
  s.fromMC(mcText);
  assert(!s.bridge.pending());
  s.fromMC(hex("0a"));
  assert(s.live);
  auto pkt = blob(2, hex("0d2b02000015ffffffff22090801120548656c6c6f35150300006"
                         "090ffffffffffffffff01"));
  auto before = s.mtOut;
  auto partner = s.mcOut;
  s.key(SwitchUI);
  assert(s.view == View::Chat && s.live && s.on && s.mt.ready && s.mc.ready);
  assert(s.mtOut == before && s.mcOut == partner);
  for (char ch : Bytes("Checking in"))
    s.key(ch);
  s.fromMT(pkt);
  s.fromMT(pkt);
  assert(s.bridge.pending() == 1);
  s.tick();
  assert(s.mcOut.find("[NEXUS MT] !0000022b: Hello") != Bytes::npos);
  s.fromMC(hex("00"));
  s.fromMC(hex("83"));
  s.tick();
  s.fromMC(mcText);
  s.fromMC(hex("0a"));
  s.now += 5100;
  s.tick();
  assert(s.mc.phase == MC::Poll);
  s.fromMC(hex("0a"));
  s.tick();
  assert(s.mtOut.find("[NEXUS MC] MeshCore: Field team: Copy") != Bytes::npos);
  assert(s.live && s.view == View::Chat && s.mtDraft == "Checking in");
  assert(s.chatCount() == 3 && s.lineAt(0)->body == "Hello" &&
         s.lineAt(2)->mine);
  s.key(Up);
  assert(s.history == 1);
  s.key(Down);
  assert(!s.history);
  s.key(NodeList);
  draw("nodes");
  s.key(ChannelList);
  s.key(Right);
  draw("channels");
  s.key(Enter);
  assert(s.mtCh == 0 && s.view == View::Channels && s.live);
  s.key(Esc);
  s.key(SwitchUI);
  assert(s.live && s.page == Home && s.mtDraft == "Checking in");
  s.key('c');
  s.key(Right);
  s.key(Enter);
  assert(s.mtCh == 0 && s.live);
  s.key(Esc);
  s.key(SwitchUI);
  s.key(Enter);
  assert(s.mtOut.find("Checking in") != Bytes::npos && s.mtDraft.empty());
  assert(s.live && s.chatCount() == 4);
  draw("meshtastic");
  s.key(SwitchUI);
  draw("live");
  s.key('c');
  s.key(Down);
  s.key(Right);
  draw("slots");
  s.key(Esc);
  assert(s.live);
  s.key('k');
  for (int i = 0; i < 98; i++)
    s.key('W');
  assert(s.draft.size() == 96);
  s.key(SwitchUI);
  for (int i = 0; i < 105; i++)
    s.key('W');
  assert(s.mtDraft.size() == 96 && s.draft.size() == 96);
  draw("maxdraft");
  s.key(Esc);
  s.key(SwitchUI);
  assert(s.page == Write && s.dest == Net::MC && s.draft.size() == 96);
  draw("draft");
  s.key(Esc);
  s.key('b');
  assert(!s.live);
  s.key('b');
  s.key(Enter);
  assert(!s.live && s.arming);
  s.fromMC(mcText);
  assert(!s.bridge.pending());
  s.fromMC(hex("0a"));
  assert(s.live);
  s.key(SwitchUI);
  s.key(ChannelList);
  s.key(Down);
  s.key(Enter);
  assert(s.live && s.view == View::Channels && s.mtCh == 0);
  s.key(Up);
  s.key(Right);
  s.key(Enter);
  assert(s.view == View::Chat && s.chatCount() == 0);
  s.key('A');
  s.key(Enter);
  assert(s.mtDraft == "A" && !s.mt.ready);
  s.key(Esc);
  s.key(SwitchUI);
  assert(!s.live && !s.mt.ready && s.mtCh == 1);
  s.now += 11000;
  s.tick();
  s.now += 11000;
  s.tick();
  assert(!s.on && !s.mc.ready && !s.live);
  s.key('w');
  s.key(Enter);
  for (B c : hex("3e0101"))
    s.receive(Net::MC, c);
  assert(!s.on);
  s.key('x');
  s.key(Esc);
  assert(!s.quit);
  s.key('x');
  s.key(Enter);
  assert(s.quit);
  Fake loss;
  loss.now = 50000;
  loss.live = true;
  loss.mt.ready = true;
  loss.mt.want = 1;
  loss.on = loss.wired = loss.mc.ready = true;
  loss.key(SwitchUI);
  loss.tick();
  assert(!loss.live && !loss.mt.ready && loss.view == View::Chat);
  std::cout << "Tanmatsu protocol, control and rendering tests passed\n";
}
