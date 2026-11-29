#!/usr/bin/env node
// karabiner.json -> config.txt (Web UI と同じ変換処理をコマンドラインで使う)
//
//   node tools/karabiner2fibula.mjs karabiner.json                    プロファイル一覧
//   node tools/karabiner2fibula.mjs karabiner.json <番号> [オプション] > config.txt
//     --exclude 04fe:0022   このキーボード個別の設定を使わない（複数可）
//     --app-if always       アプリ指定のルールも常に適用する（既定はスキップ）
//     --debug               打鍵ログをシリアルに出す
import { readFileSync } from "node:fs";
import { convert, listProfiles, listDevices } from "../web/convert.js";

const args = process.argv.slice(2);
const [file, prof] = args;
if (!file) {
  console.error("usage: karabiner2fibula.mjs karabiner.json [profile] [--exclude vid:pid] [--app-if always] [--debug]");
  process.exit(1);
}
const json = JSON.parse(readFileSync(file, "utf8"));
if (prof === undefined || prof.startsWith("--")) {
  for (const p of listProfiles(json)) console.log(`${p.index}: ${p.name}${p.selected ? "  (選択中)" : ""}`);
  process.exit(0);
}
const excludeDevices = [];
for (let i = 0; i < args.length; i++) {
  if (args[i] === "--exclude") {
    const [v, p] = args[++i].split(":");
    excludeDevices.push(`${parseInt(v, 16)}:${p === "*" ? "*" : parseInt(p, 16)}`);
  }
}
const ai = args.indexOf("--app-if");
const r = convert(json, {
  profile: Number(prof),
  excludeDevices,
  appIf: ai >= 0 ? args[ai + 1] : "skip",
  debug: args.includes("--debug"),
});
process.stdout.write(r.text);
const devs = listDevices(json, Number(prof)).map((d) => `${d.vid.toString(16)}:${d.pid == null ? "*" : d.pid.toString(16)}`);
console.error(`このプロファイルのキーボード: ${devs.join(" ") || "なし"}`);
for (const s of r.skipped) console.error("スキップ: " + s);
for (const w of r.warnings) console.error("注意: " + w);
