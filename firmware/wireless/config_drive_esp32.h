// fibula wireless - config drive (ESP32-S3)
//
// Same behaviour as the wired version (firmware/passthrough/config_drive.h):
// - the "ffat" flash partition (see partitions.csv) holds a FAT volume with config.txt
// - it is exposed as a USB drive "FIBULA", hidden by default ("no medium", so unplugging
//   does not trigger macOS' unsafe-removal warning)
// - Left Ctrl + Left Shift + Esc toggles it, ejecting it hides it again
// - once the host has stopped writing for RELOAD_QUIET_MS, the volume is remounted and
//   config.txt is re-read
//
// The volume sits on ESP-IDF wear levelling with 4096-byte sectors; the USB drive uses the
// same 4096-byte blocks so host and firmware see an identical FAT.

#pragma once

#include "USBMSC.h"
#include "esp_vfs_fat.h"
#include "wear_levelling.h"
#include "ff.h"

namespace config_drive {

static const uint32_t RELOAD_QUIET_MS = 1500;
static const char *MOUNT = "/cfg";
static const char *CONFIG_PATH = "/cfg/config.txt";
static const char *PARTITION = "ffat";

static USBMSC msc;
static wl_handle_t wl = WL_INVALID_HANDLE;
static uint32_t sector_size = 4096;
static volatile uint32_t last_write_ms = 0;
static volatile bool host_wrote = false;
static bool visible = false;
static bool mounted = false;

static const char DEFAULT_CONFIG[] =
    "fibula 1\r\n"
    "# fibula config. Generate it with the web UI and save it to the FIBULA drive.\r\n"
    "# With no rules, keys pass through unchanged.\r\n";

// Partial-sector write buffer (TinyUSB may split a block into several chunks).
static uint8_t *sec_buf = nullptr;
static int64_t sec_lba = -1;

static int32_t msc_read(uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize) {
  if ((int64_t)lba == sec_lba) {
    memcpy(buffer, sec_buf + offset, bufsize);
  } else if (wl_read(wl, (size_t)lba * sector_size + offset, buffer, bufsize) != ESP_OK) {
    return -1;
  }
  return bufsize;
}

static int32_t msc_write(uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize) {
  if ((int64_t)lba != sec_lba) {
    if (wl_read(wl, (size_t)lba * sector_size, sec_buf, sector_size) != ESP_OK) return -1;
    sec_lba = lba;
  }
  memcpy(sec_buf + offset, buffer, bufsize);
  if (offset + bufsize >= sector_size) {
    const size_t addr = (size_t)lba * sector_size;
    if (wl_erase_range(wl, addr, sector_size) != ESP_OK || wl_write(wl, addr, sec_buf, sector_size) != ESP_OK) {
      sec_lba = -1;
      return -1;
    }
    sec_lba = -1;
  }
  last_write_ms = millis();
  host_wrote = true;
  return bufsize;
}

static void set_visible(bool v) {
  visible = v;
  msc.mediaPresent(v);
  Serial.printf("fibula: config drive %s\r\n", v ? "shown" : "hidden");
}

static bool msc_start_stop(uint8_t power_condition, bool start, bool load_eject) {
  (void)power_condition;
  if (load_eject && !start) {  // ejected by the host
    visible = false;
    msc.mediaPresent(false);
  }
  return true;
}

// Minimal reader over FILE* for keymap::load().
struct FileReader {
  FILE *fp;
  bool available() {
    const int c = fgetc(fp);
    if (c == EOF) return false;
    ungetc(c, fp);
    return true;
  }
  int read() { return fgetc(fp); }
  size_t readBytesUntil(char term, char *buf, size_t n) {
    size_t i = 0;
    int c;
    while (i < n && (c = fgetc(fp)) != EOF && c != term) buf[i++] = (char)c;
    return i;
  }
};

static void load_config() {
  FILE *fp = fopen(CONFIG_PATH, "r");
  if (!fp) {
    Serial.printf("fibula: %s not found\r\n", CONFIG_PATH);
    return;
  }
  FileReader r{fp};
  keymap::load(r);
  fclose(fp);
}

static bool mount(bool format_if_needed) {
  esp_vfs_fat_mount_config_t mc = {};
  mc.format_if_mount_failed = format_if_needed;
  mc.max_files = 4;
  mc.allocation_unit_size = 0;
  const esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(MOUNT, PARTITION, &mc, &wl);
  mounted = err == ESP_OK;
  if (!mounted) Serial.printf("fibula: FAT mount failed (%s)\r\n", esp_err_to_name(err));
  return mounted;
}

static void unmount() {
  if (mounted) esp_vfs_fat_spiflash_unmount_rw_wl(MOUNT, wl);
  mounted = false;
}

// Call from setup() before USB.begin().
static void begin() {
  sec_buf = (uint8_t *)malloc(4096);
  if (!mount(true)) return;  // formats a blank partition on first boot
  sector_size = wl_sector_size(wl);

  char label[24] = {};
  if (f_getlabel("", label, nullptr) == FR_OK && strcmp(label, "FIBULA") != 0) f_setlabel("FIBULA");

  FILE *fp = fopen(CONFIG_PATH, "r");
  if (fp) {
    fclose(fp);
  } else if ((fp = fopen(CONFIG_PATH, "w"))) {
    fwrite(DEFAULT_CONFIG, 1, sizeof(DEFAULT_CONFIG) - 1, fp);
    fclose(fp);
  }

  msc.vendorID("fibula");
  msc.productID("config drive");
  msc.productRevision("1.0");
  msc.onRead(msc_read);
  msc.onWrite(msc_write);
  msc.onStartStop(msc_start_stop);
  msc.mediaPresent(false);  // hidden until the hotkey
  msc.begin(wl_size(wl) / sector_size, sector_size);

  load_config();
}

// Call from loop(): re-reads config.txt once the host has finished writing.
static void task() {
  if (!host_wrote || millis() - last_write_ms < RELOAD_QUIET_MS) return;
  host_wrote = false;
  unmount();  // drop FatFs caches so the host's changes are seen
  if (!mount(false)) return;  // never format what the user just wrote
  load_config();
}

}  // namespace config_drive
