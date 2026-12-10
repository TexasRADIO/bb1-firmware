// Voices under load: every kit, both machines, busy rhythms, fast tempo, ratchets. The engine's own counters say
// how many sampled voices sound at once, and whether any hit had to be left out.
export default async function ({ x, frames, press, turn, key, white, black, hold, str, check }) {
  frames(400);
  const run = (label, n) => { const d0 = x.emu_test_denied(), h0 = x.emu_test_hits(0) + x.emu_test_hits(1); let mx = [0, 0], cap = [0, 0], pk = 0;
    for (let i = 0; i < n; i++) { x.emu_frame(); const m = x.emu_audio_take(); const a = new Float32Array(x.memory.buffer, x.emu_audio_ptr(), m * 2); for (let j = 0; j < m * 2; j++) if (Math.abs(a[j]) * 256 > pk) pk = Math.abs(a[j]) * 256;
      for (const l of [0, 1]) { const v = x.emu_test_voices(l); mx[l] = Math.max(mx[l], v & 255); cap[l] = v >> 8; } }
    const r = { label, hits: x.emu_test_hits(0) + x.emu_test_hits(1) - h0, denied: x.emu_test_denied() - d0, maxA: mx[0], maxB: mx[1], slots: cap[0] + '/' + cap[1], peak: pk.toFixed(3) };
    console.log('     ' + JSON.stringify(r)); return r; };
  // machine B on, with its own kit and rhythm
  press('EDIT'); frames(40); hold('REC', 1); frames(4); press('ARP'); hold('REC', 0); frames(60);
  turn('ALGO', 9); frames(1200); turn('PRESETS', 3); frames(1200); press('EDIT'); frames(40);
  let worst = 0, total = 0, any = 0, clip = 0;
  press('PLAY'); frames(100);
  for (let k = 1; k <= 7; k++) {            // each sampled kit on machine A, a different busy rhythm each time
    turn('PRESETS', 1); frames(1200); turn('ALGO', 2); frames(1200);
    const r = run(str(x.emu_ui_loaded_kit_name(0)) + ' + ' + str(x.emu_ui_loaded_kit_name(1)), 900);
    worst = Math.max(worst, r.maxA, r.maxB); total += r.hits; any += r.denied; if (Number(r.peak) >= 0.999) clip++;
  }
  // the hardest case: fast, ratchets on every hat step, a fill held
  turn('SELECT', 80); frames(60); key(black(11)); frames(30);
  for (let s = 1; s <= 16; s += 2) { x.emu_key(white(s), 1); frames(20); turn('K4', 3); frames(20); x.emu_key(white(s), 0); frames(120); }
  hold('SEQ', 1); const r = run('200 BPM, x4 ratchets on the hats, fill held', 1500); hold('SEQ', 0);
  worst = Math.max(worst, r.maxA, r.maxB); total += r.hits; any += r.denied;
  press('PLAY'); frames(60);
  check(total > 2000, total + ' hits played across the scenes');
  check(any === 0, 'hits the engine had to leave out: ' + any);
  check(worst < 24, 'most sampled voices sounding at once: ' + worst + ' (of 24 per machine)');
  check(clip === 0, 'output never reached full scale');
}
