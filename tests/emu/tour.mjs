export default async function ({ x, frames, press, turn, key, white, black, shot }) {
  frames(400); shot('01-boot');
  key(black(9)); shot('02-black9');
  turn('PRESETS', 1); frames(10); shot('03-presets-turning');
  frames(300); shot('04-kit-armed-rhythms');
  turn('ALGO', 2); frames(10); shot('05-algo-turning');
  frames(300); shot('06-rhythm-loaded-home');
  press('PLAY'); frames(150); shot('07-playing');
  turn('ALGO', 1); frames(10); shot('08-algo-while-playing');
  frames(500); shot('09-next-rhythm-home');
  press('PLAY'); frames(20);
  press('ARP'); frames(40); shot('10-live-face');
  press('HOME'); frames(40); shot('11-home');
  press('HOME'); frames(60); shot('12-band');
}
