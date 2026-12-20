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

  static constexpr Color green = 0x67f3, deep = 0x0964;
  void shortcut(bool mt) {
    tile(337, 15, 231, 43, red, 0x2805);
    // F1 is the red cross on the top row, distinct from the letter X.
    for (int k = 0; k < 13; k++) {
      box(354 + k, 29 + k, 4, 4, red);
      box(354 + k, 41 - k, 4, 4, red);
    }
    text(382, 43, "F1", white, 1);
    text(420, 42, mt ? "Back to Nexus" : "Meshtastic UI", white);
  }
  void meshtastic(const Console &s) {
    text(22, 49, "MESHTASTIC", green, 2);

    box(20, 68, 256, 2, green);
    bool chat = s.view == View::Chat;
    bool nodes = s.view == View::Nodes;
    auto ch = "CH " + slot(s.mtCh);
    auto name = s.mtName.empty() ? "Meshtastic" : s.mtName;
    text(22, 103,
         chat    ? ch + "   /   " + name
         : nodes ? "Known nodes   /   " + std::to_string(s.peers.size())
                 : "Choose Meshtastic channel",
         white, 1, 485);
    right(776, 102,
          s.mt.ready ? "Connected   " + hexid(s.mt.own)
                     : "Waiting for C6 radio",
          s.mt.ready ? green : gold);
    Bytes footer;
    if (chat) {
      // Long drafts expand upward. Leave room for the newest message.
      int rows = 1, w = 0;
      for (B c : s.mtDraft + "_") {
        int advance = *font[1][idx(c)];
        if (w + advance > 714) {
          ++rows;
          w = 0;
        }
        w += advance;
      }
      int top = 386 - rows * 29;
      int count = rows > 1 ? 1 : 2;
      if (!s.lineAt(s.history)) {
        tile(20, 125, 760, top - 139, line);
        text(42, 175, "No messages on this channel yet", white, 1);
        text(42, 213,
             "Type to start a conversation. F3 selects another channel.", gray);
      }
      for (int i = 0; i < count; i++) {
        auto item = s.lineAt(s.history + i);
        if (!item)
          break;
        int y = top - 119 - i * 116;
        tile(20, y, 760, 108, item->mine ? green : line,
             item->mine ? deep : card);
        auto who = item->mine ? "You   /   submitted" : s.labelFor(item->from);
        text(42, y + 25, who, item->mine ? white : green, 0, 545);
        right(758, y + 25,
              std::to_string((s.now - item->at) / 1000) + "s ago   /   " +
                  std::to_string(s.history + i + 1) + " of " +
                  std::to_string(s.chatCount()),
              gray);
        wrapText(item->body, y + 51, 3, 0);
      }
      tile(20, top, 760, 390 - top, green, 0x08e3);
      if (s.mtDraft.empty())
        text(42, top + 24, "Type a message to " + ch + " ...", gray, 1);
      else
        wrapText(s.mtDraft + "_", top + 24, 4);
      right(779, 417, std::to_string(s.mtDraft.size()) + " / 96", green);
      footer = "Enter  Send     Esc  Clear     Up / Down  History     F2  "
               "Nodes     F3  Channels";
    } else if (nodes) {
      if (s.peers.empty())
        text(22, 174, "Waiting for the radio to report its nodes", gray, 1);
      for (size_t i = 0; i < 5 && s.nodeOffset + i < s.peers.size(); i++) {
        const auto &peer = s.peers[s.nodeOffset + i];
        int y = 122 + 54 * i;
        tile(20, y, 760, 48, line);
        text(41, y + 32, peer.name.empty() ? "Unnamed node" : peer.name, white,
             1, 545);
        right(755, y + 31,
              (peer.id == hexid(s.mt.own) ? "You   " : "") + peer.id, green);
      }
      footer = "Up / Down  Browse nodes       F2  Messages       F3  Channels";
    } else {
      for (B i = 0; i < 8; i++) {
        bool selected = s.candidate == i;
        int x = 20 + int(i % 2) * 385, y = 122 + 68 * int(i / 2);
        tile(x, y, 375, 60, selected ? green : line, selected ? deep : card);
        text(x + 16, y + 38, slot(i), selected ? green : gray, 1);
        auto name = s.channelNames[i];
        if (name.empty())
          name = s.configured[i] ? "Default"
                 : s.mt.ready    ? "Unused"
                                 : "Unknown";
        text(x + 54, y + 38, name, white, 1, x + 282);
        if (s.mtCh == i)
          right(x + 360, y + 36, "Active", green);
      }
      footer =
          "Arrows  Choose     Enter  Apply and pause bridge     Esc  Cancel";
    }
    // Keyboard letters are text here. Keep Nexus command hints off the chat
    // screen.
    const auto &hint =
        s.nexusHint
            ? (s.live ? "F1 returns to bridge controls. Forwarding is live."
                      : "F1 returns to bridge controls.")
            : s.notice;
    text(22, 417, hint, gray, 0, chat ? 681 : 779);
    box(0, 433, 800, 47, deep);
    box(0, 433, 800, 2, green);
    text(22, 463, footer, white);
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
    shortcut(s.view != View::Nexus);
    Color accent = s.live ? aqua : gold;
    tile(595, 15, 185, 43, accent, s.live ? 0x0124 : 0x20c2);
    text(614, 43, s.live ? "BRIDGE   /   LIVE" : "BRIDGE   /   PAUSED", accent);
    box(20, 68, 760, 2, line);
    box(20, 68, 208, 2, red);
    if (s.view != View::Nexus)
      return meshtastic(s);
    // Signal bars and angular header accent.
    for (int i = 0; i < 4; i++)
      box(22 + i * 10, 39 - i * 7, 7, 11 + i * 7, red, 2);
    text(77, 49, "MESH NEXUS", white, 2);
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
        right(754, 234, std::to_string(s.editor().size()) + " / 96", gray);
        wrapText(s.editor() + "_", 278, 4);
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
    if (s.page == Home && !s.mtDraft.empty())
      text(22, 416, "F1   Resume your saved MT draft on CH " + slot(s.mtCh),
           gold);
    else
      text(22, 416, s.notice, gold);
    box(0, 433, 800, 47, 0x1905);
    box(0, 433, 800, 2, red);
    text(22, 463, footer, white);
  }
};
} // namespace terminal
