// Copyright (C) 2026 chenshaorong0118
// SPDX-License-Identifier: GPL-3.0-or-later
//
// ESP32 HID Unicode (0x10) v2 — Edge-case & throughput probe for iOS (BLE + USB)
//
// Report IDs:
//   BLE 1 / USB 10: Standard Keyboard (0x07) — baseline anchor + Enter/Tab
//   BLE 2 / USB 11: Unicode (0x10) 1-slot 16-bit Array (0x0000..0xFFFF)
//   BLE 3 / USB 12: Unicode (0x10) 2-slot 16-bit Array (for simultaneous UTF-16 surrogate pair test)
//   BLE 4 / USB 13: Consumer Control (0x0C) — Eject / Globe

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include "nimble/nimble/host/include/host/ble_hs.h"
#include <esp_mac.h>
#include "USB.h"
#include "USBHID.h"
#include "tusb.h"

#define HID_UNICODE_ARRAY_DESC(rid, count) \
  0x05, 0x01,                    /* Usage Page (Generic Desktop) */ \
  0x09, 0x06,                    /* Usage (Keyboard) */ \
  0xA1, 0x01,                    /* Collection (Application) */ \
  0x85, (rid),                   /*   Report ID */ \
  0x05, 0x10,                    /*   Usage Page (Unicode) */ \
  0x15, 0x00,                    /*   Logical Minimum (0) */ \
  0x27, 0xFF, 0xFF, 0x00, 0x00,  /*   Logical Maximum (65535) */ \
  0x19, 0x00,                    /*   Usage Minimum (0x0000) */ \
  0x2A, 0xFF, 0xFF,              /*   Usage Maximum (0xFFFF) */ \
  0x75, 0x10,                    /*   Report Size (16) */ \
  0x95, (count),                 /*   Report Count */ \
  0x81, 0x00,                    /*   Input (Data, Array, Abs) */ \
  0xC0                           /* End Collection */

// ---------------- USB HID ----------------

class UnicodeV2UsbHid : public USBHIDDevice {
public:
  static const uint8_t RID_KBD = 10;
  static const uint8_t RID_UNI1 = 11;
  static const uint8_t RID_UNI2 = 12;

  UnicodeV2UsbHid() { hid_.addDevice(this, sizeof(DESC)); }
  void begin() { hid_.begin(); }

  uint16_t _onGetDescriptor(uint8_t *buf) override {
    memcpy(buf, DESC, sizeof(DESC));
    return sizeof(DESC);
  }

  bool sendKbd(uint8_t mod, uint8_t kc) {
    uint8_t r[8] = {mod, 0, kc, 0, 0, 0, 0, 0};
    return hid_.SendReport(RID_KBD, r, sizeof(r));
  }

  bool sendUni1(uint16_t cp) {
    uint8_t r[2] = {(uint8_t)(cp & 0xFF), (uint8_t)(cp >> 8)};
    return hid_.SendReport(RID_UNI1, r, sizeof(r));
  }

  bool sendUni2(uint16_t a, uint16_t b) {
    uint8_t r[4] = {(uint8_t)(a & 0xFF), (uint8_t)(a >> 8), (uint8_t)(b & 0xFF), (uint8_t)(b >> 8)};
    return hid_.SendReport(RID_UNI2, r, sizeof(r));
  }

private:
  USBHID hid_;
  static constexpr uint8_t DESC[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(RID_KBD)),
    HID_UNICODE_ARRAY_DESC(RID_UNI1, 1),
    HID_UNICODE_ARRAY_DESC(RID_UNI2, 2),
  };
};

static UnicodeV2UsbHid usbHid;

// ---------------- BLE HID ----------------

static NimBLEServer *bleServer = nullptr;
static NimBLEHIDDevice *bleHid = nullptr;
static NimBLECharacteristic *bleIn[4] = {};  // 0:Kbd(1), 1:Uni1(2), 2:Uni2(3), 3:Consumer(4)
static volatile int bleConnHandle = -1;
static volatile bool bleEncrypted = false;

static uint8_t bleReportMap[] = {
  TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(1)),
  HID_UNICODE_ARRAY_DESC(2, 1),
  HID_UNICODE_ARRAY_DESC(3, 2),
  TUD_HID_REPORT_DESC_CONSUMER(HID_REPORT_ID(4)),
};

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &info) override {
    bleConnHandle = info.getConnHandle();
    bleEncrypted = info.isEncrypted();
    Serial.printf("[BLE] connected handle=%d enc=%d\n", bleConnHandle, bleEncrypted);
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    bleConnHandle = info.getConnHandle();
    bleEncrypted = info.isEncrypted();
    Serial.printf("[BLE] auth complete handle=%d enc=%d bonded=%d\n",
                  bleConnHandle, bleEncrypted, info.isBonded());
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &info, int reason) override {
    Serial.printf("[BLE] disconnected reason=%d\n", reason);
    bleConnHandle = -1;
    bleEncrypted = false;
    NimBLEDevice::startAdvertising();
  }
};

static ServerCb serverCb;

static bool bleNotify(int idx, const void *data, size_t len) {
  if (bleConnHandle < 0 || !bleIn[idx]) return false;
  uint32_t start = millis();
  for (;;) {
    os_mbuf *mb = ble_hs_mbuf_from_flat(data, len);
    int rc = mb ? ble_gatts_notify_custom(bleConnHandle, bleIn[idx]->getHandle(), mb) : BLE_HS_ENOMEM;
    if (rc == 0) return true;
    if (rc != BLE_HS_ENOMEM || millis() - start > 100) {
      Serial.printf("[BLE] notify err idx=%d rc=%d\n", idx, rc);
      return false;
    }
    vTaskDelay(1);
  }
}

// ---------------- Unified Sender (BLE or USB) ----------------

struct Transport {
  bool useUsb;

  bool kbd(uint8_t mod, uint8_t kc, int downMs = 20, int upMs = 20) const {
    if (useUsb) {
      bool ok = usbHid.sendKbd(mod, kc);
      if (ok) delay(downMs);
      bool up = usbHid.sendKbd(0, 0);
      delay(upMs);
      return ok && up;
    } else {
      uint8_t down[8] = {mod, 0, kc, 0, 0, 0, 0, 0}, up[8] = {};
      bool ok = bleNotify(0, down, 8);
      if (ok) delay(downMs);
      bool rel = bleNotify(0, up, 8);
      delay(upMs);
      return ok && rel;
    }
  }

  bool uni1Raw(uint16_t cp) const {
    if (useUsb) {
      return usbHid.sendUni1(cp);
    } else {
      uint8_t r[2] = {(uint8_t)(cp & 0xFF), (uint8_t)(cp >> 8)};
      return bleNotify(1, r, 2);
    }
  }

  bool uni1Tap(uint16_t cp, int downMs = 15, int upMs = 15) const {
    bool ok = uni1Raw(cp);
    if (ok) delay(downMs);
    bool rel = uni1Raw(0);
    delay(upMs);
    return ok && rel;
  }

  bool uni2Tap(uint16_t a, uint16_t b, int downMs = 25, int upMs = 25) const {
    if (useUsb) {
      bool ok = usbHid.sendUni2(a, b);
      if (ok) delay(downMs);
      bool rel = usbHid.sendUni2(0, 0);
      delay(upMs);
      return ok && rel;
    } else {
      uint8_t down[4] = {(uint8_t)(a & 0xFF), (uint8_t)(a >> 8), (uint8_t)(b & 0xFF), (uint8_t)(b >> 8)};
      uint8_t up[4] = {};
      bool ok = bleNotify(2, down, 4);
      if (ok) delay(downMs);
      bool rel = bleNotify(2, up, 4);
      delay(upMs);
      return ok && rel;
    }
  }

  // Strict RFC 3629 UTF-8 decoder: rejects overlong, truncated, surrogate, and >U+10FFFF.
  static bool decodeUtf8(const uint8_t *&p, uint32_t &cp) {
    uint8_t b = *p++;
    if (b < 0x80) {
      cp = b;
      return true;
    }
    if (b < 0xC2 || b > 0xF4) return false;
    int n = b < 0xE0 ? 1 : (b < 0xF0 ? 2 : 3);
    cp = b & (uint8_t)(0x3F >> n);
    for (int i = 0; i < n; ++i) {
      uint8_t c = *p;
      if ((c & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (c & 0x3F);
      ++p;
    }
    if (n == 2 && cp < 0x800) return false;
    if (n == 3 && (cp < 0x10000 || cp > 0x10FFFF)) return false;
    if (cp >= 0xD800 && cp <= 0xDFFF) return false;
    return true;
  }

  static bool validateUtf8(const char *s, size_t *unitCount = nullptr) {
    size_t units = 0;
    const uint8_t *p = (const uint8_t *)s;
    while (*p) {
      uint32_t cp = 0;
      if (!decodeUtf8(p, cp)) return false;
      units += (cp <= 0xFFFF) ? 1 : 2;
    }
    if (unitCount) *unitCount = units;
    return true;
  }

  // Decode UTF-8 -> UTF-16 code units and send via Report ID 2 (uni1).
  // Validates the full string before typing anything and stops on the first transport failure.
  // If fastSwitch=true, only send 0x0000 lift between identical consecutive code units (and at end).
  bool sendUtf8(const char *s, int downMs = 15, int upMs = 15, bool fastSwitch = false,
                bool mapNewlineToEnter = false, uint32_t *elapsedMs = nullptr,
                size_t *sentUnits = nullptr, size_t *totalUnits = nullptr) const {
    if (elapsedMs) *elapsedMs = 0;
    if (sentUnits) *sentUnits = 0;
    if (totalUnits) *totalUnits = 0;
    size_t total = 0;
    if (!validateUtf8(s, &total)) return false;
    if (totalUnits) *totalUnits = total;

    uint32_t t0 = millis();
    uint16_t prev = 0;
    size_t sent = 0;
    const uint8_t *p = (const uint8_t *)s;

    auto releaseIfHeld = [&]() {
      if (fastSwitch && prev != 0) {
        uni1Raw(0);
        delay(upMs);
        prev = 0;
      }
    };

    auto emitUnit = [&](uint16_t u) -> bool {
      if (mapNewlineToEnter && u == 0x000A) {
        if (fastSwitch && prev != 0) {
          if (!uni1Raw(0)) return false;
          delay(upMs);
          prev = 0;
        }
        if (!kbd(0, 0x28, downMs, upMs)) return false;
        sent++;
        return true;
      }
      if (fastSwitch) {
        if (prev == u) {
          if (!uni1Raw(0)) return false;
          delay(upMs);
          prev = 0;
        }
        if (!uni1Raw(u)) {
          releaseIfHeld();
          return false;
        }
        delay(downMs);
        prev = u;
      } else {
        if (!uni1Tap(u, downMs, upMs)) return false;
      }
      sent++;
      return true;
    };

    while (*p) {
      uint32_t cp = 0;
      if (!decodeUtf8(p, cp)) {
        releaseIfHeld();
        if (sentUnits) *sentUnits = sent;
        if (elapsedMs) *elapsedMs = millis() - t0;
        return false;
      }
      if (cp <= 0xFFFF) {
        if (!emitUnit((uint16_t)cp)) {
          if (sentUnits) *sentUnits = sent;
          if (elapsedMs) *elapsedMs = millis() - t0;
          return false;
        }
      } else {
        cp -= 0x10000;
        uint16_t hi = (uint16_t)(0xD800 | (cp >> 10));
        uint16_t lo = (uint16_t)(0xDC00 | (cp & 0x3FF));
        if (!emitUnit(hi) || !emitUnit(lo)) {
          releaseIfHeld();
          if (sentUnits) *sentUnits = sent;
          if (elapsedMs) *elapsedMs = millis() - t0;
          return false;
        }
      }
    }
    bool ok = true;
    if (fastSwitch && prev != 0) {
      ok = uni1Raw(0);
      delay(upMs);
    }
    if (sentUnits) *sentUnits = sent;
    if (elapsedMs) *elapsedMs = millis() - t0;
    return ok;
  }
};

// Test 1: Emoji & Surrogate Pairs
static void testEmoji(bool useUsb) {
  Transport tr{useUsb};
  Serial.printf("[%s] Test 1: Emoji & Surrogate Pairs\n", tr.useUsb ? "USB" : "BLE");
  tr.sendUtf8("E1(BMP):", 18, 18);
  tr.sendUtf8("✨✅❤️", 25, 25);
  tr.kbd(0, 0x28);

  tr.sendUtf8("E2(seq-pair):", 18, 18);
  // 🥹 U+1F979 = D83E DD79 sent sequentially on 1-slot
  tr.uni1Tap(0xD83E, 25, 25);
  tr.uni1Tap(0xDD79, 25, 25);
  tr.kbd(0, 0x28);

  tr.sendUtf8("E3(2slot-pair):", 18, 18);
  // 🥹 U+1F979 sent simultaneously in 2-slot array
  tr.uni2Tap(0xD83E, 0xDD79, 30, 30);
  tr.kbd(0, 0x28);

  tr.sendUtf8("E4(zwj):", 18, 18);
  // 👩🏻‍💻 🏳️‍🌈 🇨🇳
  tr.sendUtf8("👩🏻‍💻 🏳️‍🌈 🇨🇳", 25, 25);
  tr.kbd(0, 0x28);
  Serial.println("Done Test 1.");
}

// Test 2: Multilingual, Symbols, Repeated chars, Control chars (\n \r \t)
static void testMultilingualAndCtrl(bool useUsb) {
  Transport tr{useUsb};
  Serial.printf("[%s] Test 2: Multilingual + Repeat + Controls\n", tr.useUsb ? "USB" : "BLE");
  tr.sendUtf8("M1: 简体中文、繁體中文、日本語、한국어、العربية、Русский、हिन्दी", 15, 15);
  tr.kbd(0, 0x28);
  tr.sendUtf8("M2: éüñ ① € ∑ ∫ ≠ → ©", 15, 15);
  tr.kbd(0, 0x28);
  tr.sendUtf8("M3(repeat): 好好好好好 AAAAA 11111", 15, 15);
  tr.kbd(0, 0x28);
  // Test raw Unicode control chars U+000A (\n), U+000D (\r), U+0009 (\t)
  tr.sendUtf8("C1(LF):", 15, 15);
  tr.uni1Tap(0x000A, 20, 20);
  tr.sendUtf8("afterLF | C2(CR):", 15, 15);
  tr.uni1Tap(0x000D, 20, 20);
  tr.sendUtf8("afterCR | C3(TAB):", 15, 15);
  tr.uni1Tap(0x0009, 20, 20);
  tr.sendUtf8("afterTAB", 15, 15);
  tr.kbd(0, 0x28);
  Serial.println("Done Test 2.");
}

// Test 3: Speed / Throughput (48 CJK chars)
static const char *SPEED_STR = "零一二三四五六七八九十百千万亿甲乙丙丁戊己庚辛壬癸子丑寅卯辰巳午未申酉戌亥春夏秋冬东西南北中发白";  // 48 distinct CJK chars

static void testSpeed(bool useUsb) {
  Transport tr{useUsb};
  Serial.printf("[%s] Test 3: Speed benchmark (48 chars each)\n", tr.useUsb ? "USB" : "BLE");

  uint32_t d1 = 0, d2 = 0, d3 = 0, d4 = 0;
  tr.sendUtf8("S1(15+15ms): ", 15, 15);
  tr.sendUtf8(SPEED_STR, 15, 15, false, false, &d1);
  tr.kbd(0, 0x28);

  tr.sendUtf8("S2(8+8ms): ", 15, 15);
  tr.sendUtf8(SPEED_STR, 8, 8, false, false, &d2);
  tr.kbd(0, 0x28);

  tr.sendUtf8("S3(fastSwitch 12ms): ", 15, 15);
  tr.sendUtf8(SPEED_STR, 12, 12, true, false, &d3);
  tr.kbd(0, 0x28);

  tr.sendUtf8("S4(fastSwitch 5ms): ", 15, 15);
  tr.sendUtf8(SPEED_STR, 5, 5, true, false, &d4);
  tr.kbd(0, 0x28);

  Serial.printf("Timings: S1=%lums S2=%lums S3=%lums S4=%lums\n",
                (unsigned long)d1, (unsigned long)d2, (unsigned long)d3, (unsigned long)d4);
}

static void setupBle() {
  NimBLEDevice::init("ESP32-Unicode-v2");
  NimBLEDevice::setMTU(517);
  NimBLEDevice::setPower(9);
  NimBLEDevice::setSecurityAuth(true, false, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);

  uint8_t mac[6], addr[6];
  esp_read_mac(mac, ESP_MAC_BT);
  for (int i = 0; i < 6; i++) addr[i] = mac[5 - i] ^ 0x5B;  // fresh address for v2
  addr[5] |= 0xC0;
  NimBLEDevice::setOwnAddr(addr);
  NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);

  bleServer = NimBLEDevice::createServer();
  bleServer->setCallbacks(&serverCb);

  bleHid = new NimBLEHIDDevice(bleServer);
  bleHid->setReportMap(bleReportMap, sizeof(bleReportMap));
  bleHid->setManufacturer("Unicode PoC v2");
  // Test-only PnP ID (pid.codes 0x1209:0x0001, reserved for private/in-house testing).
  // Do NOT ship commercial hardware with this ID; obtain your own VID/PID (e.g. via USB-IF,
  // Espressif PID allocation, or Bluetooth SIG Company Identifier) before distributing products.
  bleHid->setPnp(0x02, 0x1209, 0x0001, 0x0100);
  bleHid->setHidInfo(0, 3);
  for (int i = 0; i < 4; i++) bleIn[i] = bleHid->getInputReport(i + 1);
  bleHid->getOutputReport(1)->setValue(uint8_t(0));
  bleHid->setBatteryLevel(100);

  uint8_t zero8[8] = {};
  bleIn[0]->setValue(zero8, 8);
  bleIn[1]->setValue(zero8, 2);
  bleIn[2]->setValue(zero8, 4);
  bleIn[3]->setValue(zero8, 2);

  bleHid->startServices();

  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData advData, scanData;
  advData.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  advData.setAppearance(0x03C1);
  advData.addServiceUUID(NimBLEUUID(uint16_t(0x1812)));
  advData.addServiceUUID(NimBLEUUID(uint16_t(0x180F)));
  scanData.setName("ESP32-Unicode-v2");
  adv->setAdvertisementData(advData);
  adv->setScanResponseData(scanData);
  adv->start();
  Serial.printf("[BLE] Advertising as ESP32-Unicode-v2 (map=%u bytes)\n", (unsigned)sizeof(bleReportMap));
}

void setup() {
  pinMode(0, INPUT_PULLUP);
  Serial.begin(115200);
  usbHid.begin();
  USB.begin();
  delay(800);
  Serial.println("\n=== ESP32 HID Unicode (0x10) v2 ===");
  Serial.println("Commands (line): 1=Emoji | 2=MultiLang+Ctrl | 3=Speed | a=All(1+2+3) | w:<utf8> | s=status");
  Serial.println("BOOT button (GPIO0): runs USB test (1+2) after 1s");
  setupBle();
}

static constexpr size_t SERIAL_LINE_LIMIT = 512;
static bool lastBtn = HIGH;
static String lineBuf;
static bool lineInvalid = false;

static void handleLine(String cmd) {
  if (!cmd.startsWith("w:")) cmd.trim();
  if (!cmd.length()) return;
  if (cmd == "s") {
    Serial.printf("[STATUS] bleConn=%d enc=%d\n", bleConnHandle, bleEncrypted);
  } else if (cmd == "1") {
    if (bleConnHandle < 0) { Serial.println("[BLE] Not connected"); return; }
    testEmoji(false);
  } else if (cmd == "2") {
    if (bleConnHandle < 0) { Serial.println("[BLE] Not connected"); return; }
    testMultilingualAndCtrl(false);
  } else if (cmd == "3") {
    if (bleConnHandle < 0) { Serial.println("[BLE] Not connected"); return; }
    testSpeed(false);
  } else if (cmd == "a") {
    if (bleConnHandle < 0) { Serial.println("[BLE] Not connected"); return; }
    testEmoji(false);
    testMultilingualAndCtrl(false);
    testSpeed(false);
  } else if (cmd.startsWith("w:")) {
    if (bleConnHandle < 0) { Serial.println("[ERR] BLE not connected"); return; }
    String txt = cmd.substring(2);
    if (!txt.length()) {
      Serial.println("[ERR] empty text");
      return;
    }
    if (!Transport::validateUtf8(txt.c_str())) {
      Serial.println("[ERR] invalid UTF-8");
      return;
    }
    Transport ble{false};
    uint32_t ms = 0;
    size_t sentUnits = 0, totalUnits = 0;
    if (ble.sendUtf8(txt.c_str(), 12, 12, false, true, &ms, &sentUnits, &totalUnits)) {
      Serial.printf("[BLE] Sent custom text in %lu ms\n", (unsigned long)ms);
    } else {
      Serial.printf("[ERR] BLE send failed (%u/%u UTF-16 units)\n",
                    (unsigned)sentUnits, (unsigned)totalUnits);
    }
  } else {
    Serial.printf("Unknown cmd: %s\n", cmd.c_str());
  }
}

void loop() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (lineInvalid) {
        Serial.println("[ERR] invalid or oversized serial command");
      } else if (lineBuf.length()) {
        handleLine(lineBuf);
      }
      lineBuf = "";
      lineInvalid = false;
    } else if (c == '\0' || lineBuf.length() >= SERIAL_LINE_LIMIT || !lineBuf.concat(c)) {
      lineInvalid = true;
    }
  }

  bool btn = digitalRead(0);
  if (lastBtn == HIGH && btn == LOW) {
    delay(50);
    if (digitalRead(0) == LOW) {
      Serial.println("[BTN] BOOT pressed -> USB test in 1s...");
      delay(1000);
      testEmoji(true);
      testMultilingualAndCtrl(true);
      while (digitalRead(0) == LOW) delay(20);
    }
  }
  lastBtn = btn;
  delay(10);
}

