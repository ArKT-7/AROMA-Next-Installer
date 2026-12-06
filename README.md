<div align="center">

# AROMA-Next-Installer (`ANI`) & Filemanager (`ANF`)

**The Classic Android Touch Installer — Completely Reborn for Modern Phones, Recoveries & Root Apps**

[![Build & Release](https://github.com/Miustone/AROMA-Next-Installer/actions/workflows/build.yml/badge.svg)](https://github.com/Miustone/AROMA-Next-Installer/actions/workflows/build.yml)
[![GitHub Release](https://img.shields.io/github/v/release/Miustone/AROMA-Next-Installer?include_prereleases&label=Release&color=0099CC)](https://github.com/Miustone/AROMA-Next-Installer/releases)
[![GitHub Downloads](https://img.shields.io/github/downloads/Miustone/AROMA-Next-Installer/total?label=Downloads&color=00AA55)](https://github.com/Miustone/AROMA-Next-Installer/releases)
[![Android](https://img.shields.io/badge/Android-10%E2%80%9317%2B%20%7C%2064%2Dbit%20%26%2032%2Dbit-222222)](#downloads--which-zip-should-i-use)
[![License](https://img.shields.io/badge/License-Apache%202.0-blue)](LICENSE)

[What's New Since 2013](#-whats-new-since-the-original-2013-aroma-installer) • [Screenshots](#screenshots) • [Which ZIP Should I Download?](#downloads--which-zip-should-i-use) • [Built-In Rescue Toolkit (ANF)](#built-in-rescue-toolkit-aroma-next-filemanager) • [Ecosystem & Apps](#ecosystem--powered-by-aroma-next) • [**Full Wiki & Developer Docs**](WIKI.md) • [Changelog](CHANGELOG.md)

</div>

---

### What is AROMA-Next?

> [!IMPORTANT]
> ### 🚀 WHAT'S NEW IN `V26.12-RC5`: True 32-Bit ARGB8888 + 128-Bit NEON SIMD, Declarative `ani-wizard.json`, Tablet Scaling & Seamless AOSP Recovery Support!
> - **Native 32-Bit TrueColor Graphics + Dirty-Rects + 128-Bit ARM NEON SIMD (`arm64` & `arm32`):** Zero 16-bit color banding, ultra-crisp Material 3 gradients & true 24-bit lossless PNG screenshots, with double-buffer-coherent dirty-rect updates for silky 60–120Hz responsiveness!
> - **Modern Declarative Wizard Mode (`ani-wizard.json`) + 100% Backwards-Compatible Edify:** Author clean, conditional JSON/JSONC installer wizards with shell probes, `{{var}}` templates, and automatic `install.env` + `.prop` export — or keep using classic `aroma-config` without changing a single line!
> - **Full 60–120Hz Touch GUI + Stereo Speaker Audio Everywhere:** Flash **ANY** AROMA-Next ZIP directly inside **Magisk, KernelSU, or APatch Manager** (`BOOTMODE=1`, Android 10–17+) OR Custom/AOSP Recovery (`BOOTMODE=0`), with **Live UI & Font Scaling** for phones & tablets, **1-Tap Recovery Handover**, and flash-free clean reboots!

Remember flashing a ROM, kernel, or mod in recovery and choosing every option through a clean touch wizard instead of editing files or guessing scripts? That was **AROMA Installer** (2013) — until modern 64-bit Android phones and newer recoveries broke it.

**AROMA-Next-Installer (`ANI`)** brings that experience back for **Android 10–17+** — faster, safer, redesigned in **Material 3 AMOLED**, and paired with the built-in **AROMA-Next-Filemanager (`ANF`)** recovery rescue toolkit.

> **New here?** You don't need to understand Linux display drivers or Edify scripts to use `ANI` or `ANF` — just flash a ZIP and tap through the menus. Want all technical details, Edify commands, and developer guides? Head straight to the **[Complete Wiki & Developer Guide (`WIKI.md`)](WIKI.md)**!

---

## ✨ What's New Since the Original 2013 AROMA Installer?

A quick look at everything added since the original 2013 fork — in plain English:

| Category | Original AROMA (2013) | AROMA-Next-Installer (`ANI`) Today |
| :--- | :--- | :--- |
| **Graphics & Display Engine** | 16-bit RGB565 software blitter; 32-bit only; froze or showed a black screen on modern phones | **Native 32-Bit ARGB8888 + Double-Buffer Dirty-Rects + 128-Bit ARM NEON SIMD** (`arm64` & `arm32`) for **Android 10–17+**, **TWRP**, **OrangeFox**, **AERA Recovery**, **PitchBlack** & **AOSP Recoveries** (incl. Dual-LM split-display & tablet scaling) at **60–120Hz** |
| **Recovery + Root Apps (`BOOTMODE=1`)** | Recovery only — modules needed ugly Volume-Key scripts for Magisk/KSU | **FULL TOUCH GUI EVERYWHERE — Bye-bye Volume-Key menus!** Flash **ANY** ANI ZIP (Modules, **AnyKernel3 Kernels**, **Demo**, **ANF Filemanager**, **DFE+RO2RW**) directly inside **Magisk, KernelSU & APatch Manager** or Recovery — opens the exact same **60–120Hz Material 3 Touch GUI + Stereo Speaker Audio**, with **1-Tap Recovery Handover** (`openrecoveryscript` + preset replay) for live partition writes! *(Automatic Volume-Key fallback on Android <10 / headless)* |
| **Design & Personalization** | Fixed 2011 themes; restarted or couldn't preview live | **AMOLED Modern Material 3** default + **7 classic themes**, **8 live Accent Colors**, **7 modern fonts** (*Google Sans* default), **Live UI & Font Scaling** (phone & tablet friendly!), **5 smooth transitions**, punch-hole-safe **Top Status Bar** (local Clock, Slot A/B, Battery) — all live with 1 tap & **saved automatically** |
| **Config & Wizard Authoring** | Verbose Edify scripting only (`aroma-config`) | **Declarative `ani-wizard.json` (JSONC)** with `visible_if` conditions, shell `probes`, `{{var}}` templates & POSIX-safe `install.env` export — **alongside 100% backwards-compatible classic Edify** (even hybrid via `wizard("...")`!) |
| **New Interactive Controls** | Checkboxes, radio buttons & menus only | Brand-new **Touch Sliders**, built-in **Touch Keyboard & Volume Key Text Input**, **Pre-Flash Review Summary Card**, and **1-Tap Save/Load Presets (`.anipreset`)** so updates remember your choices |
| **Built-In Rescue Toolkit (`ANF`)** | Separate 2013 app | Built straight into the **3-Dot Menu** of *every* installer (and as a standalone ZIP): **1-Tap Bootloop-Saver** (disable all modules), **1-Tap Boot/Init_Boot/DTBO Backup**, **Color-Highlighted Log Viewer**, **ZIP Inspector/Extractor**, **Quick Reboot**, **Text Editor** & **Network Check** |
| **Hardware & Everyday Polish** | Basic vibrate & huge 9 MB `.bmp` screenshots | OLED-safe **Brightness Slider**, refined **Pixel & Qualcomm Haptic Feedback**, **5 Live UI Sound Packs** (*AROMA-Next, Google Pixel, MIUI, Razer, Retro* — plays natively through **Android Stereo Speakers (`AudioTrack`)** in `BOOTMODE=1` and ALSA/USB-C Audio in Recovery!), **Full-Screen Landscape Rotation** (`0°/90°/180°/270°` — keeps Appearance menu open!), crisp **PNG Screenshots** (`Vol-Down + Power`), and **Automatic Install Logs** saved to `/sdcard/ANI/` |
| **Online Modules (USB-C LAN)** | Offline only | Supports **USB-C LAN / Ethernet** adapters right inside Recovery — and clearly tells you when a recovery doesn't support USB-C LAN so you know to install in **Android App Mode (`BOOTMODE=1`)** instead |
| **Freeze & Crash Protection** | Could hang recovery permanently if graphics failed | Built-in **Display Watchdog & Crash Guard**: if a recovery locks or stalls the screen, `ANI` cleanly switches to **Volume Key Mode** instead of freezing |
| **Developer Workflow** | Had to commit ~6 MB of binaries into every repo | Zero-bloat **`Miustone/aroma-next-action@v1`** GitHub Action packages your ZIP automatically with the latest `ANI` + built-in config error checking |

---

## Screenshots

<p align="center">
  <em>Captured on Google Pixel 7 Pro • OrangeFox R12.0 • AMOLED Modern (Monochrome White Default) + Google Sans — Click any thumbnail for full QHD+ resolution</em>
</p>

<div align="center">
  <table>
    <tr>
      <td align="center">
        <a href="screenshots/01-welcome.png">
          <img src="screenshots/thumbs/01-welcome.png" width="215" alt="Welcome Hero Card & Status Bar">
        </a><br>
        <sub><b>1. Welcome Card &amp; Top Status Bar</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/02-3dot-menu.png">
          <img src="screenshots/thumbs/02-3dot-menu.png" width="215" alt="Material 3 Bottom Sheet (3-Dot)">
        </a><br>
        <sub><b>2. Quick 3-Dot Bottom Sheet</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/03-about-dialog.png">
          <img src="screenshots/thumbs/03-about-dialog.png" width="215" alt="About Dialog">
        </a><br>
        <sub><b>3. About &amp; Hardware Info</b></sub>
      </td>
    </tr>
    <tr>
      <td align="center">
        <a href="screenshots/04-themes-submenu.png">
          <img src="screenshots/thumbs/04-themes-submenu.png" width="215" alt="1-Tap Live Appearance Hub">
        </a><br>
        <sub><b>4. Live Appearance &amp; Controls Hub</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/05-select-theme.png">
          <img src="screenshots/thumbs/05-select-theme.png" width="215" alt="Live Themes Preview">
        </a><br>
        <sub><b>5. Live Themes (8 Themes)</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/10-live-accents.png">
          <img src="screenshots/thumbs/10-live-accents.png" width="215" alt="Live Accent Colors">
        </a><br>
        <sub><b>6. Live Accent Colors (8 Accents)</b></sub>
      </td>
    </tr>
    <tr>
      <td align="center">
        <a href="screenshots/06-select-font.png">
          <img src="screenshots/thumbs/06-select-font.png" width="215" alt="Live Fonts Preview">
        </a><br>
        <sub><b>7. Live Fonts (7 Modern Fonts)</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/07-transitions.png">
          <img src="screenshots/thumbs/07-transitions.png" width="215" alt="60-120Hz Transitions">
        </a><br>
        <sub><b>8. Smooth 60–120Hz Transitions</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/08-demo-hub.png">
          <img src="screenshots/thumbs/08-demo-hub.png" width="215" alt="Demo Hub & Material 3 Icons">
        </a><br>
        <sub><b>9. Demo Hub &amp; Material 3 Icons</b></sub>
      </td>
    </tr>
    <tr>
      <td align="center">
        <a href="screenshots/09-multilanguage-utf8.png">
          <img src="screenshots/thumbs/09-multilanguage-utf8.png" width="215" alt="UTF-8 & Multilanguage">
        </a><br>
        <sub><b>10. Full UTF-8 &amp; Multilanguage</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/11-slider-control.png">
          <img src="screenshots/thumbs/11-slider-control.png" width="215" alt="Interactive slider() Control">
        </a><br>
        <sub><b>11. Interactive Touch Slider</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/12-anf-tools.png">
          <img src="screenshots/thumbs/12-anf-tools.png" width="215" alt="ANF Bootloop-Saver & Tools">
        </a><br>
        <sub><b>12. Built-In Rescue Toolkit (ANF)</b></sub>
      </td>
    </tr>
  </table>
</div>

---

## Downloads — Which ZIP Should I Use?

Grab the latest release from the [**GitHub Releases**](https://github.com/Miustone/AROMA-Next-Installer/releases) page. Every release includes **4 ready-to-flash ZIPs**:

| Download | Who Is It For? | What Does It Do? |
| :--- | :--- | :--- |
| **`AROMA-Next-Demo.zip`** | **Anyone Curious to Try `ANI`** | Safe interactive tour of every feature — Themes, Accents, Fonts, Transitions, Touch Slider, Touch Keyboard Text Input, Pre-Flash Summary, Filemanager & simulated install. **Modifies nothing on your phone!** |
| **`AROMA-Next-Filemanager.zip`** | **Every Root / Recovery User** | Standalone recovery rescue tool (`ANF`) — manage root modules, fix bootloops in 1 tap, back up `boot`/`init_boot`/`dtbo`, inspect logs, browse files & ZIPs, or quick-reboot. |
| **`AROMA-Next-Magisk-Template.zip`** | **Magisk / KernelSU / APatch Devs** | Ready-to-use module starter: write **one** config and get the **exact same 60–120Hz Material 3 Touch GUI + Stereo Speaker Audio** in both Custom Recovery **and** Magisk / KernelSU / APatch Manager (with automatic Volume-Key fallback on Android <10 / headless). |
| **`AROMA-Next-Installer.zip`** | **ROM / Kernel / Mod Devs** | Clean, minimal base installer template for custom ROMs, kernels, or traditional flashable mods. |

> **Everyday Shortcuts Inside Any `ANI` ZIP:**
> - **3-Dot Menu → `Appearance`:** Change Theme, Accent, Font, Transition, Screen Brightness, Haptics, UI Sounds, or Touch Rotation live (saved automatically!).
> - **3-Dot Menu → `Presets`:** Save your choices as a `.anipreset` file and reload them on future updates.
> - **`Vol-Down + Power`:** Take a crisp lossless PNG screenshot (saved to `/sdcard/Pictures/AROMA-Next/`).
> - **`Vol+` + `Vol-` (hold 3s):** Rotate touch input `0° → 90° → 180° → 270°` on tablets or devices with rotated touch panels.

---

## Built-In Rescue Toolkit (`AROMA-Next-Filemanager`)

Every `ANI` installer includes **`ANF`** inside its **3-Dot Menu → `Filemanager`** (or flash `AROMA-Next-Filemanager.zip` directly) with 4 simple tabs:

- **`Modules`:** See all installed **Magisk, KernelSU & APatch** modules at a glance — enable, disable, mark for uninstall, delete, browse files, or edit `module.prop` / `system.prop`.
- **`Storage`:** Full file manager for `/sdcard` with Copy, Move, Rename, Delete, Permissions, Touch Keyboard, Text Editor, and **ZIP Inspector & Extractor**.
- **`System`:** Browse Android partitions with live `[RW]` / `[RO]` status and an optional safe remount helper.
- **`Tools` (Emergency Rescue):**
  - **Bootloop-Saver:** Disable **ALL** root modules in 1 tap (or re-enable them later) without losing any module files.
  - **1-Tap Raw Boot Backup & Slot Info:** View active/inactive A/B slot, free space, and dump raw `boot`, `init_boot` & `dtbo` backups to `/sdcard/ANI/Backups/`.
  - **Color-Highlighted Log Viewer & Exporter:** Read `/tmp/recovery.log`, live kernel `dmesg`, and crash logs (`pstore`) with red/amber error highlighting, or export all logs to `/sdcard/ANI/Logs/`.
  - **Network / USB-C LAN Check:** Test USB-C Ethernet connectivity directly in Recovery.
  - **Quick Reboot & Diagnostics:** Jump straight to System, Recovery, Bootloader, or Fastbootd, or export a hardware report.

---

## Ecosystem — Powered by AROMA-Next

All of these projects are built automatically with **[`Miustone/aroma-next-action@v1`](https://github.com/Miustone/aroma-next-action)** (zero committed binaries, automatic config checks, and instant updates whenever `ANI` ships a new release):

| Project | What It Does |
| :--- | :--- |
| **[`ANI-Online`](https://github.com/Miustone/ANI-Online)** | Dynamic online hub — browse, SHA-256 verify & download/install any active `ANI` project live from GitHub (`BOOTMODE=1` or Recovery USB-C LAN) |
| **[`ANI-Root-AIO`](https://github.com/Miustone/ANI-Root-AIO)** | Universal All-in-One Root flasher (**Magisk**, **Kitsune**, **Alpha**, **KernelSU / Next / SukiSU LKM**, **APatch** with live touch SuperKey keyboard) |
| **[`ANI-RootHiding-AIO`](https://github.com/Miustone/ANI-RootHiding-AIO)** | All-in-One Root Hiding & Play Integrity stack with automated upstream updates |
| **[`ANI-SmaliPatcher`](https://github.com/Miustone/ANI-SmaliPatcher)** | On-device Android 10–17 `services.jar` patcher with fast native in-recovery patching |
| **[`ANI-DFE-RO2RW`](https://github.com/Miustone/ANI-DFE-RO2RW)** | Disable Force Encryption + Read-Only to Read-Write (RO2RW) AIO flasher |
| **[`ANI-Debloater`](https://github.com/Miustone/ANI-Debloater)** | Dynamic Systemless Debloater with live app discovery & safety risk tiers |
| **[`ANI-DeviceTree-Forge`](https://github.com/Miustone/ANI-DeviceTree-Forge)** | On-device partition & metadata dumper for building Custom ROM / Recovery device trees |
| **[`AROMA-Next-AnyKernel3`](https://github.com/Miustone/AROMA-Next-AnyKernel3)** | Official **AnyKernel3** custom kernel template (Android 10–16+ GKI 2.0 & Non-GKI) |
| **[`NLSound`](https://github.com/Miustone/NLSound)** | Hi-Fi audio tuning module with full 60–120Hz Material 3 Touch GUI + Stereo Audio in both Recovery & Root Apps from one config |

---

## Verified Recoveries & Devices

| Device | Recovery | Status |
| :--- | :--- | :--- |
| **Google Pixel 7 Pro** (`cheetah`, Android 16/17) | OrangeFox R12.0 & **AERA Recovery** | Verified (`exynos-drm` + Live `BOOTMODE=1` Touch GUI & Stereo Audio) |
| **OnePlus 15** *(+ Qualcomm `msm_drm` devices)* | **AERA Recovery** | Verified (Dual-LM + Frame Mirror compatible) |
| **Tablets & AOSP Recoveries** *(contributed by `@ArKT-7`)* | AOSP Recovery / TWRP | Verified (DRM split-display, master takeover, UI/Font scaling & unmounted ramdisk safety) |

> Tested on another phone or recovery? Open a GitHub Issue or share your `/sdcard/ANI/` log to help expand compatibility!

---

## For Developers & Power Users

All technical details are kept neatly out of the way in dedicated docs so this README stays easy to read:

- 📖 **[Complete Wiki & Developer Guide (`WIKI.md`)](WIKI.md)** — 32-bit ARGB8888 + NEON architecture, modular codebase map, Dual-Mode (`BOOTMODE=0/1` & `EXIT 77`), **Declarative `ani-wizard.json` schema** ([example](docs/examples/ani-wizard.json)), every Edify command (`wizard`, `slider`, `inputbox`, `summary`, `preset_save/load`, `sound`, `net_status`, `require_network`, `handover_to_recovery`), `aroma-mod-lib.sh`, `--check-config` linter, unit tests & building from source.
- ⚡ **[Reusable GitHub Action (`Miustone/aroma-next-action`)](https://github.com/Miustone/aroma-next-action)** — Package your module, kernel, or ROM with `ANI` in 8 lines of YAML.
- 🎬 **[Host-Side Frame Mirror Spec (`docs/FRAME-MIRROR.md`)](docs/FRAME-MIRROR.md)** — Opt-in tear-free frame export for recovery screen recording (contributed by `@jeanrivera`).
- 📝 **[Full Release Changelog (`CHANGELOG.md`)](CHANGELOG.md)** — Complete release-by-release history since the original `amarullz/AROMA-Installer` fork.

---

<div align="center">

*Licensed under **Apache License 2.0** — Original AROMA Installer © 2011–2013 Ahmad Amarullah (`amarullz`) | AROMA-Next-Installer © 2026 [Miustone](https://github.com/Miustone)*

</div>
