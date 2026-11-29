// fibula: karabiner.json -> config.txt converter
//
// Used by the web UI (index.html) and by tools/karabiner2fibula.mjs.
// All the Karabiner-specific interpretation happens here so the firmware only has to
// read a flat table. See README "config.txt の書式" for the output format.

// Karabiner key_code name -> USB HID usage (keyboard page 0x07)
export const HID = (() => {
  const t = {};
  "abcdefghijklmnopqrstuvwxyz".split("").forEach((c, i) => (t[c] = 0x04 + i));
  "1234567890".split("").forEach((c, i) => (t[c] = 0x1e + i));
  Object.assign(t, {
    return_or_enter: 0x28, escape: 0x29, delete_or_backspace: 0x2a, tab: 0x2b, spacebar: 0x2c,
    hyphen: 0x2d, equal_sign: 0x2e, open_bracket: 0x2f, close_bracket: 0x30, backslash: 0x31,
    non_us_pound: 0x32, semicolon: 0x33, quote: 0x34, grave_accent_and_tilde: 0x35, comma: 0x36,
    period: 0x37, slash: 0x38, caps_lock: 0x39,
    print_screen: 0x46, scroll_lock: 0x47, pause: 0x48, insert: 0x49, home: 0x4a, page_up: 0x4b,
    delete_forward: 0x4c, end: 0x4d, page_down: 0x4e, right_arrow: 0x4f, left_arrow: 0x50,
    down_arrow: 0x51, up_arrow: 0x52, keypad_num_lock: 0x53, keypad_slash: 0x54,
    keypad_asterisk: 0x55, keypad_hyphen: 0x56, keypad_plus: 0x57, keypad_enter: 0x58,
    keypad_period: 0x63, non_us_backslash: 0x64, application: 0x65, keypad_equal_sign: 0x67,
    international1: 0x87, international2: 0x88, international3: 0x89, international4: 0x8a,
    international5: 0x8b, lang1: 0x90, lang2: 0x91, lang3: 0x92, lang4: 0x93, lang5: 0x94,
    // Karabiner aliases
    japanese_kana: 0x90, japanese_eisuu: 0x91, japanese_pc_katakana: 0x88,
    japanese_pc_xfer: 0x8a, japanese_pc_nfer: 0x8b,
    left_control: 0xe0, left_shift: 0xe1, left_option: 0xe2, left_command: 0xe3,
    right_control: 0xe4, right_shift: 0xe5, right_option: 0xe6, right_command: 0xe7,
  });
  for (let i = 1; i <= 12; i++) t["f" + i] = 0x3a + i - 1;
  for (let i = 13; i <= 24; i++) t["f" + i] = 0x68 + i - 13;
  "1234567890".split("").forEach((c, i) => (t["keypad_" + c] = 0x59 + i));
  return t;
})();

// Output modifiers (HID modifier byte bits)
const MOD_BITS = {
  left_control: 0x01, left_shift: 0x02, left_option: 0x04, left_command: 0x08,
  right_control: 0x10, right_shift: 0x20, right_option: 0x40, right_command: 0x80,
  control: 0x01, shift: 0x02, option: 0x04, command: 0x08,
  left_alt: 0x04, right_alt: 0x40, left_gui: 0x08, right_gui: 0x80,
};

// Input modifier matching is side-independent: C S A G
const MOD_LETTER = {
  control: "C", left_control: "C", right_control: "C",
  shift: "S", left_shift: "S", right_shift: "S",
  option: "A", left_option: "A", right_option: "A", left_alt: "A", right_alt: "A",
  command: "G", left_command: "G", right_command: "G", left_gui: "G", right_gui: "G",
};

const hex = (n) => n.toString(16).padStart(2, "0");

function modLetters(list, warn) {
  let s = "";
  for (const m of list || []) {
    if (m === "any") return "*";
    if (m === "caps_lock" || m === "fn") continue; // not a HID modifier; ignored
    const l = MOD_LETTER[m];
    if (!l) warn(`修飾キー "${m}" は未対応のため無視`);
    else if (!s.includes(l)) s += l;
  }
  return s || "-";
}

// Japanese input-mode condition -> "kana", app conditions handled by option
function convertConditions(conds, opts) {
  let cond = "any";
  for (const c of conds || []) {
    if (c.type === "input_source_if") {
      const ids = (c.input_sources || []).map((s) => s.input_mode_id || s.input_source_id || s.language || "");
      if (ids.some((id) => /Japanese|Kotoeri|^ja$/.test(id))) cond = "kana";
      else return { skip: `入力ソース条件 ${JSON.stringify(ids)} は再現できない` };
    } else if (c.type === "frontmost_application_unless") {
      // "not in app X" -> always apply (the device cannot see apps)
    } else if (c.type === "frontmost_application_if") {
      if (opts.appIf !== "always") return { skip: "アプリ指定の条件（frontmost_application_if）はハードでは判定できない" };
    } else {
      return { skip: `条件 ${c.type} は未対応` };
    }
  }
  return { cond };
}

export function listProfiles(json) {
  return (json.profiles || []).map((p, i) => ({ index: i, name: p.name, selected: !!p.selected }));
}

export function listDevices(json, profileIndex) {
  const p = json.profiles[profileIndex];
  return (p.devices || [])
    .filter((d) => d.identifiers && d.identifiers.vendor_id && d.simple_modifications)
    .map((d) => ({ vid: d.identifiers.vendor_id, pid: d.identifiers.product_id }));
}

// opts: { profile: index, device: {vid,pid} | null, appIf: "skip" | "always", debug: bool }
export function convert(json, opts = {}) {
  const warnings = [];
  const skipped = [];
  const p = json.profiles[opts.profile ?? json.profiles.findIndex((x) => x.selected)] || json.profiles[0];
  const lines = [];
  lines.push("fibula 1");
  lines.push(`# karabiner.json プロファイル「${p.name}」から変換`);
  if (opts.device) lines.push(`# キーボード vid=${hex4(opts.device.vid)} pid=${hex4(opts.device.pid)} 向けの個別設定を適用`);

  const params = (p.complex_modifications && p.complex_modifications.parameters) || {};
  const threshold = params["basic.simultaneous_threshold_milliseconds"] ?? 50;
  lines.push(`threshold ${threshold}`);
  lines.push("kana_on 90");
  lines.push("kana_off 91");
  if (opts.debug) lines.push("debug 1");

  // simple_modifications: global, overridden per key by the chosen device's list
  const simple = new Map();
  const addSimple = (list, where) => {
    for (const m of list || []) {
      const from = m.from && m.from.key_code;
      const to = m.to && m.to[0];
      if (!from) continue;
      simple.set(from, { to, where });
    }
  };
  addSimple(p.simple_modifications, "全体");
  if (opts.device) {
    const d = (p.devices || []).find(
      (d) => d.identifiers && d.identifiers.vendor_id === opts.device.vid && d.identifiers.product_id === opts.device.pid && d.simple_modifications,
    );
    if (d) addSimple(d.simple_modifications, "キーボード個別");
  }
  for (const [from, { to }] of simple) {
    if (!to || !to.key_code) {
      skipped.push(`単純置換 ${from} → ${JSON.stringify(to)}（キーボードとして送れない出力）`);
      continue;
    }
    if (to.key_code === from) continue;
    if (!(from in HID) || !(to.key_code in HID)) {
      warnings.push(`未知のキー名: ${from} → ${to.key_code}`);
      continue;
    }
    lines.push(`remap ${hex(HID[from])} ${hex(HID[to.key_code])}  # ${from} -> ${to.key_code}`);
  }

  // complex_modifications
  for (const rule of (p.complex_modifications && p.complex_modifications.rules) || []) {
    let n = 0;
    const before = lines.length;
    lines.push(`# ${rule.description}`);
    for (const m of rule.manipulators || []) {
      const label = `「${rule.description}」${m.description ? " / " + m.description : ""}`;
      const warn = (w) => warnings.push(`${label}: ${w}`);
      if (m.type !== "basic") { skipped.push(`${label}: type=${m.type}`); continue; }
      const extra = Object.keys(m).filter((k) => !["type", "from", "to", "conditions", "description"].includes(k));
      if (extra.length) { skipped.push(`${label}: ${extra.join(", ")} は未対応`); continue; }
      const c = convertConditions(m.conditions, opts);
      if (c.skip) { skipped.push(`${label}: ${c.skip}`); continue; }

      const f = m.from || {};
      let keys;
      if (f.simultaneous) {
        if (f.simultaneous.length !== 2) { skipped.push(`${label}: 3キー以上の同時押し`); continue; }
        if (f.simultaneous_options) warn("simultaneous_options は無視");
        keys = f.simultaneous.map((k) => k.key_code);
      } else {
        keys = [f.key_code];
      }
      if (keys.some((k) => !(k in HID))) { skipped.push(`${label}: 未知のキー ${keys.join("+")}`); continue; }
      const mand = modLetters(f.modifiers && f.modifiers.mandatory, warn);
      const opt = modLetters(f.modifiers && f.modifiers.optional, warn);

      const outs = [];
      let bad = false;
      for (const t of m.to || []) {
        if (!t.key_code || !(t.key_code in HID)) { bad = true; break; }
        let mods = 0;
        for (const md of t.modifiers || []) mods |= MOD_BITS[md] || 0;
        outs.push(mods ? `${hex(mods)}:${hex(HID[t.key_code])}` : hex(HID[t.key_code]));
      }
      if (bad || outs.length === 0) { skipped.push(`${label}: キー以外の出力（shell_command など）`); continue; }
      if (outs.length > 6) { skipped.push(`${label}: 出力が7キー以上`); continue; }

      const desc = m.description ? `  # ${m.description}` : `  # ${keys.join("+")}`;
      lines.push(`rule ${c.cond} ${mand} ${opt} ${keys.map((k) => hex(HID[k])).join("+")} > ${outs.join(" ")}${desc}`);
      n++;
    }
    if (n === 0) lines.length = before; // drop empty rule headers
  }
  return { text: lines.join("\r\n") + "\r\n", warnings, skipped, profile: p.name };
}

function hex4(n) {
  return n.toString(16).padStart(4, "0");
}
