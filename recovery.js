// Local interrupted-write checkpoint helper (no network, stays in this browser).
const KEY = 'nx.inflight.v1';

export function markWriteStart({ board, name, mode, version, backupName }) {
  try {
    localStorage.setItem(KEY, JSON.stringify({
      board: String(board || ''),
      name: String(name || board || ''),
      mode: String(mode || 'install'),
      version: String(version || ''),
      backupName: String(backupName || ''),
      startedAt: new Date().toISOString()
    }));
  } catch {}
}

export function clearWriteMark() {
  try { localStorage.removeItem(KEY); } catch {}
}

export function pendingWrite() {
  try {
    const raw = localStorage.getItem(KEY);
    if (!raw) return null;
    const obj = JSON.parse(raw);
    if (!obj || !obj.board) return null;
    return obj;
  } catch {
    return null;
  }
}
