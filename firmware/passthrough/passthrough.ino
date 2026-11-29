// fibula - step 2: keyboard passthrough
//
//   keyboard --USB--> [ PIO-USB host on GP1/GP2 ]  XIAO RP2040  [ native USB device ] --USB-C--> iPad
//
// Keyboard reports are forwarded unchanged (boot protocol, 8-byte reports).
// Caps Lock / Num Lock LED state from the iPad is forwarded back to the keyboard.
// Key conversion (remap, thumb-shift rules) is done by keymap.h on core0, driven by
// config.txt on the FIBULA USB drive (config_drive.h).
//
// Build: arduino-pico core, Board "Seeed XIAO RP2040",
//        USB Stack "Adafruit TinyUSB", CPU Speed 120 MHz (must be a multiple of 12 MHz),
//        library "Pico PIO USB".
//
// Cores:
//   core0: USB device stack (to the iPad) + status LED
//   core1: USB host stack (PIO-USB, to the keyboard)
// Reports cross cores through pico queues, so neither stack is touched from the wrong core.

#include "pio_usb.h"  // must come before Adafruit_TinyUSB.h so the host stack is enabled
#include "Adafruit_TinyUSB.h"
#include "pico/util/queue.h"
#include "hardware/clocks.h"
#include "keymap.h"
#include "config_drive.h"

//--------------------------------------------------------------------+
// Pins
//--------------------------------------------------------------------+

// Keyboard USB host: D+ = XIAO D7 = GPIO1, D- = XIAO D8 = GPIO2.
// Pico-PIO-USB requires D- to be D+ + 1.
#define PIN_USB_HOST_DP 1

// User RGB LED, active LOW.
static const uint8_t LED_ON = LOW;
static const uint8_t LED_OFF = HIGH;

//--------------------------------------------------------------------+
// USB device side (to the iPad): one boot keyboard interface
//--------------------------------------------------------------------+

uint8_t const desc_hid_report[] = {TUD_HID_REPORT_DESC_KEYBOARD()};

// desc, len, boot protocol keyboard, 1 ms poll interval, no OUT endpoint
Adafruit_USBD_HID usb_hid(desc_hid_report, sizeof(desc_hid_report), HID_ITF_PROTOCOL_KEYBOARD, 1, false);

Adafruit_USBH_Host USBHost;

//--------------------------------------------------------------------+
// Shared state between cores
//--------------------------------------------------------------------+

static queue_t kbd_queue;  // core1 -> core0 : hid_keyboard_report_t

static volatile uint8_t host_leds = 0;          // core0 -> core1 : LED bits from the iPad
static volatile bool host_leds_dirty = false;
static volatile uint8_t keyboards_mounted = 0;  // written by core1
static volatile uint32_t report_count = 0;      // written by core1
static volatile bool clock_error = false;       // written by core1
static volatile uint16_t kbd_vid = 0, kbd_pid = 0;  // written by core1 on mount
static volatile bool kbd_changed = false;

static bool report_has_keys(hid_keyboard_report_t const *r) {
  if (r->modifier) return true;
  for (uint8_t i = 0; i < 6; i++) {
    if (r->keycode[i]) return true;
  }
  return false;
}

//--------------------------------------------------------------------+
// Core0: device
//--------------------------------------------------------------------+

// SET_REPORT from the iPad (keyboard LEDs: bit0 Num, bit1 Caps, bit2 Scroll, ...)
static void set_report_cb(uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize) {
  (void)report_id;
  if (report_type == HID_REPORT_TYPE_OUTPUT && bufsize >= 1) {
    host_leds = buffer[0];
    host_leds_dirty = true;
  }
}

static uint16_t get_report_cb(uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {
  (void)report_id;
  (void)report_type;
  (void)buffer;
  (void)reqlen;
  return 0;
}

void setup() {
  queue_init(&kbd_queue, sizeof(hid_keyboard_report_t), 64);

  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_B, OUTPUT);
  digitalWrite(PIN_LED_R, LED_OFF);
  digitalWrite(PIN_LED_G, LED_OFF);
  digitalWrite(PIN_LED_B, LED_OFF);

  TinyUSBDevice.setManufacturerDescriptor("fibula");
  TinyUSBDevice.setProductDescriptor("fibula keyboard relay");

  usb_hid.setReportCallback(get_report_cb, set_report_cb);
  usb_hid.begin();

  Serial.begin(115200);

  keymap::begin();
  config_drive::begin();

  // If the device was already enumerated before the HID interface was added,
  // re-enumerate so the iPad sees the keyboard interface.
  if (TinyUSBDevice.mounted()) {
    TinyUSBDevice.detach();
    delay(10);
    TinyUSBDevice.attach();
  }
}

static void update_status_led() {
  const uint32_t now = millis();
  static uint32_t last_count = 0;
  static uint32_t red_until = 0;

  if (clock_error) {
    // Fast red blink: CPU clock is not a multiple of 12 MHz, host disabled.
    digitalWrite(PIN_LED_R, (now / 100) % 2 ? LED_ON : LED_OFF);
    digitalWrite(PIN_LED_G, LED_OFF);
    digitalWrite(PIN_LED_B, LED_OFF);
    return;
  }

  // Short red flash on every keyboard report.
  const uint32_t c = report_count;
  if (c != last_count) {
    last_count = c;
    red_until = now + 30;
  }
  digitalWrite(PIN_LED_R, (int32_t)(red_until - now) > 0 ? LED_ON : LED_OFF);

  if (config_drive::visible) {
    // White: the FIBULA drive is shown (eject it, or press the hotkey again, to hide).
    digitalWrite(PIN_LED_R, LED_ON);
    digitalWrite(PIN_LED_G, LED_ON);
    digitalWrite(PIN_LED_B, LED_ON);
  } else if (keyboards_mounted) {
    // Keyboard connected: green = alphanumeric mode, blue = kana mode (thumb-shift rules active).
    digitalWrite(PIN_LED_G, keymap::kana_mode() ? LED_OFF : LED_ON);
    digitalWrite(PIN_LED_B, keymap::kana_mode() ? LED_ON : LED_OFF);
  } else {
    // Slow blue blink: waiting for a keyboard.
    digitalWrite(PIN_LED_G, LED_OFF);
    digitalWrite(PIN_LED_B, (now / 500) % 2 ? LED_ON : LED_OFF);
  }
}

void loop() {
  update_status_led();
  config_drive::task();

  // Heartbeat on the debug serial so the state is visible without a keyboard.
  static uint32_t last_beat = 0;
  if (millis() - last_beat >= 5000) {
    last_beat = millis();
    Serial.printf("fibula: alive cpu=%luMHz usb_mounted=%d keyboards=%u reports=%lu\r\n",
                  (unsigned long)(clock_get_hz(clk_sys) / 1000000), TinyUSBDevice.mounted(), keyboards_mounted,
                  (unsigned long)report_count);
  }

  hid_keyboard_report_t report;

  if (!TinyUSBDevice.mounted()) {
    // Not connected to the iPad: drop queued reports so no stale keys burst out later.
    while (queue_try_remove(&kbd_queue, &report)) {
    }
    keymap::clear_queue();
    return;
  }

  if (TinyUSBDevice.suspended()) {
    // iPad is asleep: a key press wakes it (if the iPad allows remote wakeup).
    if (queue_try_peek(&kbd_queue, &report) && report_has_keys(&report)) {
      TinyUSBDevice.remoteWakeup();
    }
    return;
  }

  // Raw keyboard reports -> keymap engine -> output queue -> iPad
  const uint32_t now = millis();
  while (queue_try_remove(&kbd_queue, &report)) {
    keymap::feed(&report, now);
  }
  if (kbd_changed) {
    kbd_changed = false;
    keymap::set_keyboard(kbd_vid, kbd_pid);
  }
  keymap::tick(now);
  if (keymap::drive_toggle_requested) {
    keymap::drive_toggle_requested = false;
    config_drive::set_visible(!config_drive::visible);
  }

  if (usb_hid.ready() && keymap::pop(&report)) {
    usb_hid.sendReport(0, &report, sizeof(report));
  }
}

//--------------------------------------------------------------------+
// Core1: host
//--------------------------------------------------------------------+

struct KeyboardSlot {
  bool used;
  uint8_t dev_addr;
  uint8_t instance;
};
static KeyboardSlot kbd_slots[4];

// tuh_hid_set_report() keeps a pointer to this until the transfer finishes.
static uint8_t led_report_buf = 0;

void setup1() {
  // PIO-USB bit-bangs USB; the system clock must be a multiple of 12 MHz.
  const uint32_t cpu_hz = clock_get_hz(clk_sys);
  if (cpu_hz % 12000000UL) {
    clock_error = true;
    while (true) {
      Serial.printf("fibula: CPU clock %lu Hz is not a multiple of 12 MHz. Build with CPU Speed 120 MHz.\r\n",
                    (unsigned long)cpu_hz);
      delay(2000);
    }
  }

  pio_usb_configuration_t pio_cfg = PIO_USB_DEFAULT_CONFIG;
  pio_cfg.pin_dp = PIN_USB_HOST_DP;
  USBHost.configure_pio_usb(1, &pio_cfg);

  // Ask keyboards for boot protocol so every report is the standard 8 bytes.
  tuh_hid_set_default_protocol(HID_PROTOCOL_BOOT);

  // Run the host stack on root hub port 1 (PIO-USB), on this core.
  USBHost.begin(1);
}

static void send_leds_to_keyboards() {
  led_report_buf = host_leds;
  for (auto &s : kbd_slots) {
    if (s.used) {
      tuh_hid_set_report(s.dev_addr, s.instance, 0, HID_REPORT_TYPE_OUTPUT, &led_report_buf, 1);
    }
  }
}

void loop1() {
  USBHost.task();

  if (host_leds_dirty) {
    host_leds_dirty = false;
    send_leds_to_keyboards();
  }
}

extern "C" {

// Any USB device enumerated on the PIO-USB port (keyboard, hub, ...). Logged so that
// "nothing seen at all" can be told apart from "device seen but no keyboard interface".
void tuh_mount_cb(uint8_t dev_addr) {
  uint16_t vid = 0, pid = 0;
  tuh_vid_pid_get(dev_addr, &vid, &pid);
  Serial.printf("fibula: USB device mounted addr=%u vid=%04x pid=%04x\r\n", dev_addr, vid, pid);
}

void tuh_umount_cb(uint8_t dev_addr) {
  Serial.printf("fibula: USB device unmounted addr=%u\r\n", dev_addr);
}

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *desc_report, uint16_t desc_len) {
  (void)desc_report;
  (void)desc_len;

  uint16_t vid = 0, pid = 0;
  tuh_vid_pid_get(dev_addr, &vid, &pid);
  const uint8_t itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);
  Serial.printf("fibula: HID mounted addr=%u inst=%u vid=%04x pid=%04x itf_protocol=%u protocol=%u\r\n", dev_addr,
                instance, vid, pid, itf_protocol, tuh_hid_get_protocol(dev_addr, instance));

  if (itf_protocol != HID_ITF_PROTOCOL_KEYBOARD) {
    // Mouse / consumer-control / vendor interfaces are ignored for now.
    return;
  }

  for (auto &s : kbd_slots) {
    if (!s.used) {
      s.used = true;
      s.dev_addr = dev_addr;
      s.instance = instance;
      keyboards_mounted = keyboards_mounted + 1;
      kbd_vid = vid;
      kbd_pid = pid;
      kbd_changed = true;
      break;
    }
  }

  // Restore the current Caps Lock state on the newly connected keyboard.
  host_leds_dirty = true;

  if (!tuh_hid_receive_report(dev_addr, instance)) {
    Serial.printf("fibula: cannot request report from addr=%u inst=%u\r\n", dev_addr, instance);
  }
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
  Serial.printf("fibula: HID unmounted addr=%u inst=%u\r\n", dev_addr, instance);

  for (auto &s : kbd_slots) {
    if (s.used && s.dev_addr == dev_addr && s.instance == instance) {
      s.used = false;
      keyboards_mounted = keyboards_mounted - 1;

      // Release every key so nothing stays stuck on the iPad.
      hid_keyboard_report_t empty = {};
      queue_try_add(&kbd_queue, &empty);
      break;
    }
  }
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *report, uint16_t len) {
  if (tuh_hid_interface_protocol(dev_addr, instance) == HID_ITF_PROTOCOL_KEYBOARD) {
    if (len >= sizeof(hid_keyboard_report_t)) {
      if (!queue_try_add(&kbd_queue, report)) {
        Serial.printf("fibula: report queue full, dropped\r\n");
      }
      report_count = report_count + 1;
    } else {
      Serial.printf("fibula: short keyboard report len=%u\r\n", len);
    }
  }

  // Keep listening.
  tuh_hid_receive_report(dev_addr, instance);
}

}  // extern "C"
