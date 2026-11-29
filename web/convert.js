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

// ---------------------------------------------------------------------------
// Conversion to config.txt "fibula 2" (see README "config.txt の書式")
// ---------------------------------------------------------------------------

const isJapanese = (id) => /Japanese|Kotoeri|^ja$/.test(id);
const isEnglish = (id) => /keylayout\.(ABC|US|British|Dvorak|Colemak)|^en$/.test(id);

export function listProfiles(json) {
  return (json.profiles || []).map((p, i) => ({ index: i, name: p.name, selected: !!p.selected }));
}

// Keyboards that the profile mentions (devices[] with a vendor_id).
export function listDevices(json, profileIndex) {
  const p = json.profiles[profileIndex];
  const seen = new Set();
  const out = [];
  for (const d of p.devices || []) {
    const id = d.identifiers || {};
    if (!id.vendor_id || id.is_pointing_device) continue;
    const key = `${id.vendor_id}:${id.product_id ?? "*"}`;
    if (seen.has(key)) continue;
    seen.add(key);
    out.push({ vid: id.vendor_id, pid: id.product_id ?? null, ignore: !!d.ignore, simple: (d.simple_modifications || []).length });
  }
  return out;
}

const devKey = (vid, pid) => `${vid}:${pid ?? "*"}`;

// opts: { profile, appIf: "skip"|"always", debug, excludeDevices: ["vid:pid", ...] }
export function convert(json, opts = {}) {
  const warnings = [];
  const skipped = [];
  const profileIndex = opts.profile ?? Math.max(0, json.profiles.findIndex((x) => x.selected));
  const p = json.profiles[profileIndex];
  const exclude = new Set(opts.excludeDevices || []);
  const kbType = (p.virtual_hid_keyboard && (p.virtual_hid_keyboard.keyboard_type_v2 || p.virtual_hid_keyboard.keyboard_type)) || "ansi";
  const out = [];
  out.push("fibula 2");
  out.push(`# karabiner.json プロファイル「${p.name}」から変換`);

  const params = (p.complex_modifications && p.complex_modifications.parameters) || {};
  out.push(`threshold ${params["basic.simultaneous_threshold_milliseconds"] ?? 50}`);
  out.push(`alone_timeout ${params["basic.to_if_alone_timeout_milliseconds"] ?? 1000}`);
  out.push(`held_threshold ${params["basic.to_if_held_down_threshold_milliseconds"] ?? 500}`);
  out.push("kana_on 90");
  out.push("kana_off 91");
  if (opts.debug) out.push("debug 1");

  // devices
  const devices = []; // {vid, pid, n}
  const devNum = (vid, pid) => {
    if (exclude.has(devKey(vid, pid))) return 0;
    let d = devices.find((x) => x.vid === vid && x.pid === pid);
    if (!d) {
      if (devices.length >= 8) return -1;
      d = { vid, pid, n: devices.length + 1, ignore: false };
      devices.push(d);
    }
    return d.n;
  };
  for (const d of p.devices || []) {
    const id = d.identifiers || {};
    if (!id.vendor_id || id.is_pointing_device) continue;
    const n = devNum(id.vendor_id, id.product_id ?? null);
    if (n > 0 && d.ignore) devices[n - 1].ignore = true;
  }

  // variables: 0 = kana (input source), others by name
  const varIds = new Map();
  const varVals = new Map();
  const varId = (name) => {
    if (!varIds.has(name)) {
      if (varIds.size >= 15) return -1;
      varIds.set(name, varIds.size + 1);
    }
    return varIds.get(name);
  };
  const varVal = (name, v) => {
    if (typeof v === "boolean") return v ? 1 : 0;
    if (Number.isInteger(v) && v >= 0 && v <= 255) return v;
    // strings / other numbers: number them per variable
    const m = varVals.get(name) || new Map();
    varVals.set(name, m);
    const k = JSON.stringify(v);
    if (!m.has(k)) m.set(k, m.size + 1);
    return m.get(k);
  };

  // simple_modifications
  const remapLines = [];
  const simpleLine = (where, m, label) => {
    const from = m.from && m.from.key_code;
    const to = m.to && m.to[0];
    if (!from) { skipped.push(`${label}: キー以外の入力 ${JSON.stringify(m.from)}`); return; }
    if (!to || !to.key_code) { skipped.push(`${label}: ${from} → ${JSON.stringify(to)}（キーボードとして送れない出力）`); return; }
    if (!(from in HID) || !(to.key_code in HID)) { warnings.push(`${label}: 未知のキー名 ${from} → ${to.key_code}`); return; }
    remapLines.push(`remap ${where} ${hex(HID[from])} ${hex(HID[to.key_code])}  # ${from} -> ${to.key_code}`);
  };
  for (const m of p.simple_modifications || []) {
    if (m.to && m.to[0] && m.to[0].key_code === m.from?.key_code) continue;
    simpleLine("*", m, "単純置換（全体）");
  }
  for (const d of p.devices || []) {
    const id = d.identifiers || {};
    if (!id.vendor_id || id.is_pointing_device || !d.simple_modifications) continue;
    const n = devNum(id.vendor_id, id.product_id ?? null);
    if (n <= 0) continue;
    for (const m of d.simple_modifications) simpleLine(String(n), m, `単純置換（キーボード ${n}）`);
  }

  // complex_modifications
  const ruleLines = [];
  for (const rule of (p.complex_modifications && p.complex_modifications.rules) || []) {
    const before = ruleLines.length;
    ruleLines.push(`# ${rule.description}`);
    for (const m of rule.manipulators || []) {
      const label = `「${rule.description}」${m.description ? " / " + m.description : ""}`;
      const r = convertManipulator(m, { opts, kbType, devNum, varId, varVal, warn: (w) => warnings.push(`${label}: ${w}`) });
      if (r.skip) skipped.push(`${label}: ${r.skip}`);
      else ruleLines.push(...r.lines);
    }
    if (ruleLines.length === before + 1) ruleLines.length = before; // nothing converted
  }

  for (const d of devices) {
    out.push(`device ${d.n} ${hex4(d.vid)} ${d.pid == null ? "ffff" : hex4(d.pid)}${d.ignore ? " ignore" : ""}`);
  }
  for (const [name, id] of varIds) out.push(`# v${id} = ${name}`);
  out.push(...remapLines, ...ruleLines);
  return { text: out.join("\r\n") + "\r\n", warnings, skipped, profile: p.name, devices };
}

const UNSUPPORTED_TO = ["shell_command", "consumer_key_code", "pointing_button", "select_input_source", "mouse_key",
  "software_function", "sticky_modifier", "apple_vendor_keyboard_key_code", "apple_vendor_top_case_key_code",
  "generic_desktop", "send_user_command"];

function convertManipulator(m, ctx) {
  const { opts, kbType, devNum, varId, varVal, warn } = ctx;
  if (m.type !== "basic") return { skip: `type=${m.type}` };
  const known = ["type", "from", "to", "to_if_alone", "to_if_held_down", "to_after_key_up", "to_delayed_action",
    "conditions", "description", "parameters"];
  const extra = Object.keys(m).filter((k) => !known.includes(k));
  if (extra.length) return { skip: `${extra.join(", ")} は未対応` };

  // conditions
  const ifs = [];
  for (const c of m.conditions || []) {
    const t = c.type;
    if (t === "frontmost_application_unless") continue; // the device cannot see apps: always true
    if (t === "frontmost_application_if") {
      if (opts.appIf === "always") continue;
      return { skip: "アプリ指定の条件はハードでは判定できない" };
    }
    if (t === "input_source_if" || t === "input_source_unless") {
      const ids = (c.input_sources || []).map((s) => s.input_mode_id || s.input_source_id || s.language || "");
      let kana;
      if (ids.some(isJapanese)) kana = 1;
      else if (ids.length && ids.every(isEnglish)) kana = 0;
      else return { skip: `入力ソース条件 ${JSON.stringify(ids)} は再現できない` };
      const want = t === "input_source_if" ? kana : 1 - kana;
      ifs.push(`v0=${want}`);
      continue;
    }
    if (t === "variable_if" || t === "variable_unless") {
      const id = varId(c.name);
      if (id < 0) return { skip: "変数が多すぎる（15個まで）" };
      ifs.push(`v${id}${t === "variable_if" ? "=" : "!"}${varVal(c.name, c.value)}`);
      continue;
    }
    if (t === "device_if" || t === "device_unless") {
      const ns = [];
      for (const id of c.identifiers || []) {
        if (!id.vendor_id) return { skip: "vendor_id のない device 条件は未対応" };
        const n = devNum(id.vendor_id, id.product_id ?? null);
        if (n < 0) return { skip: "キーボードが多すぎる（8台まで）" };
        if (n > 0) ns.push(n);
      }
      if (t === "device_if") {
        if (!ns.length) return { skip: "対象のキーボードを除外したため適用されない" };
        ifs.push(`d${ns.join(",")}`);
      } else if (ns.length) {
        ifs.push(`d!${ns.join(",")}`);
      }
      continue;
    }
    if (t === "keyboard_type_if" || t === "keyboard_type_unless") {
      const hit = (c.keyboard_types || []).includes(kbType);
      if ((t === "keyboard_type_if") !== hit) return { skip: `キーボード種別の条件（${kbType}）に合わない` };
      continue;
    }
    return { skip: `条件 ${t} は未対応` };
  }
  if (ifs.length > 4) return { skip: "条件が5個以上" };

  // from
  const f = m.from || {};
  let keys;
  if (f.simultaneous) {
    if (f.simultaneous.length !== 2) return { skip: "3キー以上の同時押し" };
    if (f.simultaneous_options) warn("simultaneous_options は無視");
    keys = f.simultaneous.map((k) => k.key_code);
  } else if (f.key_code) {
    keys = [f.key_code];
  } else {
    return { skip: `キー以外の入力 ${JSON.stringify(f)}` };
  }
  if (keys.some((k) => !(k in HID))) return { skip: `未知のキー ${keys.join("+")}` };
  const mand = modLetters(f.modifiers && f.modifiers.mandatory, warn);
  const opt = modLetters(f.modifiers && f.modifiers.optional, warn);
  if (mand === "*") return { skip: "mandatory: any は未対応" };

  // to lists
  const conv = (list, name) => {
    const acts = [];
    let repeat = true;
    for (const t of list || []) {
      if (t.set_variable) {
        const id = varId(t.set_variable.name);
        if (id < 0) return { error: "変数が多すぎる（15個まで）" };
        if (t.set_variable.type === "unset") acts.push(`v${id}=0`);
        else acts.push(`v${id}=${varVal(t.set_variable.name, t.set_variable.value)}`);
        continue;
      }
      if (t.key_code) {
        if (!(t.key_code in HID)) return { error: `未知のキー ${t.key_code}` };
        let mods = 0;
        for (const md of t.modifiers || []) mods |= MOD_BITS[md] || 0;
        let key = HID[t.key_code];
        if (key >= 0xe0) { mods |= 1 << (key - 0xe0); key = 0; } // a modifier key as output
        acts.push(mods ? `${hex(mods)}:${hex(key)}` : hex(key));
        repeat = t.repeat !== false;
        if (t.hold_down_milliseconds) warn(`${name}: hold_down_milliseconds は無視`);
        continue;
      }
      const what = UNSUPPORTED_TO.find((k) => k in t) || Object.keys(t).join(",");
      warn(`${name}: ${what} は送れないので省略`);
    }
    return { acts, repeat };
  };
  const to = conv(m.to, "to");
  const alone = conv(m.to_if_alone, "to_if_alone");
  const held = conv(m.to_if_held_down, "to_if_held_down");
  const up = conv(m.to_after_key_up, "to_after_key_up");
  for (const x of [to, alone, held, up]) if (x.error) return { skip: x.error };
  if (m.to_delayed_action) warn("to_delayed_action は無視");
  if (!to.acts.length && !alone.acts.length && !held.acts.length && !up.acts.length) {
    return { skip: "送れる出力がない（shell_command など）" };
  }
  if (keys.length === 2 && (alone.acts.length || held.acts.length || up.acts.length)) {
    warn("同時押しの to_if_alone / to_if_held_down / to_after_key_up は無視");
    alone.acts = held.acts = up.acts = [];
  }
  const total = to.acts.length + alone.acts.length + held.acts.length + up.acts.length;
  if (total > 16) return { skip: "出力が多すぎる（16個まで）" };

  const lines = [`rule ${mand} ${opt} ${keys.map((k) => hex(HID[k])).join("+")}  # ${m.description || keys.join("+")}`];
  if (ifs.length) lines.push(` if ${ifs.join(" ")}`);
  const pm = m.parameters || {};
  const param = [];
  if (pm["basic.simultaneous_threshold_milliseconds"]) param.push(`sim ${pm["basic.simultaneous_threshold_milliseconds"]}`);
  if (pm["basic.to_if_alone_timeout_milliseconds"]) param.push(`alone ${pm["basic.to_if_alone_timeout_milliseconds"]}`);
  if (pm["basic.to_if_held_down_threshold_milliseconds"]) param.push(`held ${pm["basic.to_if_held_down_threshold_milliseconds"]}`);
  if (param.length) lines.push(` param ${param.join(" ")}`);
  if (to.acts.length || !to.repeat) lines.push(` to ${to.acts.join(" ")}${to.repeat ? "" : " norepeat"}`.replace("to  norepeat", "to norepeat"));
  if (alone.acts.length) lines.push(` alone ${alone.acts.join(" ")}`);
  if (held.acts.length) lines.push(` held ${held.acts.join(" ")}`);
  if (up.acts.length) lines.push(` up ${up.acts.join(" ")}`);
  return { lines };
}

function hex4(n) {
  return n.toString(16).padStart(4, "0");
}
