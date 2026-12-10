export default async function ({ x, frames, press, turn, key, white, black, shot }) {
  frames(400);
  turn('PRESETS', 1); frames(900); shot('01-boot-then-linn');
  press('PLAY'); frames(200); shot('02-linn-playing');
  key(white(3)); frames(20); key(white(7)); frames(60); shot('03-edited');
  turn('PRESETS', 1); frames(1200); shot('04-edited-swap-next');
  turn('PRESETS', 3); frames(1200); shot('05-three-on');
  turn('PRESETS', -5); frames(1200); shot('06-back-to-808');
  press('PLAY'); frames(60);
  turn('PRESETS', 6); frames(1200); shot('07-stopped-kit6');
  turn('ALGO', 1); frames(900); shot('08-rhythm-next');
}
