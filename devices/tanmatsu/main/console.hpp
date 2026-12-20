#pragma once
#include "protocol.h"

namespace terminal {
using namespace micro;

struct SerialMC {
  B data[256]{};
  int pos = 0, size = 0;
  int push(B c) {
    if (!pos) {
      pos = c == '>';
      return 0;
    }
    if (pos == 1) {
      size = c;
      pos++;
      return 0;
    }
    if (pos == 2) {
      size += int(c) << 8;
      pos++;
      if (size <= 0 || size > 256) {
        pos = 0;
        return -1;
      }
      return 0;
    }
    data[pos++ - 3] = c;
    if (pos == size + 3) {
      pos = 0;
      return size;
    }
    return 0;
  }
};
inline Bytes wrap(const Bytes &s) {
  return Bytes(1, '<') + char(s.size()) + char(s.size() >> 8) + s;
}
struct Entry {
  Net net;
  Bytes label, body;
  U at;
};
enum Page { Home, Slots, Write, Arm, Attach, Exit };
enum Key { Up = 256, Down, Left, Right, Esc, Enter };
struct Console {
  MT mt;
  MC mc;
  Parser p{};
  SerialMC serial;
  Bridge bridge;
  B mtCh = 0, mcCh = 0, a = 0, b = 0;
  bool arming = false, live = false, wired = false, dirty = true,
       selectedMC = false, quit = false;
  U now = 0, lastMT = 0, lastBeat = 0, started = 0, lastKey = 0, mtCount = 0,
    mcCount = 0, submitted = 0;
  Page page = Home;
  Net dest = Net::MT;
  Bytes draft, notice = "Waiting for the onboard Meshtastic radio", mtName,
               mcName;
  std::deque<Entry> log;
  size_t scroll = 0;
  // The adapter is synchronous. No radio writes survive pause or a port reset.
  virtual bool port(bool enabled) = 0;
  virtual bool tx(Net n, const Bytes &data) = 0;
  virtual U nonce() = 0;
  virtual ~Console() = default;
  void status(const Bytes &s) {
    notice = s;
    dirty = true;
  }
  void pause() {
    arming = false;
    bridge.pause();
    live = false;
    if (page == Arm)
      page = Home;
    dirty = true;
  }
  void dropMC(const Bytes &s) {
    pause();
    wired = false;
    port(false);
    mc = MC{};
    serial = SerialMC{};
    mcName.clear();
    status(s);
  }
  void restart(const Bytes &s) {
    pause();
    mt = MT{};
    p = Parser{};
    mtName.clear();
    started = lastMT = lastBeat = now;
    status(s);
  }
  bool sendFrame(Net n, const Bytes &s) {
    if (s.empty())
      return true;
    if (tx(n, n == Net::MT ? s : wrap(s)))
      return true;
    if (n == Net::MC)
      dropMC("MeshCore write failed. W to reconnect");
    else
      restart("Radio write failed. Retrying");
    return false;
  }
  void attach() {
    pause();
    serial = SerialMC{};
    mcName.clear();
    if (!(wired = port(true))) {
      status("Could not open the CATT serial port");
      return;
    }
    status("Checking MeshCore channel and emptying backlog");
    sendFrame(Net::MC, mc.begin(mcCh, now));
  }
  void add(Net n, Bytes title, Bytes body) {
    log.push_front({n, title, body, now});
    if (log.size() > 32)
      log.pop_back();
    if (scroll && scroll + 2 < log.size())
      scroll++;
    dirty = true;
  }
  void incoming(const Message &m) {
    bool fromMT = m.net == Net::MT;
    (fromMT ? mtCount : mcCount)++;
    bool queued =
        live && (!fromMT || m.text.size() <= 104) && bridge.ingest(m, now);
    add(m.net,
        (fromMT ? "MT " : "MC ") + m.channel + "   " + m.sender +
            (queued ? "   /   queued" : "   /   received"),
        m.text);
  }
  void receive(Net n, B c) {
    Message m;
    if (n == Net::MT) {
      if (!mt.want)
        return;
      int len = p.push(c);
      if (len < 0)
        return restart("Invalid MT frame. Retrying");
      if (!len)
        return;
      Fields f{p.data, size_t(len)};
      bool prev = mt.ready;
      auto channel = f.sub(10);
      if (channel.n && channel.matches(1, mtCh)) {
        auto name = channel.sub(2).sub(3);
        if (name.n && name.n <= 32)
          mtName.assign((const char *)name.p, name.n);
      }
      int r = mt.receive(f, m);
      if (r < 0)
        return restart("Check Meshtastic channel. Retrying");
      lastMT = now;
      if (!prev && mt.ready)
        status("Meshtastic ready. M to write a channel message");
      if (r == 1)
        incoming(m);
    } else if (wired) {
      int len = serial.push(c);
      if (len < 0)
        return dropMC("Invalid MeshCore frame. Check serial firmware");
      if (!len)
        return;
      bool prev = mc.ready;
      if (mc.phase == MC::Channel && len >= 50 && serial.data[0] == 18) {
        const char *name = (const char *)serial.data + 2;
        mcName.assign(name, strnlen(name, 32));
      }
      Bytes next;
      int r = mc.receive(serial.data, len, now, m, next);
      if (r < 0)
        return dropMC("Check MeshCore channel or serial link. W to retry");
      if (!prev && mc.ready) {
        if (arming && both()) {
          arming = false;
          bridge.configure({slot(mtCh), slot(mcCh)});
          live = bridge.enable();
          status("Forwarding channel text both ways. B to pause");
        } else
          status("MeshCore ready. B to review bridging");
      }
      if (r == 1)
        incoming(m);
      if (r == 2)
        status("MeshCore accepted a send request");
      sendFrame(n, next);
    }
  }
  bool both() const { return mt.ready && mc.ready && wired; }
  bool submit(const Message &m) {
    if (m.net == Net::MT) {
      if (!mt.ready || !sendFrame(m.net, mtSend(m, mtCh)))
        return false;
    } else if (!mc.ready || mc.phase != MC::Idle ||
               !sendFrame(m.net, mc.send(m, now)))
      return false;
    ++submitted;
    status("Submitted to radio. Delivery unconfirmed");
    return true;
  }
  void tick() {
    if (!mt.want && now - started >= 2000) {
      started = lastBeat = now;
      sendFrame(Net::MT, mt.begin(nonce(), mtCh));
    } else if (mt.want) {
      if ((mt.ready && now - lastMT > 45000) ||
          (!mt.ready && now - started > 60000))
        restart("MT timeout. Check C6 Meshtastic firmware");
      else if (now - lastBeat >= 10000) {
        lastBeat = now;
        sendFrame(Net::MT, frame(Bytes("\x3a\x00", 2)));
      }
    }
    if (wired) {
      if (mc.expired(now))
        dropMC("MeshCore timeout. W to reconnect");
      else
        sendFrame(Net::MC, mc.tick(now));
    }
    if (!both() && live)
      pause();
    if (live && mc.phase == MC::Idle) {
      Message m;
      if (bridge.take(now, m) && !submit(m))
        pause();
    }
    if ((page == Attach || page == Arm || page == Exit) &&
        now - lastKey > 30000)
      page = Home, dirty = true;
  }
  void key(int c) {
    dirty = true;
    lastKey = now;
    if (c == Esc) {
      page = Home;
      scroll = 0;
      draft.clear();
      return;
    }
    if (page == Write) {
      if (c == '\b') {
        if (!draft.empty())
          draft.pop_back();
      } else if (c >= 32 && c < 127 && draft.size() < 96)
        draft += char(c);
      else if (c == Enter && draft.find_first_not_of(' ') != Bytes::npos) {
        Bytes ch = slot(dest == Net::MT ? mtCh : mcCh);
        if (submit({dest, ch, "", "You", draft})) {
          add(dest,
              (dest == Net::MT ? "MT " : "MC ") + ch + "   You   /   submitted",
              draft);
          page = Home;
          scroll = 0;
          draft.clear();
        } else
          status("Radio offline or busy. Retry or Esc to cancel");
      }
      return;
    }
    if (page == Slots) {
      if (c == Up || c == Down)
        selectedMC = !selectedMC;
      B &v = selectedMC ? b : a;
      if (c == Left && v)
        v--;
      if (c == Right && v < (selectedMC ? 39 : 7))
        v++;
      if (c == Enter) {
        page = Home;
        if (mtCh == a && mcCh == b)
          return;
        pause();
        if (mtCh != a) {
          mtCh = a;
          restart("Checking new Meshtastic slot");
        }
        if (mcCh != b) {
          mcCh = b;
          if (wired)
            dropMC("New MeshCore slot. W to reconnect");
        }
        status("Slots changed. Bridge paused");
      }
      return;
    }
    if (page != Home) {
      if (c != Enter)
        return;
      Page action = page;
      page = Home;
      if (action == Arm && both()) {
        if (mc.phase != MC::Idle) {
          status("MeshCore busy. Press B again when ready");
          return;
        }
        // Discard messages received by the companion before consent.
        arming = true;
        mc.ready = false;
        status("Clearing old messages before forwarding. B cancels");
        sendFrame(Net::MC, mc.sync(now));
      }
      if (action == Attach)
        attach();
      if (action == Exit) {
        pause();
        quit = true;
      }
      return;
    }
    if (c >= 'A' && c <= 'Z')
      c += 32;
    if (c == 'm' || c == 'k') {
      dest = c == 'm' ? Net::MT : Net::MC;
      if (dest == Net::MT ? !mt.ready : !mc.ready) {
        status(c == 'm' ? "Waiting for C6 Meshtastic"
                        : "W connects a wired MeshCore companion");
        return;
      }
      draft.clear();
      page = Write;
      status("Enter submits to the selected channel only");
    } else if (c == 'b') {
      if (live || arming) {
        pause();
        status("Bridge paused. Queue cleared");
      } else if (both())
        page = Arm;
      else
        status("Requires two ready radios. W for wired MeshCore");
    } else if (c == 'w') {
      if (wired)
        dropMC("MeshCore disconnected. Bridge paused");
      else
        page = Attach;
    } else if (c == 'c') {
      page = Slots;
      selectedMC = false;
      a = mtCh;
      b = mcCh;
    } else if (c == 'x')
      page = Exit;
    else if (c == Up && scroll + 2 < log.size())
      scroll++;
    else if (c == Down && scroll)
      scroll--;
  }
};
} // namespace terminal
