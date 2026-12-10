export default async function ({ x, frames, press, turn, key, white, black, shot, listen, hold }) {
  frames(400); shot('01-power-on');
  key(white(3)); frames(30); key(white(7)); frames(30); key(black(2)); frames(10); key(white(5)); frames(30); key(white(13)); frames(60); shot('02-a-beat-from-nothing');
  turn('PRESETS',1); frames(5); shot('03-kits'); frames(800); shot('04-linndrum-same-beat');
  turn('ALGO',3); frames(5); shot('05-rhythms'); frames(800); shot('06-rhythm-loaded');
  press('PLAY'); frames(62); shot('07-playing-a'); frames(8); shot('08-playing-b');
  x.emu_key(white(13),1); frames(30); turn('K4',1); frames(20); shot('09-held-step'); x.emu_key(white(13),0); frames(300);
  key(black(2)); frames(20); key(white(16)); frames(300); x.emu_key(white(16),1); frames(20); turn('K3',4); frames(30); shot('10-condition-fill'); x.emu_key(white(16),0); frames(300); shot('11-fill-step');
  hold('SEQ',1); frames(20); shot('12-fill-held'); hold('SEQ',0); frames(80);
  hold('REC',1); frames(8); key(black(11),6); frames(8); hold('REC',0); frames(40); shot('13-hats-muted');
  hold('REC',1); frames(8); key(black(11),6); frames(8); hold('REC',0); frames(40);
  turn('SELECT',4); frames(6); shot('14-tempo');
  hold('REC',1); frames(4); press('SAVE'); hold('REC',0); frames(10); shot('15-save-owed');
  press('ARP'); frames(80); shot('16-pads');
  press('SEQ'); frames(40); press('EDIT'); frames(100); shot('17-machine-b'); press('EDIT'); frames(40);
  press('ENV'); frames(90); shot('18-sound'); press('FX'); frames(90); shot('19-fx'); press('HOME'); frames(40);
  hold('HOME',1); frames(70); shot('20-help'); hold('HOME',0); frames(30);
  press('PLAY'); frames(40); press('HOME'); frames(60); shot('21-the-band');
}
