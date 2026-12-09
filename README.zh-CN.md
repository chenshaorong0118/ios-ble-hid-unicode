# ios-ble-hid-unicode

[English](README.md) | [简体中文](README.zh-CN.md)

[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25009719.svg)](https://doi.org/10.5281/zenodo.25009719)

> **隶属于 `iHIDCore` 技术体系** — *Open-source HID capabilities for Apple devices.*

**基于 ESP32-S3 与标准 BLE HID（`Usage Page 0x10`）实现免越狱 Apple iOS 原生 UTF-16LE Unicode 硬件输入（实测支持含辅助平面与 Emoji 序列）—— 仅需 29 字节 HID 描述符、发送端速率最高 195.9 汉字/秒，零 App、零剪贴板污染、零快捷指令、零自定义输入法、无需切换键盘。**

> 已在免越狱 **iPhone 17 Pro（iOS 27）** + **ESP32-S3-PICO-1**（`NimBLE-Arduino 2.5.1`，`esp32:esp32 3.3.12`）真机实测验证。

---

## 真机演示

在免越狱 **iPhone 17 Pro（iOS 27）** 备忘录中、**保持中文九宫格拼音键盘激活状态**下通过 BLE HID 实录（17 秒无加速剪辑；本地备份见 [`assets/demo.mp4`](assets/demo.mp4)）：

https://github.com/user-attachments/assets/39b6d37b-4997-4a29-aac7-135f25214bfb

---

## 为什么这件事很重要？

在做**免越狱 iOS 硬件自动化、手机 AI Agent（Computer Use）、BLE 语音听写外设、跨语言硬件宏键盘**时，所有人都会卡在同一个痛点：**怎么从外部硬件稳定、原生地向 iOS 任意输入框打中文、日文、韩文、符号、网址和 Emoji？**

对比此前社区常见的 3 种绕路方案：

| 方案 | 原理 | 核心痛点 |
| :--- | :--- | :--- |
| **标准 HID 键盘（`0x07`）** | 发送扫描码，依赖手机当前键盘布局/输入法 | 无法直接输入中日韩与 Emoji；开启中文输入法时连英文/URL 都会被拼音候选栏拦截 |
| **快捷指令 + 剪贴板粘贴** | 借辅助触控/触发器写剪贴板再发 `Cmd+V` | 污染用户剪贴板、依赖辅助功能触发、存在延迟与焦点/弹窗风险 |
| **自定义第三方输入法扩展** | 主 App + App Group + `insertText()` | 必须安装签名 iOS App、切输入法、开完全访问，且连着外接键盘时软键盘会被系统隐藏 |
| **本方案：HID Unicode（`0x10`）** | **29 字节描述符直发 UTF-16 码元** | **零 App、零剪贴板、零输入法切换、无视中文拼音拦截、发送端速率高达 195.9 汉字/秒** |

### 为什么此前几乎没人用？
USB-IF HID Usage Tables 对 `Usage Page 0x10 (Unicode)` 的原始定义停留在历史上的 16-bit UCS-2（BMP 平面），且 **Windows 与 Linux（`evdev`）普遍不将其翻译为文本输入**，因此 QMK 等跨平台固件社区长期未采用它。

但 **Apple 的 `IOHIDFamily`（`kHIDPage_Unicode = 0x10`）原生将 16-bit Usage ID 作为 UTF-16LE 码元送入系统文本输入管线**，并且真机实测表明 iOS 当前实现能够正确拼合顺序发送的 **UTF-16 代理对（Emoji 等辅助平面字符）** 与 **ZWJ 复合序列**。需要注意的是，BMP 字符有明确 HID 标准依据，而辅助平面 Emoji 依赖苹果当前实现对 UTF-16 序列的处理，并非所有 HID 主机通用保证。

---

## 原理与典型应用场景

```mermaid
flowchart LR
    A["任意 UTF-8 文本<br/>(多语言 / Emoji / URL / 多行)"] --> B["ESP32-S3<br/>UTF-8 → UTF-16 码元"]
    B -->|"BLE HID 报告 (Usage Page 0x10)<br/>29 字节单槽 16-bit Array"| C["iOS IOHIDFamily<br/>(原生 UTF-16 文本管线)"]
    C --> D["任意聚焦的 iOS 输入框<br/>(直接绕过当前中文拼音拦截)"]
```

### 典型应用方向
- **免越狱 iOS AI Agent（Computer Use）**：在现有 BLE HID（多指触控 Digitizer / 鼠标 / 键盘）中仅追加 29 字节描述符，即可让 AI 无感输入全球任意语言与 Emoji，彻底告别剪贴板与快捷指令。
- **独立硬件语音转文字外设**：外设端完成 ASR 转录后，直接把多语言文字实时“吐”进微信、备忘录、Safari 或邮件，手机端无需安装任何配套 App。
- **无视输入法状态的硬件宏键盘 / 密码钥匙**：不管手机当前停留在中文九宫格、日文假名还是英文键盘，都能 100% 准确输入密码、URL、代码片段与数学符号（`€ ∑ ≠ →`）。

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

## 真机实测总结的 6 条关键工程避坑

1. **必须用 4 字节无符号安全的 `Logical Maximum`**：写成 `0x27, 0xFF, 0xFF, 0x00, 0x00`（`65535`）；若写成 2 字节 `0x26, 0xFF, 0xFF`，严格 HID 解析器会按有符号补码当成 `-1` 导致整段失效。
2. **非 BMP Emoji 必须用「单槽顺序发代理对」，千万别用「双槽同帧发」**：单槽顺序发 `0xD83E` → `0xDD79` 可 100% 干净拼出 `🥹`（`U+1F979`），连复杂 ZWJ/肤色/国旗（`👩🏻‍💻 🏳️‍🌈 🇨🇳`）都完全正常；而双槽同帧发（`E3`）会额外产生两个乱码框 `􏿽􏿽🥹`。
3. **Fast-Switch 减少不同码元之间的报告数**：相邻**不同**的 UTF-16 码元之间无需发 `0x0000` 抬起报告，仅在**相邻相同码元**（如 `好好`）和字符串末尾发一次 `0x0000` 即可，BLE 发送 48 个不同汉字的发送端调用耗时为 **245 ms（发送端速率 195.9 汉字/秒，发送后目视确认 48/48 完整）**。
4. **彻底根治中文输入法拦截英文**：即使手机处于中文九宫格/全键盘拼音状态，`0x10` 发出的英文字母与符号也会绕过拼音组词直接上屏。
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

## 快速复现（ESP32-S3）

### 环境要求
- ESP32-S3 开发板（实测芯片：ESP32-S3-PICO-1，8 MB Flash / 8 MB OPI PSRAM）
- `arduino-cli` + `esp32:esp32`（`3.3.12`）+ `NimBLE-Arduino`（`2.5.1`）

### 编译与烧录

```bash
FQBN="esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=cdc,FlashSize=8M,PSRAM=opi,PartitionScheme=default_8MB"
arduino-cli compile -b "$FQBN" firmware/ios_ble_hid_unicode
arduino-cli upload  -b "$FQBN" -p <PORT> firmware/ios_ble_hid_unicode
```

### 使用方法
1. 在 iPhone **设置 › 蓝牙** 中配对连接 **`ESP32-Unicode-v2`**。
2. 打开任意 App 输入框（备忘录、Safari、微信等）并聚焦。
3. 打开 USB CDC 串口（`115200` 波特率），按行发送指令：
   - `1` — Emoji 与 UTF-16 代理对测试（`E1`–`E4`）
   - `2` — 七国语言、符号、连续重字与 `LF/CR/TAB` 测试（`M1`–`M3`, `C1`–`C3`）
   - `3` — 四档速度基准压测（`S1`–`S4`）
   - `a` — 一键运行全套测试（`1` + `2` + `3`）
   - `w:<任意 UTF-8 文本>` — 实时向 iPhone 发送任意文本
   - `s` — 查看 BLE 连接与加密状态

---

## 已知边界
- **仅限 Apple 平台特性**：依赖 Apple `IOHIDFamily` 对 `kHIDPage_Unicode (0x10)` 的原生实现；Windows 与 Linux（`evdev`）一般不会将 `0x10` 翻译为文本输入。
- **快捷键分工**：组合快捷键（`Cmd+C/V/A`）、退格键、方向键仍需保留在标准键盘（`Usage Page 0x07`）中。
- **生产发包间隔建议**：虽然 `5 ms` Fast-Switch 实测 48/48 零丢字，但长文本在复杂无线环境下建议默认取 `8–12 ms` 留足安全余量。

- **硬件标识与认证**：示例固件中使用 `pid.codes` 预留的本地测试专用 PnP ID（`0x1209:0x0001`），仅限研发测试。商业产品上市分发前须申请独立的合法 VID/PID，并按地区法规完成 Bluetooth SIG Qualification 与无线电认证。

---

## iHIDCore 技术矩阵

| 仓库 | 核心能力 | HID Usage Page / 传输 | 状态 |
| :--- | :--- | :--- | :--- |
| **[ios-ble-hid-unicode](https://github.com/chenshaorong0118/ios-ble-hid-unicode)** | 原生 UTF-16LE Unicode & Emoji 输入（发送端速率 195.9 字/秒） | `0x10` Unicode（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-multitouch](https://github.com/chenshaorong0118/ios-ble-hid-multitouch)** | 5 指绝对多点触控 + 4 方向横竖屏映射 | `0x0D` Digitizer + `0x0C` Consumer（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-hid-bci](https://github.com/chenshaorong0118/ios-ble-hid-bci)** | 苹果脑机接口双向 UI 扫描反馈与编号选控 | `0x60` BCI（BLE / 兼容 USB） | 已发布 |
| **[ios-ble-ancs](https://github.com/chenshaorong0118/ios-ble-ancs)** | ANCS 通知/验证码/来电客户端 + HID `0x10` 共存 | BLE ANCS + `0x10` Unicode | 已发布 |
| `ios-ble-hid-braille` | VoiceOver 盲文显示器输出解析 *(规划中)* | `0x41` Braille | 规划中 |
| **[ios-ble-hid-telephony](https://github.com/chenshaorong0118/ios-ble-hid-telephony)** | 电话与 Consumer 系统快捷键实测矩阵 | `0x0B` Telephony + `0x0C` Consumer（BLE / 兼容 USB） | 已发布 |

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

## 开源协议与商业授权

本项目基于 **[GNU AGPL-3.0-or-later](LICENSE)** 开源，并**单独提供商业授权**：

- **开源使用（`AGPL-3.0-or-later`）**：个人学习、私下修改自用以及兼容 AGPL-3.0 的开源项目可免费使用。若向他人分发修改后的固件，或依据 AGPL 第 13 条通过网络向用户提供修改版服务，须遵守相应的完整源码提供义务。仅通过标准 HID 协议与其他应用交互不会自动使外部程序成为 AGPL 衍生作品。
- **商业授权**：如需将本代码或固件集成至**闭源固件、商业硬件产品或专有 SDK/服务**中而不受 AGPL-3.0 开源义务约束，请联系作者（`@chenshaorong0118`）另行获取商业授权。

