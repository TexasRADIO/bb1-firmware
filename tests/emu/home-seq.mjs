// The hardware has no text buffer at low addresses. WASM permits those writes.
export default function ({ x, frames, press, key, white, shot, check }) {
  frames(400);
  const low = new Uint8Array(x.memory.buffer, 0, 256);
  const initial = low.slice();
  const intact = () => initial.every((value, i) => value === low[i]);
  check(x.emu_top_mode() === 0 && x.emu_nav_landing() === 1, 'starts on drum HOME');
  press('HOME');
  check(x.emu_top_mode() === 1 && x.emu_nav_landing() === 1, 'HOME reaches Dillo');
  press('SEQ');
  frames(30);
  check(x.emu_top_mode() === 1 && !x.emu_nav_landing(), 'SEQ opens Dillo steps');
  check(intact(), 'drawing the step count preserves low memory');
  shot('dillo-steps');
  key(white(4));
  press('PLAY');
  frames(240);
  check(x.emu_running() === 1 && intact(), 'playing Dillo steps preserves low memory');
  press('PLAY');
  press('HOME');
  check(x.emu_running() === 0 && x.emu_nav_landing() === 1 && intact(), 'stops and returns home');
}
