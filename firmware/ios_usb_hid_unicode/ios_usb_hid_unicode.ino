// SPDX-License-Identifier: GPL-3.0-or-later
// ESP32-S3 USB-OTG to target, 115200 UART0 to controller. No BLE stack.
#include <Arduino.h>
#include <USB.h>
#include <USBHID.h>
#include <tusb.h>
#include "protocol.h"

#if ARDUINO_USB_MODE || ARDUINO_USB_CDC_ON_BOOT
#error "Use USB-OTG (TinyUSB) with CDC On Boot disabled."
#endif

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
static const uint8_t reportMap[] = {
  TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(10)),
  HID_UNICODE_ARRAY_DESC(11,1),
  HID_UNICODE_ARRAY_DESC(12,2),
};

static USBHID hid;

class WiredDevice : public USBHIDDevice {
 public:
  uint16_t _onGetDescriptor(uint8_t *buffer) override {
    memcpy(buffer, reportMap, sizeof(reportMap));
    return sizeof(reportMap);
  }

} device;

static bool configured, online;
static uint32_t sent, failed;
static uint8_t releaseId, releaseSize;
static char line[256];
static size_t used;
static bool discard;

static bool mounted() {
  return configured && tud_mounted() && !tud_suspended();
}

static bool transmit(uint8_t id, const uint8_t *data, uint8_t size) {
  if (mounted() && hid.ready() && hid.SendReport(id, data, size, 60)) {
    ++sent;
    return true;
  }
  ++failed;
  return false;
}

static bool releasePending() {
  static const uint8_t zero[8] = {};
  if (releaseId && !transmit(releaseId, zero, releaseSize)) return false;
  releaseId = 0;
  return true;
}

// Never replay a press. Block further input until any uncertain press is released.
static bool emitReport(uint8_t id, const uint8_t *data, uint8_t size, unsigned hold) {
  if (releaseId || !size || size > 8) return false;
  if (!hold) return transmit(id, data, size);
  releaseId = id;
  releaseSize = size;
  bool ok = transmit(id, data, size);
  if (ok) delay(hold);
  bool up = releasePending();
  delay(15);
  return ok && up;
}

void setup() {
  Serial0.begin(115200);

  if (!USBHID::addDevice(&device, sizeof(reportMap))) {
    Serial0.println("ERR descriptor");
    return;
  }
  hid.begin();
  USB.productName("iHIDCore USB Unicode");
  configured = USB.begin();
  if (!configured) Serial0.println("ERR USB");
}

static void dispatch() {
  if (!strcmp(line, "s")) {
    Serial0.printf("usb=%d pending=%u sent=%lu fail=%lu\n", mounted(), releaseId,
                   (unsigned long)sent, (unsigned long)failed);

  } else if (!mounted()) Serial0.println("ERR offline");
  else if (releaseId) Serial0.println("ERR release pending");
  else Serial0.println(command(line, emitReport));
}

void loop() {
  bool ready = mounted();
  if (ready != online) {
    online = ready;
    used = 0;
    discard = false;
    for (int n = Serial0.available(); n > 0; --n) Serial0.read();
    Serial0.println(online ? "USB mounted" : "USB unavailable");
  }
  if (online && releaseId && hid.ready()) {
    if (releasePending()) Serial0.println("OK released");
    else delay(10);
  }

  for (int i=0; i<128 && Serial0.available(); ++i) {
    int c = Serial0.read();
    if (c == '\r' || c == '\n') {
      if (discard) Serial0.println("ERR line");
      else if (used) {
        line[used] = 0;
        dispatch();
      }
      used = 0;
      discard = false;
      break;
    }
    if (c < 32 || c == 127 || used >= sizeof(line)-1) discard = true;
    else if (!discard) line[used++] = char(c);
  }
  delay(1);
}
