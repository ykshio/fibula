#!/usr/bin/env node
// karabiner.json -> config.txt (Web UI と同じ変換処理をコマンドラインで使う)
//
//   node tools/karabiner2fibula.mjs karabiner.json            プロファイル一覧
//   node tools/karabiner2fibula.mjs karabiner.json <番号> [--device 04fe:0022] [--debug] > config.txt
import { readFileSync } from "node:fs";
import { convert, listProfiles, listDevices } from "../web/convert.js";

const [file, prof, ...rest] = process.argv.slice(2);
if (!file) {
  console.error("usage: karabiner2fibula.mjs karabiner.json [profile] [--device vid:pid] [--debug]");
  process.exit(1);
}
const json = JSON.parse(readFileSync(file, "utf8"));
if (prof === undefined) {
  for (const p of listProfiles(json)) console.log(`${p.index}: ${p.name}${p.selected ? "  (選択中)" : ""}`);
  process.exit(0);
}
let device = null;
const di = rest.indexOf("--device");
if (di >= 0) {
  const [v, p] = rest[di + 1].split(":").map((x) => parseInt(x, 16));
  device = { vid: v, pid: p };
}
const r = convert(json, { profile: Number(prof), device, debug: rest.includes("--debug") });
process.stdout.write(r.text);
console.error(`devices in profile: ${listDevices(json, Number(prof)).map((d) => d.vid.toString(16) + ":" + d.pid.toString(16)).join(" ")}`);
for (const s of r.skipped) console.error("スキップ: " + s);
for (const w of r.warnings) console.error("注意: " + w);
