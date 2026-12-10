// Drive the BB1 browser module (the real firmware, compiled to WebAssembly) and save screens.
import fs from 'fs';
import zlib from 'zlib';
const [, , wasmPath, soundPath, outDir, scriptName] = process.argv;
const { instance } = await WebAssembly.instantiate(fs.readFileSync(wasmPath), {});
const x = instance.exports;
const snd = fs.readFileSync(soundPath);
new Uint8Array(x.memory.buffer, x.emu_sound_window(), snd.length).set(snd);
if (x.emu_test_flash) x.emu_test_flash();
x.emu_init();
const B = ["FX","SCL","ENV","LFO","EDIT","GLO","HOME","SAVE","ARP","SEQ","PLAY","REC","OCT-","OCT+"];
const E = ["SELECT","ALGO","PRESETS","K1","K2","K3","K4"];
const frames = n => { for (let i = 0; i < n; i++) { x.emu_frame(); x.emu_audio_take(); } };
const press = (b, hold = 3) => { x.emu_button(B.indexOf(b), 1); frames(hold); x.emu_button(B.indexOf(b), 0); frames(6); };
const turn = (e, n) => { const s = Math.sign(n); for (let i = 0; i < Math.abs(n); i++) { x.emu_turn(E.indexOf(e), s); frames(2); } frames(6); };
const key = (k, hold = 3) => { x.emu_key(k, 1); frames(hold); x.emu_key(k, 0); frames(6); };
const white = n => n - 1, black = n => 15 + n;
function crc32(buf) { let c, crc = ~0; for (let n = 0; n < buf.length; n++) { c = (crc ^ buf[n]) & 255; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; crc = (crc >>> 8) ^ c; } return ~crc >>> 0; }
function chunk(type, data) { const len = Buffer.alloc(4); len.writeUInt32BE(data.length); const td = Buffer.concat([Buffer.from(type), data]); const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td)); return Buffer.concat([len, td, crc]); }
function shot(name, scale = 2) {
  const fb = new Uint16Array(x.memory.buffer, x.emu_fb(), 240 * 240), W = 240 * scale;
  const raw = Buffer.alloc((W * 3 + 1) * W);
  for (let y = 0; y < W; y++) { raw[y * (W * 3 + 1)] = 0; for (let xx = 0; xx < W; xx++) { const c = fb[((y / scale) | 0) * 240 + ((xx / scale) | 0)], o = y * (W * 3 + 1) + 1 + xx * 3; raw[o] = (c >> 11) << 3; raw[o + 1] = ((c >> 5) & 63) << 2; raw[o + 2] = (c & 31) << 3; } }
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(W, 0); ihdr.writeUInt32BE(W, 4); ihdr[8] = 8; ihdr[9] = 2;
  fs.writeFileSync(`${outDir}/${name}.png`, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
  const leds = []; for (let i = 14; i < 41; i++) leds.push(x.emu_led_state(i));
  console.log(name, 'page', x.emu_nav_page(), 'landing', x.emu_nav_landing(), 'top', x.emu_top_mode(), 'row', x.emu_focus_row(), 'run', x.emu_running(), 'white', leds.slice(0, 16).join(''), 'black', leds.slice(16).join(''));
}
const listen = n => { let sum = 0, cnt = 0, peak = 0, h = 0; for (let i = 0; i < n; i++) { x.emu_frame(); const m = x.emu_audio_take(); const a = new Float32Array(x.memory.buffer, x.emu_audio_ptr(), m * 2); for (let j = 0; j < m * 2; j++) { const v = a[j]; sum += v * v; cnt++; if (Math.abs(v) > peak) peak = Math.abs(v); h = (h * 31 + Math.round(v * 32767)) | 0; } } return { rms: Math.sqrt(sum / Math.max(cnt, 1)).toFixed(4), peak: peak.toFixed(3), n: cnt, hash: (h >>> 0).toString(16) }; };
const str = p => { if (!p) return ''; const m = new Uint8Array(x.memory.buffer); let e = p; while (m[e]) e++; return Buffer.from(m.subarray(p, e)).toString('latin1'); };
let fails = 0; const check = (ok, what) => { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) fails++; };
const hold = (b, on) => x.emu_button(B.indexOf(b), on ? 1 : 0);
// External MIDI clock: `beats` beats at `bpm`, each tick stamped at its true time (+/- jitter ms), frames run in between.
let clockT = 0;
const clock = (bpm, beats, jitter = 0, source = 1) => { if (!clockT) clockT = x.emu_test_ms() + 5; const iv = 60000 / bpm / 24; for (let i = 0; i < beats * 24; i++) { const t = clockT + (jitter ? (Math.sin(i * 12.9898) * 43758.5453 % 1) * jitter : 0); while (x.emu_test_ms() < t) frames(1); x.emu_test_midi(0xF8, 0, 0, source, Math.round(t)); clockT += iv; } frames(2); };
const midi = (st, a = 0, b = 0, source = 1) => { x.emu_test_midi(st, a, b, source, x.emu_test_ms()); frames(3); };
const api = { clock, midi, resetClock: () => { clockT = 0; }, x, frames, press, turn, key, white, black, shot, listen, str, check, hold };
const script = await import(scriptName);
await script.default(api);
if (fails) { console.log(fails + ' check(s) failed'); process.exit(1); }
