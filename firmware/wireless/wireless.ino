// fibula wireless - step 1: Bluetooth LE keyboard probe (XIAO ESP32S3)
//
//   keyboard --Bluetooth LE--> XIAO ESP32S3 --USB-C (power + serial log)--> Mac
//
// Purpose: find out whether the ESP32-S3 can pair with the keyboard (HHKB Professional
// HYBRID Type-S) and receive key reports. Reports are only printed to USB serial;
// forwarding them as a USB keyboard is the next step.
//
// Pairing: put the keyboard in pairing mode. If it asks for a passkey, type 123456 then
// Enter on the keyboard (the ESP32 has no display, so the passkey is fixed).
// The bond is stored in flash; afterwards the keyboard reconnects on its own.
//
// Serial commands: "c" = forget all bonds.
//
// Build: board "XIAO_ESP32S3", USB Mode "Hardware CDC and JTAG", library NimBLE-Arduino 2.x.

#include <NimBLEDevice.h>

static const uint32_t PASSKEY = 123456;
static const NimBLEUUID HID_SERVICE((uint16_t)0x1812);
static const NimBLEUUID PROTOCOL_MODE((uint16_t)0x2A4E);
static const NimBLEUUID BOOT_KBD_INPUT((uint16_t)0x2A22);
static const NimBLEUUID REPORT((uint16_t)0x2A4D);

static NimBLEClient *client = nullptr;
static NimBLEAddress target;
static volatile bool have_target = false;
static volatile bool connected = false;

static void print_hex(const uint8_t *d, size_t n) {
  for (size_t i = 0; i < n; i++) Serial.printf("%02x ", d[i]);
}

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
  }
  uint32_t onPassKeyDisplay(NimBLEConnInfo &info) override {
    Serial.printf("fibula: type %06lu then Enter on the keyboard\r\n", (unsigned long)PASSKEY);
    return PASSKEY;
  }
  void onConfirmPasskey(NimBLEConnInfo &info, uint32_t pin) override {
    Serial.printf("fibula: numeric comparison %06lu -> accept\r\n", (unsigned long)pin);
    NimBLEDevice::injectConfirmPasskey(info, true);
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    Serial.printf("fibula: auth complete encrypted=%d bonded=%d\r\n", info.isEncrypted(), info.isBonded());
  }
};

static ScanCB scan_cb;
static ClientCB client_cb;

static void on_report(NimBLERemoteCharacteristic *ch, uint8_t *data, size_t len, bool notify) {
  Serial.printf("fibula: report h=%u len=%u : ", ch->getHandle(), (unsigned)len);
  print_hex(data, len);
  Serial.printf("\r\n");
}

static bool connect_keyboard() {
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&client_cb, false);
    client->setConnectionParams(6, 12, 0, 200);  // 7.5-15 ms interval, 2 s timeout
  }
  client->setConnectTimeout(5000);
  bool ok = false;
  for (int attempt = 1; attempt <= 3 && !ok; attempt++) {
    delay(200);  // let the scan stop completely
    Serial.printf("fibula: connecting %s (type %u) try %d\r\n", target.toString().c_str(), target.getType(), attempt);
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
  for (auto *ch : svc->getCharacteristics(true)) {
    Serial.printf("fibula: char %s h=%u notify=%d\r\n", ch->getUUID().toString().c_str(), ch->getHandle(), ch->canNotify());
  }

  // Ask for boot protocol so reports are the standard 8 bytes (same as the wired version).
  bool boot = false;
  NimBLERemoteCharacteristic *pm = svc->getCharacteristic(PROTOCOL_MODE);
  NimBLERemoteCharacteristic *bk = svc->getCharacteristic(BOOT_KBD_INPUT);
  if (pm && bk) {
    const uint8_t zero = 0;
    pm->writeValue(&zero, 1, false);
    boot = bk->subscribe(true, on_report);
  }
  Serial.printf("fibula: boot protocol %s\r\n", boot ? "ok" : "not available, using report protocol");
  if (!boot) {
    for (auto *ch : svc->getCharacteristics()) {
      if (ch->getUUID() == REPORT && ch->canNotify()) ch->subscribe(true, on_report);
    }
  }
  connected = true;
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.printf("fibula wireless probe\r\n");

  NimBLEDevice::init("fibula");
  NimBLEDevice::setSecurityAuth(true, true, true);  // bond, MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEDevice::setSecurityPasskey(PASSKEY);
  Serial.printf("fibula: %d bonded device(s)\r\n", NimBLEDevice::getNumBonds());

  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scan_cb, false);
  scan->setActiveScan(true);
}

void loop() {
  if (Serial.available() && Serial.read() == 'c') {
    NimBLEDevice::deleteAllBonds();
    Serial.printf("fibula: bonds cleared\r\n");
  }
  if (connected) {
    delay(10);
    return;
  }
  if (have_target) {
    have_target = false;
    if (connect_keyboard()) return;
    delay(500);
  }
  NimBLEScan *scan = NimBLEDevice::getScan();
  if (!scan->isScanning()) {
    Serial.printf("fibula: scanning (put the keyboard in pairing mode)\r\n");
    scan->start(5000, false, true);
  }
  delay(50);
}
