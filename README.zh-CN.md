# ios-hid-unicode — 面向 iOS、iPadOS 和 macOS 的蓝牙与 USB HID Unicode 输入方案

[English](README.md) | [简体中文](README.zh-CN.md)

**[USB 有线版](#usb-有线版)** · [独立固件](firmware/ios_usb_hid_unicode/ios_usb_hid_unicode.ino) 使用原生 USB HID 和独立 UART0。以下真机数据来自 BLE 测试，USB 版待真机验证。

[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25009719.svg)](https://doi.org/10.5281/zenodo.25009719)

> **隶属于 `iHIDCore` 技术体系** — *Open-source HID capabilities for Apple devices.*

ESP32-S3 通过低功耗蓝牙（BLE HID）向当前聚焦的文本框发送中文、日文、韩文（CJK）、Emoji 表情等 Unicode 文本。固件将 UTF-8 文本转换为 UTF-16LE 码元，通过 HID Unicode Usage Page（`0x10`）发送。iPhone 演示无需配套 App、剪贴板或快捷指令，也无需切换输入法。

## 苹果平台兼容性

据维护者说明，iPhone、iPad 和 Mac 可使用同一份固件。

| 平台 | 仓库中的验证记录 |
| --- | --- |
| iPhone（iOS） | 已在备忘录中启用中文九宫格拼音进行测试，见[演示视频](assets/demo.mp4)和[结果截图](assets/demo-result.png)。 |
| iPad（iPadOS） | 维护者说明兼容，仓库暂无 iPad 真机测试记录。 |
| Mac（macOS） | 维护者说明兼容，仓库暂无 Mac 真机测试记录。 |

下文的 Emoji、输入法表现和基准数据对应以下 iPhone 测试环境。其他系统版本及应用的表现需分别核对。

> 已在免越狱 **iPhone 17 Pro（iOS 27）** + **ESP32-S3-PICO-1**（`NimBLE-Arduino 2.5.1`，`esp32:esp32 3.3.12`）真机实测验证。

---

## 真机演示

在免越狱 **iPhone 17 Pro（iOS 27）** 备忘录中、**保持中文九宫格拼音键盘激活状态**下通过 BLE HID 实录（17 秒无加速剪辑；本地备份见 [`assets/demo.mp4`](assets/demo.mp4)）：

https://github.com/user-attachments/assets/39b6d37b-4997-4a29-aac7-135f25214bfb

---

## 为什么这件事很重要？

AI Agent、语音听写外设或宏键盘如何向 iPhone、iPad 或 Mac 输入多语言文本？下面以 iOS 为例。

### iOS 文本输入方式对比

| 方案 | 原理 | 核心痛点 |
| :--- | :--- | :--- |
| **标准 HID 键盘（`0x07`）** | 由主机键盘布局解释按键码 | 输入中日韩文字和 Emoji 可能需要输入法。拼音输入法可能把网址中的字母当作拼音。 |
| **快捷指令 + 剪贴板粘贴** | 借辅助触控/触发器写剪贴板再发 `Cmd+V` | 污染用户剪贴板、依赖辅助功能触发、存在延迟与焦点/弹窗风险 |
| **自定义第三方输入法扩展** | 主 App + App Group + `insertText()` | 需要安装 App 并选择键盘。连接硬件键盘后，屏幕键盘可能隐藏。 |
| **本方案：HID Unicode（`0x10`）** | **29 字节描述符直发 UTF-16 码元** | **iPhone 演示中未触发拼音组词，发送端速率最高为 195.9 汉字/秒** |

### 为什么此前几乎没人用？
USB-IF HID Usage Tables 对 `Usage Page 0x10 (Unicode)` 的原始定义停留在历史上的 16-bit UCS-2（BMP 平面），且 **Windows 与 Linux（`evdev`）普遍不将其翻译为文本输入**，因此 QMK 等跨平台固件社区长期未采用它。

在 iPhone 测试中，备忘录正确显示了按顺序发送的 **UTF-16 代理对**所表示的辅助平面字符，以及由零宽连接符（**ZWJ**）组合的 Emoji。显示效果取决于主机对码元序列的处理。

---

## 原理与典型应用场景

```mermaid
flowchart LR
    A["任意 UTF-8 文本<br/>(多语言 / Emoji / URL / 多行)"] --> B["ESP32-S3<br/>UTF-8 → UTF-16 码元"]
    B -->|"BLE HID 报告 (Usage Page 0x10)<br/>29 字节单槽 16-bit Array"| C["苹果设备<br/>iPhone / iPad / Mac"]
    C --> D["当前聚焦的文本框"]
```

### 典型应用方向
- **AI Agent（Computer Use）** 可将 29 字节 Unicode 报告描述符与 BLE HID 触控、鼠标或键盘功能组合，用于输入多语言文本。
- **语音听写外设**可将转写文本发到已聚焦的编辑器，例如苹果备忘录。
- **宏键盘**可发送网址、代码片段和符号（`€ ∑ ≠ →`）。请在目标输入法和应用中核对输出。

---

## 最小 29 字节 HID 描述符

```c
#define HID_UNICODE_1SLOT_DESC(rid) \
  0x05, 0x01,                    /* Usage Page (Generic Desktop) */ \
  0x09, 0x06,                    /* Usage (Keyboard) */ \
  0xA1, 0x01,                    /* Collection (Application) */ \
  0x85, (rid),                   /*   Report ID */ \
  0x05, 0x10,                    /*   Usage Page (Unicode) */ \
  0x15, 0x00,                    /*   Logical Minimum (0) */ \
  0x27, 0xFF, 0xFF, 0x00, 0x00,  /*   Logical Maximum (65535，4字节防有符号溢出) */ \
  0x19, 0x00,                    /*   Usage Minimum (0x0000) */ \
  0x2A, 0xFF, 0xFF,              /*   Usage Maximum (0xFFFF) */ \
  0x75, 0x10,                    /*   Report Size (16) */ \
  0x95, 0x01,                    /*   Report Count (1) */ \
  0x81, 0x00,                    /*   Input (Data, Array, Abs) */ \
  0xC0                           /* End Collection */
```

---

## iPhone 真机测试中的六条工程经验

1. **必须用 4 字节无符号安全的 `Logical Maximum`**：写成 `0x27, 0xFF, 0xFF, 0x00, 0x00`（`65535`）；若写成 2 字节 `0x26, 0xFF, 0xFF`，严格 HID 解析器会按有符号补码当成 `-1` 导致整段失效。
2. **单槽与双槽 Emoji 测试**。在单个 16 位槽中顺序发送 `0xD83E` → `0xDD79` 后，备忘录正确显示了 `🥹`（`U+1F979`）。测试中的组合序列（`👩🏻‍💻`、`🏳️‍🌈`、`🇨🇳`）也显示正常。双槽同帧发送代理对（`E3`）时，画面多出两个替换符（`􏿽􏿽🥹`）。
3. **Fast-Switch 减少不同码元之间的报告数**：相邻**不同**的 UTF-16 码元之间无需发 `0x0000` 抬起报告，仅在**相邻相同码元**（如 `好好`）和字符串末尾发一次 `0x0000` 即可，BLE 发送 48 个不同汉字的发送端调用耗时为 **245 ms（发送端速率 195.9 汉字/秒，发送后目视确认 48/48 完整）**。
4. **中文九宫格拼音**：在 iPhone 测试中，备忘录直接插入了通过 `0x10` 发送的英文字母与标点，未弹出拼音候选栏。
5. **极低 GATT 体积占用（29 字节）**：可轻松与标准鼠标、键盘、媒体键（Consumer）及 5 指触控 Digitizer 塞进同一个 ≤ 512 字节的 BLE GATT Report Map 中。
6. **与标准键盘（`0x07`）清晰分工**：`Cmd+C/V/A`、Backspace、方向键、Esc 等快捷键继续走标准 `0x07`；所有可打印文本、URL、多行和多语言内容全部走 `0x10`。

---

## 真机实测数据表

基准负载包含 48 个不同汉字。下表速率按 `48,000 / 发送端调用毫秒数` 计算，属于发送端节奏速率，并非独立测量的接收端文字提交速率。论文中每台设备每档仅测试一次，输出通过目视检查。在相同逐报告延迟下，Fast-Switch 将此负载的报告数从 96 降为 49；S1 到 S4 的耗时差异还包含延迟缩短的影响。

测试设备：**iPhone 17 Pro（iOS 27，免越狱）**，Apple 备忘录，中文九宫格键盘激活，BLE HID（终帧截图见 [`assets/demo-result.png`](assets/demo-result.png)）：

| 测试项 | 发送内容 | 实际屏幕显示 | 结论 |
| :--- | :--- | :--- | :--- |
| **E1 · BMP Emoji** | `✨✅❤️` | `✨✅❤️` | 100% 完整 |
| **E2 · 代理对（单槽顺序发）** | `0xD83E` → `0xDD79` | `🥹` | 100% 完整 |
| **E3 · 代理对（双槽同帧发）** | `[0xD83E, 0xDD79]` | `􏿽􏿽🥹` | 会出多余替换符（请用单槽） |
| **E4 · ZWJ / 肤色 / 国旗** | `👩🏻‍💻 🏳️‍🌈 🇨🇳` | `👩🏻‍💻 🏳️‍🌈 🇨🇳` | 100% 完整 |
| **M1 · 七国语言** | `简体中文、繁體中文、日本語、한국어、العربية、Русский、हिन्दी` | 一字不差 | 100% 完整（含阿拉伯语 RTL / 印地语连字） |
| **M2 · 特殊符号** | `éüñ ① € ∑ ∫ ≠ → ©` | 一字不差 | 100% 完整 |
| **M3 · 连续重字** | `好好好好好 AAAAA 11111` | 一字不差 | 0 丢字 |
| **C1–C3 · 原始控制符** | `U+000A (LF)`、`U+000D (CR)`、`U+0009 (TAB)` | 换行 / 换行 / 缩进 | 原生生效 |
| **S1 · 48 汉字（`15+15 ms`）** | 48 个不同汉字 | 48/48 零丢字 | **1440 ms**（33.3 字/秒） |
| **S2 · 48 汉字（`8+8 ms`）** | 48 个不同汉字 | 48/48 零丢字 | **768 ms**（62.5 字/秒） |
| **S3 · 48 汉字（Fast-Switch `12 ms`）** | 48 个不同汉字 | 48/48 零丢字 | **588 ms**（81.6 字/秒） |
| **S4 · 48 汉字（Fast-Switch `5 ms`）** | 48 个不同汉字 | **48/48 零丢字** | **245 ms（195.9 字/秒）** |

---

## USB 有线版

使用 ESP32-S3 和 Arduino ESP32 3.3.12。选择 USB-OTG（TinyUSB），关闭 CDC On Boot。先在电脑上编译、刷写，再把板子的原生 USB 口通过数据线接到作为主机的目标设备。视接口需要使用主机转接器。电脑通过板载 USB 转串口桥或独立 3.3 V UART 模块发命令（UART0，115200 8N1，TX/RX 交叉，共地，外接模块 VCC 留空）。先核对板子原理图，避免双路供电倒灌。无需 BLE 配对。

```sh
arduino-cli compile -b esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=default,FlashSize=4M,PSRAM=disabled,PartitionScheme=huge_app firmware/ios_usb_hid_unicode
```

每行最多 255 字节，以 CR 或 LF 结束。先发 `s` 确认 `usb=1 pending=0`，每次等回复再发下一条。`OK` 只表示 USB 报告发送成功。释放失败时固件只重试释放，在此期间拒绝新命令。

用 `w:你好🙂` 逐个发送 UTF-16LE 码元（ID 11），用 `pair:🙂` 测试双槽代理对（ID 12），`enter` 单独发送回车（ID 10）。冒号后的空格会保留。整行通过 UTF-8 校验才开始输入，每个码元或代理对之后发送全零释放报告。请在空白备忘录中测试，传输失败时先检查是否已输入部分文字。

离线协议测试（仓库根目录）: `c++ -std=c++17 tools/test-usb.cpp -o test-usb && ./test-usb`.

## 快速复现（ESP32-S3）

以下步骤仅适用于 BLE 固件。

### 环境要求
- ESP32-S3 开发板（实测芯片：ESP32-S3-PICO-1，8 MB Flash / 8 MB OPI PSRAM）
- `arduino-cli` + `esp32:esp32`（`3.3.12`）+ `NimBLE-Arduino`（`2.5.1`）

### 编译与烧录

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_unicode
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_unicode
```

### 复现 iPhone 演示
1. 在 iPhone **设置 › 蓝牙** 中配对连接 **`ESP32-Unicode-v2`**。
2. 在苹果备忘录中新建空白笔记，点按正文输入区。
3. 打开 USB CDC 串口（`115200` 波特率），按行发送指令：
   - `1` — Emoji 与 UTF-16 代理对测试（`E1`–`E4`）
   - `2` — 七国语言、符号、连续重字与 `LF/CR/TAB` 测试（`M1`–`M3`, `C1`–`C3`）
   - `3` — 四档速度基准压测（`S1`–`S4`）
   - `a` — 一键运行全套测试（`1` + `2` + `3`）
   - `w:<任意 UTF-8 文本>` — 实时向 iPhone 发送任意文本
   - `s` — 查看 BLE 连接与加密状态

---

## 已知边界
- **主机支持**取决于系统和应用如何处理 HID Unicode 报告（`kHIDPage_Unicode = 0x10`）。在新环境中，可聚焦空白笔记并通过串口发送 `w:Hello 好好 🥹`，检查两个「好」和表情是否完整显示。
- **快捷键分工**：组合快捷键（`Cmd+C/V/A`）、退格键、方向键仍需保留在标准键盘（`Usage Page 0x07`）中。
- **生产发包间隔建议**：虽然 `5 ms` Fast-Switch 实测 48/48 零丢字，但长文本在复杂无线环境下建议默认取 `8–12 ms` 留足安全余量。

- **硬件标识与认证**：示例固件中使用 `pid.codes` 预留的本地测试专用 PnP ID（`0x1209:0x0001`），仅限研发测试。商业产品上市分发前须申请独立的合法 VID/PID，并按地区法规完成 Bluetooth SIG Qualification 与无线电认证。

---

## iHIDCore 技术矩阵

| 仓库 | 核心能力 | HID Usage Page / 传输 | 状态 |
| :--- | :--- | :--- | :--- |
| **[ios-hid-unicode](https://github.com/chenshaorong0118/ios-hid-unicode)** | iOS、iPadOS 和 macOS 的 UTF-16LE Unicode 与 Emoji 输入（iPhone 测试发送端速率 195.9 字/秒） | `0x10` Unicode（BLE / 实验版 USB HID） | 已发布 |
| **[ios-hid-multitouch](https://github.com/chenshaorong0118/ios-hid-multitouch)** | 绝对多点触控与四方向映射 | BLE（5/12 指）· USB HID（实验版 5 指） | 已发布 |
| **[ios-hid-bci](https://github.com/chenshaorong0118/ios-hid-bci)** | 苹果脑机接口双向 UI 扫描反馈与编号选控 | `0x60` BCI（BLE / 实验版 USB HID） | 已发布 |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS 通知/验证码/来电客户端 + HID `0x10` 共存 | BLE ANCS + `0x10` Unicode | 已发布 |
| `ios-ble-hid-braille` | VoiceOver 盲文显示器输出解析 *(规划中)* | `0x41` Braille | 规划中 |
| **[ios-hid-telephony](https://github.com/chenshaorong0118/ios-hid-telephony)** | 电话与 Consumer 系统快捷键实测矩阵 | `0x0B` Telephony + `0x0C` Consumer（BLE / 实验版 USB HID） | 已发布 |

---

## 引用（Citation）

如果你在研究或工程中使用了本仓库、其 HID 描述符或实证结论，请引用配套技术报告：

- **预印本（v1）：** Wang, S. (2026). *From Keystrokes to Characters: Empirical Characterization of BLE HID Unicode Input (0x10) on Unjailbroken iOS* (Version v1). Zenodo. https://doi.org/10.5281/zenodo.25009719
- **全版本 DOI（始终指向最新版）：** https://doi.org/10.5281/zenodo.25009718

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

采用 [GPL-3.0](LICENSE) 许可。

