export default async function ({ x, frames, press, turn, shot }) {
  frames(400); press('FX'); frames(20); shot('fx-a'); frames(400); shot('fx-b');
  press('HOME'); frames(30); press('HOME'); frames(40); press('HOME'); frames(60); shot('band-empty'); frames(400); shot('band-empty-later');
  press('HOME'); frames(40); shot('drums-back');
}
