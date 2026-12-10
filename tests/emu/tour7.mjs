export default async function ({ x, frames, press, turn, key, white, black, shot }) {
  frames(400);
  key(black(9)); frames(8); shot('01-select-no-popup');
  turn('K3', 3); frames(8); shot('02-808-decay-popup');
  turn('PRESETS', 1); frames(400); turn('ALGO', 2); frames(400); shot('03-linn-groups');
  key(black(10)); frames(30); turn('K3', -6); frames(10); shot('04-linn-hats-level');
  press('PLAY'); frames(300);
  turn('PRESETS', 2); frames(1200); shot('05-swap-playing-dmx');
  turn('PRESETS', -3); frames(1200); shot('06-swap-playing-808');
  turn('ALGO', 1); frames(900); shot('07-808-rich-rhythm');
  key(black(2)); frames(20); turn('K2', 5); frames(10); shot('08-808-rich-snare-tune');
  press('PLAY'); frames(30);
}
