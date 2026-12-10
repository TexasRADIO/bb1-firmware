export default async function ({ x, frames, press, turn, key, white, black, shot, hold, str }) {
  const st = (n) => console.log(n, 'page', x.emu_nav_page(), 'run', x.emu_running(), 'rec', x.emu_record_phase(), 'hits', x.emu_record_hits(), 'hint', str(x.emu_ui_hint()));
  frames(400); turn('ALGO', 2); frames(900);
  hold('REC',1); frames(4); press('SEQ'); hold('REC',0); frames(40); shot('r01-armed'); st('armed');
  frames(200); shot('r02-count'); st('count');
  for (const k of [3, 6, 4, 6, 5, 6, 3]) { key(white(k), 4); frames(17); }
  shot('r03-recording'); st('recording');
  frames(200); press('REC'); frames(60); shot('r04-finish'); st('finish');
  frames(200); shot('r05-review'); st('review');
  press('EDIT'); frames(200); shot('r06-kept'); st('kept');
  // retro take: REC tap on the step row while playing
  press('ARP'); frames(30); for (const k of [3, 3, 5]) { key(white(k), 4); frames(13); } frames(30); press('REC'); frames(60); shot('r08-retro'); st('retro'); frames(300); shot('r09-retro-later'); st('retro later');
  press('PLAY'); frames(30);
}
