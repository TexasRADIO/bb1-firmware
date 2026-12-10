// node big-beat/installer/test_any_start.mjs
// The installer takes any FM-1 on any starting firmware unless a release manifest lists
// starting identities, and never anything that is not an FM-1.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { Updater } from "./fm1ota.js";

class Fake extends Updater {
  constructor(text) { super(null, () => {}); this.text = text; this.closed = 0; }
  async find(filter) {
    const [model] = this.text.split("_");
    const id = { model, text: this.text };
    return filter(id) ? { id, link: { close: () => { this.closed++; } } } : null;
  }
}
const target = "FM-1_92200232";
for (const start of ["FM-1_20250416", "FM-1_92200231", "FM-1_103117", "FM-1_922", "FM-1_1"]) {
  const dev = await new Fake(start).findStartingFirmware(target, null);
  assert.equal(dev.id.text, start, `no list: ${start} is accepted`);
}
await assert.rejects(new Fake("FM-2_1").findStartingFirmware(target, null), (e) => e.code === "model");
await assert.rejects(new Fake("ota-FM-1_1").findStartingFirmware(target, null), (e) => e.code === "notfound");
// A manifest that does list identities is still honoured.
await assert.rejects(new Fake("FM-1_103117").findStartingFirmware(target, ["FM-1_92200231"]), (e) => e.code === "baseline");
await assert.rejects(new Fake("FM-1_103117").findStartingFirmware(target, []), (e) => e.code === "baseline");
// The page passes "no list" as null, never as an empty list (which refuses everything).
const page = readFileSync(new URL("./index.tpl.html", import.meta.url), "utf8");
assert.equal(page.includes("startingProducts ?? []"), false);
assert.equal(page.match(/meta\.startingProducts \?\? null/g).length, 2);
console.log("ok: any FM-1 on any starting firmware");
