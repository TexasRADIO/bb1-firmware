// Dillo audit 1: getting there, every button, keys, steps, sound, patch browse.
export default async function ({ x, frames, press, turn, key, white, black, shot, hold, str, listen }) {
  const st = (n) => console.log(n, 'page', x.emu_nav_page(), 'landing', x.emu_nav_landing(), 'top', x.emu_top_mode(), 'row', x.emu_focus_row(), 'hint', str(x.emu_ui_hint()));
  frames(400);
  const dillo = () => { for (let i = 0; i < 4 && !(x.emu_top_mode() === 1 && x.emu_nav_landing() === 1 && x.emu_nav_page() === 1); i++) { press('HOME'); frames(40); } };
  press('HOME'); frames(40); shot('a02-dillo'); st('HOME once');
  press('PLAY'); frames(100); shot('a03-dillo-playing'); console.log('audio', JSON.stringify(listen(120)));
  key(white(1)); frames(8); shot('a04-key1'); key(white(5)); frames(8); key(black(3)); frames(20); shot('a05-keys');
  for (const b of ['SEQ','ARP','ENV','LFO','FX','SCL','GLO','SAVE','EDIT']) { press(b); frames(50); shot('b-' + b); st(b); if (b !== 'SEQ' && b !== 'ARP' && b !== 'SCL' && b !== 'EDIT') { press('HOME'); frames(30); } }
  dillo(); st('home'); shot('c01-home');
  press('SEQ'); frames(40); key(white(3)); frames(30); shot('c02-step3'); key(black(4)); frames(30); shot('c03-pitch');
  x.emu_key(white(3), 1); frames(40); shot('c04-step-held'); turn('K1', 2); frames(10); shot('c05-held-k1'); x.emu_key(white(3), 0); frames(60);
  hold('REC', 1); frames(60); shot('c06-rec-held'); hold('REC', 0); frames(30);
  hold('HOME', 1); frames(70); shot('c07-help'); turn('SELECT', 1); frames(10); shot('c08-help2'); hold('HOME', 0); frames(30);
  turn('PRESETS', 1); frames(6); shot('d01-patch-list'); frames(700); shot('d02-patch-settled'); st('patch');
  press('EDIT'); frames(60); shot('d03-patch-edit'); st('patch-edit');
  turn('ALGO', 1); frames(6); shot('d04-pattern-list'); frames(700); shot('d05-pattern-settled'); st('pattern');
  press('EDIT'); frames(200); shot('d06-pattern-edit'); st('pattern-edit');
  turn('K1', 3); frames(8); shot('e01-k1'); turn('K2', 3); frames(8); shot('e02-k2'); turn('SELECT', 2); frames(20); shot('e03-select'); st('select+2');
  press('PLAY'); frames(30);
}
