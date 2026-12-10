// 2.4: MIDI Song Position. Stopped, sent to a sixteenth and continued, BB1 is where it would be had it played
// there from Start: the clock's count, the drum phrase's step and the hits it plays over the next bar.
export default async function ({ x, frames, midi, turn, check }) {
  frames(400); turn('ALGO', 2); frames(900);                     // a kit with a drum phrase of its own
  const ticks = () => x.emu_test_ticks(), head = () => x.emu_test_playhead(0) & 0xFFFF, hits = () => x.emu_test_hits(0);
  const until = (t) => { let guard = 40000; while (ticks() < t && guard--) frames(1); };
  const spp = (p) => midi(0xF2, p & 127, p >> 7);
  for (const p of [0, 1, 2, 3, 6, 13, 16, 21, 40, 77, 200]) {
    midi(0xFA); until(p + 1); const h0 = hits(); until(p + 9); const refHead = head(); until(p + 17); const refHits = hits() - h0;
    midi(0xFC); frames(10); check(x.emu_running() === 0, 'stopped');
    spp(p); frames(4); check(x.emu_running() === 0, 'Song Position alone does not start it');
    midi(0xFB); frames(2); check(x.emu_running() === 1 && ticks() >= p && ticks() <= p + 2, 'position ' + p + ': Continue plays from it (count ' + ticks() + ')');
    until(p + 1); const h1 = hits(); until(p + 9); const gotHead = head(); until(p + 17); const gotHits = hits() - h1;
    check((refHead & 255) !== 255 && gotHead === refHead, 'position ' + p + ': phrase step ' + (gotHead & 255) + ' (from Start: ' + (refHead & 255) + ')');
    check(Math.abs(gotHits - refHits) <= 1, 'position ' + p + ': ' + gotHits + ' hits in the next bar (from Start: ' + refHits + ')');
    midi(0xFC); frames(10);
  }
  // while it plays, a position is ignored
  midi(0xFA); until(30); spp(100); frames(6); check(ticks() < 40, 'a position sent while playing is ignored (count ' + ticks() + ')');
  // from the other input it is ignored
  midi(0xFC); frames(10); const before = ticks(); x.emu_test_midi(0xF2, 9, 0, 2, x.emu_test_ms()); frames(6);
  midi(0xFB); frames(3); check(ticks() >= before && ticks() <= before + 1, 'a position from the input that is not the clock is ignored');
  midi(0xFC); frames(10);
}
