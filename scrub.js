// SPDX-License-Identifier: MIT
// Local privacy-scrubbing diagnostic log sanitizer for Mesh Nexus / Nexus GO.
// Adapted from geekgarage/dualmesh (MIT License). Everything stays in this browser.

const PUBLIC_CHANNELS = new Set([
  'public', 'longfast', 'longslow', 'longmoderate', 'longturbo',
  'mediumfast', 'mediumslow', 'shortfast', 'shortslow', 'shortturbo',
  'verylongslow', 'narrowfast', 'narrowslow'
]);

export function scrubDiagnostics(input) {
  const aliases = { node: new Map(), id: new Map() };
  const stats = {};
  const bump = (k) => { stats[k] = (stats[k] || 0) + 1; };
  const alias = (kind, raw, prefix) => {
    const k = raw.toLowerCase();
    const m = aliases[kind];
    if (!m.has(k)) m.set(k, prefix + (m.size + 1));
    return m.get(k);
  };

  function scrubLine(line) {
    let s = String(line);

    // 1. Scrub Mesh Nexus bridged messages and raw chat lines.
    s = s.replace(/(\[NEXUS (?:MT|MC)\])(\s+)(.+)$/g, (_, tag, sp, body) => {
      bump('messages');
      return tag + sp + '<message, ' + body.length + ' chars>';
    });
    s = s.replace(/^(\[(?:MT|MC)\]\s+(?:channel|DM|text|#)[^:]*:\s*)(.+)$/i, (_, pre, body) => {
      bump('messages');
      return pre + '<message, ' + body.length + ' chars>';
    });

    // 2. Scrub explicit secrets: PINs, passwords, PSKs, SSIDs, tokens, .nxkey seeds.
    s = s.replace(/\b(PIN|passkey)(\s*[:=]?\s*)\d{4,8}\b/gi, (_, k, sep) => {
      bump('secrets'); return k + sep + '<secret>';
    });
    s = s.replace(/\b(password|passwd|pass|pwd|psk|seed|token|secret|api[_-]?key|ssid|wifi[_-]?pass)(\s*[:=]\s*)(?:"[^"]*"|'[^']*'|[^\s,)}]+)/gi, (_, k, sep) => {
      bump('secrets'); return k + sep + '<secret>';
    });
    s = s.replace(/("(?:seed|psk|password|pass|token|ssid|key)"\s*:\s*)"[^"]*"/gi, (_, pre) => {
      bump('secrets'); return pre + '"<secret>"';
    });

    // 3. Scrub GPS coordinates (lat/lon/alt fields and high-precision decimal pairs).
    s = s.replace(/\b(lat|lon|lng|latitude|longitude|alt|altitude)("?\s*[:=]\s*)-?\d+(?:\.\d+)?/gi, (_, k, sep) => {
      bump('positions'); return k + sep + '<position>';
    });
    s = s.replace(/-?\d{1,3}\.\d{3,}\s*,\s*-?\d{1,3}\.\d{3,}/g, () => {
      bump('positions'); return '<position>';
    });

    // 4. Scrub URLs, emails, MAC addresses, and IPv4 addresses (keep localhost 127.0.0.1).
    s = s.replace(/\b([a-z][a-z0-9+.-]*):\/\/(?!127\.0\.0\.1\b|localhost\b)[^\s"'<>]+/gi, (_, scheme) => {
      bump('addresses'); return scheme + '://<host>';
    });
    s = s.replace(/[\w.+-]+@[\w-]+\.[\w.-]+/g, () => {
      bump('addresses'); return '<email>';
    });
    s = s.replace(/\b(?:[0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}\b/g, () => {
      bump('mac'); return '<mac>';
    });
    s = s.replace(/\b(?!127\.0\.0\.1\b)(?:\d{1,3}\.){3}\d{1,3}\b/g, () => {
      bump('ip'); return '<ip>';
    });

    // 5. Preserve Meshtastic node IDs as deterministic aliases (!<node1>) so logs stay traceable.
    s = s.replace(/!([0-9a-fA-F]{8})\b/g, (all, id) => {
      if (id.toLowerCase() === 'ffffffff') return all;
      bump('node_ids');
      return '!<' + alias('node', id, 'node') + '>';
    });

    // 6. Scrub long base64/hex keys (preserve explicit ELF-SHA256 / SHA-256 checksums labeled as firmware).
    s = s.replace(/\b(?:0x)?[0-9a-fA-F]{32,}\b/g, (m, off, full) => {
      const prev = full.slice(Math.max(0, off - 24), off);
      if (/(?:elf|sha(?:-?1|-?256|-?512)?|md5|hash|fw|firmware|digest)[\s:=_-]*$/i.test(prev)) return m;
      bump('keys');
      return '<hex-key>';
    });
    s = s.replace(/(?:^|(?<=[^A-Za-z0-9+/]))(?=[A-Za-z0-9+/]*[0-9])(?=[A-Za-z0-9+/]*[A-Z])(?=[A-Za-z0-9+/]*[a-z])[A-Za-z0-9+/]{24,}={0,2}(?=$|[^A-Za-z0-9+/])/g, (tok) => {
      if ((tok.match(/\//g) || []).length >= 2) return tok;
      if (PUBLIC_CHANNELS.has(tok.toLowerCase())) return tok;
      bump('keys');
      return '<key>';
    });

    return s;
  }

  const text = String(input || '').replace(/\r\n?/g, '\n').split('\n').map(scrubLine).join('\n');
  return { text, stats };
}
