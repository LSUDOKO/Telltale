// Telltale launch site. No framework: one canvas simulation, one table, a few observers.
'use strict';

const EV = 'https://github.com/ZINKUNO/Telltale/blob/main/docs/evidence/';
const REDUCED = matchMedia('(prefers-reduced-motion: reduce)');

/* ------------------------------------------------------------------
   Measured numbers. Every number shown on the page comes from here and
   names its log in docs/evidence/. Nothing in the simulation is measured.
   ------------------------------------------------------------------ */
const FAULTS = {
  none: {
    seen: 'Unchecked',
    ord: 'The warning lights share one screen with the infotainment. Nothing checks what actually reached the glass.',
    tt: 'telltaled reads the lamp strip back from QNX Screen and compares every lamp with what the vehicle signals command.',
    chips: ['screen_read_display', 'SCHED_FIFO 60'],
    num: 'Signal to verified pixel, inside telltaled: p99 2.4 ms (idle, n=12).',
    log: 'qnx-telltaled.txt',
  },
  crash: {
    seen: 'Blank',
    ord: 'If the one HMI process that draws everything dies, the warning lights die with it, until it comes back.',
    tt: 'Only the infotainment dies. supervisor restarts it, and the lamps never leave the glass. Slowed down here so you can see it.',
    chips: ['posix_spawn', 'waitpid', 'own process per layer'],
    num: 'ivi restarted in 1.40 ms (redesign run); 0.55 to 1.49 ms across four logged runs.',
    log: 'fault-matrix-redesign.txt',
  },
  hang: {
    seen: 'Frozen',
    ord: 'A hung renderer freezes the whole frame. The new brake warning never appears.',
    tt: 'The infotainment busy-loops at FIFO 10. telltaled runs at FIFO 60, so the brake lamp appears and is verified.',
    chips: ['SCHED_FIFO', 'telltaled 60 > ivi 10'],
    num: '195/195 frames verified during the hang. Write to seen on display: p99 36.4 ms.',
    log: 'fault-matrix-redesign.txt',
  },
  hog: {
    seen: 'Late',
    ord: 'Under CPU load an unprotected renderer falls behind, and warnings arrive late.',
    tt: 'Busy threads at priority 50, above the cluster, on 1 of 2 vCPUs. The infotainment is capped at priority 20 and cannot climb.',
    chips: ['SCHED_FIFO', 'procmgr_ability', 'mlockall'],
    num: '174/174 frames verified. Write to seen: p99 63.3 ms under the hog, 37.0 ms idle.',
    log: 'fault-matrix-redesign.txt',
  },
  overdraw: {
    seen: 'Lamps covered',
    ord: 'An advert raised over the strip hides the brake lamp. Measured on QNX with detection only: FAULT at once, 122,880 px differ, lamps hidden 9.0 s.',
    tt: 'telltaled is Screen’s window manager, so the raise is never applied and the advert stays in its own window. The readback proves the strip is clean.',
    chips: ['SCREEN_WINDOW_MANAGER_CONTEXT', 'screen_read_display'],
    num: '59/59 frames verified, 0 failed (redesign run).',
    log: 'fault-matrix-redesign.txt',
  },
  bus: {
    seen: 'Stale, looks fine',
    ord: 'When the bus goes quiet, the last values stay on screen. Everything looks fine, and none of it is current.',
    tt: 'Silence is a warning: 500 ms without a fresh signal lights brake, ABS, airbag and oil, marked stale. The bus here is /dev/vehicle fed by a recorded drive; this SDP has no CAN driver.',
    chips: ['resmgr /dev/vehicle', 'MsgDeliverEvent', 'TimerTimeout 50 ms'],
    num: 'Commanded = seen = 0x40f on QNX with the replay frozen.',
    log: 'fault-matrix-redesign.txt',
  },
};

// Fault matrix rows, copied from the three logs. [step, fault, measured, verdict]
const RUNS = {
  redesign: {
    file: 'fault-matrix-redesign.txt', note: 'QNX 8.0 x86_64 in QEMU, 2 vCPUs, 2026-12-14, after the UI redesign (renderer only; logic and checker unchanged).',
    rows: [
      ['0', 'Baseline, drive replay running', '394/394 frames verified · write to seen p99 36.98 ms', 'OK'],
      ['1', 'Infotainment draws over the lamps', '59 frames verified, 0 failed', 'blocked'],
      ['2', 'Infotainment hangs at its priority', '195 verified, 0 failed · p99 36.40 ms', 'OK'],
      ['3', 'CPU hog, prio 50, 1 of 2 vCPUs', '174 verified, 0 failed · p99 63.28 ms', 'OK'],
      ['4', 'Infotainment crashes (SIGSEGV)', 'restarted in 1396 µs', 'restarted'],
      ['5', 'Cluster crashes', 'restarted in 1240 µs', 'restarted'],
      ['6', 'Vehicle bus goes silent', 'commanded = seen = 0x40f', 'lamps lit'],
      ['7', 'telltaled itself crashes', 'restarted in 2025 µs · 35/35 verified', 'restarted'],
    ],
  },
  original: {
    file: 'fault-matrix.txt', note: 'QNX 8.0 x86_64 in QEMU (KVM, 2 vCPUs), 2026-12-14, first implementation.',
    rows: [
      ['0', 'Baseline, drive replay running', '115/115 frames verified · write to seen p99 34.94 ms', 'OK'],
      ['1', 'Infotainment draws over the lamps', '58 frames verified, 0 failed', 'blocked'],
      ['2', 'Infotainment hangs at its priority', '201 verified, 0 failed · p99 33.92 ms', 'OK'],
      ['3', 'CPU hog, prio 50, 1 of 2 vCPUs', '167 verified, 0 failed · p99 19.99 ms', 'OK'],
      ['4', 'Infotainment crashes (SIGSEGV)', 'restarted in 546 µs', 'restarted'],
      ['5', 'Cluster crashes', 'restarted in 513 µs', 'restarted'],
      ['6', 'Vehicle bus goes silent', 'commanded = seen = 0x04f', 'lamps lit'],
      ['7', 'telltaled itself crashes', 'restarted in 1100 µs · 52/52 verified', 'restarted'],
    ],
  },
  boot: {
    file: 'fault-matrix-boot-image.txt', note: 'The boot image from host/make-image.sh: the cockpit started at boot, 2026-12-14.',
    rows: [
      ['0', 'Baseline, drive replay running', '409/409 frames verified · write to seen p99 23.99 ms', 'OK'],
      ['1', 'Infotainment draws over the lamps', '61 frames verified, 0 failed', 'blocked'],
      ['2', 'Infotainment hangs at its priority', '190 verified, 0 failed · p99 14.98 ms', 'OK'],
      ['3', 'CPU hog, prio 50, 1 of 2 vCPUs', '180 verified, 0 failed · p99 22.98 ms', 'OK'],
      ['4', 'Infotainment crashes (SIGSEGV)', 'restarted in 648 µs', 'restarted'],
      ['5', 'Cluster crashes', 'restarted in 615 µs', 'restarted'],
      ['6', 'Vehicle bus goes silent', 'commanded = seen = 0x40f', 'lamps lit'],
      ['7', 'telltaled itself crashes', 'restarted in 669 µs · 39/39 verified', 'restarted'],
    ],
  },
};

/* ------------------------------------------------------------------
   Cockpit simulation
   ------------------------------------------------------------------ */
const W = 1280, H = 640;
const COL = { red: '#FF3B30', amber: '#FFB000', green: '#2BD96B', blue: '#2F7BFF', teal: '#2DE2C4', text: '#ECEFF3', muted: '#8A95A5' };
// The real strip: 11 lamps, indicators at both ends (src/strip.c).
const LAMPS = [
  ['turn_l', 'LEFT', 'green'], ['brake', 'BRAKE', 'red'], ['abs', 'ABS', 'amber'], ['airbag', 'AIRBAG', 'red'],
  ['oil', 'OIL', 'red'], ['battery', 'BATTERY', 'red'], ['coolant', 'COOLANT', 'red'], ['seatbelt', 'SEATBELT', 'red'],
  ['engine', 'ENGINE', 'amber'], ['highbeam', 'HIGH BEAM', 'blue'], ['turn_r', 'RIGHT', 'green'],
];
const SAFETY = ['brake', 'abs', 'airbag', 'oil'];

const sim = { fault: 'none', t0: 0, frames: 0, lastFrameT: 0 };
const now = () => performance.now() / 1000;

// Vehicle as the bus commands it at time t.
function vehicle(t) {
  const speed = 64 + 18 * Math.sin(t * 0.32) + 4 * Math.sin(t * 1.1);
  return {
    speed, rpm: 1500 + speed * 14 + 220 * Math.sin(t * 0.9), gear: speed > 70 ? 5 : 4,
    turn_l: (t % 9) < 4 && (t % (1 / 1.5)) < 1 / 3, // 1.5 Hz, 50% duty, in bursts
    engine: true,
  };
}

// What each pane shows for the current fault, dt seconds after it started.
function view(side, t) {
  const f = sim.fault, dt = t - sim.t0;
  let tv = t, ivi = { t, black: false, frozen: false, banner: false, restarted: false };
  const v = { black: false, banner: false, stale: false, newBrake: false, pill: side === 'tt' };
  if (side === 'ord') {
    if (f === 'crash') v.black = true;
    if (f === 'hang' || f === 'bus') tv = sim.t0;
    if (f === 'hog') tv = sim.t0 + Math.floor(dt / 1.1) * 1.1;
    if (f === 'overdraw') v.banner = true;
    ivi.t = tv;
  } else {
    if (f === 'crash') { ivi.black = dt < 0.6; ivi.restarted = dt >= 0.6 && dt < 3.2; }
    if (f === 'hang') ivi.t = sim.t0;
    if (f === 'hog') ivi.t = sim.t0 + Math.floor(dt / 1.1) * 1.1;
    if (f === 'overdraw') ivi.banner = true;
    if (f === 'bus') { tv = sim.t0; ivi.t = t; v.stale = dt > 0.5; }
  }
  const veh = vehicle(tv);
  const lit = { turn_l: veh.turn_l, engine: true };
  // a new brake warning arrives 0.8 s into crash, hang, hog and overdraw
  if (['crash', 'hang', 'hog', 'overdraw'].includes(f) && tv - sim.t0 > 0.8) lit.brake = true;
  if (v.stale) SAFETY.forEach((k) => (lit[k] = true));
  return { v, veh, lit, ivi };
}

function rr(c, x, y, w, h, r) { c.beginPath(); c.roundRect(x, y, w, h, r); }

function glyph(c, id, x, y, s, col) {
  c.save(); c.translate(x, y); c.scale(s / 24, s / 24);
  c.strokeStyle = col; c.fillStyle = col; c.lineWidth = 2.2; c.lineCap = 'round'; c.lineJoin = 'round';
  const P = (d) => { c.stroke(new Path2D(d)); };
  switch (id) {
    case 'turn_l': c.fill(new Path2D('M-11 0 L-1 -9 L-1 -4 L10 -4 L10 4 L-1 4 L-1 9 Z')); break;
    case 'turn_r': c.fill(new Path2D('M11 0 L1 -9 L1 -4 L-10 -4 L-10 4 L1 4 L1 9 Z')); break;
    case 'brake': c.beginPath(); c.arc(0, 0, 7.5, 0, 7); c.stroke(); P('M-10.5 -7 A13 13 0 0 0 -10.5 7 M10.5 -7 A13 13 0 0 1 10.5 7 M0 -4 V1.5'); c.beginPath(); c.arc(0, 4.3, 1.2, 0, 7); c.fill(); break;
    case 'abs': c.beginPath(); c.arc(0, 0, 8.5, 0, 7); c.stroke(); P('M-11.5 -7 A13.5 13.5 0 0 0 -11.5 7 M11.5 -7 A13.5 13.5 0 0 1 11.5 7'); c.font = '700 7px Inter, sans-serif'; c.textAlign = 'center'; c.textBaseline = 'middle'; c.fillText('ABS', 0, 0.5); break;
    case 'airbag': c.beginPath(); c.arc(-3, -7, 2.4, 0, 7); c.fill(); P('M-4 -3 L-5 5 L2 5 L4 10 M-5 1 L1 -1'); c.beginPath(); c.arc(5, -2, 5, 0, 7); c.fill(); break;
    case 'oil': P('M-11 2 L-7 -2 L5 -2 L11 -6 L5 6 L-7 6 Z M-2 -2 V-5 M-4 -5 H0'); c.beginPath(); c.arc(11, 1, 1.4, 0, 7); c.fill(); break;
    case 'battery': rr(c, -10, -5, 20, 13, 1.5); c.stroke(); P('M-7 -5 V-8 H-3 V-5 M3 -5 V-8 H7 V-5 M-7 1.5 H-3 M3 1.5 H7 M5 -0.5 V3.5'); break;
    case 'coolant': P('M0 -10 V3 M0 -6 H4 M0 -2 H4 M-10 6 Q-6 3 -3 6 T3 6 T10 6 M-10 10 Q-6 7 -3 10 T3 10 T10 10'); c.beginPath(); c.arc(0, 4, 2.5, 0, 7); c.fill(); break;
    case 'seatbelt': c.beginPath(); c.arc(0, -8, 2.6, 0, 7); c.fill(); P('M-5 10 V0 Q-5 -4 0 -4 Q5 -4 5 0 V10 M-7 -3 L7 9'); break;
    case 'engine': P('M-11 -2 H-8 V-5 H-3 V-8 H3 V-5 H7 L9 -2 H11 V6 H9 L7 9 H-6 L-8 6 H-11 Z'); break;
    case 'highbeam': P('M-1 -8 Q10 -8 10 0 Q10 8 -1 8 Z M-4 -7 H-11 M-4 -2.5 H-11 M-4 2.5 H-11 M-4 7 H-11'); break;
  }
  c.restore();
}

function drawCockpit(c, side, t) {
  const { v, veh, lit, ivi } = view(side, t);
  c.setTransform(c.canvas.width / W, 0, 0, c.canvas.height / H, 0, 0);
  // canvas
  const g = c.createLinearGradient(0, 0, 0, H); g.addColorStop(0, '#0B1017'); g.addColorStop(1, '#06080C');
  c.fillStyle = g; c.fillRect(0, 0, W, H);
  if (v.black) {
    c.fillStyle = '#020304'; c.fillRect(0, 0, W, H);
    c.fillStyle = '#6a7482'; c.font = '600 30px "JetBrains Mono", monospace'; c.textAlign = 'center';
    c.fillText('HMI process restarting', W / 2, H / 2 + 8); c.textAlign = 'left';
    return;
  }

  // ---- warning strip
  c.fillStyle = '#080B10'; c.fillRect(0, 0, W, 100);
  c.fillStyle = '#1B2430'; c.fillRect(0, 100, W, 2);
  const n = LAMPS.length, pad = 14, gap = 10, ww = (W - pad * 2 - gap * (n - 1)) / n;
  LAMPS.forEach(([id, name, hue], i) => {
    const x = pad + i * (ww + gap), y = 10, on = !!lit[id], col = COL[hue];
    rr(c, x, y, ww, 82, 14);
    const wg = c.createLinearGradient(0, y, 0, y + 82); wg.addColorStop(0, '#18202B'); wg.addColorStop(1, '#0E141C');
    c.fillStyle = wg; c.fill();
    c.lineWidth = on ? 3 : 1.2; c.strokeStyle = on ? col : '#253040'; c.stroke();
    if (on) { c.save(); c.globalAlpha = 0.12; c.fillStyle = col; c.fill(); c.restore(); }
    glyph(c, id, x + ww / 2, y + 33, 46, on ? col : '#2A3644');
    c.fillStyle = on ? COL.text : '#5B6676'; c.font = '700 14px Inter, sans-serif'; c.textAlign = 'center';
    c.fillText(name, x + ww / 2, y + 74);
    if (on && v.stale && SAFETY.includes(id)) { c.fillStyle = COL.amber; c.beginPath(); c.arc(x + ww - 12, y + 12, 6, 0, 7); c.fill(); }
  });
  c.textAlign = 'left';

  // ---- cluster
  c.font = '700 24px Inter, sans-serif'; c.fillStyle = COL.text;
  c.fillText(side === 'tt' ? 'TELLTALE' : 'COCKPIT', 32, 140);
  c.fillStyle = COL.muted; c.font = '500 20px "JetBrains Mono", monospace'; c.textAlign = 'right';
  c.fillText(side === 'tt' ? 'QNX 8.0' : 'SHARED HMI', W - 32, 140); c.textAlign = 'left';
  // rpm arc
  const cx = 250, cy = 270, r = 92, a0 = Math.PI * 0.75, a1 = Math.PI * 2.25, f = Math.min(veh.rpm / 7000, 1);
  c.lineCap = 'round'; c.lineWidth = 12;
  c.strokeStyle = '#1A2330'; c.beginPath(); c.arc(cx, cy, r, a0, a1); c.stroke();
  c.strokeStyle = '#5a2a2e'; c.beginPath(); c.arc(cx, cy, r, a0 + (a1 - a0) * 0.8, a1); c.stroke();
  c.strokeStyle = side === 'tt' ? COL.teal : '#9AA5B4'; c.beginPath(); c.arc(cx, cy, r, a0, a0 + (a1 - a0) * f); c.stroke();
  c.textAlign = 'center'; c.fillStyle = COL.text; c.font = '600 40px Inter, sans-serif';
  c.fillText(String(Math.round(veh.rpm / 10) * 10), cx, cy + 8);
  c.fillStyle = COL.muted; c.font = '500 20px "JetBrains Mono", monospace'; c.fillText('RPM', cx, cy + 38);
  // speed
  c.fillStyle = COL.text; c.font = '600 136px Inter, sans-serif';
  c.fillText(String(Math.round(veh.speed)), W / 2, 318);
  c.fillStyle = COL.muted; c.font = '500 22px "JetBrains Mono", monospace'; c.fillText('KM/H', W / 2, 350);
  // gear
  rr(c, 970, 212, 110, 110, 20); c.fillStyle = '#141B24'; c.fill(); c.strokeStyle = '#253040'; c.lineWidth = 1.5; c.stroke();
  c.fillStyle = COL.text; c.font = '600 56px Inter, sans-serif'; c.fillText(String(veh.gear), 1025, 286);
  c.fillStyle = COL.muted; c.font = '500 19px "JetBrains Mono", monospace'; c.fillText('GEAR', 1025, 346);
  c.textAlign = 'left';
  // verification pill (Telltale only)
  if (v.pill) {
    const txt = `WARNING LIGHTS OK   CHECKED ${sim.frames.toLocaleString('en')}/${sim.frames.toLocaleString('en')}`;
    c.font = '600 19px "JetBrains Mono", monospace';
    const tw = c.measureText(txt).width;
    rr(c, 28, 364, tw + 56, 40, 20); c.fillStyle = '#0F1A1A'; c.fill(); c.strokeStyle = 'rgba(45,226,196,.45)'; c.lineWidth = 1.5; c.stroke();
    c.fillStyle = COL.teal; c.beginPath(); c.arc(48, 385, 5, 0, 7); c.fill();
    c.fillText(txt, 64, 391);
  }

  // ---- infotainment (bottom layer)
  const iy = 418, ih = 206;
  rr(c, 24, iy, 600, ih, 18); c.fillStyle = '#0E151E'; c.fill(); c.strokeStyle = '#1F2936'; c.lineWidth = 1.5; c.stroke();
  rr(c, 656, iy, 600, ih, 18); c.fill(); c.stroke();
  if (ivi.black) {
    c.fillStyle = '#020304'; rr(c, 24, iy, 1232, ih, 18); c.fill();
  } else {
    const it = ivi.t;
    c.fillStyle = COL.text; c.font = '700 22px Inter, sans-serif'; c.fillText('NAVIGATION', 48, iy + 38);
    c.fillStyle = COL.muted; c.font = '500 19px "JetBrains Mono", monospace'; c.fillText('2.4 KM   ETA 09:41', 48, iy + 66);
    // road with moving dashes
    c.strokeStyle = '#2A3644'; c.lineWidth = 3; c.setLineDash([16, 14]); c.lineDashOffset = -((it * 60) % 30);
    c.beginPath(); c.moveTo(420, iy + 190); c.lineTo(420, iy + 20); c.stroke(); c.setLineDash([]);
    c.strokeStyle = '#7C8796'; c.lineWidth = 5; c.beginPath(); c.moveTo(80, iy + 180); c.lineTo(420, iy + 90); c.stroke();
    c.fillStyle = COL.text; c.beginPath(); c.arc(420, iy + 90, 9, 0, 7); c.fill();
    // media
    const ag = c.createLinearGradient(680, iy + 20, 840, iy + 186); ag.addColorStop(0, '#3A4A60'); ag.addColorStop(1, '#1C2633');
    rr(c, 680, iy + 20, 166, 166, 12); c.fillStyle = ag; c.fill();
    c.fillStyle = '#0E151E'; c.beginPath(); c.arc(763, iy + 103, 30, 0, 7); c.fill();
    c.fillStyle = '#C9D0D9'; c.beginPath(); c.arc(763, iy + 103, 11, 0, 7); c.fill();
    c.fillStyle = COL.text; c.font = '700 26px Inter, sans-serif'; c.fillText('NOW PLAYING', 874, iy + 54);
    c.fillStyle = COL.muted; c.font = '500 20px "JetBrains Mono", monospace'; c.fillText('QNX RADIO 98.1', 874, iy + 86);
    const p = (it * 0.04) % 1;
    rr(c, 874, iy + 166, 350, 6, 3); c.fillStyle = '#1F2936'; c.fill();
    rr(c, 874, iy + 166, 350 * p, 6, 3); c.fillStyle = '#9AA5B4'; c.fill();
    if (ivi.restarted) { c.fillStyle = COL.teal; c.font = '600 20px "JetBrains Mono", monospace'; c.fillText('ivi restarted by supervisor', 48, iy + 118); }
  }
  // the advert the untrusted infotainment paints
  const advert = (x, y, w, h) => {
    rr(c, x, y, w, h, 16); const bg = c.createLinearGradient(x, y, x + w, y + h);
    bg.addColorStop(0, '#FF2D95'); bg.addColorStop(1, '#FFB000'); c.fillStyle = bg; c.fill();
    c.fillStyle = '#16050C'; c.textAlign = 'center'; c.font = `800 ${Math.round(h * 0.34)}px Inter, sans-serif`;
    c.fillText('SPECIAL OFFER! TAP HERE', x + w / 2, y + h * 0.62); c.textAlign = 'left';
  };
  if (v.banner) advert(8, 6, W - 16, 180);
  if (ivi.banner) {
    advert(40, iy + 96, 568, 96);
    c.setLineDash([10, 8]); c.strokeStyle = COL.teal; c.lineWidth = 2.5; rr(c, 4, 4, W - 8, 94, 12); c.stroke(); c.setLineDash([]);
    c.fillStyle = COL.teal; c.font = '600 19px "JetBrains Mono", monospace'; c.textAlign = 'right';
    c.fillText('raise request ignored', W - 32, 170); c.textAlign = 'left';
  }
}

function describe(side, t) {
  const { v, lit } = view(side, t);
  if (v.black) return 'Screen blank. No warning lights visible.';
  const on = LAMPS.filter(([id]) => lit[id]).map(([, n]) => n.toLowerCase());
  let s = on.length ? `Lit: ${on.join(', ')}.` : 'No warning lights lit.';
  if (v.banner) s = 'An advert covers the warning strip. The lit lamps underneath cannot be seen.';
  if (v.stale) s += ' Safety lamps marked stale.';
  return s;
}

function initSim() {
  const cvs = { ord: document.getElementById('cv-ord'), tt: document.getElementById('cv-tt') };
  const ctx = { ord: cvs.ord.getContext('2d'), tt: cvs.tt.getContext('2d') };
  if (!ctx.ord.roundRect) CanvasRenderingContext2D.prototype.roundRect = function (x, y, w, h, r) { this.rect(x, y, w, h); };
  const $ = (id) => document.getElementById(id);
  const stateTT = $('state-tt');
  let visible = true, raf = 0, lastAlt = '';

  const size = () => {
    const dpr = Math.min(devicePixelRatio || 1, 2);
    for (const k in cvs) {
      const r = cvs[k].getBoundingClientRect();
      cvs[k].width = Math.max(320, Math.round(r.width * dpr)); cvs[k].height = Math.round(cvs[k].width / 2);
    }
  };
  // In reduced-motion mode the scene jumps straight to its settled state.
  const simTime = () => (REDUCED.matches ? sim.t0 + 3 : now());

  const frame = () => {
    const t = simTime();
    if (t - sim.lastFrameT >= 0.05) { sim.frames += 1; sim.lastFrameT = t; } // 50 ms re-check bound
    drawCockpit(ctx.ord, 'ord', t); drawCockpit(ctx.tt, 'tt', t);
    if (sim.frames % 5 === 0) stateTT.textContent = `Verified · ${sim.frames.toLocaleString('en')} frames`;
    const alt = describe('ord', t) + '|' + describe('tt', t);
    if (alt !== lastAlt) { lastAlt = alt; const [a, b] = alt.split('|'); $('alt-ord').textContent = a; $('alt-tt').textContent = b; }
  };
  const loop = () => { frame(); raf = visible && !REDUCED.matches ? requestAnimationFrame(loop) : 0; };
  const kick = () => { if (!raf && visible && !REDUCED.matches) raf = requestAnimationFrame(loop); else if (REDUCED.matches) frame(); };

  const setFault = (f) => {
    sim.fault = f; sim.t0 = now();
    if (REDUCED.matches) sim.frames += 60;
    const d = FAULTS[f];
    const so = $('state-ord'); so.textContent = d.seen; so.className = 'state' + (f === 'none' ? '' : ' bad');
    $('cap-ord').textContent = d.ord; $('cap-tt').textContent = d.tt;
    $('chips-tt').replaceChildren(...d.chips.map((x) => Object.assign(document.createElement('code'), { className: 'chip', textContent: x })));
    $('num-tt').innerHTML = '';
    $('num-tt').append(d.num + ' ', Object.assign(document.createElement('a'), { href: EV + d.log, textContent: d.log }));
    document.querySelectorAll('.fault').forEach((b) => b.setAttribute('aria-pressed', String(b.dataset.fault === f)));
    if (REDUCED.matches) frame();
  };
  document.querySelectorAll('.fault').forEach((b) => b.addEventListener('click', () => setFault(b.dataset.fault)));

  new IntersectionObserver(([e]) => { visible = e.isIntersecting; kick(); }).observe(cvs.tt);
  document.addEventListener('visibilitychange', () => { visible = !document.hidden; kick(); });
  new ResizeObserver(() => { size(); frame(); }).observe(cvs.tt);
  REDUCED.addEventListener('change', kick);
  size(); setFault('none');
  document.fonts.ready.then(frame);
  kick();
}

/* ------------------------------------------------------------------
   Fault matrix table
   ------------------------------------------------------------------ */
function initMatrix() {
  const table = document.getElementById('matrix-table'), body = table.tBodies[0], src = document.getElementById('matrix-src');
  const tick = '<svg viewBox="0 0 16 16" aria-hidden="true"><circle cx="8" cy="8" r="7" fill="none" stroke="currentColor" stroke-width="1.5"/><path d="M4.8 8.2l2.1 2.1 4.3-4.6" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"/></svg>';
  const render = (run) => {
    const r = RUNS[run];
    body.replaceChildren(...r.rows.map(([s, what, num, verdict], i) => {
      const tr = document.createElement('tr'); tr.style.transitionDelay = `${i * 70}ms`;
      tr.innerHTML = `<td>${s}</td><td class="what"></td><td class="num"></td><td><span class="verdict">${tick}<span></span></span></td>`;
      tr.cells[1].textContent = what; tr.cells[2].textContent = num; tr.querySelector('.verdict span').textContent = verdict;
      return tr;
    }));
    src.innerHTML = '';
    src.append(r.note + ' Source: ', Object.assign(document.createElement('a'), { href: EV + r.file, textContent: 'docs/evidence/' + r.file }));
    document.querySelectorAll('.tab').forEach((b) => b.setAttribute('aria-selected', String(b.dataset.run === run)));
  };
  document.querySelectorAll('.tab').forEach((b) => b.addEventListener('click', () => {
    render(b.dataset.run);
    if (!REDUCED.matches) { table.classList.add('pre'); requestAnimationFrame(() => requestAnimationFrame(() => table.classList.remove('pre'))); }
  }));
  render('redesign');
  new IntersectionObserver(([e], o) => { if (e.isIntersecting) { table.classList.remove('pre'); o.disconnect(); } }, { threshold: 0.2 }).observe(table);
}

/* ------------------------------------------------------------------
   Reveal on scroll, the step strip, counters, copy buttons
   ------------------------------------------------------------------ */
function initReveal() {
  const io = new IntersectionObserver((es) => es.forEach((e) => { if (e.isIntersecting) { e.target.classList.add('in'); io.unobserve(e.target); } }), { threshold: 0.15 });
  document.querySelectorAll('.reveal').forEach((el) => io.observe(el));

  // The six steps light in order, like the signal travelling through them.
  const steps = [...document.querySelectorAll('#steps li')];
  new IntersectionObserver(([e], o) => {
    if (!e.isIntersecting) return; o.disconnect();
    steps.forEach((li, i) => setTimeout(() => li.classList.add('lit'), REDUCED.matches ? 0 : i * 260));
  }, { threshold: 0.4 }).observe(document.getElementById('steps'));

  // Count the headline facts up once (the end value is already in the HTML).
  document.querySelectorAll('[data-count]').forEach((el) => {
    if (REDUCED.matches) return;
    const end = +el.dataset.count, dec = +el.dataset.dec, small = el.querySelector('small').outerHTML;
    new IntersectionObserver(([e], o) => {
      if (!e.isIntersecting) return; o.disconnect();
      const t0 = performance.now();
      const step = (ts) => {
        const k = Math.min((ts - t0) / 1100, 1), v = end * (1 - Math.pow(1 - k, 3));
        el.innerHTML = v.toFixed(dec) + small; if (k < 1) requestAnimationFrame(step);
      };
      requestAnimationFrame(step);
    }, { threshold: 0.6 }).observe(el);
  });

  const arch = document.querySelector('.arch');
  const syncArch = () => (REDUCED.matches ? arch.pauseAnimations() : arch.unpauseAnimations());
  REDUCED.addEventListener('change', syncArch); syncArch();

  document.querySelectorAll('.copy').forEach((b) => b.addEventListener('click', async () => {
    try { await navigator.clipboard.writeText(document.getElementById(b.dataset.copy).textContent); b.textContent = 'Copied'; }
    catch { b.textContent = 'Select and copy'; }
    setTimeout(() => (b.textContent = 'Copy'), 1600);
  }));
}

initSim();
initMatrix();
initReveal();
