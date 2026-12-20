#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include <algorithm>
#include "bridge_engine.h"

namespace micro {
using namespace nexus;
using Bytes = std::string;
using U = uint32_t;
using B = uint8_t;

inline U le(const B *b) { return U(b[0]) | (U(b[1]) << 8) | (U(b[2]) << 16) | (U(b[3]) << 24); }
inline Bytes word(U v) {
  Bytes s;
  for (int i = 0; i < 4; ++i)
    s += char(v >> (8 * i));
  return s;
}
inline Bytes var(U v) {
  Bytes s;
  while (v >= 128) {
    s += char(v | 128);
    v >>= 7;
  }
  return s + char(v);
}
inline Bytes blob(U id, const Bytes &s) { return var(id * 8 + 2) + var(s.size()) + s; }
inline Bytes frame(const Bytes &body) {
  return Bytes("\x94\xc3", 2) + char(body.size() >> 8) + char(body.size()) + body;
}
inline Bytes mtSend(const Message &m, B ch) {
  Bytes data = Bytes("\x08\x01", 2) + blob(2, m.text);
  Bytes pkt = char(21) + word(0xffffffff) + char(24) + char(ch) + blob(4, data);
  return frame(blob(1, pkt));
}
inline Bytes mcSend(const Message &m, B ch, U ts) {
  return Bytes("\x03\x00", 2) + char(ch) + word(ts) + m.text;
}
// Read just the protobuf fields used by the bridge. Reject truncated or ambiguous fields.
struct Fields {
  const B *p = nullptr;
  size_t n = 0;
  static bool read(const B *&s, const B *end, U &u) {
    u = 0;
    for (int i = 0; i < 5 && s < end; ++i) {
      B b = *s++;
      if (i == 4 && b > 15)
        return false;
      u |= U(b & 127) << (7 * i);
      if (!(b & 128))
        return true;
    }
    return false;
  }
  bool get(U id, U type, U &num, Fields &out, bool optional = false) const {
    if (!n)
      return false;
    auto s = p, end = s + n;
    bool found = false;
    while (s < end) {
      U tag, v = 0, len = 0;
      if (!read(s, end, tag) || !(tag >> 3))
        return false;
      switch (tag & 7) {
      case 0:
        // Negative int32 RSSI is encoded as a ten-byte varint on real MT packets.
        if ((tag >> 3) == id) {
          if (!read(s, end, v))
            return false;
        } else {
          for (int i = 0;; ++i) {
            if (s == end || (i == 9 && *s > 1))
              return false;
            if (!(*s++ & 128))
              break;
          }
        }
        break;
      case 1:
        len = 8;
        break;
      case 2:
        if (!read(s, end, len))
          return false;
        break;
      case 5:
        len = 4;
        break;
      default:
        return false;
      }
      if (len > size_t(end - s))
        return false;
      if (tag >> 3 == id) {
        if (found || (tag & 7) != type)
          return false;
        found = true;
        num = type == 5 ? le(s) : v;
        out = {s, len};
      }
      s += len;
    }
    return found || optional;
  }
  U num(U id, U type = 0) const {
    Fields f;
    U v = 0;
    return get(id, type, v, f) ? v : 0;
  }
  // A missing optional scalar defaults to zero. Duplicate or mistyped fields must fail closed.
  bool matches(U id, U expected) const {
    Fields f;
    U v = 0;
    return get(id, 0, v, f, true) && v == expected;
  }
  Fields sub(U id) const {
    Fields f;
    U v;
    return get(id, 2, v, f) ? f : Fields{};
  }
};
struct Parser {
  B data[1024];
  int len = 0, at = 0;
  int push(B b) {
    if (at == 0) {
      at = b == 0x94 ? 1 : 0;
      return 0;
    }
    if (at == 1) {
      at = b == 0xc3 ? 2 : b == 0x94 ? 1 : 0;
      return 0;
    }
    if (at == 2) {
      len = int(b) << 8;
      at++;
      return 0;
    }
    if (at == 3) {
      len |= b;
      if (len < 1 || len > 1024) {
        at = 0;
        return -1;
      }
      at++;
      return 0;
    }
    data[at++ - 4] = b;
    if (at - 4 < len)
      return 0;
    at = 0;
    return len;
  }
};
inline bool printable(const B *p, size_t n) {
  if (!n || n > 120)
    return false;
  for (size_t i = 0; i < n;) {
    B a = p[i++];
    if (a < 32 || a == 127)
      return false;
    if (a < 128)
      continue;
    if (a < 194 || a > 244)
      return false;
    size_t count = a < 224 ? 1 : a < 240 ? 2 : 3;
    if (i + count > n || (a == 224 && p[i] < 160) || (a == 237 && p[i] >= 160) ||
        (a == 240 && p[i] < 144) || (a == 244 && p[i] >= 144))
      return false;
    while (count--)
      if ((p[i++] & 192) != 128)
        return false;
  }
  return true;
}
inline Bytes hexid(U a) {
  char h[10];
  snprintf(h, sizeof h, "!%08lx", (unsigned long)a);
  return h;
}
inline Bytes slot(B i) { return std::to_string(unsigned(i)); }
struct MT {
  U want = 0, own = 0;
  bool mapped = false, ready = false;
  B channel = 0;
  Bytes begin(U nonce, B ch) {
    *this = MT{};
    want = nonce | 1;
    channel = ch;
    return frame(char(24) + var(want));
  }
  // -1 invalid session, 0 control/ignored, 1 new channel text
  int receive(Fields f, Message &m) {
    if (f.num(8))
      return -1;
    auto info = f.sub(3), c = f.sub(10);
    if (info.n) {
      if (ready)
        return -1;
      own = info.num(1);
    }
    if (c.n && c.matches(1, channel)) {
      if (ready)
        return -1;
      mapped = (c.num(3) == 1 || c.num(3) == 2);
    }
    if (want && f.num(7) == want) {
      ready = own && mapped;
      return ready ? 0 : -1;
    }
    auto p = f.sub(2);
    if (!ready || !p.n)
      return 0;
    auto d = p.sub(4), txt = d.sub(2);
    U from = p.num(1, 5), id = p.num(6, 5);
    if (!from || from == own || !id || p.num(2, 5) != 0xffffffff || !p.matches(3, channel) ||
        !p.matches(14, 0) || p.sub(5).n || d.num(1) != 1 || !printable(txt.p, txt.n))
      return 0;
    m = {Net::MT, slot(channel), hexid(from) + hexid(id), hexid(from), Bytes((const char *)txt.p, txt.n)};
    return 1;
  }
};
struct MC {
  enum Phase { Down, Device, Self, Channel, Time, Drain, Idle, Poll, Sent } phase = Down;
  U start = 0, radioTime = 0, clockAt = 0, lastPoll = 0;
  B channel = 0;
  bool pending = false, ready = false;
  Bytes begin(B ch, U now) {
    *this = MC{};
    channel = ch;
    phase = Device;
    start = now;
    return Bytes("\x16\x03", 2);
  }
  U seconds(U now) const { return radioTime + (now - clockAt) / 1000; }
  Bytes sync(U now) {
    phase = ready ? Poll : Drain;
    pending = false;
    start = lastPoll = now;
    return Bytes(1, 10);
  }
  bool expired(U now) const { return phase != Down && phase != Idle && now - start > 10000; }
  Bytes tick(U now) {
    if (phase != Idle)
      return {};
    if (now - clockAt > 60000) {
      phase = Time;
      start = now;
      return Bytes(1, 5);
    }
    if (pending || now - lastPoll > 5000)
      return sync(now);
    return {};
  }
  Bytes send(const Message &m, U now) {
    phase = Sent;
    start = now;
    return mcSend(m, channel, seconds(now));
  }
  // Only one request outstanding. Notifications are wakeups, never confirmations.
  int receive(const B *b, size_t n, U now, Message &m, Bytes &next) {
    if (!n || phase == Down)
      return -1;
    if (b[0] >= 128) {
      if (b[0] == 131)
        pending = true;
      return 0;
    }
    if (b[0] == 1)
      return -1;
    if (phase == Device && b[0] == 13 && n >= 4 && b[3] > channel) {
      phase = Self;
      start = now;
      next = Bytes(1, 1) + Bytes(7, 0) + "Nexus";
      return 0;
    }
    if (phase == Self && b[0] == 5 && n >= 36) {
      phase = Channel;
      start = now;
      next = Bytes(1, 31) + char(channel);
      return 0;
    }
    if (phase == Channel && b[0] == 18 && n >= 50 && b[1] == channel && b[2]) {
      phase = Time;
      start = now;
      next = Bytes(1, 5);
      return 0;
    }
    if (phase == Time && b[0] == 9 && n >= 5) {
      radioTime = le(b + 1);
      clockAt = now;
      next = sync(now);
      return 0;
    }
    if (phase == Sent && b[0] == 0) {
      phase = Idle;
      return 2;
    }
    if (phase != Drain && phase != Poll)
      return -1;
    if (b[0] == 10) {
      ready = true;
      phase = Idle;
      return 0;
    }
    if (b[0] == 27) {
      next = sync(now);
      return 0;
    }
    if (b[0] != 8 && b[0] != 17 && b[0] != 7 && b[0] != 16)
      return -1;
    next = sync(now);
    if (!ready || b[0] == 7 || b[0] == 16)
      return 0;
    size_t ch = b[0] == 17 ? 4 : 1, off = ch + 7;
    if (n <= off || b[ch] != channel || b[ch + 2] != 0 || !printable(b + off, n - off))
      return 0;
    Bytes body((const char *)b + off, n - off);
    // MeshCore channel frames carry timestamp and sender-prefixed text, not a packet ID.
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char x : body)
      h = (h ^ x) * 1099511628211ULL;
    m = {Net::MC, slot(channel), hexid(le(b + ch + 3)) + hexid(U(h >> 32)) + hexid(U(h)), "MeshCore", body};
    return 1;
  }
};
} // namespace micro
