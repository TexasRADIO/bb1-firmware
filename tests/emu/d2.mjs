// Conductor audit: welcome, play, cue sections, scope, mutes, song list, tabs, help, leaving.
export default async function ({ x, frames, press, turn, key, white, black, shot, hold, str, listen }) {
  const st = (n) => console.log(n, 'page', x.emu_nav_page(), 'bank', x.emu_nav_bank(), 'landing', x.emu_nav_landing(), 'top', x.emu_top_mode(), 'run', x.emu_running(), 'hint', str(x.emu_ui_hint()));
  frames(400);
  press('HOME'); frames(40); press('HOME'); frames(40); shot('a01-welcome'); st('welcome');
  turn('ALGO', 1); frames(30); shot('a02-algo'); st('algo');
  press('PLAY'); frames(160); shot('a03-play'); st('play');
  key(white(2)); frames(10); shot('a04-cue2'); frames(260); shot('a05-cue2-after'); st('cue');
  key(white(4)); frames(8); shot('a06-cue4-queued');  frames(300);
  turn('K4', 1); frames(20); shot('b01-scope-a'); st('scope'); key(white(1)); frames(20); shot('b02-scope-key'); hold('REC',1); frames(8); key(white(3),6); frames(8); hold('REC',0); frames(200); shot('b03-rec-white'); st('rec-white');
  turn('K4', 1); frames(20); shot('b04-scope-b'); turn('K4', 1); frames(20); shot('b05-scope-dillo'); turn('K4', -3); frames(20);
  key(black(1)); frames(30); shot('c01-mute-a'); key(black(1)); frames(30); key(black(3)); frames(30); shot('c02-mute-dillo'); key(black(3)); frames(20);
  hold('REC',1); frames(8); key(black(1),6); frames(8); hold('REC',0); frames(30); shot('c03-solo-a'); hold('REC',1); frames(8); key(black(1),6); frames(8); hold('REC',0); frames(30);
  key(black(4)); frames(30); shot('c04-b4-stage'); st('b4');
  turn('K1', 3); frames(8); shot('d01-k1'); turn('K2', 3); frames(8); shot('d02-k2'); turn('K3', 3); frames(8); shot('d03-k3'); turn('SELECT', 1); frames(20); shot('d04-select'); st('select');
  hold('HOME',1); frames(70); shot('e01-help'); turn('SELECT',1); frames(10); shot('e02-help2'); turn('SELECT',1); frames(10); shot('e03-help3'); hold('HOME',0); frames(30);
  hold('REC',1); frames(60); shot('e04-rec-help'); hold('REC',0); frames(20);
  press('EDIT'); frames(30); shot('f01-songs'); key(black(6)); frames(30); shot('f02-eras'); key(black(7)); frames(30); shot('f03-presets'); key(black(5)); frames(20);
  key(white(5)); frames(30); shot('f04-pick5'); st('pick5'); frames(400); shot('f05-pick5-later'); st('pick5 later');
  press('PLAY'); frames(40); shot('g01-stopped'); st('stopped');
  press('PLAY'); frames(100); shot('g02-restart'); press('PLAY'); frames(30);
  press('ENV'); frames(60); shot('h01-env'); press('HOME'); frames(30); press('FX'); frames(60); shot('h02-fx'); press('HOME'); frames(30); press('ARP'); frames(40); shot('h03-arp'); st('arp'); press('HOME'); frames(40); shot('h04-home'); st('home');
  press('GLO'); frames(40); key(white(4)); frames(60); shot('i01-song-arranger'); st('song'); press('HOME'); frames(40);
}
