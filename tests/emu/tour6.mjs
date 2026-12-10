export default async function ({ x, frames, press, turn, key, white, black, shot }) {
  frames(400); shot('01-boot');
  turn('PRESETS', 1); frames(400); turn('ALGO', 2); frames(400); shot('02-linn-rhythm');
  key(black(11)); frames(30); shot('03-closed-hat');
  turn('K3', -5); frames(30); shot('04-ch-decay');
  key(white(2)); frames(60); shot('05-ch-step2');
  key(black(7)); frames(30); shot('06-clap');
  press('PLAY'); frames(300); shot('07-playing');
  turn('PRESETS', 3); frames(900); shot('08-kit-swap-playing');
  press('PLAY'); frames(30);
}
