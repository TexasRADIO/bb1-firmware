// External clock: what BB1 does with MIDI clock, start, stop, tempo changes, jitter and loss.
export default async function ({ x, frames, press, clock, midi, resetClock, check }) {
  frames(400);
  const bpm = () => x.emu_test_bpm();
  check(bpm() === 120, 'internal tempo 120');
  midi(0xFA); frames(10); check(x.emu_running() === 1, 'MIDI Start starts the machine');
  clock(120, 4); check(bpm() === 120, 'clock at 120: stays 120 (' + bpm() + ')');
  clock(98, 12); check(Math.abs(bpm() - 98) <= 1, 'clock moves to 98: follows within beats (' + bpm() + ')');
  clock(140, 12); check(Math.abs(bpm() - 140) <= 1, 'clock to 140 (' + bpm() + ')');
  // stability: once the bar is lined up with the clock the tempo sits on the source, a BPM either way at most
  for (const t of [87, 93, 111, 128, 133, 147, 160, 174, 185]) {
    clock(t, 40); const seen = new Set();
    for (let k = 0; k < 16; k++) { clock(t, 1); seen.add(bpm()); }
    check(seen.size <= 2 && [...seen].every((v) => Math.abs(v - t) <= 1), 'steady ' + t + ' for 16 beats: ' + [...seen].join('/'));
  }
  // the same with +/- 1.5 ms of arrival jitter, as a USB host gives
  for (const t of [93, 120, 133, 174]) {
    clock(t, 40, 1.5); const seen = new Set();
    for (let k = 0; k < 16; k++) { clock(t, 1, 1.5); seen.add(bpm()); }
    check(seen.size <= 3 && [...seen].every((v) => Math.abs(v - t) <= 1), 'jittered ' + t + ' for 16 beats: ' + [...seen].join('/'));
  }
  // a non-integer source tempo: settle on a neighbour, do not alternate every beat
  { clock(120.5, 40); const seq = []; for (let k = 0; k < 24; k++) { clock(120.5, 1); seq.push(bpm()); }
    let flips = 0; for (let k = 1; k < seq.length; k++) flips += seq[k] !== seq[k - 1];
    check(seq.every((v) => v >= 119 && v <= 122), '120.5 source: ' + flips + ' tempo changes in 24 beats (' + [...new Set(seq)].join('/') + ')'); }
  // loss and recovery
  clock(120, 4); const before = bpm(); frames(300); check(x.emu_running() === 1 && bpm() === before, 'clock lost for 5 s: keeps playing at ' + bpm());
  resetClock(); clock(100, 4); check(bpm() === 100, 'clock returns at 100: follows (' + bpm() + ')');
  midi(0xFC); frames(10); check(x.emu_running() === 0, 'MIDI Stop stops');
  midi(0xFB); frames(10); check(x.emu_running() === 1, 'MIDI Continue resumes');
  midi(0xFC); frames(10);
  // a long session: an hour of clock at 128
  resetClock(); midi(0xFA); const h0 = x.emu_test_hits(0); clock(128, 128 * 10); check(bpm() === 128 && x.emu_running() === 1, 'ten minutes of clock at 128: still 128 and running');
  check(x.emu_test_hits(0) > h0, 'drums played throughout (' + (x.emu_test_hits(0) - h0) + ' hits)');
  midi(0xFC);
}
