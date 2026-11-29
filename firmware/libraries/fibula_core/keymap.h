// fibula - key mapping engine (shared by the wired RP2040 and wireless ESP32-S3 firmware)
//
// A small re-implementation of the parts of Karabiner-Elements that make sense in hardware.
// The web UI converts karabiner.json into config.txt ("fibula 2", see README); this file
// only interprets that flat format:
//
//   remap   simple_modifications, global or per keyboard (vid/pid)
//   rule    complex_modifications "basic" manipulators:
//             from: one key, or two keys pressed together (simultaneous),
//                   with mandatory / optional modifiers
//             if:   variable_if/unless, device_if/unless
//             to, to_if_alone, to_if_held_down, to_after_key_up:
//                   key events and set_variable. The last key of "to" is held while the
//                   from-key is held (so the OS repeats it) unless marked norepeat.
//
// The device cannot see the OS input mode. Variable 0 ("kana") is set by the kana_on key
// and cleared by the kana_off key whenever they reach the host; it stands in for
// Karabiner's input_source_if on Japanese input.
//
// Not thread safe: call everything from one task/core.

#pragma once

namespace keymap {

static const uint16_t MAX_RULES = 255;
static const uint8_t MAX_ACTS = 16;
static const uint8_t MAX_CONDS = 4;
static const uint8_t MAX_VARS = 16;
static const uint8_t MAX_DEVS = 8;
static const uint8_t MAX_DEV_REMAPS = 128;
static const uint8_t MAX_SLOTS = 6;

enum : uint8_t { C_VAR_EQ = 1, C_VAR_NE, C_DEV_IN, C_DEV_NOTIN };
enum : uint8_t { A_KEY = 1, A_SETVAR };

struct Cond {
  uint8_t type, a, b;  // VAR: a=var b=value ; DEV: a=bitmask of device numbers (bit0 = device 1)
};

struct Act {
  uint8_t type, a, b;  // KEY: a=mods b=key (0 = modifiers only) ; SETVAR: a=var b=value
};

struct Rule {
  uint8_t ncond;
  Cond cond[MAX_CONDS];
  uint8_t mand, opt;  // 4-bit C S A G (side independent); opt 0x0f = any
  uint8_t k1, k2;     // k2 = 0: single key
  bool repeat;        // hold the last key of "to" while the from-key is held
  uint16_t sim_ms, alone_ms, held_ms;   // 0 = global default
  uint8_t n_to, n_alone, n_held, n_up;  // action lists, stored back to back in act[]
  Act act[MAX_ACTS];
};

struct Device {
  uint16_t vid, pid;  // 0xffff = any
  bool ignore;
};

struct DevRemap {
  uint8_t dev, from, to;
};

struct Config {
  bool valid;
  bool debug;
  uint16_t sim_ms, alone_ms, held_ms;
  uint8_t kana_on, kana_off;
  uint8_t remap[256];  // global
  uint8_t n_devs;
  Device devs[MAX_DEVS];
  uint8_t n_dev_remaps;
  DevRemap dev_remaps[MAX_DEV_REMAPS];
  uint16_t n_rules;
  Rule rules[MAX_RULES];
};

static Config cfg_a, cfg_b;
static Config *cfg = &cfg_a;

//--------------------------------------------------------------------+
// Output queue (drained by the firmware and sent to the host)
//--------------------------------------------------------------------+

static const uint16_t OUTQ_SIZE = 256;
static hid_keyboard_report_t outq[OUTQ_SIZE];
static uint16_t outq_head = 0, outq_tail = 0;
static hid_keyboard_report_t last_pushed = {};

static void push_report(const hid_keyboard_report_t &r) {
  if (!memcmp(&r, &last_pushed, sizeof(r))) return;  // nothing changed
  const uint16_t next = (outq_head + 1) % OUTQ_SIZE;
  if (next == outq_tail) {
    Serial.printf("fibula: output queue full\r\n");
    return;
  }
  outq[outq_head] = r;
  last_pushed = r;
  outq_head = next;
}

static void push(uint8_t mods, uint8_t key) {
  hid_keyboard_report_t r = {};
  r.modifier = mods;
  r.keycode[0] = key;
  push_report(r);
}

static bool pop(hid_keyboard_report_t *r) {
  if (outq_tail == outq_head) return false;
  *r = outq[outq_tail];
  outq_tail = (outq_tail + 1) % OUTQ_SIZE;
  return true;
}

static void clear_queue() {
  outq_tail = outq_head;
  memset(&last_pushed, 0, sizeof(last_pushed));  // the host starts from "nothing pressed"
}

//--------------------------------------------------------------------+
// State
//--------------------------------------------------------------------+

static uint8_t remap[256];  // effective table for the connected keyboard
static int8_t cur_dev = 0;  // matching device number (1..), 0 = none
static bool dev_ignored = false;
static uint16_t cur_vid = 0, cur_pid = 0;

static uint8_t vars[MAX_VARS];
static bool kana_mode() { return vars[0] != 0; }

static uint8_t mods_held = 0;  // physical modifiers after remap
static uint8_t keys_held[6];   // passthrough keys
static uint8_t n_held = 0;
static uint8_t consumed[32];   // keys whose key-up must be ignored (simultaneous rules)
static uint8_t prev_set[32];   // pressed usages in the previous report (after remap)

// A from-key that fired a single-key rule and is still held.
struct Slot {
  bool used;
  uint8_t from;
  const Rule *r;
  uint8_t mods, key;  // output held on behalf of this rule
  uint8_t suppress;   // physical modifiers hidden while the output is held (the mandatory ones)
  bool alone, held_fired;
  uint32_t t;
};
static Slot slots[MAX_SLOTS];

static bool pending = false;  // a key waiting for its simultaneous partner
static uint8_t pending_key = 0;
static uint32_t pending_ms = 0;
static uint16_t pending_window = 0;

// Hotkey Left Ctrl + Left Shift + Esc (physical keys, before remap): toggles the config drive.
// The Esc of the hotkey never reaches the host.
static bool drive_toggle_requested = false;
static bool hotkey_esc_held = false;

static inline bool bit_get(const uint8_t *b, uint8_t k) { return b[k >> 3] & (1 << (k & 7)); }
static inline void bit_set(uint8_t *b, uint8_t k) { b[k >> 3] |= (1 << (k & 7)); }
static inline void bit_clr(uint8_t *b, uint8_t k) { b[k >> 3] &= ~(1 << (k & 7)); }
static inline uint8_t generic_mods(uint8_t m) { return (m | (m >> 4)) & 0x0f; }
static inline uint8_t both_sides(uint8_t g) { return g | (g << 4); }

static uint8_t suppressed() {
  uint8_t s = 0;
  for (auto &sl : slots)
    if (sl.used) s |= sl.suppress;
  return s;
}

// Modifiers as the host currently sees them: physical (minus suppressed) + held by rules.
// Rules match against these, like Karabiner (e.g. caps_lock -> left_control by one rule,
// control+h -> backspace by another).
static uint8_t effective_mods() {
  uint8_t m = mods_held & ~suppressed();
  for (auto &sl : slots) {
    if (!sl.used) continue;
    uint8_t others = 0;  // what the other slots suppress
    for (auto &o : slots)
      if (o.used && &o != &sl) others |= o.suppress;
    m |= sl.mods & ~others;
  }
  return m;
}

// Report = passthrough keys/modifiers + outputs held by rules.
static void emit_state() {
  hid_keyboard_report_t r = {};
  r.modifier = effective_mods();
  uint8_t n = 0;
  for (uint8_t i = 0; i < n_held && n < 6; i++) r.keycode[n++] = keys_held[i];
  for (auto &sl : slots)
    if (sl.used && sl.key && n < 6) r.keycode[n++] = sl.key;
  push_report(r);
}

static void track_kana(uint8_t k) {
  if (k == cfg->kana_on) vars[0] = 1;
  if (k == cfg->kana_off) vars[0] = 0;
}

//--------------------------------------------------------------------+
// Matching
//--------------------------------------------------------------------+

static bool mods_match(const Rule &r, uint8_t m) {
  const uint8_t g = generic_mods(m);
  if ((g & r.mand) != r.mand) return false;
  return (g & ~r.mand & ~r.opt & 0x0f) == 0;
}

static bool cond_match(const Rule &r) {
  const uint8_t devbit = cur_dev > 0 ? (1 << (cur_dev - 1)) : 0;
  for (uint8_t i = 0; i < r.ncond; i++) {
    const Cond &c = r.cond[i];
    switch (c.type) {
      case C_VAR_EQ: if (vars[c.a] != c.b) return false; break;
      case C_VAR_NE: if (vars[c.a] == c.b) return false; break;
      case C_DEV_IN: if (!(c.a & devbit)) return false; break;
      case C_DEV_NOTIN: if (c.a & devbit) return false; break;
    }
  }
  return true;
}

static const Rule *find_single(uint8_t k, uint8_t m) {
  for (uint16_t i = 0; i < cfg->n_rules; i++) {
    const Rule &r = cfg->rules[i];
    if (r.k2 == 0 && r.k1 == k && mods_match(r, m) && cond_match(r)) return &r;
  }
  return nullptr;
}

static const Rule *find_combo(uint8_t a, uint8_t b, uint8_t m) {
  for (uint16_t i = 0; i < cfg->n_rules; i++) {
    const Rule &r = cfg->rules[i];
    if (r.k2 && ((r.k1 == a && r.k2 == b) || (r.k1 == b && r.k2 == a)) && mods_match(r, m) && cond_match(r)) return &r;
  }
  return nullptr;
}

// Longest simultaneous window among the rules that could pair this key; 0 = none.
static uint16_t combo_window(uint8_t k, uint8_t m) {
  uint16_t w = 0;
  for (uint16_t i = 0; i < cfg->n_rules; i++) {
    const Rule &r = cfg->rules[i];
    if (r.k2 && (r.k1 == k || r.k2 == k) && mods_match(r, m) && cond_match(r)) {
      const uint16_t rw = r.sim_ms ? r.sim_ms : cfg->sim_ms;
      if (rw > w) w = rw;
    }
  }
  return w;
}

//--------------------------------------------------------------------+
// Actions
//--------------------------------------------------------------------+

// Taps a key: modifier change, key down, key up, each in a report of its own. If a modifier
// change and a key press share one report, iPadOS may apply them in the wrong order
// (Ctrl+M -> Return arrived as Ctrl+Return and deleted the IME composition).
static void tap(uint8_t mods, uint8_t key) {
  const uint8_t m = mods | effective_mods();
  push(m, 0);
  if (key) {
    push(m, key);
    push(m, 0);
    track_kana(key);
  }
}

// Runs n actions; with hold, the last key action is held in slot s instead of tapped.
static void run(const Act *a, uint8_t n, Slot *s, bool hold) {
  int last_key = -1;
  if (hold && s) {
    for (int i = n - 1; i >= 0; i--) {
      if (a[i].type == A_KEY) {
        last_key = i;
        break;
      }
    }
  }
  for (uint8_t i = 0; i < n; i++) {
    if (a[i].type == A_SETVAR) {
      if (a[i].a < MAX_VARS) vars[a[i].a] = a[i].b;
    } else if ((int)i == last_key) {
      s->mods = a[i].a;
      emit_state();  // modifier change first
      s->key = a[i].b;
      emit_state();
      track_kana(a[i].b);
    } else {
      tap(a[i].a, a[i].b);
    }
  }
  emit_state();
}

static void fire_single(const Rule &r, uint8_t k, uint32_t now) {
  if (cfg->debug) Serial.printf("fibula: rule %02x fired\r\n", r.k1);
  Slot *s = nullptr;
  for (auto &sl : slots) {
    if (!sl.used) {
      s = &sl;
      break;
    }
  }
  if (!s) {  // all slots busy: degrade to a tap
    run(r.act, r.n_to, nullptr, false);
    bit_set(consumed, k);
    return;
  }
  *s = {};
  s->used = true;
  s->from = k;
  s->r = &r;
  s->t = now;
  s->alone = r.n_alone > 0;
  // Mandatory modifiers (physical, or held by another rule) are hidden while this rule's
  // output is held, and come back when it is released.
  s->suppress = both_sides(r.mand) & effective_mods();
  run(r.act, r.n_to, s, r.repeat);
  if (!s->key && !s->mods) {  // nothing held: give the modifiers back right away
    s->suppress = 0;
    emit_state();
  }
}

static void release_slot(Slot &s, uint32_t now) {
  const Rule &r = *s.r;
  const bool alone = s.alone && !s.held_fired && (now - s.t) < (uint32_t)(r.alone_ms ? r.alone_ms : cfg->alone_ms);
  // Release what was held: key first, then modifiers.
  s.key = 0;
  emit_state();
  s.mods = 0;
  s.suppress = 0;
  emit_state();
  if (alone) run(r.act + r.n_to, r.n_alone, nullptr, false);
  run(r.act + r.n_to + r.n_alone + r.n_held, r.n_up, nullptr, false);
  s.used = false;
  emit_state();
}

static void fire_held(Slot &s) {
  const Rule &r = *s.r;
  s.held_fired = true;
  s.alone = false;
  s.key = 0;
  s.mods = 0;
  emit_state();
  run(r.act + r.n_to + r.n_alone, r.n_held, &s, true);
}

static void passthrough_down(uint8_t k) {
  if (n_held < 6) keys_held[n_held++] = k;
  track_kana(k);
  emit_state();
}

static void resolve_single(uint8_t k, uint32_t now) {
  const Rule *r = find_single(k, effective_mods());
  if (r) fire_single(*r, k, now);
  else passthrough_down(k);
}

static void resolve_pending(uint32_t now) {
  if (!pending) return;
  pending = false;
  resolve_single(pending_key, now);
}

static void key_down(uint8_t k, uint32_t now) {
  for (auto &sl : slots) sl.alone = false;  // any other key press cancels to_if_alone
  if (k >= 0xe0 && k <= 0xe7) {
    resolve_pending(now);
    // Rules can start from a modifier too (e.g. left_control, to_if_alone escape).
    const Rule *r = find_single(k, effective_mods());
    if (r) {
      fire_single(*r, k, now);
      return;
    }
    mods_held |= 1 << (k - 0xe0);
    emit_state();
    return;
  }
  if (pending) {
    const Rule *r = find_combo(pending_key, k, effective_mods());
    if (r) {
      pending = false;
      if (cfg->debug) Serial.printf("fibula: rule %02x+%02x fired\r\n", r->k1, r->k2);
      run(r->act, r->n_to, nullptr, false);
      bit_set(consumed, pending_key);
      bit_set(consumed, k);
      return;
    }
    resolve_pending(now);
  }
  const uint16_t w = combo_window(k, effective_mods());
  if (w) {
    pending = true;
    pending_key = k;
    pending_ms = now;
    pending_window = w;
    return;
  }
  resolve_single(k, now);
}

static void key_up(uint8_t k, uint32_t now) {
  if (k >= 0xe0 && k <= 0xe7) {
    resolve_pending(now);
    for (auto &sl : slots) {
      if (sl.used && sl.from == k) {
        release_slot(sl, now);
        return;
      }
    }
    mods_held &= ~(1 << (k - 0xe0));
    emit_state();
    return;
  }
  if (pending && pending_key == k) resolve_pending(now);  // released inside the window
  if (bit_get(consumed, k)) {
    bit_clr(consumed, k);
    return;
  }
  for (auto &sl : slots) {
    if (sl.used && sl.from == k) {
      release_slot(sl, now);
      return;
    }
  }
  for (uint8_t i = 0; i < n_held; i++) {
    if (keys_held[i] == k) {
      keys_held[i] = keys_held[--n_held];
      emit_state();
      return;
    }
  }
}

//--------------------------------------------------------------------+
// Public API
//--------------------------------------------------------------------+

// Releases everything (config change, keyboard change).
static void reset() {
  pending = false;
  mods_held = 0;
  n_held = 0;
  memset(slots, 0, sizeof(slots));
  memset(consumed, 0, sizeof(consumed));
  memset(prev_set, 0, sizeof(prev_set));
  emit_state();
}

// Builds the remap table for the connected keyboard (Karabiner: a device's
// simple_modifications override the global ones key by key).
static void apply_device() {
  cur_dev = 0;
  dev_ignored = false;
  for (uint8_t i = 0; i < cfg->n_devs; i++) {
    const Device &d = cfg->devs[i];
    if ((d.vid == 0xffff || d.vid == cur_vid) && (d.pid == 0xffff || d.pid == cur_pid)) {
      cur_dev = i + 1;
      dev_ignored = d.ignore;
      break;
    }
  }
  memcpy(remap, cfg->remap, sizeof(remap));
  for (uint8_t i = 0; i < cfg->n_dev_remaps; i++) {
    const DevRemap &m = cfg->dev_remaps[i];
    if (m.dev == cur_dev) remap[m.from] = m.to;
  }
  Serial.printf("fibula: keyboard %04x:%04x -> device %d%s\r\n", cur_vid, cur_pid, cur_dev,
                dev_ignored ? " (ignore: keys pass unchanged)" : "");
  reset();
}

// Tell the engine which keyboard is connected (USB or Bluetooth PnP ID vid/pid).
static void set_keyboard(uint16_t vid, uint16_t pid) {
  cur_vid = vid;
  cur_pid = pid;
  apply_device();
}

// Feed one raw 8-byte keyboard report.
static void feed(const hid_keyboard_report_t *raw, uint32_t now) {
  hid_keyboard_report_t in = *raw;

  bool esc = false;
  for (uint8_t i = 0; i < 6; i++) esc |= in.keycode[i] == 0x29;
  if (esc && !hotkey_esc_held && (in.modifier & 0x03) == 0x03) {
    hotkey_esc_held = true;
    drive_toggle_requested = true;
  }
  if (!esc) hotkey_esc_held = false;
  if (hotkey_esc_held) {
    for (uint8_t i = 0; i < 6; i++)
      if (in.keycode[i] == 0x29) in.keycode[i] = 0;
  }

  if (cfg->debug) {
    Serial.printf("fibula: in mod=%02x keys=%02x %02x %02x %02x %02x %02x\r\n", in.modifier, in.keycode[0],
                  in.keycode[1], in.keycode[2], in.keycode[3], in.keycode[4], in.keycode[5]);
  }
  if (dev_ignored) {
    push_report(in);
    return;
  }

  uint8_t set[32] = {};
  for (uint8_t i = 0; i < 8; i++)
    if (in.modifier & (1 << i)) bit_set(set, remap[0xe0 + i]);
  for (uint8_t i = 0; i < 6; i++) {
    const uint8_t k = in.keycode[i];
    if (k > 0x03) bit_set(set, remap[k]);  // 0x01-0x03 are rollover error codes
  }
  // Releases first, then presses.
  for (uint16_t k = 1; k < 256; k++)
    if (bit_get(prev_set, k) && !bit_get(set, k)) key_up(k, now);
  for (uint16_t k = 1; k < 256; k++)
    if (!bit_get(prev_set, k) && bit_get(set, k)) key_down(k, now);
  memcpy(prev_set, set, sizeof(set));
}

// Call often: simultaneous window and to_if_held_down timers.
static void tick(uint32_t now) {
  if (pending && now - pending_ms >= pending_window) resolve_pending(now);
  for (auto &sl : slots) {
    if (sl.used && !sl.held_fired && sl.r->n_held &&
        now - sl.t >= (uint32_t)(sl.r->held_ms ? sl.r->held_ms : cfg->held_ms)) {
      fire_held(sl);
    }
  }
}

//--------------------------------------------------------------------+
// config.txt parser ("fibula 2")
//--------------------------------------------------------------------+

static bool parse_hex(const char *s, uint8_t *out) {
  char *end;
  long v = strtol(s, &end, 16);
  if (*s == 0 || *end != 0 || v < 0 || v > 255) return false;
  *out = (uint8_t)v;
  return true;
}

static bool parse_hex16(const char *s, uint16_t *out) {
  char *end;
  long v = strtol(s, &end, 16);
  if (*s == 0 || *end != 0 || v < 0 || v > 0xffff) return false;
  *out = (uint16_t)v;
  return true;
}

static bool parse_mods(const char *s, uint8_t *out, bool allow_any) {
  *out = 0;
  if (!strcmp(s, "-")) return true;
  if (!strcmp(s, "*")) {
    *out = 0x0f;
    return allow_any;
  }
  for (; *s; s++) {
    switch (*s) {
      case 'C': *out |= 1; break;
      case 'S': *out |= 2; break;
      case 'A': *out |= 4; break;
      case 'G': *out |= 8; break;
      default: return false;
    }
  }
  return true;
}

// "v3=1" / "v3!1"
static bool parse_var(const char *s, uint8_t *var, uint8_t *val, char *op) {
  if (s[0] != 'v') return false;
  char *end;
  long v = strtol(s + 1, &end, 10);
  if (end == s + 1 || (*end != '=' && *end != '!') || v < 0 || v >= MAX_VARS) return false;
  *op = *end;
  *var = (uint8_t)v;
  long x = strtol(end + 1, &end, 10);
  if (*end != 0 || x < 0 || x > 255) return false;
  *val = (uint8_t)x;
  return true;
}

// "d1,3" (connected keyboard is device 1 or 3) / "d!2"
static bool parse_dev(const char *s, Cond *c) {
  if (s[0] != 'd') return false;
  s++;
  c->type = C_DEV_IN;
  if (*s == '!') {
    c->type = C_DEV_NOTIN;
    s++;
  }
  c->a = 0;
  while (*s) {
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || v < 1 || v > MAX_DEVS) return false;
    c->a |= 1 << (v - 1);
    s = end;
    if (*s == ',') s++;
    else if (*s) return false;
  }
  return true;
}

static bool parse_act(const char *s, Act *a) {
  uint8_t var, val;
  char op;
  if (parse_var(s, &var, &val, &op)) {
    if (op != '=') return false;
    *a = {A_SETVAR, var, val};
    return true;
  }
  char buf[8];
  strncpy(buf, s, sizeof(buf) - 1);
  buf[sizeof(buf) - 1] = 0;
  char *colon = strchr(buf, ':');
  a->type = A_KEY;
  if (colon) {
    *colon = 0;
    return parse_hex(buf, &a->a) && parse_hex(colon + 1, &a->b);
  }
  a->a = 0;
  return parse_hex(buf, &a->b);
}

static int8_t list_stage = 0;  // order of to/alone/held/up lines inside the current rule

// Returns false if the line is malformed.
static bool parse_line(Config &c, char *line) {
  char *hash = strchr(line, '#');
  if (hash) *hash = 0;
  char *tok[24];
  uint8_t n = 0;
  for (char *t = strtok(line, " \t\r\n"); t && n < 24; t = strtok(nullptr, " \t\r\n")) tok[n++] = t;
  if (n == 0) return true;
  const char *k = tok[0];
  Rule *r = c.n_rules ? &c.rules[c.n_rules - 1] : nullptr;

  if (!strcmp(k, "fibula")) return (c.valid = (n == 2 && !strcmp(tok[1], "2")));
  if (!strcmp(k, "threshold") && n == 2) return (c.sim_ms = atoi(tok[1])) > 0;
  if (!strcmp(k, "alone_timeout") && n == 2) return (c.alone_ms = atoi(tok[1])) > 0;
  if (!strcmp(k, "held_threshold") && n == 2) return (c.held_ms = atoi(tok[1])) > 0;
  if (!strcmp(k, "debug") && n == 2) {
    c.debug = atoi(tok[1]) != 0;
    return true;
  }
  if (!strcmp(k, "kana_on") && n == 2) return parse_hex(tok[1], &c.kana_on);
  if (!strcmp(k, "kana_off") && n == 2) return parse_hex(tok[1], &c.kana_off);

  if (!strcmp(k, "device") && (n == 4 || n == 5)) {  // device <n> <vid> <pid> [ignore]
    const int idx = atoi(tok[1]);
    if (idx != c.n_devs + 1 || idx > MAX_DEVS) return false;
    Device &d = c.devs[c.n_devs];
    if (!parse_hex16(tok[2], &d.vid) || !parse_hex16(tok[3], &d.pid)) return false;
    d.ignore = n == 5 && !strcmp(tok[4], "ignore");
    c.n_devs++;
    return true;
  }
  if (!strcmp(k, "remap") && n == 4) {  // remap <*|n> <from> <to>
    uint8_t a, b;
    if (!parse_hex(tok[2], &a) || !parse_hex(tok[3], &b)) return false;
    if (!strcmp(tok[1], "*")) {
      c.remap[a] = b;
      return true;
    }
    if (c.n_dev_remaps >= MAX_DEV_REMAPS) return false;
    c.dev_remaps[c.n_dev_remaps++] = {(uint8_t)atoi(tok[1]), a, b};
    return true;
  }
  if (!strcmp(k, "rule") && n == 4) {  // rule <mand> <opt> <k1>[+<k2>]
    if (c.n_rules >= MAX_RULES) return false;
    Rule nr = {};
    nr.repeat = true;
    if (!parse_mods(tok[1], &nr.mand, false) || !parse_mods(tok[2], &nr.opt, true)) return false;
    char *plus = strchr(tok[3], '+');
    if (plus) {
      *plus = 0;
      if (!parse_hex(plus + 1, &nr.k2)) return false;
    }
    if (!parse_hex(tok[3], &nr.k1)) return false;
    c.rules[c.n_rules++] = nr;
    list_stage = 0;
    return true;
  }
  if (!r) return false;

  if (!strcmp(k, "if")) {
    for (uint8_t i = 1; i < n; i++) {
      if (r->ncond >= MAX_CONDS) return false;
      Cond &cd = r->cond[r->ncond];
      uint8_t var, val;
      char op;
      if (parse_var(tok[i], &var, &val, &op)) cd = {op == '=' ? C_VAR_EQ : C_VAR_NE, var, val};
      else if (!parse_dev(tok[i], &cd)) return false;
      r->ncond++;
    }
    return true;
  }
  if (!strcmp(k, "param")) {  // param sim 40 alone 200 held 300
    for (uint8_t i = 1; i + 1 < n; i += 2) {
      const uint16_t v = atoi(tok[i + 1]);
      if (!strcmp(tok[i], "sim")) r->sim_ms = v;
      else if (!strcmp(tok[i], "alone")) r->alone_ms = v;
      else if (!strcmp(tok[i], "held")) r->held_ms = v;
      else return false;
    }
    return true;
  }
  static const char *const lists[] = {"to", "alone", "held", "up"};
  for (int8_t li = 0; li < 4; li++) {
    if (strcmp(k, lists[li])) continue;
    if (li < list_stage) return false;  // lists must come in this order
    list_stage = li + 1;
    uint8_t *cnt[] = {&r->n_to, &r->n_alone, &r->n_held, &r->n_up};
    for (uint8_t i = 1; i < n; i++) {
      if (li == 0 && !strcmp(tok[i], "norepeat")) {
        r->repeat = false;
        continue;
      }
      const uint8_t used = r->n_to + r->n_alone + r->n_held + r->n_up;
      if (used >= MAX_ACTS || !parse_act(tok[i], &r->act[used])) return false;
      (*cnt[li])++;
    }
    return true;
  }
  return false;
}

static void init_config(Config &c) {
  c.valid = false;
  c.debug = false;
  c.sim_ms = 50;
  c.alone_ms = 1000;
  c.held_ms = 500;
  c.kana_on = 0x90;
  c.kana_off = 0x91;
  c.n_devs = c.n_dev_remaps = 0;
  c.n_rules = 0;
  for (int i = 0; i < 256; i++) c.remap[i] = i;
}

// Loads config from anything with available() / read() / readBytesUntil() (an Arduino File,
// or the small FILE* reader in the wireless firmware) and makes it active.
template <class Reader>
static void load(Reader &f) {
  Config &next = (cfg == &cfg_a) ? cfg_b : cfg_a;
  init_config(next);
  list_stage = 0;
  char buf[256];
  uint16_t lineno = 0, errors = 0;
  while (f.available()) {
    size_t len = f.readBytesUntil('\n', buf, sizeof(buf) - 1);
    buf[len] = 0;
    lineno++;
    if (len == sizeof(buf) - 1) {
      while (f.available() && f.read() != '\n') {  // drop the rest of an over-long line
      }
    }
    if (!parse_line(next, buf)) {
      errors++;
      Serial.printf("fibula: config line %u ignored\r\n", lineno);
    }
  }
  if (!next.valid) {
    Serial.printf("fibula: config is not \"fibula 2\" (regenerate it with the web UI); keys pass through\r\n");
    init_config(next);
  }
  cfg = &next;
  memset(vars, 0, sizeof(vars));
  Serial.printf("fibula: config loaded: %u rules, %u devices, %u errors\r\n", next.n_rules, next.n_devs, errors);
  apply_device();
}

static void begin() {
  init_config(cfg_a);
  cfg = &cfg_a;
  apply_device();
}

}  // namespace keymap
