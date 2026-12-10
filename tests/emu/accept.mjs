// BB1 2.4 rc.2: what the candidate promises, checked on the real firmware in the emulator.
export default async function ({ x, frames, press, turn, key, white, black, shot, listen, str, check, hold }) {
  const kit = () => str(x.emu_ui_loaded_kit_name(0)), hint = () => str(x.emu_ui_hint());
  const home = () => x.emu_nav_page() === 1 && x.emu_nav_landing() === 1 && x.emu_top_mode() === 0;
  frames(400);
  check(home(), 'boots on the drum machine, step row');
  check(kit().startsWith('808'), 'boot kit is the 808 (' + kit() + ')');

  // 1. a beat made from nothing survives a kit change
  key(white(3)); frames(40); key(white(7)); frames(40);
  const edits0 = x.emu_led_state(14 + 2) & 1 && x.emu_led_state(14 + 6) & 1;
  check(edits0, 'steps 3 and 7 placed on the bass drum');
  turn('PRESETS', 1); frames(900);
  check(home(), 'PRESETS at rest returns to the step row, no list to answer');
  check(kit().startsWith('LinnDrum'), 'kit is LinnDrum (' + kit() + ')');
  check((x.emu_led_state(14 + 2) & 1) && (x.emu_led_state(14 + 6) & 1), 'the made beat is still there under the new kit');
  turn('PRESETS', -1); frames(900);
  check(kit().startsWith('808') && (x.emu_led_state(14 + 2) & 1), 'back to the 808, beat intact');

  // 2. a rhythm loads from ALGO alone; EDIT in the list also loads and goes home
  turn('ALGO', 2); frames(900);
  check(home(), 'ALGO at rest loads the rhythm and returns to the step row');
  const len = x.emu_phrase_meta(0) >> 8 & 255;
  check(len === 32, 'New Romantic is in the machine (32 steps: ' + len + ')');
  turn('ALGO', 1); frames(4); press('EDIT'); frames(60);
  check(home(), 'EDIT in the rhythm list loads and returns home');
  frames(600);

  // 3. playing: kit changes do not stop the music; SEQ from the pads is the one home
  press('PLAY'); frames(120);
  check(x.emu_running() === 1, 'PLAY starts');
  turn('PRESETS', 2); frames(1200);
  check(x.emu_running() === 1 && home() && !kit().startsWith('808'), 'kit changed while playing (' + kit() + ')');
  const a = listen(200); check(Number(a.peak) > 0, 'sound is coming out after the change');
  press('ARP'); frames(40); check(x.emu_nav_page() === 1 && x.emu_nav_landing() === 0, 'ARP: the pads');
  press('SEQ'); frames(40); check(home(), 'SEQ: back to the one step row (no second step page)');

  // 4. mutes from home: REC + a drum's key
  const mix0 = x.emu_ui_drum_mix(0, 2);
  hold('REC', 1); frames(8); key(black(11), 6); frames(8); hold('REC', 0); frames(40);
  const mixHats = x.emu_ui_drum_mix(0, 2);
  check(mixHats !== mix0, 'REC + closed hat mutes the HATS group');
  hold('REC', 1); frames(8); key(black(11), 6); frames(8); hold('REC', 0); frames(40);
  check(mix0 === x.emu_ui_drum_mix(0, 2), 'REC + closed hat again: HATS back');

  // 5. save asked for while playing is owed, not refused
  hold('REC', 1); frames(4); press('SAVE'); hold('REC', 0); frames(10);
  check(hint() === 'SAVES AT STOP', 'REC+SAVE while playing: "' + hint() + '"');

  // 6. fills (only in a build with step conditions)
  if ((x.emu_phrase_fill(0) >>> 0) !== 0xffffffff) {
    check(x.emu_phrase_fill(0) === 0, 'fill is off');
    hold('SEQ', 1); frames(30); check(x.emu_phrase_fill(0) === 1, 'SEQ held on the step row: fill on');
    hold('SEQ', 0); frames(30); check(x.emu_phrase_fill(0) === 0, 'SEQ released: fill off');
    press('ARP'); frames(30); x.emu_key(black(5), 1); frames(30); check(x.emu_phrase_fill(0) === 1, 'pads: black 5 held is the fill');
    x.emu_key(black(5), 0); frames(30); check(x.emu_phrase_fill(0) === 0, 'pads: released');
    press('SEQ'); frames(30);
    // a condition on a step
    key(black(2)); frames(20); key(white(16)); frames(400);
    x.emu_key(white(16), 1); frames(30); turn('K3', 4); frames(30); const said = hint(); x.emu_key(white(16), 0); frames(400);
    let found = 0; for (let v = 0; v < 32; v++) { const c = x.emu_step_condition(0, v, 15) >>> 0; if (c === 4) found = 1; }
    check(found, 'hold step 16 + K3: the snare on 16 plays only in a fill ("' + said + '")');
  } else console.log('note  this build has no step conditions: fill checks skipped');

  press('PLAY'); frames(60);
  check(x.emu_running() === 0, 'PLAY stops');
  // 7. HOME: one press from anywhere is the drum machine; from home it is the Band, and back
  press('FX'); frames(20); press('HOME'); frames(30); check(home(), 'HOME from FX: the step row');
  press('HOME'); frames(40); check(x.emu_top_mode() === 1 && x.emu_nav_landing() === 1, 'HOME on home: Dillo');
  press('HOME'); frames(40); check(x.emu_top_mode() === 2, 'HOME on Dillo: the Band');
  press('HOME'); frames(40); check(home(), 'HOME on the Band: the drum machine');
}
