#include "protocol.h"
#include <cassert>
#include <iostream>
using namespace micro;
const B *raw(const Bytes &b) { return reinterpret_cast<const B *>(b.data()); }
Bytes hex(const Bytes &str) {
  Bytes b;
  for (size_t i = 0; i < str.size(); i += 2)
    b += char(std::stoi(str.substr(i, 2), nullptr, 16));
  return b;
}
int main() {
  MT mt;
  MC mc;
  Bridge bridge;
  Message m{}, sent{};
  Parser parser{};
  auto read = [&](const Bytes &body) {
    auto bytes = frame(body);
    int len = 0;
    for (B b : bytes)
      len = parser.push(b);
    assert(len == int(body.size()));
    return mt.receive({parser.data, body.size()}, m);
  };
  Bytes next;
  auto ble = [&](const Bytes &b) {
    next.clear();
    return mc.receive(raw(b), b.size(), 1000, m, next);
  };
  assert(mt.begin(123, 0) == hex("94c30002187b"));
  assert(!read(hex("1a020864")));
  assert(!read(hex("52021801")));
  assert(!read(hex("387a")) && !mt.ready);
  assert(!read(hex("387b")) && mt.ready);
  // Serialized using meshtastic.FromRadio with rx_rssi = -112 and omitted channel 0.
  Bytes pkt = hex("0d2b02000015ffffffff22090801120548656c6c6f35150300006090ffffffffffffffff01");
  assert(read(blob(2, pkt)) == 1 && m.sender == "!0000022b" && m.text == "Hello");
  assert(bridge.configure({"0", "2"}) && !bridge.ingest(m, 0));
  assert(bridge.enable() && bridge.ingest(m, 0) && !bridge.ingest(m, 1));
  assert(bridge.take(1, sent) && sent.net == Net::MC);
  assert(sent.text == "[NEXUS MT] !0000022b: Hello");
  for (auto suffix : {"1801", "7001", "18001801", "1a0100", "2a0101", "80"})
    assert(!read(blob(2, pkt + hex(suffix))));
  for (auto pos : {1, 6, 13}) {
    auto x = pkt;
    if (pos == 1)
      x.replace(1, 4, word(100));
    else
      x[pos] = 4;
    assert(!read(blob(2, x)));
  }
  assert(!read(blob(2, pkt.substr(0, 20))));
  assert(mc.begin(2, 0) == hex("1603"));
  assert(!ble(hex("0d0e3208")) && next == char(1) + Bytes(7, 0) + "Nexus");
  assert(!ble(char(5) + Bytes(50, 0)) && next == hex("1f02"));
  assert(!ble(hex("1202") + "Test" + Bytes(44, 0)) && next == hex("05"));
  assert(!ble(hex("0901000067")) && next == hex("0a"));
  auto text = hex("1100000002ff0002000067") + "Node: Hi";
  assert(!ble(text) && !mc.ready);
  assert(!ble(hex("0a")) && mc.ready);
  assert(mc.send(sent, 2000) == hex("03000202000067") + sent.text);
  assert(!ble(hex("83")) && mc.phase == MC::Sent);
  assert(ble(hex("00")) == 2 && mc.tick(2001) == hex("0a"));
  assert(!ble(hex("1000")) && !ble(hex("0700")));
  auto wrong = text;
  wrong[4] = 3;
  assert(!ble(wrong));
  wrong = text;
  wrong[6] = 1;
  assert(!ble(wrong));
  assert(ble(text) == 1 && m.text == "Node: Hi" && m.net == Net::MC);
  assert(bridge.ingest(m, 10) && !bridge.ingest(m, 11));
  assert(ble(char(8) + text.substr(4)) == 1 && !bridge.ingest(m, 12));
  assert(!bridge.take(5000, sent) && bridge.take(5001, sent));
  auto msg = mtSend(sent, 0);
  assert(msg == hex("94c3002c0a2a15ffffffff180022210801121d") + "[NEXUS MC] MeshCore: Node: Hi");
  assert(!ble(hex("0a")) && mc.phase == MC::Idle);
  assert(mc.tick(62000) == hex("05") && mc.expired(72001));
  assert(ble(hex("01")) < 0);
  mc.begin(8, 0);
  assert(ble(hex("0d0e3208")) < 0);
  mt.begin(123, 3);
  read(hex("1a020864"));
  read(hex("52021801"));
  assert(read(hex("387b")) < 0);
  assert(!printable(raw(hex("c080")), 2));
  m.text = "[NEXUS MT] Hello";
  assert(!bridge.ingest(m, 6000));
  m.id = "new";
  m.text = "Later";
  assert(bridge.ingest(m, 6001));
  bridge.pause();
  assert(!bridge.pending());
  std::cout << "Micro Bridge protocol tests passed\n";
}
