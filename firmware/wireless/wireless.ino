// fibula wireless (XIAO ESP32S3)
//
//   keyboard --Bluetooth LE--> XIAO ESP32S3 --USB-C (power + USB keyboard)--> Mac / iPad
//
// Receives report-protocol input reports from a Bluetooth LE keyboard (tested: HHKB Professional
// HYBRID Type-S), runs them through the shared keymap engine (firmware/libraries/fibula_core)
// and sends them to the host as a USB keyboard. config.txt lives on the "FIBULA" USB drive
// (hidden by default; Left Ctrl + Left Shift + Esc shows it), same as the wired version.
//
// Pairing: put the keyboard in pairing mode. When it asks for a passkey, type 123456 then
// Enter on the keyboard (the ESP32 has no display, so the passkey is fixed).
// The bond is stored in flash; afterwards the keyboard reconnects on its own.
//
// Serial (USB CDC) commands: "c" = forget all bonds, "d" = log every report.
//
// Build: board "XIAO_ESP32S3", USB Mode "USB-OTG (TinyUSB)", USB CDC On Boot "Enabled",
//        libraries NimBLE-Arduino 2.x and fibula_core (--libraries firmware/libraries).

// USB Mode "USB-OTG (TinyUSB)" -> USB keyboard. "Hardware CDC" -> serial only (debug build).
#if ARDUINO_USB_MODE == 0
#define FIBULA_USB_HID 1
#include "USB.h"
#include "USBHIDKeyboard.h"
#else
#define FIBULA_USB_HID 0
#include "class/hid/hid.h"
#endif
#include <NimBLEDevice.h>
#include "keymap.h"
#if FIBULA_USB_HID
#include "config_drive_esp32.h"
#endif

static const uint32_t PASSKEY = 123456;
static const NimBLEUUID HID_SERVICE((uint16_t)0x1812);
static const NimBLEUUID PROTOCOL_MODE((uint16_t)0x2A4E);
static const NimBLEUUID REPORT((uint16_t)0x2A4D);
static const NimBLEUUID DEVICE_INFO((uint16_t)0x180A);
static const NimBLEUUID PNP_ID((uint16_t)0x2A50);
static volatile uint16_t kbd_vid = 0, kbd_pid = 0;
static volatile bool kbd_changed = false;

// XIAO ESP32S3 user LED (orange), active LOW. On = keyboard connected.
static const uint8_t LED_PIN = LED_BUILTIN;

#if FIBULA_USB_HID
USBHIDKeyboard usb_kbd;
#endif

static NimBLEClient *client = nullptr;
static NimBLEAddress target;
static volatile bool have_target = false;
static volatile bool connected = false;
static bool debug_rx = false;  // serial "d": log every report and every named device seen
struct RxItem {
  uint16_t handle;
  uint8_t len;
  uint8_t data[16];
};
static QueueHandle_t kbd_queue;  // BLE task -> loop : RxItem
static volatile uint32_t rx_count = 0, tx_count = 0;

class ScanCB : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *dev) override {
    const bool hid = dev->isAdvertisingService(HID_SERVICE);
    const bool bonded = NimBLEDevice::isBonded(dev->getAddress());
    if (debug_rx && dev->haveName()) {  // "d": list every named device, to find keyboards that don't advertise HID
      Serial.printf("fibula: seen %s name=\"%s\" hid=%d appearance=0x%04x rssi=%d\r\n", dev->getAddress().toString().c_str(),
                    dev->getName().c_str(), hid, dev->haveAppearance() ? dev->getAppearance() : 0, dev->getRSSI());
    }
    if (!hid && !bonded) return;
    Serial.printf("fibula: found %s name=\"%s\" hid=%d bonded=%d rssi=%d\r\n", dev->getAddress().toString().c_str(),
                  dev->getName().c_str(), hid, bonded, dev->getRSSI());
    target = dev->getAddress();
    have_target = true;
    NimBLEDevice::getScan()->stop();
  }
};

class ClientCB : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient *c) override { Serial.printf("fibula: connected\r\n"); }
  void onDisconnect(NimBLEClient *c, int reason) override {
    Serial.printf("fibula: disconnected reason=0x%x\r\n", reason);
    connected = false;
    RxItem empty = {};  // release every key on the host
    empty.len = 8;
    xQueueSend(kbd_queue, &empty, 0);
  }
  uint32_t onPassKeyDisplay(NimBLEConnInfo &info) override {
    Serial.printf("fibula: type %06lu then Enter on the keyboard\r\n", (unsigned long)PASSKEY);
    return PASSKEY;
  }
  void onConfirmPasskey(NimBLEConnInfo &info, uint32_t pin) override {
    NimBLEDevice::injectConfirmPasskey(info, true);
  }
  bool onConnParamsUpdateRequest(NimBLEClient *c, const ble_gap_upd_params *p) override {
    Serial.printf("fibula: conn params request itvl=%u-%u latency=%u timeout=%u\r\n", p->itvl_min, p->itvl_max, p->latency,
                  p->supervision_timeout);
    return true;
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    Serial.printf("fibula: auth complete encrypted=%d bonded=%d\r\n", info.isEncrypted(), info.isBonded());
  }
};

static ScanCB scan_cb;
static ClientCB client_cb;

// Runs in the NimBLE host task: only hand the report over.
static void on_report(NimBLERemoteCharacteristic *ch, uint8_t *data, size_t len, bool notify) {
  RxItem it = {};
  it.handle = ch->getHandle();
  it.len = len > sizeof(it.data) ? sizeof(it.data) : len;
  memcpy(it.data, data, it.len);
  rx_count = rx_count + 1;
  xQueueSend(kbd_queue, &it, 0);  // no Serial here: never block the BLE host task
}

static bool connect_keyboard() {
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&client_cb, false);
    client->setConnectionParams(6, 12, 0, 200);  // 7.5-15 ms interval, 2 s supervision timeout
    client->setConnectTimeout(5000);
  }
  bool ok = false;
  for (int attempt = 1; attempt <= 3 && !ok; attempt++) {
    delay(200);  // let the scan stop completely
    Serial.printf("fibula: connecting %s try %d\r\n", target.toString().c_str(), attempt);
    ok = client->connect(target);
    if (!ok) Serial.printf("fibula: connect failed err=%d\r\n", client->getLastError());
  }
  if (!ok) return false;
  if (!client->secureConnection()) {
    Serial.printf("fibula: pairing/encryption failed\r\n");
    client->disconnect();
    return false;
  }
  // Vendor / product ID (Device Information > PnP ID) so per-keyboard settings can apply.
  NimBLERemoteService *dis = client->getService(DEVICE_INFO);
  NimBLERemoteCharacteristic *pnp = dis ? dis->getCharacteristic(PNP_ID) : nullptr;
  if (pnp) {
    NimBLEAttValue v = pnp->readValue();  // source(1) vid(2) pid(2) version(2), little endian
    if (v.size() >= 5) {
      const uint8_t *d = v.data();
      kbd_vid = d[1] | (d[2] << 8);
      kbd_pid = d[3] | (d[4] << 8);
    }
  }
  Serial.printf("fibula: keyboard vid=%04x pid=%04x\r\n", kbd_vid, kbd_pid);
  kbd_changed = true;

  NimBLERemoteService *svc = client->getService(HID_SERVICE);
  if (!svc) {
    Serial.printf("fibula: no HID service\r\n");
    client->disconnect();
    return false;
  }
  // Discover every characteristic (and their descriptors) first, like the probe that worked.
  for (auto *ch : svc->getCharacteristics(true)) {
    Serial.printf("fibula: char %s h=%u notify=%d\r\n", ch->getUUID().toString().c_str(), ch->getHandle(), ch->canNotify());
  }
  // Boot protocol: standard 8-byte reports, same as the wired version.
  // Report protocol (what Mac/iPad use). HHKB HYBRID stops sending after a few reports in
  // boot protocol, so boot protocol is not used. Listen on every notifying Report
  // characteristic; the keyboard input report is the 8-byte one.
  NimBLERemoteCharacteristic *pm = svc->getCharacteristic(PROTOCOL_MODE);
  if (pm) {
    const uint8_t one = 1;
    pm->writeValue(&one, 1, false);
  }
  int subs = 0;
  for (auto *ch : svc->getCharacteristics()) {
    if (ch->getUUID() == REPORT && ch->canNotify() && ch->subscribe(true, on_report)) subs++;
  }
  Serial.printf("fibula: report protocol, %d report characteristics subscribed\r\n", subs);
  Serial.printf("fibula: keyboard ready\r\n");
  connected = true;
  return true;
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);
  kbd_queue = xQueueCreate(64, sizeof(RxItem));

  Serial.begin(115200);
  keymap::begin();
#if FIBULA_USB_HID
  config_drive::begin();  // before USB.begin(): adds the mass storage interface
  USB.manufacturerName("fibula");
  USB.productName("fibula wireless");
  usb_kbd.begin();
  USB.begin();
#endif

  NimBLEDevice::init("fibula");
  NimBLEDevice::setSecurityAuth(true, true, true);  // bond, MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEDevice::setSecurityPasskey(PASSKEY);
  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scan_cb, false);
  scan->setActiveScan(true);
}

static void pump_keys() {
  const uint32_t now = millis();
  hid_keyboard_report_t r;
  RxItem it;
  while (xQueueReceive(kbd_queue, &it, 0) == pdTRUE) {
    if (debug_rx) {
      Serial.printf("fibula: %lu rx h=%u len=%u :", (unsigned long)now, it.handle, it.len);
      for (uint8_t i = 0; i < it.len; i++) Serial.printf(" %02x", it.data[i]);
      Serial.printf("\r\n");
    }
    // 8 bytes = keyboard input report (modifiers, reserved, 6 keys). Other reports of the
    // keyboard (1 byte on HHKB: consumer / system keys) are ignored for now.
    if (it.len == 8) {
      memcpy(&r, it.data, sizeof(r));
      keymap::feed(&r, now);
    }
  }
  if (kbd_changed) {
    kbd_changed = false;
    keymap::set_keyboard(kbd_vid, kbd_pid);
  }
  keymap::tick(now);
  while (keymap::pop(&r)) {
#if FIBULA_USB_HID
    usb_kbd.sendReport((KeyReport *)&r);  // same 8-byte layout
#endif
    tx_count = tx_count + 1;
  }
}

void loop() {
  if (Serial.available()) {
    const int c = Serial.read();
    if (c == 'c') {
      NimBLEDevice::deleteAllBonds();
      Serial.printf("fibula: bonds cleared\r\n");
    } else if (c == 'd') {
      debug_rx = !debug_rx;
      Serial.printf("fibula: report log %s\r\n", debug_rx ? "on" : "off");
    }
  }

  pump_keys();
#if FIBULA_USB_HID
  config_drive::task();
  if (keymap::drive_toggle_requested) {
    keymap::drive_toggle_requested = false;
    config_drive::set_visible(!config_drive::visible);
  }
  // LED: fast blink = FIBULA drive shown, on = keyboard connected
  if (config_drive::visible) digitalWrite(LED_PIN, (millis() / 150) % 2 ? LOW : HIGH);
  else
#endif
    digitalWrite(LED_PIN, connected ? LOW : HIGH);

  static uint32_t last_beat = 0;
  if (millis() - last_beat >= 5000) {
    last_beat = millis();
    int rssi = 0, itvl = 0, lat = 0;
    if (connected && client) {
      rssi = client->getRssi();
      NimBLEConnInfo ci = client->getConnInfo();
      itvl = ci.getConnInterval();
      lat = ci.getConnLatency();
    }
    Serial.printf("fibula: %lu alive connected=%d rx=%lu tx=%lu rssi=%d itvl=%d latency=%d\r\n", (unsigned long)millis(),
                  connected, (unsigned long)rx_count, (unsigned long)tx_count, rssi, itvl, lat);
  }

  if (connected) {
    delay(1);
    return;
  }
  if (have_target) {
    have_target = false;
    if (connect_keyboard()) return;
  }
  NimBLEScan *scan = NimBLEDevice::getScan();
  if (!scan->isScanning()) scan->start(5000, false, true);
  delay(5);
}
