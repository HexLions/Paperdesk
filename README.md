<div align="center">

# 🖥️ PaperDesk

### Your to-do list on e-paper — control it from the web or Telegram.

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](./LICENSE)
[![Platform](https://img.shields.io/badge/platform-ESP32-blue.svg)](#)
[![Display](https://img.shields.io/badge/display-e--Paper%204.2%22-lightgrey.svg)](#)
[![Telegram](https://img.shields.io/badge/Telegram-bot-26A5E4.svg)](https://core.telegram.org/bots)
[![No Install](https://img.shields.io/badge/web%20app-no%20install-success.svg)](#)
[![Version](https://img.shields.io/badge/version-4.2-purple.svg)](#)

**🌐 Local web app at `http://paperdesk.local`**

</div>

---

## 🤔 What is this?

A low-power **e-paper task board** for your desk, built on an ESP32 (LOLIN32 Lite) and a 4.2" e-paper display. Add and manage your to-do list from a clean web app or a full-featured Telegram bot — and run it for weeks on a single LiPo charge thanks to native deep sleep.

---

## ✨ Features

- 📋 **E-paper display** — multi-page view: task lists, focus mode, clock, and status, on a crisp 400×300 panel that holds its image with zero power
- 🌐 **Web app (PWA)** — add, edit, complete, and delete tasks from any browser; installable as a phone/desktop app
- 🤖 **Telegram bot** — full control from your phone with a persistent reply keyboard and inline buttons
- 🔔 **Scheduled notifications** — the bot pings you with urgent/overdue tasks at two configurable times each day
- 🏷️ **Priorities, categories & due dates** — three priority levels, free-text categories, and due badges (TODAY, TMW, overdue)
- 🔋 **Deep-sleep power management** — selectable sleep intervals; wakes, syncs, refreshes, and sleeps again automatically
- 🔘 **Button wake** — press a physical button to wake the board instantly from deep sleep
- ⚡ **Optimized polling** — throttled Telegram polling avoids continuous TLS handshakes, the main battery drain
- 🪫 **Battery monitoring** — on-board LiPo voltage sensing via ADC

---

## 🚀 Quick Start

### What you need

- 🧠 An **AZDelivery LOLIN32 Lite** (ESP32 with on-board LiPo charger)
- 🖥️ A **WeAct 4.2" e-Paper** display (GDEY042T81, 400×300)
- 🔋 A single-cell **3.7 V LiPo** battery (JST PH 2.0)
- 🔘 Optionally, **4 push buttons**
- 💻 Arduino IDE with the **ESP32 board package**

### Step-by-step

```
┌─────────────────────────────────────────────────────────┐
│  1. 🔌 Wire the e-paper + (optional) buttons to the ESP32 │
│  2. 🛠️  Set Partition Scheme → "Huge APP (3MB No OTA)"     │
│  3. ✏️  Enter your WiFi credentials in paperdesk.ino       │
│  4. ⬆️  Upload from the Arduino IDE                        │
│  5. 🌐 Open http://paperdesk.local and start adding tasks  │
└─────────────────────────────────────────────────────────┘
```

> 💡 **Sketch too big?** This firmware is large (HTTPS/TLS for Telegram). Set **Tools → Partition Scheme → "Huge APP (3MB No OTA/1MB SPIFFS)"** (any scheme with ≥1.9 MB app works). If WiFi fails on boot, the board opens an access point `PaperDesk` / `paperdesk123` at `192.168.4.1`.

---

## 🔌 Hardware & Wiring

**E-paper (VSPI)**

| e-Paper | ESP32 GPIO |
|---|---|
| CLK  | GPIO18 |
| DIN  | GPIO23 |
| CS   | GPIO5  |
| DC   | GPIO17 |
| RST  | GPIO16 |
| BUSY | GPIO4  |

**Buttons** (active-low, internal pull-ups) · **Battery sense** on GPIO35 (100K/100K divider)

| Button | ESP32 GPIO |
|---|---|
| NEXT    | GPIO33 |
| DONE    | GPIO32 |
| PAGE    | GPIO25 |
| REFRESH | GPIO26 — also wakes the board from deep sleep |

---

## 🖨️ 3D Printed Parts

> _To be added._

<!--
Add your printable enclosure here. Suggested format:

| Part | File | Material | Notes |
|------|------|----------|-------|
| Front bezel | bezel.stl | PLA | — |
| Back / stand | stand.stl | PLA | — |

Print settings, filament, and assembly notes go here.
-->

---

## 🤖 Telegram Commands

| Command | Action |
|---|---|
| `/add`, `/addh`, `/addl` | Add a task (normal / high / low priority) — interactive if no text |
| `/done <id>` | Toggle a task complete |
| `/del <id>` | Delete a task |
| `/edit <id>` | Edit a task's text |
| `/due <id>` | Set a due date (YYYY-MM-DD) |
| `/cat <id>` | Set a category |
| `/list` | Active tasks (with ✅ 🗑 buttons) |
| `/focus` | Top-priority task (with ⏭ 📅 buttons) |
| `/status` | Board info (IP, RSSI, heap, uptime, sleep mode, firmware) |
| `/refresh` | Refresh the display |
| `/clear` | Remove completed tasks |
| `/page <n>` | Change the displayed page (0–4) |

> Set your bot token (from [@BotFather](https://t.me/BotFather)) and chat ID (from [@userinfobot](https://t.me/userinfobot)) in the ⚙ **Settings** panel of the web app.

---

## 🔋 Power & Battery Life

In a sleep mode the device wakes, processes messages, refreshes, stays awake briefly, then sleeps again.

| Mode | Wake response | Relative battery life |
|---|---|---|
| Always On | instant | shortest |
| Sleep 5 min | ≤ 5 min | good |
| Sleep 15 min | ≤ 15 min | better |
| Sleep 30 min | ≤ 30 min | best |

Deep-sleep current is limited mainly by the board's regulator, not the firmware. Telegram polling is throttled (2 s always-on, 5 s in battery mode) to avoid continuous TLS handshakes.

---

## 📁 Project structure

```
paperdesk/
├── paperdesk.ino       ← Main: WiFi, deep sleep, button wake, setup/loop
├── config.h            ← Persistent configuration (LittleFS JSON)
├── task_manager.h      ← Task storage engine
├── buttons.h           ← Physical buttons + highlight logic
├── display_render.h    ← E-paper rendering (list / focus / clock / status)
├── web_server.h        ← REST API + PWA endpoints
├── telegram.h          ← Telegram bot (commands, keyboards, notifications)
└── page.h              ← Web UI (single-page app, embedded HTML/CSS/JS)
```

---

## 🙏 Credits

This project stands on the shoulders of an amazing open-source community:

- 🖼️ **[GxEPD2](https://github.com/ZinggJM/GxEPD2)** by Jean-Marc Zingg — the e-paper display driver
- 🧩 **[ArduinoJson](https://arduinojson.org/)** by Benoît Blanchon — JSON parsing & serialization
- 🔧 **[Espressif ESP32 Arduino core](https://github.com/espressif/arduino-esp32)** — WiFi, web server, deep sleep, mDNS
- 📡 **[Telegram Bot API](https://core.telegram.org/bots/api)** — remote control & notifications

---

## 📜 License

Released under the **[MIT License](LICENSE)** — free to use, modify, and distribute.

---

<div align="center">

**Made with 💚 by [HexLions](https://github.com/HexLions)** · *Florence, Italy* 🇮🇹

*If this helped you, drop a ⭐ on the repo!*

</div>
