// Host-side test of the keymap engine (firmware/libraries/fibula_core/keymap.h).
//   c++ -std=c++17 tests/keymap_test.cpp -o /tmp/keymap_test && /tmp/keymap_test tests/features.txt
// Each case feeds key presses/releases and compares the reports sent to the host.
// Report notation: [mm:kk] modifiers:key, [mm:--] modifiers only, "." nothing pressed.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>

struct {
  template <class... A>
  void printf(const char *f, A... a) {}  // silence engine logs
} Serial;
struct hid_keyboard_report_t {
  uint8_t modifier, reserved, keycode[6];
};
#include "../firmware/libraries/fibula_core/keymap.h"

struct FileReader {
  FILE *fp;
  bool available() {
    int c = fgetc(fp);
    if (c == EOF) return false;
    ungetc(c, fp);
    return true;
  }
  int read() { return fgetc(fp); }
  size_t readBytesUntil(char t, char *b, size_t n) {
    size_t i = 0;
    int c;
    while (i < n && (c = fgetc(fp)) != EOF && c != t) b[i++] = c;
    return i;
  }
};

using namespace keymap;
static uint32_t T = 0;
static uint8_t held[6], nh = 0, hm = 0;
static int failures = 0;

static void send() {
  hid_keyboard_report_t r = {};
  r.modifier = hm;
  for (int i = 0; i < nh; i++) r.keycode[i] = held[i];
  feed(&r, T);
}
static void dn(uint8_t k) {
  if (k >= 0xe0) hm |= 1 << (k - 0xe0);
  else held[nh++] = k;
  send();
}
static void up(uint8_t k) {
  if (k >= 0xe0) hm &= ~(1 << (k - 0xe0));
  else
    for (int i = 0; i < nh; i++)
      if (held[i] == k) {
        held[i] = held[--nh];
        break;
      }
  send();
}
static void wait(int ms) {
  for (int i = 0; i < ms; i++) tick(++T);
}
static void expect(const char *name, const char *want) {
  std::string got;
  hid_keyboard_report_t r;
  char b[32];
  while (pop(&r)) {
    if (!r.modifier && !r.keycode[0]) {
      got += " .";
      continue;
    }
    snprintf(b, sizeof(b), " [%02x:", r.modifier);
    got += b;
    if (!r.keycode[0]) got += "--";
    for (int i = 0; i < 6 && r.keycode[i]; i++) {
      snprintf(b, sizeof(b), "%s%02x", i ? "+" : "", r.keycode[i]);
      got += b;
    }
    got += "]";
  }
  const bool ok = got == want;
  if (!ok) failures++;
  printf("%s %-40s%s%s\n", ok ? "ok  " : "FAIL", name, got.c_str(), ok ? "" : ("   (want" + std::string(want) + ")").c_str());
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  begin();
  FILE *f = fopen(argv[1], "r");
  FileReader fr{f};
  load(fr);
  fclose(f);
  expect("load", "");

  dn(0x39); wait(50); up(0x39); wait(10);
  expect("caps tap -> ctrl, then esc (to_if_alone)", " [01:--] . [00:29] .");
  dn(0x39); wait(500); up(0x39); wait(10);
  expect("caps held past alone_timeout -> ctrl", " [01:--] .");
  dn(0x39); dn(0x06); up(0x06); up(0x39); wait(10);
  expect("caps+c -> ctrl+c, no esc", " [01:--] [01:06] [01:--] .");
  dn(0x09); wait(50); up(0x09); wait(10);
  expect("f tap -> f", " [00:09] .");
  dn(0x09); wait(50); dn(0x0b); wait(30); up(0x0b); up(0x09); wait(10);
  expect("f held (layer) + h -> left arrow", " [00:50] .");
  dn(0x2c); wait(450); dn(0x04); up(0x04); up(0x2c); wait(10);
  expect("space: to on press, held -> shift", " [00:2c] . [02:--] [02:04] [02:--] .");
  dn(0xe0); dn(0x0b); wait(600); up(0x0b); up(0xe0); wait(10);
  expect("ctrl+h held -> backspace held", " [01:--] . [00:2a] . [01:--] .");
  set_keyboard(0x04fe, 0x0022);
  expect("keyboard change releases nothing new", "");
  dn(0x39); wait(20); up(0x39); wait(10);
  expect("device 1 remap overrides global", " [00:39] .");
  set_keyboard(0x1234, 0x5678);
  dn(0x0b); wait(20); up(0x0b); wait(10);
  expect("layer var cleared after f released", " [00:0b] .");

  printf("%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
