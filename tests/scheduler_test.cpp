#include "rx_scheduler.h"
#include "pmtiles_reader.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

using namespace nexus;

static void testLegacyRxScheduler() {
  RxScheduler s; s.reset(0);
  assert(s.tick(179) == RxAction::None);
  assert(s.tick(180) == RxAction::StartPeek);
  assert(s.cadResult(false, 200) == RxAction::StartHome);
  s.preamble(350); assert(s.tick(500) == RxAction::None);
  s.header(550); assert(s.tick(4000) == RxAction::None);
  s.finished(); assert(s.tick(4001) == RxAction::StartPeek);
  assert(s.cadResult(true, 4020) == RxAction::None);
  assert(s.tick(4239) == RxAction::None);
  assert(s.tick(4240) == RxAction::StartHome);
  assert(s.tick(4420) == RxAction::StartPeek);
  s.cadResult(true, 4440); s.preamble(4500); s.preamble(4700);
  assert(s.tick(4849) == RxAction::None);
  assert(s.tick(4850) == RxAction::StartHome);
  assert(s.tick(5030) == RxAction::StartPeek);
  s.cadResult(true, 5050); s.header(5100); s.preamble(5200); s.header(6000);
  assert(s.tick(9099) == RxAction::None);
  assert(s.tick(9100) == RxAction::StartHome);
  assert(s.tick(9280) == RxAction::StartPeek);
  assert(s.tick(9340) == RxAction::StartHome);
  s.reset(0xfffffff0u); assert(s.tick(163) == RxAction::None); assert(s.tick(164) == RxAction::StartPeek);
}

static void testEdfCadScheduler() {
  phy::LoraProfile mt{"MT LongFast", 906.875f, 250.0f, 11, 5, 0x2B, 16, 0, true, false};
  phy::LoraProfile mc{"MC US",       910.525f, 62.5f,   7, 5, 0x12, 32, 0, true, false};
  phy::LoraProfile lw{"LoRaWAN US",  903.900f, 125.0f,  7, 5, 0x34,  8, 0, true, false};

  // Verify LoRa PHY math (SF11/250kHz => 8.192 ms/sym, SF7/62.5kHz => 2.048 ms/sym)
  assert(std::fabs(phy::symbolUs(mt) - 8192.0) < 1.0);
  assert(std::fabs(phy::symbolUs(mc) - 2048.0) < 1.0);
  assert(!phy::ldro(mt));
  assert(phy::airtimeUs(mt, 32) > 200000);

  EdfCadScheduler edf2;
  assert(edf2.addProfile(mt) == 0);
  assert(edf2.addProfile(mc) == 1);
  // 2-profile MT LongFast + MC US is strictly schedulable (utilization < 1.0)
  assert(edf2.utilization() > 0.0 && edf2.utilization() < 1.0);
  uint32_t t = 1000;
  auto a = edf2.start(t);
  assert(a.kind == EdfActionKind::StartCad);
  assert(a.profile == 1); // MC US (51.4ms period) has tighter deadline than MT LongFast (77.2ms)
  t += 6000;
  a = edf2.onCadDone(false, t);
  assert(a.kind == EdfActionKind::StartCad);
  assert(a.profile == 1); // MC's renewed deadline (58.4ms) is still earlier than MT's (78.2ms)
  t += 6000;
  a = edf2.onCadDone(false, t);
  assert(a.kind == EdfActionKind::StartCad);
  assert(a.profile == 1); // MC (64.4ms) still ahead of MT (78.2ms)
  t += 22000;
  a = edf2.onCadDone(false, t);
  assert(a.kind == EdfActionKind::StartCad);
  assert(a.profile == 0); // Now MT LongFast (78.2ms) is earlier than MC (86.4ms)

  // Hit on MT -> enters Lock; false alarm early-abort triggers after verifyUs
  t += 21000;
  a = edf2.onCadDone(true, t);
  assert(a.kind == EdfActionKind::None);
  assert(edf2.state() == EdfState::Lock);
  uint32_t verifyUs = edf2.slot(0).verifyUs;
  assert(edf2.tick(t + verifyUs - 100).kind == EdfActionKind::None);
  a = edf2.tick(t + verifyUs + 10);
  assert(a.kind == EdfActionKind::AbortToCad);
  assert(edf2.slot(0).falseAlarmCount == 1);

  // Calibration updates retune EMA without crashing or zeroing periods
  edf2.recordRetuneUs(600);
  edf2.recordCadUs(0, 21000);
  assert(edf2.calibratedRetuneUs() == 600);
  assert(edf2.slot(0).periodUs > 0);

  // Real packet lock + header + rxDone increments rxCount
  t += verifyUs + 2000;
  a = edf2.onCadDone(true, t);
  uint8_t lockedProf = edf2.activeProfile();
  edf2.onPreamble(t + 1000);
  edf2.onHeader(t + 4000);
  assert(edf2.tick(t + 4000 + edf2.slot(lockedProf).verifyUs + 5000).kind == EdfActionKind::None);
  a = edf2.onRxDone(true, t + 120000);
  assert(a.kind == EdfActionKind::StartCad);
  assert(edf2.slot(lockedProf).rxCount == 1);

  // 3-profile (MT + MC + 8-sym LoRaWAN) serves earliest deadline and detects oversubscription
  EdfCadScheduler edf3;
  assert(edf3.addProfile(mt) == 0);
  assert(edf3.addProfile(mc) == 1);
  assert(edf3.addProfile(lw) == 2);
  assert(edf3.profileCount() == 3);
  assert(edf3.utilization() > 1.0);
  assert(edf3.start(1000).profile == 2); // LoRaWAN 8-sym has tightest deadline

  // 3-profile Dual-MT (2.7 LongFast 906.875 + 2.8 LongTurbo 908.750) + MeshCore (910.525):
  // Verify schedulability (<78% utilization even at 1.2ms hardware retune) and 100% preamble catch
  // across 400 arrival phases for all 3 profiles using zero-drop CAD_GOTO_RX handoff!
  phy::LoraProfile mt28{"MT LongTurbo", 908.750f, 500.0f, 11, 8, 0x2B, 16, 0, true, false};
  assert(std::fabs(phy::symbolUs(mt28) - 4096.0) < 1.0);
  assert(std::fabs(phy::preambleUs(mt28) - 65536.0) < 1.0);

  EdfCadScheduler dualMt;
  assert(dualMt.addProfile(mt) == 0);
  assert(dualMt.addProfile(mc) == 1);
  assert(dualMt.addProfile(mt28) == 2);
  dualMt.recordRetuneUs(1200);
  assert(dualMt.utilization() > 0.45 && dualMt.utilization() < 0.78);

  const phy::LoraProfile simProfs[3] = {mt, mc, mt28};
  for (uint8_t targetProf = 0; targetProf < 3; ++targetProf) {
    const uint32_t symUs = uint32_t(phy::symbolUs(simProfs[targetProf]) + 0.5);
    const uint32_t preUs = uint32_t(phy::preambleUs(simProfs[targetProf]) + 0.5);
    for (uint32_t phaseOffUs = 0; phaseOffUs < 200000; phaseOffUs += 500) {
      EdfCadScheduler sim;
      sim.addProfile(mt);
      sim.addProfile(mc);
      sim.addProfile(mt28);
      sim.recordRetuneUs(1200);
      uint32_t clockUs = 1000;
      auto act = sim.start(clockUs);
      const uint32_t pktStartUs = 100000 + phaseOffUs;
      const uint32_t pktPreEndUs = pktStartUs + preUs;
      bool caught = false;
      while (clockUs < pktPreEndUs + 60000) {
        clockUs += 1200; // SPI retune
        uint32_t cadStart = clockUs;
        uint32_t cadDur = phy::cadUs(simProfs[act.profile], act.cad);
        clockUs += cadDur;
        // CAD detects when the entire CAD window overlaps the on-air preamble (or active frame)
        // and leaves >= 2.5 symbols before sync word for CAD_GOTO_RX demodulator lock
        bool hit = (act.profile == targetProf) &&
                   (cadStart >= pktStartUs) &&
                   (clockUs + (symUs * 2) <= pktPreEndUs);
        if (hit) {
          caught = true;
          break;
        }
        act = sim.onCadDone(false, clockUs);
      }
      assert(caught);
    }
  }

  // 32-bit microsecond wrap-around safety
  auto wrap = edf2.start(0xFFFFFF00u);
  assert(wrap.kind == EdfActionKind::StartCad);
  auto wrapNext = edf2.onCadDone(false, 0x00001000u);
  assert(wrapNext.kind == EdfActionKind::StartCad);
}

static void encodeVarint(std::vector<uint8_t>& out, uint64_t v) {
  while (v >= 0x80) { out.push_back(uint8_t((v & 0x7F) | 0x80)); v >>= 7; }
  out.push_back(uint8_t(v));
}

static void testPmTilesReader() {
  // Known Hilbert TileIDs from PMTiles v3 spec
  assert(pmtiles::zxyToTileId(0, 0, 0) == 0);
  assert(pmtiles::zxyToTileId(1, 0, 0) == 1);
  assert(pmtiles::zxyToTileId(1, 0, 1) == 2);
  assert(pmtiles::zxyToTileId(1, 1, 1) == 3);
  assert(pmtiles::zxyToTileId(1, 1, 0) == 4);

  // Build valid 127-byte PMTiles v3 header
  uint8_t hdr[pmtiles::HeaderSize] = {};
  memcpy(hdr, "PMTiles", 7);
  hdr[7] = 3;
  hdr[8] = 127; // rootOffset = 127
  hdr[16] = 16; // rootLength = 16
  hdr[96] = 1;  // clustered
  hdr[97] = pmtiles::CompNone;
  hdr[98] = pmtiles::CompNone;
  hdr[99] = pmtiles::TilePng;
  hdr[100] = 4; // minZoom
  hdr[101] = 12; // maxZoom
  int32_t minLon = -1000000000, minLat = 300000000, maxLon = -900000000, maxLat = 400000000;
  memcpy(hdr + 102, &minLon, 4);
  memcpy(hdr + 106, &minLat, 4);
  memcpy(hdr + 110, &maxLon, 4);
  memcpy(hdr + 114, &maxLat, 4);

  pmtiles::Header h;
  assert(pmtiles::parseHeader(hdr, sizeof(hdr), h));
  assert(h.version == 3 && h.rootOffset == 127 && h.tileType == pmtiles::TilePng);
  assert(h.contains(35.0, -95.0));
  assert(!h.contains(55.0, 12.0));

  // Encode a 2-entry directory: tileId=1 (run=2, len=100, off=0), tileId=5 (run=1, len=250, off=contiguous 100)
  std::vector<uint8_t> dir;
  encodeVarint(dir, 2);
  encodeVarint(dir, 1); encodeVarint(dir, 4); // deltas -> ids 1, 5
  encodeVarint(dir, 2); encodeVarint(dir, 1); // runs
  encodeVarint(dir, 100); encodeVarint(dir, 250); // lengths
  encodeVarint(dir, 1); encodeVarint(dir, 0); // offsets: (1-1)=0, contiguous -> 0+100=100

  pmtiles::DirEntry entries[4];
  assert(pmtiles::decodeDirectory(dir.data(), dir.size(), entries, 4) == 2);
  assert(entries[0].tileId == 1 && entries[0].offset == 0 && entries[0].length == 100);
  assert(entries[1].tileId == 5 && entries[1].offset == 100 && entries[1].length == 250);
  assert(pmtiles::findTile(entries, 2, 1) == &entries[0]);
  assert(pmtiles::findTile(entries, 2, 2) == &entries[0]); // within runLength=2
  assert(pmtiles::findTile(entries, 2, 3) == nullptr);
  assert(pmtiles::findTile(entries, 2, 5) == &entries[1]);
}

int main() {
  testLegacyRxScheduler();
  testEdfCadScheduler();
  testPmTilesReader();
  std::cout << "All Nexus-GO scheduler (legacy + EDF CAD) and PMTiles v3 assertions passed\n";
}
