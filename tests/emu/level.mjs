// 2.4 step level: hold a step, turn K1. The machine says the level, the key's height shows it, and below
// ghost the knob stops. (How loud each level is, is measured on the computer by tests/test_step_level.c.)
export default async function ({ x, frames, turn, key, white, black, str, check, shot }) {
  const hint = () => str(x.emu_ui_hint());
  frames(400);
  turn('ALGO', 2); frames(900);                    // a rhythm
  key(black(2)); frames(30);                       // the snare's row
  key(white(16)); frames(300);                     // a snare on 16
  const level = n => { x.emu_key(white(16), 1); frames(30); turn('K1', n); const h = hint(); frames(30); x.emu_key(white(16), 0); frames(300); return h; };
  // the height of key 16 on the screen: rows of the key that are not background
  const tall = () => { const fb = new Uint16Array(x.memory.buffer, x.emu_fb(), 240 * 240); let n = 0; for (let y = 80; y < 118; y++) if (fb[y * 240 + 8 + 14 * 15 + 6]) n++; return n; };
  const said = [], height = [];
  said.push(level(1)); height.push(tall()); shot('level-accent');
  said.push(level(-1)); height.push(tall()); shot('level-normal');
  said.push(level(-1)); height.push(tall()); shot('level-soft');
  said.push(level(-1)); height.push(tall()); shot('level-ghost');
  check(said.every(h => h.startsWith('LEVEL APPLIED')), 'held step + K1: each turn is applied (' + said[3] + ')');
  check(height[1] > height[2] && height[2] > height[3] && height[3] > 0, 'the key is shorter the softer the step: ' + height.join(' '));
  const before = tall(); level(-1);
  check(tall() === before, 'below ghost the knob stops; the step is still there');
  x.emu_key(white(15), 1); frames(30); turn('K1', -1); const none = hint(); frames(30); x.emu_key(white(15), 0); frames(300);
  check(none === 'NO HIT ON THIS STEP', 'on an empty step: ' + none);
}
