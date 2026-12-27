import { scrubDiagnostics } from './scrub.js?v=190';

const $ = (id) => document.getElementById(id);
const serialSupported = !!(window.isSecureContext && navigator.serial && window.top === window);

let activePort = null;
let activeReader = null;
let stopRequested = false;

function analyzeBoot(raw) {
  const badge = $('healthBadge');
  if (!raw.trim()) {
    badge.hidden = true;
    return;
  }
  badge.hidden = false;
  badge.className = 'pill';
  if (/Guru Meditation|Brownout detector|invalid header|flash read err|rst:0x[0-9a-f]+.*WDT/i.test(raw)) {
    badge.classList.add('bad');
    badge.textContent = 'Crash / boot fault detected';
  } else if (/LR1110.*updating|updateFirmware/i.test(raw)) {
    badge.classList.add('warn');
    badge.textContent = 'LR1110 radio update in progress';
  } else if (/MESH NEXUS|Meshtastic|THINKNODE M9|CROWPANEL P4|L2 PRO|Do TFT init|LR11x0/i.test(raw)) {
    badge.classList.add('ok');
    badge.textContent = 'Firmware boot detected';
  } else if (/rst:0x|boot:0x|ESP-ROM/i.test(raw)) {
    badge.classList.add('warn');
    badge.textContent = 'ROM bootloader output seen';
  } else {
    badge.classList.add('warn');
    badge.textContent = 'Log loaded (review below)';
  }
}

function updateScrub() {
  const raw = $('rawLog').value;
  const { text, stats } = scrubDiagnostics(raw);
  $('cleanLog').value = text;
  const entries = Object.entries(stats);
  $('redactionStats').textContent = entries.length
    ? 'Redacted locally: ' + entries.map(([k, v]) => `${v} ${k.replace('_', ' ')}`).join(' · ')
    : (raw.trim() ? 'No sensitive fields detected.' : 'No redactions yet.');
  const hasText = !!text.trim();
  $('copyClean').disabled = !hasText;
  $('downloadClean').disabled = !hasText;
  analyzeBoot(raw);
}

async function stopCapture() {
  stopRequested = true;
  try { if (activeReader) await activeReader.cancel(); } catch {}
}

async function captureUsb() {
  if (!serialSupported) {
    $('usbStatus').textContent = 'Web Serial requires desktop Chrome or Edge over HTTPS or localhost.';
    return;
  }
  stopRequested = false;
  $('capture').disabled = true;
  $('stop').hidden = false;
  $('usbStatus').textContent = 'Select the USB serial port for your device…';
  let opened = false;
  try {
    activePort = await navigator.serial.requestPort();
    await activePort.open({ baudRate: 115200 });
    opened = true;
    if ($('pulseReset').checked) {
      $('usbStatus').textContent = 'Pulsing reset and listening at 115200 baud (12s)…';
      try {
        await activePort.setSignals({ dataTerminalReady: false, requestToSend: true });
        await new Promise((r) => setTimeout(r, 100));
        await activePort.setSignals({ dataTerminalReady: false, requestToSend: false });
      } catch {}
    } else {
      $('usbStatus').textContent = 'Listening at 115200 baud (12s)… press Reset on the device if silent.';
    }
    const dec = new TextDecoder();
    let buf = '';
    activeReader = activePort.readable.getReader();
    const deadline = Date.now() + 12000;
    while (!stopRequested && Date.now() < deadline && buf.length < 32768) {
      const left = Math.max(50, deadline - Date.now());
      const res = await Promise.race([
        activeReader.read(),
        new Promise((r) => setTimeout(() => r({ timeout: true }), left))
      ]);
      if (!res || res.timeout || res.done) break;
      if (res.value) {
        buf += dec.decode(res.value, { stream: true });
        $('rawLog').value = buf;
        updateScrub();
      }
    }
    $('usbStatus').textContent = buf.trim()
      ? `Captured ${buf.length} bytes at 115200 baud and sanitized locally below.`
      : 'No serial output received in 12s. Try toggling the physical power switch or pressing the physical Reset button, then capture again.';
  } catch (e) {
    $('usbStatus').textContent = e.name === 'NotFoundError' ? 'Port selection cancelled.' : 'USB capture error: ' + e.message;
  } finally {
    try { if (activeReader) { await activeReader.cancel(); activeReader.releaseLock(); } } catch {}
    activeReader = null;
    try { if (opened && activePort) await activePort.close(); } catch {}
    activePort = null;
    $('capture').disabled = false;
    $('stop').hidden = true;
  }
}

$('rawLog').addEventListener('input', updateScrub);
$('capture').addEventListener('click', captureUsb);
$('stop').addEventListener('click', stopCapture);
$('clearAll').addEventListener('click', () => { $('rawLog').value = ''; updateScrub(); });
$('copyClean').addEventListener('click', async () => {
  try {
    await navigator.clipboard.writeText($('cleanLog').value);
    $('copyClean').textContent = 'Copied!';
    setTimeout(() => { $('copyClean').textContent = 'Copy sanitized report'; }, 1800);
  } catch {
    $('cleanLog').select();
  }
});
$('downloadClean').addEventListener('click', () => {
  const blob = new Blob([$('cleanLog').value], { type: 'text/plain;charset=utf-8' });
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = 'mesh-nexus-sanitized-log-' + new Date().toISOString().replace(/\D/g, '').slice(0, 14) + '.txt';
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 2000);
});

if (!serialSupported) {
  $('capture').disabled = true;
  $('usbStatus').textContent = 'Web Serial capture requires desktop Chrome or Edge. You can still paste logs below to scrub them locally.';
}
updateScrub();
