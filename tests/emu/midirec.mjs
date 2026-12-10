// 2.4: a drum played from MIDI is kept by TAKE at the level nearest to how hard it was played.
export default async function ({ x, frames, press, turn, key, black, str, check, shot, midi }) {
  const hint = () => str(x.emu_ui_hint());
  // the height of each step key on the screen (38 a full key, about 26 soft, about 13 ghost, 0 no hit shown lit)
  const keys = () => { const fb = new Uint16Array(x.memory.buffer, x.emu_fb(), 240 * 240), out = []; for (let k = 0; k < 16; k++) { let n = 0; for (let y = 80; y < 118; y++) if (fb[y * 240 + 8 + 14 * k + 6]) n++; out.push(n); } return out; };
  frames(400); turn('ALGO', 2); frames(900);
  key(black(2)); frames(30);                                   // the snare's row
  const before = keys();
  press('PLAY'); frames(30);
  const at = n => { let guard = 4000; while ((x.emu_test_playhead() & 31) !== n && guard--) frames(1); };
  at(8); midi(0x99, 38, 30);                                    // GM snare on channel 10, quietly, on step 9
  at(9); midi(0x99, 38, 60);                                    // a little harder on step 10
  at(0); frames(40);                                            // the loop comes round
  press('REC'); frames(60); const said = hint(); frames(600);
  press('PLAY'); frames(300); shot('midirec');
  const after = keys();
  console.log('said', said); console.log('before', before.join(' ')); console.log('after ', after.join(' '));
  const fresh = after.map((h, k) => h !== before[k] ? k + 1 + ':' + h : null).filter(Boolean);
  console.log('changed keys', fresh.join(' '));
  check(fresh.length === 2, 'TAKE kept the two MIDI snares');
  check(after[8] > 0 && after[8] < after[9] && after[9] < 33, 'the quiet one is a ghost key, the other a soft key: ' + after[8] + ' ' + after[9]);
}
