#pragma once
#include <stdint.h>
#include "lora_phy.h"

namespace nexus {
enum class RxState { Home, Peek, Lock };
enum class RxAction { None, StartPeek, StartHome };

class RxScheduler {
 RxState state_=RxState::Home;
 uint32_t start_=0,busyStart_=0,busyMs_=0;
 bool headerSeen_=false,preambleSeen_=false;
public:
 static constexpr uint32_t HomeMs=180, PeekMs=60, AcquireMs=220, PreambleMs=350, PacketMs=4000;
 RxState state() const{return state_;}
 void reset(uint32_t now){state_=RxState::Home;start_=now;busyMs_=0;headerSeen_=preambleSeen_=false;}
 void preamble(uint32_t now){
   if(state_==RxState::Peek||headerSeen_||preambleSeen_)return;
   preambleSeen_=true;busyStart_=now;busyMs_=PreambleMs;
 }
 void header(uint32_t now){
   if(state_==RxState::Peek||headerSeen_)return;
   headerSeen_=true;busyStart_=now;busyMs_=PacketMs;
 }
 void finished(){busyMs_=0;headerSeen_=preambleSeen_=false;}
 RxAction tick(uint32_t now){
   if(state_==RxState::Home){
     if(busyMs_&&uint32_t(now-busyStart_)<busyMs_)return RxAction::None;
     if(uint32_t(now-start_)>=HomeMs){state_=RxState::Peek;start_=now;busyMs_=0;headerSeen_=preambleSeen_=false;return RxAction::StartPeek;}
   }else{
     uint32_t limit=state_==RxState::Peek?PeekMs:AcquireMs;
     bool expired=state_==RxState::Lock&&busyMs_?uint32_t(now-busyStart_)>=busyMs_:uint32_t(now-start_)>=limit;
     if(expired){reset(now);return RxAction::StartHome;}
   }
   return RxAction::None;
 }
 RxAction cadResult(bool detected,uint32_t now){
   if(state_!=RxState::Peek)return RxAction::None;
   if(detected){state_=RxState::Lock;start_=now;busyMs_=0;headerSeen_=preambleSeen_=false;return RxAction::None;}
   reset(now);return RxAction::StartHome;
 }
 RxAction peekFinished(uint32_t now){if(state_==RxState::Home)return RxAction::None;reset(now);return RxAction::StartHome;}
};

// Earliest-Deadline-First (EDF) multi-profile CAD scheduler.
// Adapted from geekgarage/dualmesh (MIT License) for arbitrary LoRa profile sets
// (e.g., Meshtastic LongFast + MeshCore US + LoRaWAN US or EU868 presets).
enum class EdfState : uint8_t { Idle, Cad, Lock };
enum class EdfActionKind : uint8_t { None, StartCad, AbortToCad };

struct EdfAction {
  EdfActionKind kind = EdfActionKind::None;
  uint8_t profile = 0;
  phy::CadParams cad = {2, 22, 10};
};

class EdfCadScheduler {
public:
  static constexpr uint8_t MaxProfiles = 4;

  struct ProfileSlot {
    phy::LoraProfile profile{};
    phy::CadParams cad{};
    uint32_t periodUs = 0;       // max safe interval between CAD starts
    uint32_t cadEstUs = 0;       // estimated or measured CAD duration
    uint32_t verifyUs = 0;       // early-abort false-alarm window after CAD hit
    uint32_t maxPacketUs = 0;    // max RX dwell once header is seen
    uint32_t nextDeadlineUs = 0; // wrap-safe 32-bit microsecond deadline
    uint32_t cadCount = 0;
    uint32_t hitCount = 0;
    uint32_t falseAlarmCount = 0;
    uint32_t rxCount = 0;
  };

  struct Config {
    uint32_t retuneUs = 400;
    uint32_t cadFixedUs = 150;
    uint32_t irqLatencyUs = 100;
    uint8_t lockMarginSyms = 4;
    uint8_t verifySyms = 6;
    uint32_t maxVerifyUs = 80000;      // Cap preamble-wait false-CAD bailout (80 ms, per JonnyNeutron/duo)
    uint32_t maxHeaderWaitUs = 300000; // Cap header-wait bailout after preamble (300 ms)
    bool earlyAbort = true;
  };

  EdfCadScheduler() : cfg_{} {}
  explicit EdfCadScheduler(const Config& cfg) : cfg_(cfg) {}

  void clear() {
    count_ = 0;
    state_ = EdfState::Idle;
    active_ = 0;
    headerSeen_ = preambleSeen_ = false;
    retuneMeasuredUs_ = cfg_.retuneUs;
    retuneSamples_ = 0;
  }

  int addProfile(const phy::LoraProfile& p) {
    if (count_ >= MaxProfiles) return -1;
    ProfileSlot& s = slots_[count_];
    s = ProfileSlot{};
    s.profile = p;
    s.cad = phy::defaultCad(p);
    computeTiming(s);
    return int(count_++);
  }

  uint8_t profileCount() const { return count_; }
  EdfState state() const { return state_; }
  uint8_t activeProfile() const { return active_; }
  const ProfileSlot& slot(uint8_t idx) const { return slots_[idx]; }
  uint32_t calibratedRetuneUs() const { return retuneMeasuredUs_; }

  // Report measured hardware retune latency (EMA smoothed) to tighten EDF budgets.
  void recordRetuneUs(uint32_t us) {
    if (us == 0 || us > 50000) return;
    if (retuneSamples_ == 0) retuneMeasuredUs_ = us;
    else retuneMeasuredUs_ = (retuneMeasuredUs_ * 3 + us) / 4;
    if (retuneSamples_ < 255) ++retuneSamples_;
    for (uint8_t i = 0; i < count_; ++i) computeTiming(slots_[i]);
  }

  // Report measured CAD duration for a profile (EMA smoothed).
  void recordCadUs(uint8_t idx, uint32_t us) {
    if (idx >= count_ || us == 0 || us > 200000) return;
    ProfileSlot& s = slots_[idx];
    s.cadEstUs = s.cadEstUs ? (s.cadEstUs * 3 + us) / 4 : us;
    computeTiming(s);
  }

  EdfAction start(uint32_t nowUs) {
    if (count_ == 0) return {};
    for (uint8_t i = 0; i < count_; ++i) {
      slots_[i].nextDeadlineUs = nowUs + slots_[i].periodUs;
    }
    return scheduleNext(nowUs, EdfActionKind::StartCad);
  }

  void onPreamble(uint32_t nowUs) {
    if (state_ != EdfState::Lock || headerSeen_) return;
    preambleSeen_ = true;
    lockSinceUs_ = nowUs;
  }

  void onHeader(uint32_t nowUs) {
    if (state_ != EdfState::Lock) return;
    headerSeen_ = true;
    lockSinceUs_ = nowUs;
  }

  EdfAction onCadDone(bool detected, uint32_t nowUs) {
    if (state_ != EdfState::Cad || count_ == 0) return {};
    ProfileSlot& s = slots_[active_];
    s.cadCount++;
    s.nextDeadlineUs = nowUs + s.periodUs;
    if (detected) {
      s.hitCount++;
      state_ = EdfState::Lock;
      lockSinceUs_ = nowUs;
      headerSeen_ = preambleSeen_ = false;
      return {};
    }
    return scheduleNext(nowUs, EdfActionKind::StartCad);
  }

  EdfAction onRxDone(bool validPacket, uint32_t nowUs) {
    if (state_ != EdfState::Lock || count_ == 0) return {};
    if (validPacket) slots_[active_].rxCount++;
    slots_[active_].nextDeadlineUs = nowUs + slots_[active_].periodUs;
    headerSeen_ = preambleSeen_ = false;
    return scheduleNext(nowUs, EdfActionKind::StartCad);
  }

  EdfAction tick(uint32_t nowUs) {
    if (count_ == 0) return {};
    if (state_ == EdfState::Idle) return scheduleNext(nowUs, EdfActionKind::StartCad);
    ProfileSlot& s = slots_[active_];
    if (state_ == EdfState::Cad) {
      // Safety watchdog in case radio CAD IRQ was lost.
      uint32_t limit = s.cadEstUs * 4 + 20000;
      if (uint32_t(nowUs - cadSinceUs_) >= limit) {
        s.nextDeadlineUs = nowUs + s.periodUs;
        return scheduleNext(nowUs, EdfActionKind::AbortToCad);
      }
      return {};
    }
    // Lock state: early-abort false alarms if neither preamble nor header appears within verifyUs.
    uint32_t elapsed = uint32_t(nowUs - lockSinceUs_);
    if (!headerSeen_ && !preambleSeen_ && cfg_.earlyAbort && elapsed >= s.verifyUs) {
      s.falseAlarmCount++;
      s.nextDeadlineUs = nowUs + s.periodUs;
      return scheduleNext(nowUs, EdfActionKind::AbortToCad);
    }
    uint32_t hdrLimit = s.verifyUs * 2 + 100000;
    if (cfg_.maxHeaderWaitUs > 0 && hdrLimit > cfg_.maxHeaderWaitUs) hdrLimit = cfg_.maxHeaderWaitUs;
    uint32_t limit = headerSeen_ ? s.maxPacketUs : hdrLimit;
    if (elapsed >= limit) {
      s.nextDeadlineUs = nowUs + s.periodUs;
      headerSeen_ = preambleSeen_ = false;
      return scheduleNext(nowUs, EdfActionKind::AbortToCad);
    }
    return {};
  }

  // Returns fraction of radio airtime consumed by CAD scanning across all profiles (<= 1.0 is schedulable).
  double utilization() const {
    double u = 0.0;
    for (uint8_t i = 0; i < count_; ++i) {
      if (slots_[i].periodUs == 0) continue;
      u += double(slots_[i].cadEstUs + retuneMeasuredUs_ + cfg_.irqLatencyUs) / double(slots_[i].periodUs);
    }
    return u;
  }

private:
  void computeTiming(ProfileSlot& s) {
    const double sym = phy::symbolUs(s.profile);
    if (s.cadEstUs == 0) s.cadEstUs = phy::cadUs(s.profile, s.cad, cfg_.cadFixedUs);
    const double pre = phy::planPreambleUs(s.profile);
    const double margin = double(cfg_.lockMarginSyms) * sym + double(s.cadEstUs) + double(retuneMeasuredUs_) + double(cfg_.irqLatencyUs);
    // Latest safe CAD period so at least lockMarginSyms of preamble remain after a hit.
    double period = pre - margin;
    const double minPeriod = double(s.cadEstUs + retuneMeasuredUs_ + 1000);
    if (period < minPeriod) period = minPeriod;
    s.periodUs = uint32_t(period);
    s.verifyUs = uint32_t(double(cfg_.verifySyms) * sym + double(retuneMeasuredUs_) + 2000.0);
    if (cfg_.maxVerifyUs > 0 && s.verifyUs > cfg_.maxVerifyUs) s.verifyUs = cfg_.maxVerifyUs;
    s.maxPacketUs = phy::airtimeUs(s.profile, 255) + 50000;
  }

  // Signed wrap-safe comparison: returns true if deadline a is earlier than deadline b.
  static bool earlier(uint32_t a, uint32_t b) {
    return int32_t(a - b) < 0;
  }

  EdfAction scheduleNext(uint32_t nowUs, EdfActionKind kind) {
    uint8_t best = 0;
    for (uint8_t i = 1; i < count_; ++i) {
      if (earlier(slots_[i].nextDeadlineUs, slots_[best].nextDeadlineUs)) best = i;
    }
    active_ = best;
    state_ = EdfState::Cad;
    cadSinceUs_ = nowUs;
    EdfAction act;
    act.kind = kind;
    act.profile = best;
    act.cad = slots_[best].cad;
    return act;
  }

  Config cfg_;
  ProfileSlot slots_[MaxProfiles]{};
  uint8_t count_ = 0;
  EdfState state_ = EdfState::Idle;
  uint8_t active_ = 0;
  uint32_t cadSinceUs_ = 0;
  uint32_t lockSinceUs_ = 0;
  uint32_t retuneMeasuredUs_ = 400;
  uint8_t retuneSamples_ = 0;
  bool headerSeen_ = false;
  bool preambleSeen_ = false;
};

} // namespace nexus
