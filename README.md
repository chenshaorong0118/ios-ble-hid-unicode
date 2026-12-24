# ios-hid-unicode — BLE and USB HID Unicode input for iOS, iPadOS and macOS

[English](README.md) | [简体中文](README.zh-CN.md)

**[Wired USB HID](#wired-usb-hid)** · [Standalone sketch](firmware/ios_usb_hid_unicode/ios_usb_hid_unicode.ino) with separate UART0 control. Device results below are for BLE. USB device testing is pending.

[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25009719.svg)](https://doi.org/10.5281/zenodo.25009719)

> **Part of `iHIDCore`** — *Open-source HID capabilities for Apple devices.*

An ESP32-S3 can send Chinese, Japanese, Korean (CJK), emoji and other Unicode text to a focused text field over Bluetooth Low Energy (BLE HID). The firmware converts UTF-8 text to UTF-16LE code units and sends them using the HID Unicode Usage Page (`0x10`). The iPhone demo requires no companion app, clipboard access, Shortcuts or input method switching.

## Apple platform compatibility

The maintainer reports that the same firmware works on iPhone, iPad and Mac.

| Platform | Evidence in this repository |
| --- | --- |
| iPhone (iOS) | Tested in Apple Notes with Chinese 9-key Pinyin active. See the [demo](assets/demo.mp4) and [screenshot](assets/demo-result.png). |
| iPad (iPadOS) | Maintainer-reported compatibility. No iPad test results documented here. |
| Mac (macOS) | Maintainer-reported compatibility. No Mac test results documented here. |

The emoji, input method and benchmark results below describe the following iPhone setup. Check behavior on your target OS version and app.

> Verified on an unjailbroken **iPhone 17 Pro (iOS 27)** with **ESP32-S3-PICO-1** (`NimBLE-Arduino 2.5.1`, `esp32:esp32 3.3.12`).

---

## Demo

Recorded on an unjailbroken **iPhone 17 Pro (iOS 27)** in Apple Notes **while the Chinese 9-key Pinyin keyboard is active**, over BLE HID (17 s unedited trim; local file in [`assets/demo.mp4`](assets/demo.mp4)):

https://github.com/user-attachments/assets/39b6d37b-4997-4a29-aac7-135f25214bfb

---

## Why This Matters

How can an AI agent, voice dictation device or macro keyboard enter multilingual text on an iPhone, iPad or Mac? The comparison below uses iOS as an example.

### Text input methods on iOS

| Approach | Mechanism | Key Limitations |
| :--- | :--- | :--- |
| **Standard HID Keyboard (`0x07`)** | Send key codes interpreted by the host keyboard layout | CJK and emoji may require an input method. A Pinyin IME can treat letters in URLs as composition input. |
| **Shortcuts + Clipboard Paste** | Copy via Shortcut/AssistiveTouch, then `Cmd+V` | Mutates user clipboard, needs accessibility triggers, suffers focus/banner/latency issues |
| **Custom iOS Keyboard Extension** | Companion app + App Group + `insertText()` | Requires installation and keyboard selection. A hardware keyboard can hide the onscreen keyboard. |
| **This PoC: HID Unicode (`0x10`)** | **29-byte HID descriptor sending UTF-16 code units** | **In the iPhone demo, text bypassed Pinyin composition. Peak sender pacing was 195.9 CJK chars/s** |

### Why Has This Been Overlooked?
The USB-IF HID Usage Tables define `Usage Page 0x10` (Unicode) around historical 16-bit UCS-2 code points, and **Windows and Linux (`evdev`) generally do not translate it into text input**, so most cross-platform keyboard projects (such as QMK) dismissed it.

In the iPhone test, Apple Notes displayed supplementary characters sent as sequential **UTF-16 surrogate pairs** and emoji joined with zero-width joiners (**ZWJ**). These results depend on how the host processes the sequence.

---

## Architecture & Use Cases

```mermaid
flowchart LR
    A["UTF-8 Text<br/>(CJK / Emoji / URL / Multiline)"] --> B["ESP32-S3<br/>UTF-8 → UTF-16 Code Units"]
    B -->|"BLE HID Report (Usage Page 0x10)<br/>29-byte 1-slot 16-bit Array"| C["Apple device<br/>iPhone / iPad / Mac"]
    C --> D["Focused text field"]
```

### Practical Applications
- **AI agents (Computer Use)** can pair the 29-byte Unicode report descriptor with BLE HID touch, mouse or keyboard controls to enter multilingual text.
- **Voice dictation devices** can send transcribed text to a focused editor such as Apple Notes.
- **Macro keyboards** can send URLs, code snippets and symbols (`€ ∑ ≠ →`). Check the resulting text with the intended input method and app.

---

## Minimal 29-Byte HID Report Descriptor

```c
#define HID_UNICODE_1SLOT_DESC(rid) \
  0x05, 0x01,                    /* Usage Page (Generic Desktop) */ \
  0x09, 0x06,                    /* Usage (Keyboard) */ \
  0xA1, 0x01,                    /* Collection (Application) */ \
  0x85, (rid),                   /*   Report ID */ \
  0x05, 0x10,                    /*   Usage Page (Unicode) */ \
  0x15, 0x00,                    /*   Logical Minimum (0) */ \
  0x27, 0xFF, 0xFF, 0x00, 0x00,  /*   Logical Maximum (65535, signed-safe 32-bit) */ \
  0x19, 0x00,                    /*   Usage Minimum (0x0000) */ \
  0x2A, 0xFF, 0xFF,              /*   Usage Maximum (0xFFFF) */ \
  0x75, 0x10,                    /*   Report Size (16) */ \
  0x95, 0x01,                    /*   Report Count (1) */ \
  0x81, 0x00,                    /*   Input (Data, Array, Abs) */ \
  0xC0                           /* End Collection */
```

---

## Six engineering notes from the iPhone test

1. **Signed-safe `Logical Maximum` is mandatory**: Use 4-byte `0x27, 0xFF, 0xFF, 0x00, 0x00` (`65535`). Writing 2-byte `0x26, 0xFF, 0xFF` is interpreted as signed `-1` by strict HID parsers and breaks the report.
2. **Single-slot and two-slot emoji tests**. Notes displayed `🥹` (`U+1F979`) when the firmware sent `0xD83E` → `0xDD79` sequentially in one 16-bit slot. The tested sequences (`👩🏻‍💻`, `🏳️‍🌈`, `🇨🇳`) also displayed correctly. Sending both halves together in two slots (`E3`) produced two extra glyphs (`􏿽􏿽🥹`).
3. **Fast-switch reduces report count for distinct code units**: iOS commits each new code unit when the 16-bit value changes. You only need to send a `0x0000` release report **between identical consecutive code units** (e.g. `好好`) and at the end of a string — reaching **48/48 CJK chars visually intact after a 245 ms sender call (195.9 chars/s sender pacing rate)** over BLE.
4. **Chinese 9-key Pinyin**: In the iPhone test, Notes inserted letters and punctuation sent via `0x10` directly without opening the Pinyin candidate bar.
5. **Tiny GATT footprint (29 bytes)**: Easily fits inside the 512-byte BLE GATT Report Map limit alongside standard Mouse, Keyboard, Consumer Control, and Multi-Touch Digitizer collections.
6. **Clean split with standard Keyboard (`0x07`)**: Keep `Usage Page 0x07` for shortcuts and navigation (`Cmd+C/V/A`, Backspace, arrow keys, Escape) and route all printable/multiline UTF-8 text through `Usage Page 0x10`.

---

## Real-Device Benchmark Results

The benchmark payload contains 48 distinct Hanzi. Rates below are sender-side pacing rates, calculated as `48,000 / sender_call_ms`; they are not independently measured receiver commit rates. Each pacing regime was run once per device in the paper, with output verified visually. At equal per-report delays, Fast-Switch reduces this payload from 96 to 49 reports; the S1-to-S4 timing difference also includes shorter delays.

Verified on an unjailbroken **iPhone 17 Pro (iOS 27)** in Apple Notes over BLE HID (Chinese 9-key Pinyin IME active; final screen capture in [`assets/demo-result.png`](assets/demo-result.png)):

| Test | Input Payload | Observed Output | Result |
| :--- | :--- | :--- | :--- |
| **E1 · BMP Emoji** | `✨✅❤️` | `✨✅❤️` | 100% intact |
| **E2 · Surrogate pair (1-slot seq)** | `0xD83E` → `0xDD79` | `🥹` | 100% intact |
| **E3 · Surrogate pair (2-slot same frame)** | `[0xD83E, 0xDD79]` | `􏿽􏿽🥹` | Stray surrogates (use 1-slot!) |
| **E4 · ZWJ / skin-tone / flags** | `👩🏻‍💻 🏳️‍🌈 🇨🇳` | `👩🏻‍💻 🏳️‍🌈 🇨🇳` | 100% intact |
| **M1 · 7 scripts** | `简体中文、繁體中文、日本語、한국어、العربية、Русский、हिन्दी` | Exact match | 100% intact (incl. RTL & Indic) |
| **M2 · Symbols** | `éüñ ① € ∑ ∫ ≠ → ©` | Exact match | 100% intact |
| **M3 · Repeated chars** | `好好好好好 AAAAA 11111` | Exact match | 0 dropped |
| **C1–C3 · Control chars** | `U+000A (LF)`, `U+000D (CR)`, `U+0009 (TAB)` | Newline / Newline / Tab | Native behavior |
| **S1 · 48 CJK (`15+15 ms`)** | 48 distinct Hanzi | 48/48 intact | **1440 ms** (33.3 chars/s) |
| **S2 · 48 CJK (`8+8 ms`)** | 48 distinct Hanzi | 48/48 intact | **768 ms** (62.5 chars/s) |
| **S3 · 48 CJK (fast-switch `12 ms`)** | 48 distinct Hanzi | 48/48 intact | **588 ms** (81.6 chars/s) |
| **S4 · 48 CJK (fast-switch `5 ms`)** | 48 distinct Hanzi | **48/48 intact** | **245 ms (195.9 chars/s)** |

---

## Wired USB HID

Use ESP32-S3 with Arduino ESP32 3.3.12, USB-OTG (TinyUSB) and CDC On Boot disabled. Flash from the computer first. Connect native USB to the target acting as USB host using a data cable and host adapter if needed. Send commands via the onboard UART bridge or a separate 3.3 V UART adapter (UART0, 115200 8N1, cross TX/RX, common ground, leave external adapter VCC disconnected). Check the board schematic to avoid backfeeding power. No BLE pairing.

```sh
arduino-cli compile -b esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=default,FlashSize=4M,PSRAM=disabled,PartitionScheme=huge_app firmware/ios_usb_hid_unicode
```

Send one line at a time (up to 255 bytes, CR or LF) and wait for a reply. Send `s` first and check `usb=1 pending=0`. `OK` confirms report delivery only. A failed release blocks new commands and only the release is retried.

Use `w:你好🙂` for sequential UTF-16LE units (ID 11), `pair:🙂` to test a supplementary character in one two-slot report (ID 12), or `enter` for keyboard Return (ID 10). Spaces after the colon are preserved. Malformed UTF-8 is rejected before typing. Each unit or pair is followed by a zero release. Test in an empty note. If a transfer fails, inspect the field before retrying because a prefix may have arrived.

Offline protocol test from the repository root: `c++ -std=c++17 tools/test-usb.cpp -o test-usb && ./test-usb`.

## Quick Start (ESP32-S3)

The steps below apply to the BLE sketch.

### Requirements
- ESP32-S3 board (tested on ESP32-S3-PICO-1, 8 MB Flash / 8 MB OPI PSRAM)
- `arduino-cli` with `esp32:esp32` (`3.3.12`) and `NimBLE-Arduino` (`2.5.1`)

### Build & Flash

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_unicode
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_unicode
```

### Reproduce the iPhone demo
1. On iPhone, open **Settings › Bluetooth** and pair with **`ESP32-Unicode-v2`**.
2. Open a blank note in Apple Notes and focus the text field.
3. Open the USB CDC serial console (`115200` baud) and send line commands:
   - `1` — Emoji & surrogate pair tests (`E1`–`E4`)
   - `2` — 7 scripts, symbols, repeated chars & `LF/CR/TAB` (`M1`–`M3`, `C1`–`C3`)
   - `3` — 4-tier speed benchmark (`S1`–`S4`)
   - `a` — Run full suite (`1` + `2` + `3`)
   - `w:<any UTF-8 text>` — Type arbitrary live UTF-8 text immediately
   - `s` — Print BLE connection & encryption status

---

## Known Limitations
- **Host support** depends on how the OS and app handle HID Unicode reports (`kHIDPage_Unicode = 0x10`). To check a new setup, focus a blank note and send `w:Hello 好好 🥹` over serial. Check both repeated characters and the emoji.
- **Shortcuts & editing keys**: Modifier combos (`Cmd+C/V/A`), Backspace, and arrow keys should remain on standard Keyboard (`Usage Page 0x07`).
- **Production pacing**: While `5 ms` fast-switch passed 48/48 CJK chars with 0 drops in testing, `8–12 ms` is recommended as a conservative default for long paragraphs under congested BLE radio conditions.

- **Hardware identifiers & certification**: The sketch uses the `pid.codes` test-only PnP ID (`0x1209:0x0001`) strictly for local prototyping. Commercial products must obtain their own VID/PID and complete applicable Bluetooth SIG Qualification and radio regulatory certifications.

---

## iHIDCore Family

| Repository | Capability | HID Usage Page / Transport | Status |
| :--- | :--- | :--- | :--- |
| **[ios-hid-unicode](https://github.com/chenshaorong0118/ios-hid-unicode)** | UTF-16LE Unicode & emoji input for iOS, iPadOS and macOS (iPhone test: 195.9 chars/s sender pacing) | `0x10` Unicode (BLE / experimental USB HID) | Available |
| **[ios-hid-multitouch](https://github.com/chenshaorong0118/ios-hid-multitouch)** | Absolute multi-touch, four orientations | BLE (5/12 contacts) · USB HID (5 contacts, experimental) | Available |
| **[ios-hid-bci](https://github.com/chenshaorong0118/ios-hid-bci)** | Bidirectional Apple BCI UI scan feedback & index selection | `0x60` BCI (BLE / experimental USB HID) | Available |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS notification/OTP/call client + HID `0x10` coexistence | BLE ANCS + `0x10` Unicode | Available |
| `ios-ble-hid-braille` | VoiceOver Braille display feedback *(research)* | `0x41` Braille | Planned |
| **[ios-hid-telephony](https://github.com/chenshaorong0118/ios-hid-telephony)** | Telephony & Consumer system control matrix | `0x0B` Telephony + `0x0C` Consumer (BLE / experimental USB HID) | Available |

---

## Citation

If you use this repository, its HID descriptor, or the empirical findings in your research or engineering work, please cite the accompanying technical report:

- **Preprint (v1):** Wang, S. (2026). *From Keystrokes to Characters: Empirical Characterization of BLE HID Unicode Input (0x10) on Unjailbroken iOS* (Version v1). Zenodo. https://doi.org/10.5281/zenodo.25009719
- **All-versions DOI:** https://doi.org/10.5281/zenodo.25009718

```bibtex
@misc{wang2026keystrokes,
  author       = {Wang, Shaw},
  title        = {From Keystrokes to Characters: Empirical Characterization of BLE HID Unicode Input (0x10) on Unjailbroken iOS},
  month        = dec,
  year         = 2026,
  publisher    = {Zenodo},
  version      = {v1},
  doi          = {10.5281/zenodo.25009719},
  url          = {https://doi.org/10.5281/zenodo.25009719}
}
```

---

Licensed under [GPL-3.0](LICENSE).

