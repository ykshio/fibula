// fibula wireless (XIAO ESP32S3)
//
//   keyboard --Bluetooth LE--> XIAO ESP32S3 --USB-C (power + USB keyboard)--> Mac / iPad
//
// Receives boot-protocol reports from a Bluetooth LE keyboard (tested: HHKB Professional
// HYBRID Type-S), runs them through the shared keymap engine (firmware/libraries/fibula_core)
// and sends them to the host as a USB keyboard. No config drive yet: keys pass through.
//
// Pairing: put the keyboard in pairing mode. When it asks for a passkey, type 123456 then
// Enter on the keyboard (the ESP32 has no display, so the passkey is fixed).
// The bond is stored in flash; afterwards the keyboard reconnects on its own.
//
// Serial (USB CDC) commands: "c" = forget all bonds.
//
// Build: board "XIAO_ESP32S3", USB Mode "USB-OTG (TinyUSB)", USB CDC On Boot "Enabled",
//        libraries NimBLE-Arduino 2.x and fibula_core (--libraries firmware/libraries).

#include "USB.h"
#include "USBHIDKeyboard.h"
#include <NimBLEDevice.h>
#include "keymap.h"

static const uint32_t PASSKEY = 123456;
static const NimBLEUUID HID_SERVICE((uint16_t)0x1812);
static const NimBLEUUID PROTOCOL_MODE((uint16_t)0x2A4E);
static const NimBLEUUID BOOT_KBD_INPUT((uint16_t)0x2A22);
static const NimBLEUUID REPORT((uint16_t)0x2A4D);

// XIAO ESP32S3 user LED (orange), active LOW. On = keyboard connected.
static const uint8_t LED_PIN = LED_BUILTIN;

USBHIDKeyboard usb_kbd;

static NimBLEClient *client = nullptr;
static NimBLEAddress target;
static volatile bool have_target = false;
static volatile bool connected = false;
static QueueHandle_t kbd_queue;  // BLE task -> loop : hid_keyboard_report_t

class ScanCB : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *dev) override {
    const bool hid = dev->isAdvertisingService(HID_SERVICE);
    const bool bonded = NimBLEDevice::isBonded(dev->getAddress());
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
    hid_keyboard_report_t empty = {};  // release every key on the host
    xQueueSend(kbd_queue, &empty, 0);
  }
  uint32_t onPassKeyDisplay(NimBLEConnInfo &info) override {
    Serial.printf("fibula: type %06lu then Enter on the keyboard\r\n", (unsigned long)PASSKEY);
    return PASSKEY;
  }
  void onConfirmPasskey(NimBLEConnInfo &info, uint32_t pin) override {
    NimBLEDevice::injectConfirmPasskey(info, true);
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    Serial.printf("fibula: auth complete encrypted=%d bonded=%d\r\n", info.isEncrypted(), info.isBonded());
  }
};

static ScanCB scan_cb;
static ClientCB client_cb;

// Runs in the NimBLE host task: only hand the report over.
static void on_report(NimBLERemoteCharacteristic *ch, uint8_t *data, size_t len, bool notify) {
  if (len < sizeof(hid_keyboard_report_t)) return;
  hid_keyboard_report_t r;
  memcpy(&r, data, sizeof(r));
  if (xQueueSend(kbd_queue, &r, 0) != pdTRUE) Serial.printf("fibula: report queue full\r\n");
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
  NimBLERemoteService *svc = client->getService(HID_SERVICE);
  if (!svc) {
    Serial.printf("fibula: no HID service\r\n");
    client->disconnect();
    return false;
  }
  // Boot protocol: standard 8-byte reports, same as the wired version.
  NimBLERemoteCharacteristic *pm = svc->getCharacteristic(PROTOCOL_MODE);
  NimBLERemoteCharacteristic *bk = svc->getCharacteristic(BOOT_KBD_INPUT);
  bool boot = false;
  if (pm && bk) {
    const uint8_t zero = 0;
    pm->writeValue(&zero, 1, false);
    boot = bk->subscribe(true, on_report);
  }
  if (!boot) {
    Serial.printf("fibula: keyboard has no boot protocol; not supported yet\r\n");
    client->disconnect();
    return false;
  }
  Serial.printf("fibula: keyboard ready\r\n");
  connected = true;
  return true;
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);
  kbd_queue = xQueueCreate(64, sizeof(hid_keyboard_report_t));

  USB.manufacturerName("fibula");
  USB.productName("fibula wireless");
  usb_kbd.begin();
  USB.begin();
  Serial.begin(115200);

  keymap::begin();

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
  while (xQueueReceive(kbd_queue, &r, 0) == pdTRUE) keymap::feed(&r, now);
  keymap::tick(now);
  while (keymap::pop(&r)) usb_kbd.sendReport((KeyReport *)&r);  // same 8-byte layout
}

void loop() {
  if (Serial.available() && Serial.read() == 'c') {
    NimBLEDevice::deleteAllBonds();
    Serial.printf("fibula: bonds cleared\r\n");
  }

  pump_keys();
  digitalWrite(LED_PIN, connected ? LOW : HIGH);

  static uint32_t last_beat = 0;
  if (millis() - last_beat >= 5000) {
    last_beat = millis();
    Serial.printf("fibula: alive connected=%d bonds=%d\r\n", connected, NimBLEDevice::getNumBonds());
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
