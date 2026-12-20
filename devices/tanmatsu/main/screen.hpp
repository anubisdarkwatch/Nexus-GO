#pragma once
#include "console.hpp"
namespace terminal {
class Screen {
  using Color = uint16_t;
  static constexpr Color white = 0xef7f, gray = 0x9d36, aqua = 0x26fb,
                         blue = 0x653f, red = 0xf9cc, gold = 0xfda9,
                         bg = 0x0842, card = 0x10c4, line = 0x2207;
  Color *fb;
  const B *font[3][95];
  // ST7701 panel is portrait. Logical 800 x 480 rotates clockwise.
  Color &pixel(int x, int y) { return fb[x * 480 + 479 - y]; }
  void box(int x, int y, int w, int h, Color color, int r = 0) {
    for (int i = 0; i < w; i++) {
      int d = std::min(i, w - 1 - i),
          cut = d >= r ? 0 : (r - d) * (r - d) / (r + 1);
      std::fill_n(&pixel(x + i, y + h - cut - 1), h - 2 * cut, color);
    }
  }
  static Color blend(Color c, Color d, unsigned k) {
    uint32_t s = ((uint32_t(c) << 16) | c) & 0x07e0f81f,
             t = ((uint32_t(d) << 16) | d) & 0x07e0f81f;
    uint32_t m = ((s * k + t * (16 - k)) >> 4) & 0x07e0f81f;
    return Color(m | (m >> 16));
  }
  static int idx(unsigned char c) {
    return (c < 32 || c >= 127 ? '?' : c) - 32;
  }
  int width(int f, const Bytes &s) {
    int w = 0;
    for (B c : s)
      w += *font[f][idx(c)];
    return w;
  }
  void text(int x, int y, const Bytes &s, Color color, int f = 0,
            int limit = 780) {
    for (B ch : s) {
      auto g = font[f][idx(ch)];
      if (x + g[0] > limit)
        break;
      for (int j = 0; j < g[2]; j++)
        for (int i = 0; i < g[1]; i++) {
          int n = j * g[1] + i;
          B alpha = (g[5 + n / 2] >> (n % 2 ? 0 : 4)) & 15;
          if (!alpha)
            continue;
          int xx = x + i + g[3] - 64, yy = y + j + g[4] - 64;
          if (xx >= 0 && xx < limit && xx < 800 && yy >= 0 && yy < 480) {
            auto &p = pixel(xx, yy);
            p = alpha == 15 ? color : blend(color, p, alpha);
          }
        }
      x += g[0];
    }
  }
  void right(int x, int y, const Bytes &s, Color color, int f = 0) {
    text(x - width(f, s), y, s, color, f, x);
  }
  void tile(int x, int y, int w, int h, Color edge, Color fill = card) {
    box(x, y, w, h, edge, 12);
    box(x + 1, y + 1, w - 2, h - 2, fill, 11);
  }
  void wrapText(Bytes s, int y, int rows, int f = 1) {
    for (int i = 0; i < rows && !s.empty(); i++) {
      size_t n = 0;
      int w = 0;
      while (n < s.size() && (w += *font[f][idx(s[n])]) <= 714)
        n++;
      if (n < s.size() && i + 1 == rows) {
        text(42, y, s.substr(0, n) + "...", white, f);
        return;
      }
      text(42, y, s.substr(0, n), white, f);
      s.erase(0, n);
      y += f ? 29 : 21;
    }
  }
  void radio(int x, Bytes title, Color c, bool ready, Bytes state, B slotNo,
             U total) {
    tile(x, 85, 374, 90, ready ? c : line);
    box(x + 17, 104, 10, 10, ready ? c : gray, 4);
    text(x + 38, 117, title, ready ? c : white, 1);
    right(x + 355, 116, "CH " + slot(slotNo), white, 1);
    text(x + 17, 154, state, gray, 0, x + 230);
    right(x + 355, 154, "RX  " + std::to_string(total), c);
  }

public:
  Screen(Color *pixels, const B *g) : fb(pixels) {
    for (auto &f : font)
      for (auto &p : f) {
        p = g;
        g += 5 + (g[1] * g[2] + 1) / 2;
      }
  }
  void draw(const Console &s) {
    box(0, 0, 800, 480, bg);
    // Signal bars and angular header accent.
    for (int i = 0; i < 4; i++)
      box(22 + i * 10, 39 - i * 7, 7, 11 + i * 7, red, 2);
    text(77, 49, "MESH NEXUS", white, 2);
    text(327, 46, "TANMATSU   /   BETA 01", gray);
    Color accent = s.live ? aqua : gold;
    tile(595, 15, 185, 43, accent, s.live ? 0x0124 : 0x20c2);
    text(614, 43, s.live ? "BRIDGE   /   LIVE" : "BRIDGE   /   PAUSED", accent);
    box(20, 68, 760, 2, line);
    box(20, 68, 208, 2, red);
    radio(20, "Meshtastic", aqua, s.mt.ready,
          s.mt.ready ? (s.mtName.empty() ? hexid(s.mt.own) : s.mtName)
                     : "C6  /  connecting",
          s.mtCh, s.mtCount);
    radio(406, "MeshCore", blue, s.mc.ready,
          s.mc.ready ? s.mcName
          : s.wired  ? "CATT  /  checking"
                     : "W  /  connect wired",
          s.mcCh, s.mcCount);
    Bytes footer = "Esc  Cancel       Enter  Confirm";
    if (s.page == Home) {
      text(22, 202, "ACTIVITY   /   " + std::to_string(s.log.size()), gray);
      right(777, 202,
            "Up / Down   History      " + std::to_string(s.submitted) +
                " submitted",
            gray);
      if (s.log.empty()) {
        tile(20, 217, 760, 158, line);
        text(42, 266, "Waiting for channel messages", white, 1);
        text(42, 305,
             "M   Write on Meshtastic                 C   Select channels",
             aqua);
        text(42, 340,
             "Use the onboard radio alone or connect a wired MeshCore node.",
             gray);
      }
      for (size_t i = 0; i < 2 && s.scroll + i < s.log.size(); i++) {
        auto &e = s.log[s.scroll + i];
        int y = 213 + i * 87;
        tile(20, y, 760, 81, line);
        Color c = e.net == Net::MT ? aqua : blue;
        box(21, y + 14, 4, 53, c, 2);
        text(42, y + 23, e.label, c);
        right(760, y + 23, std::to_string((s.now - e.at) / 1000) + "s ago",
              gray);
        wrapText(e.body, y + 49, 2, 0);
      }
      footer = "M  MT text     K  MC text     C  Channels     W  Wired     B  "
               "Bridge     X  Exit";
    } else {
      tile(20, 195, 760, 188, line);
      if (s.page == Slots) {
        text(42, 232, "Choose channel slots", white, 1);
        for (int i = 0; i < 2; i++) {
          int y = 246 + 47 * i;
          bool focus = s.selectedMC == bool(i);
          tile(40, y, 716, 41, focus ? red : line, focus ? 0x30c6 : bg);
          text(58, y + 27,
               i ? "MeshCore     /     0 - 39" : "Meshtastic   /     0 - 7",
               i ? blue : aqua);
          right(726, y + 28, "<    " + slot(i ? s.b : s.a) + "    >", white, 1);
        }
        text(42, 366,
             "Changes pause the bridge. Only configured slots will connect.",
             gray);
        footer = "Up / Down  Radio      Left / Right  Slot      Enter  Apply   "
                 "   Esc  Cancel";
      } else if (s.page == Write) {
        text(42, 235,
             s.dest == Net::MT ? "Meshtastic   /   CH " + slot(s.mtCh)
                               : "MeshCore   /   CH " + slot(s.mcCh),
             s.dest == Net::MT ? aqua : blue, 1);
        right(754, 234, std::to_string(s.draft.size()) + " / 96", gray);
        wrapText(s.draft + "_", 278, 4);
        footer =
            "Enter  Send to channel       Backspace  Delete       Esc  Discard";
      } else if (s.page == Attach) {
        text(42, 236, "Connect a dedicated MeshCore node?", white, 1);
        text(42, 278,
             "CATT   /   3.3 V serial   /   115200 baud   /   Common ground",
             blue);
        text(42, 317,
             "Confirm only after checking the wiring and companion firmware.",
             white);
        text(42, 352,
             "This reads and discards the companion's existing message queue.",
             gold);
      } else if (s.page == Arm) {
        text(42, 239, "Enable two-way forwarding?", white, 1);
        text(42, 285,
             "Meshtastic CH " + slot(s.mtCh) + "      < >      MeshCore CH " +
                 slot(s.mcCh),
             aqua, 1);
        text(42, 327,
             "New channel messages and sender IDs will cross networks.", white);
        text(42, 357, "Check both audiences first. Press B from Home to pause.",
             gold);
      } else {
        text(42, 242, "Exit Mesh Nexus?", white, 1);
        text(42, 292, "Forwarding will stop and activity history will clear.",
             gray);
        text(42, 335, "AppFS returns to the launcher. Standalone restarts.",
             gold);
      }
    }
    text(22, 416, s.notice, gold);
    box(0, 433, 800, 47, 0x1905);
    box(0, 433, 800, 2, red);
    text(22, 463, footer, white);
  }
};
} // namespace terminal
