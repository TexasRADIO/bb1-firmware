// Saving: a scene asked for while playing is written at the stop, and comes back after a change.
export default async function ({ x, frames, press, turn, key, white, black, hold, str, check, shot }) {
  const hint = () => str(x.emu_ui_hint()), kit = () => str(x.emu_ui_loaded_kit_name(0));
  const led = n => x.emu_led_state(14 + n - 1) & 1;
  frames(400);
  turn('ALGO', 2); frames(900); turn('PRESETS', 1); frames(900);
  key(black(2)); frames(30); key(white(16)); frames(300);
  x.emu_key(white(16), 1); frames(30); turn('K3', 4); frames(30); x.emu_key(white(16), 0); frames(300);
  turn('SELECT', 7); frames(30);
  check(kit().startsWith('LinnDrum') && led(16) && x.emu_test_bpm() === 127, 'made: LinnDrum, New Romantic, snare on 16 (fill only), tempo 127');
  press('PLAY'); frames(120);
  hold('REC', 1); frames(4); press('SAVE'); hold('REC', 0); frames(20);
  check(hint() === 'SAVES AT STOP', 'REC+SAVE while playing: ' + hint());
  check((x.emu_test_session() & 255) === 0, 'nothing is written while the music plays');
  press('PLAY'); frames(6);
  let said = ''; for (let i = 0; i < 600 && said !== 'SAVED / FLASH VERIFIED'; i++) { frames(1); said = hint(); }
  check(said === 'SAVED / FLASH VERIFIED', 'at the stop the scene is written and read back: ' + said); shot('save-01-after-store');
  // change everything
  turn('PRESETS', -1); frames(900); turn('ALGO', 3); frames(900); turn('SELECT', -20); frames(30);
  check(kit().startsWith('808') && x.emu_test_bpm() !== 127, 'changed: 808, another rhythm, tempo ' + x.emu_test_bpm());
  // load scene 1 back: SAVE page, REC + white 1
  press('SAVE'); frames(40); hold('REC', 1); frames(6); key(white(1), 6); frames(6); hold('REC', 0);
  frames(600); console.log('     after load: "' + hint() + '"'); shot('save-02-after-load');
  check(x.emu_nav_page() === 1 && x.emu_nav_landing() === 1 && x.emu_top_mode() === 0, 'loaded: lands on the step row'); key(black(2)); frames(30); press('PLAY'); frames(200); press('PLAY'); frames(600); shot('save-03-home');
  console.log('     selected kit id layer A: ' + x.emu_selected_kit(0));
  check(kit().startsWith('LinnDrum'), 'loaded: kit is LinnDrum again (' + kit() + ')');
  check(x.emu_test_bpm() === 127, 'loaded: tempo 127 (' + x.emu_test_bpm() + ')');
  check(led(16), 'loaded: the snare on 16 is back');
  let cond = 0; for (let v = 0; v < 32; v++) if ((x.emu_step_condition(0, v, 15) >>> 0) === 4) cond = 1;
  check(cond, 'loaded: and it is still fill-only');
}
