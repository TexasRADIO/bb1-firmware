// The same performance on two builds: the audio must be the same, sample for sample, while no condition is set.
export default async function ({ x, frames, press, turn, key, white, black, shot, listen }) {
  frames(400);
  const out = [];
  press('PLAY'); out.push(['808 default', listen(400).hash]);
  turn('ALGO', 2); frames(700); out.push(['new romantic 808', listen(600).hash]);
  turn('PRESETS', 1); frames(900); out.push(['linn', listen(600).hash]);
  key(black(2)); frames(10); key(white(15)); frames(60); out.push(['edit', listen(400).hash]);
  x.emu_key(white(1),1); frames(30); turn('K4',2); frames(10); x.emu_key(white(1),0); frames(60); out.push(['ratchet', listen(400).hash]);
  turn('ALGO', 3); frames(900); out.push(['rhythm+3', listen(600).hash]);
  press('EDIT'); frames(30); x.emu_button(11,1); frames(4); press('ARP'); x.emu_button(11,0); frames(60); out.push(['layer b on', listen(600).hash]);
  press('PLAY'); frames(60);
  for (const [n, h] of out) console.log('EQ', n, h);
}
