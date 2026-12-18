'use strict';
const $ = id => document.getElementById(id);
const PRESETS = { off: 0, subtle: 0.16, standard: 0.34, darkwatch: 0.56 };
const GLYPHS = Array.from('𓂀𓃣𓆣𓋹𓊹𓇳𓅓𓏏');
const media = matchMedia('(prefers-reduced-motion: reduce)');
const canvas = $('rain');
const ctx = canvas ? canvas.getContext('2d') : null;

let rafId = 0;
let lastFrame = 0;
let lastWidth = 0;
let columns = [];

function load(k, fallback) {
  try {
    return localStorage.getItem(k) || fallback;
  } catch {
    return fallback;
  }
}

function save(k, v) {
  try {
    localStorage.setItem(k, v);
  } catch {}
}

const savedPreset = load('nexus.rain', 'subtle');
$('preset').value = Object.hasOwn(PRESETS, savedPreset) ? savedPreset : 'subtle';
$('gold').checked = load('nexus.gold', 'false') === 'true';

function resize(force) {
  if (!canvas || !ctx) return;
  const w = window.innerWidth;
  const h = window.innerHeight;
  if (!force && w === lastWidth && Math.abs(canvas.height / (window.devicePixelRatio || 1) - h) < 120) {
    return;
  }
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  lastWidth = w;
  canvas.width = Math.max(1, Math.round(w * dpr));
  canvas.height = Math.max(1, Math.round(h * dpr));
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  columns = Array.from({ length: Math.ceil(w / 24) }, () => Math.random() * h);
}

function stop() {
  if (rafId) {
    cancelAnimationFrame(rafId);
    rafId = 0;
  }
  lastFrame = 0;
  if (ctx && canvas) {
    ctx.save();
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    ctx.restore();
  }
}

function step(now) {
  rafId = 0;
  const intensity = PRESETS[$('preset').value] || 0;
  if (!ctx || !intensity || media.matches || document.hidden) {
    stop();
    return;
  }
  if (!lastFrame || now - lastFrame >= 65) {
    lastFrame = now;
    const w = window.innerWidth;
    const h = window.innerHeight;
    ctx.fillStyle = 'rgba(7, 5, 10, 0.22)';
    ctx.fillRect(0, 0, w, h);
    ctx.font = '18px serif';
    const goldOn = $('gold').checked;
    for (let i = 0; i < columns.length; i++) {
      const y = columns[i];
      ctx.fillStyle = goldOn && Math.random() < 0.03
        ? 'rgba(232, 190, 118, 0.58)'
        : 'rgba(245, 52, 78, ' + intensity + ')';
      ctx.fillText(GLYPHS[Math.floor(Math.random() * GLYPHS.length)], i * 24, y);
      columns[i] = y > h && Math.random() < 0.12 ? 0 : y + 8;
    }
  }
  rafId = requestAnimationFrame(step);
}

function start() {
  stop();
  const intensity = PRESETS[$('preset').value] || 0;
  if (!ctx || !intensity || media.matches || document.hidden) return;
  resize(true);
  rafId = requestAnimationFrame(step);
}

$('preset').addEventListener('change', () => {
  save('nexus.rain', $('preset').value);
  start();
});
$('gold').addEventListener('change', () => save('nexus.gold', String($('gold').checked)));
media.addEventListener('change', start);
document.addEventListener('visibilitychange', start);
window.addEventListener('resize', () => resize(false));
start();

function rssiPct(v) {
  return Math.max(0, Math.min(100, ((v + 130) / 100) * 100)) + '%';
}

function snrPct(v) {
  return Math.max(0, Math.min(100, ((v + 20) / 35) * 100)) + '%';
}

function setModeBadge(text, isSim) {
  const badge = $('mode');
  badge.classList.toggle('sim', isSim);
  const dot = document.createElement('span');
  dot.id = 'modeDot';
  dot.className = 'dot';
  badge.replaceChildren(dot, document.createTextNode(text));
}

$('demo').onclick = () => {
  setModeBadge('SIMULATED DATA · NO RF', true);
  $('bandPill').textContent = 'ADAPTIVE CAD';
  $('bandPill').classList.add('live');
  $('cadState').textContent = 'SIMULATED';
  $('cadState').classList.add('live');
  $('state').textContent = 'Demo only — RX monitor active';
  $('mt').textContent = '24';
  $('mc').textContent = '18';
  $('mtRssiVal').textContent = '-64.0 dBm';
  $('mtSnrVal').textContent = '+8.5 dB';
  $('mtRssiBar').style.width = rssiPct(-64);
  $('mtSnrBar').style.width = snrPct(8.5);
  $('mcRssiVal').textContent = '-71.2 dBm';
  $('mcSnrVal').textContent = '+6.2 dB';
  $('mcRssiBar').style.width = rssiPct(-71.2);
  $('mcSnrBar').style.width = snrPct(6.2);
  $('rf').textContent = 'Sample dual-profile RF: MT −64.0 dBm (+8.5 dB) · MC −71.2 dBm (+6.2 dB)';
  $('scheduler').textContent = 'Scheduler: simulated · MC home dwell 180 ms / MT 2-symbol CAD peek';
  $('cadScans').textContent = '639';
  $('cadHits').textContent = '25';
  $('cadHeaders').textContent = '4';
  $('cadErrors').textContent = '0';
};

$('clear').onclick = () => {
  setModeBadge('OFFLINE DEMO · NO RADIO CONTROL', false);
  $('bandPill').textContent = 'STANDBY';
  $('bandPill').classList.remove('live');
  $('cadState').textContent = 'IDLE';
  $('cadState').classList.remove('live');
  $('state').textContent = 'Not connected';
  $('mt').textContent = '—';
  $('mc').textContent = '—';
  $('mtRssiVal').textContent = '—';
  $('mtSnrVal').textContent = '—';
  $('mtRssiBar').style.width = '0%';
  $('mtSnrBar').style.width = '0%';
  $('mcRssiVal').textContent = '—';
  $('mcSnrVal').textContent = '—';
  $('mcRssiBar').style.width = '0%';
  $('mcSnrBar').style.width = '0%';
  $('rf').textContent = 'No live telemetry available.';
  $('scheduler').textContent = 'Scheduler: not connected';
  $('cadScans').textContent = '—';
  $('cadHits').textContent = '—';
  $('cadHeaders').textContent = '—';
  $('cadErrors').textContent = '—';
};
