# ios-ble-hid-unicode

[English](README.md) | [简体中文](README.zh-CN.md)

[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25009719.svg)](https://doi.org/10.5281/zenodo.25009719)

> **Part of `iHIDCore`** — *Open-source HID capabilities for Apple devices.*

**Direct Apple iOS UTF-16LE Unicode HID input (including supplementary-plane characters & Emoji) on unjailbroken iOS over standard BLE HID (`Usage Page 0x10`) using an ESP32-S3 — 29 bytes of HID descriptor, 195.9 CJK chars/s sender pacing rate, zero iOS App, zero clipboard mutation, zero Shortcuts, zero custom keyboard, and zero IME switching.**

> Verified on an unjailbroken **iPhone 17 Pro (iOS 27)** with **ESP32-S3-PICO-1** (`NimBLE-Arduino 2.5.1`, `esp32:esp32 3.3.12`).

---

## Demo

Recorded on an unjailbroken **iPhone 17 Pro (iOS 27)** in Apple Notes **while the Chinese 9-key Pinyin keyboard is active**, over BLE HID (17 s unedited trim; local file in [`assets/demo.mp4`](assets/demo.mp4)):

https://github.com/user-attachments/assets/39b6d37b-4997-4a29-aac7-135f25214bfb

---

## Why This Matters

Anyone building **unjailbroken iOS hardware automation, AI phone agents, BLE voice-dictation gadgets, or cross-language macro keyboards** hits the same wall: *how do you reliably type Chinese, Japanese, Korean, Arabic, symbols, URLs, or Emoji into any iOS app from external hardware?*

Every conventional workaround comes with painful trade-offs:

| Approach | Mechanism | Key Limitations |
| :--- | :--- | :--- |
| **Standard HID Keyboard (`0x07`)** | Send scan codes via active host keyboard layout | Cannot type CJK / Emoji directly; active CJK IMEs intercept even ASCII/URLs into Pinyin candidates |
| **Shortcuts + Clipboard Paste** | Copy via Shortcut/AssistiveTouch, then `Cmd+V` | Mutates user clipboard, needs accessibility triggers, suffers focus/banner/latency issues |
| **Custom iOS Keyboard Extension** | Companion App + App Group + `insertText()` | Requires installing/signing an iOS app, switching keyboards, Full Access, and gets hidden when a hardware HID keyboard is attached |
| **This PoC: HID Unicode (`0x10`)** | **29-byte HID descriptor sending UTF-16 code units** | **Zero app, zero clipboard, zero IME switching, bypasses CJK composition, up to 195.9 CJK chars/s sender pacing rate** |

### Why Has This Been Overlooked?
The USB-IF HID Usage Tables define `Usage Page 0x10` (Unicode) around historical 16-bit UCS-2 code points, and **Windows and Linux (`evdev`) generally do not translate it into text input**, so most cross-platform keyboard projects (such as QMK) dismissed it.

However, **Apple's `IOHIDFamily` (`kHIDPage_Unicode = 0x10`) natively accepts 16-bit Usage IDs as UTF-16LE code units** fed straight into the iOS text input pipeline — and real-device testing shows iOS also reassembles sequential **UTF-16 surrogate pairs** (supplementary-plane characters & Emoji `> U+FFFF`) and **ZWJ sequences**. While non-BMP support is an empirical behavior of Apple's current implementation rather than a universal HID-host guarantee, it provides a native, zero-dependency text channel on iOS.

---

## Architecture & Use Cases

```mermaid
flowchart LR
    A["UTF-8 Text<br/>(CJK / Emoji / URL / Multiline)"] --> B["ESP32-S3<br/>UTF-8 → UTF-16 Code Units"]
    B -->|"BLE HID Report (Usage Page 0x10)<br/>29-byte 1-slot 16-bit Array"| C["iOS IOHIDFamily<br/>(Native UTF-16 Pipeline)"]
    C --> D["Any Focused iOS Text Input<br/>(Bypasses Active CJK IME)"]
```

### Practical Applications
- **Unjailbroken iOS AI Agents (Computer Use)**: Pair a 29-byte Unicode report descriptor with BLE HID Touch Digitizer / Mouse / Keyboard to give an AI agent native, layout-independent typing in any language without companion-app hacks or clipboard pollution.
- **Standalone AI Voice-to-Text Hardware**: Transcribe speech on an edge device or cloud backend and stream multilingual text directly into WeChat, Notes, Safari, or Mail on any paired iPhone — no companion app required.
- **Layout-Independent Macro / Snippet / Password Hardware**: Inject exact URLs, code snippets, symbols (`€ ∑ ≠ →`), or multilingual phrases regardless of whether the phone is currently on an English, Chinese Pinyin, or Japanese keyboard.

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

## 6 Hardware Engineering Takeaways (Verified on Real Device)

1. **Signed-safe `Logical Maximum` is mandatory**: Use 4-byte `0x27, 0xFF, 0xFF, 0x00, 0x00` (`65535`). Writing 2-byte `0x26, 0xFF, 0xFF` is interpreted as signed `-1` by strict HID parsers and breaks the report.
2. **Use 1-slot sequential UTF-16 for Emoji — NOT 2-slot simultaneous**: Sending a non-BMP surrogate pair sequentially on a single 16-bit slot (`0xD83E` → `0xDD79`) cleanly commits `🥹` (`U+1F979`), and full ZWJ sequences (`👩🏻‍💻`, `🏳️‍🌈`, `🇨🇳`) work out of the box. Sending both halves in a 2-slot array (`E3`) emits stray replacement glyphs (`􏿽􏿽🥹`).
3. **Fast-switch reduces report count for distinct code units**: iOS commits each new code unit when the 16-bit value changes. You only need to send a `0x0000` release report **between identical consecutive code units** (e.g. `好好`) and at the end of a string — reaching **48/48 CJK chars visually intact after a 245 ms sender call (195.9 chars/s sender pacing rate)** over BLE.
4. **Bypasses active CJK IME composition**: Even while iOS is on a Chinese Pinyin keyboard, Latin letters and punctuation sent via `0x10` commit verbatim without opening the Pinyin candidate bar.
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

## Quick Start (ESP32-S3)

### Requirements
- ESP32-S3 board (tested on ESP32-S3-PICO-1, 8 MB Flash / 8 MB OPI PSRAM)
- `arduino-cli` with `esp32:esp32` (`3.3.12`) and `NimBLE-Arduino` (`2.5.1`)

### Build & Flash

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_unicode
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_unicode
```

### Usage
1. On iPhone, open **Settings › Bluetooth** and pair with **`ESP32-Unicode-v2`**.
2. Focus any text input (Notes, Safari, WeChat, etc.).
3. Open the USB CDC serial console (`115200` baud) and send line commands:
   - `1` — Emoji & surrogate pair tests (`E1`–`E4`)
   - `2` — 7 scripts, symbols, repeated chars & `LF/CR/TAB` (`M1`–`M3`, `C1`–`C3`)
   - `3` — 4-tier speed benchmark (`S1`–`S4`)
   - `a` — Run full suite (`1` + `2` + `3`)
   - `w:<any UTF-8 text>` — Type arbitrary live UTF-8 text immediately
   - `s` — Print BLE connection & encryption status

---

## Known Limitations
- **Apple-platform behavior**: Relies on Apple's `IOHIDFamily` support for `kHIDPage_Unicode (0x10)`. Windows and Linux (`evdev`) generally ignore HID Page `0x10`.
- **Shortcuts & editing keys**: Modifier combos (`Cmd+C/V/A`), Backspace, and arrow keys should remain on standard Keyboard (`Usage Page 0x07`).
- **Production pacing**: While `5 ms` fast-switch passed 48/48 CJK chars with 0 drops in testing, `8–12 ms` is recommended as a conservative default for long paragraphs under congested BLE radio conditions.

- **Hardware identifiers & certification**: The sketch uses the `pid.codes` test-only PnP ID (`0x1209:0x0001`) strictly for local prototyping. Commercial products must obtain their own VID/PID and complete applicable Bluetooth SIG Qualification and radio regulatory certifications.

---

## iHIDCore Family

| Repository | Capability | HID Usage Page / Transport | Status |
| :--- | :--- | :--- | :--- |
| **[ios-ble-hid-unicode](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** | Direct UTF-16LE Unicode & Emoji input (195.9 chars/s sender pacing) | `0x10` Unicode (BLE / USB-compatible) | Available |
| **[ios-ble-hid-multitouch](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)** | 5-finger absolute multi-touch & 4-orientation mapping | `0x0D` Digitizer + `0x0C` Consumer (BLE / USB-compatible) | Available |
| **[ios-ble-hid-bci](https://github.com/chenshaorong0118/ios-ble-hid-bci)** | Bidirectional Apple BCI UI scan feedback & index selection | `0x60` BCI (BLE / USB-compatible) | Available |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS notification/OTP/call client + HID `0x10` coexistence | BLE ANCS + `0x10` Unicode | Available |
| `ios-ble-hid-braille` | VoiceOver Braille display feedback *(research)* | `0x41` Braille | Planned |
| **[ios-ble-hid-telephony](https://github.com/chenshaorong0118/ios-ble-hid-telephony)** | Telephony & Consumer system control matrix | `0x0B` Telephony + `0x0C` Consumer (BLE / USB-compatible) | Available |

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

## License & Commercial Use

This project is licensed under **[GNU AGPL-3.0-or-later](LICENSE)**, with **commercial licensing available separately**:

- **Open Source (`AGPL-3.0-or-later`)**: Free for personal study, local private modification, and AGPL-3.0-compatible open-source projects. Distributing modified firmware or operating a modified version over a network for users (AGPL Section 13) triggers corresponding source-code obligations under AGPL-3.0. Merely communicating with other applications over the standard HID protocol does not by itself make them AGPL derivative works.
- **Commercial Licensing**: If you wish to incorporate this firmware/code into closed-source hardware, proprietary firmware, or commercial products without AGPL-3.0 obligations, please contact the author (`@chenshaorong0118`) for a separate commercial license.

