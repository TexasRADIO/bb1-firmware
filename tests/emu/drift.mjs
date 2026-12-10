export default async function ({ x, frames, clock, midi, resetClock, check }) {
  frames(400);
  for (const t of [120, 120.5, 97.3, 133.33, 174.8]) {
    resetClock(); midi(0xFA); frames(2); const t0 = x.emu_test_ticks();
    let worst = 0; const beats = 256;
    for (let b = 1; b <= beats; b++) { clock(t, 1); const err = (x.emu_test_ticks() - t0) / 4 - b; if (b > 8 && Math.abs(err) > Math.abs(worst)) worst = err; }
    const end = (x.emu_test_ticks() - t0) / 4 - beats;
    console.log('source ' + t + ' BPM, ' + beats + ' beats: BB1 ends ' + end.toFixed(2) + ' beats from the clock, worst ' + worst.toFixed(2) + ', tempo shown ' + x.emu_test_bpm());
    check(Math.abs(worst) <= 0.25, 'held to the clock at ' + t + ' BPM for ' + beats + ' beats (worst ' + worst.toFixed(2) + ' beat)');
    midi(0xFC); frames(20);
  }
}
