# SwitchFox

Buy me a coffee, and support my next project, Thanks

https://ko-fi.com/ipungsx https://saweria.co/ipungsx

A native **Gecko / SpiderMonkey / WebRender** web browser for the Nintendo Switch (Homebrew `.nro`), running ARM64 Firefox ESR directly on Horizon OS.

<p align="center">
  <img src="docs/screenshots/launcher.jpg" alt="SwitchFox Launcher" width="420" />
  <img src="docs/screenshots/browser.jpg" alt="SwitchFox Browser" width="420" />
</p>

## Overview

SwitchFox does **not** use the Nintendo Switch's built-in WebKit applet. Instead, it embeds a Linux kernel as a library (**LKL**) inside the `.nro` and executes an unmodified **Debian ARM64 Firefox ESR** binary natively (ARM64-on-ARM64) through the `gx` ELF loader and Wayland compositor, bridged directly to Switch graphics, audio, touch, and controller input.

## Features

- **Native ARM64 Gecko Engine**: Full modern HTML5, CSS, JavaScript (SpiderMonkey Baseline + IonMonkey + Wasm JIT), TLS/HTTPS, and WebRender rendering.
- **Native Switch Controls & Auto On-Screen Keyboard**:
  - **Touchscreen**: Tap to click, drag to scroll; tapping or clicking text inputs and search fields automatically opens the Switch on-screen keyboard (`zwp_text_input_v3`).
  - **Left Stick**: Smooth 60 FPS hardware-composited arrow cursor (`A` to click).
  - **Right Stick**: Smooth page scrolling.
  - **`+` Button**: In-browser overlay menu (full screen, orientation, controls, keyboard, clipboard, launcher/quit).
- **Custom Launcher & Auto-Updater**: Redesigned ambient gradient home screen with quick apps, bookmarks (`My sites`), downloads manager, hardware rendering toggle, and one-tap updates via **Settings -> Check now**.
- **Animated Startup Splash**: Smooth loading indicator while initializing LKL and the browser engine.

## Installation

1. Download **`SwitchFox.nro`** and **`switchfox.ext4`** from the latest [Releases](https://github.com/ipungsx/SwitchFox/releases/latest) page.
2. Copy both files to your SD card at:
   ```text
   sdmc:/switch/SwitchFox/SwitchFox.nro
   sdmc:/switch/SwitchFox/switchfox.ext4
   ```
3. Launch via **Title Override** (hold `R` while launching a game to open hbmenu with full RAM access) or create a **39-bit Forwarder** using **Sphaira**:
   - Highlight `SwitchFox` -> press `X` -> **Install Forwarder** -> **Address Space: `39-bit`** -> **Create Forwarder**.
4. *(Optional)* If upgrading from an older version after a crash, deleting `sdmc:/switch/SwitchFox/profile.ext4` once will recreate a fresh profile on next launch.

> **Note:** Applet Mode (Album) does not provide enough memory or address space. Always run via Title Override or a 39-bit Forwarder.

## Controls

| Input | Action |
| :--- | :--- |
| **Touchscreen Tap** | Left click / focus text field (auto-opens Switch keyboard) |
| **Touchscreen Hold (~0.5s)** | Right click (opens **Copy / Cut / Paste / Select All** menu) |
| **Touchscreen Drag** | Scroll page vertically |
| **Left Analog Stick** | Move arrow cursor |
| **`A` Button** | Click / hold + drag to select text / open keyboard on text field |
| **`ZR` Button** | Right click (opens **Copy / Cut / Paste** menu) |
| **Right Analog Stick** | Scroll page |
| **`Y` Button** | Open Switch on-screen keyboard for address bar |
| **`+` Button** | Open browser overlay menu (includes **Clipboard Copy/Paste**) / Quit |

## Building from Source

The repository includes a reproducible GitHub Actions workflow (`.github/workflows/build.yml`) using Docker:

1. **Build the ARM64 browser rootfs (`switchfox.ext4`)**:
   ```bash
   docker build -t switchfox-gx gx/docker
   git clone --depth 1 https://github.com/lkl/linux.git /tmp/sf-work/linux
   docker run --rm -v "$(pwd):/project" -v /tmp/sf-work:/work switchfox-gx bash -c \
     "set -eu; bash /project/gx/build-lkl.sh && NO_TESTS=1 bash /project/gx/build-pc.sh && NO_TESTS=1 bash /project/gx/build-firefox.sh"
   ```
2. **Build `SwitchFox.nro`**:
   ```bash
   docker run --rm -v "$(pwd):/project" -v /tmp/sf-work:/work devkitpro/devkita64:latest bash -c \
     "set -eu; apt-get update -qq && apt-get install -y -qq flex bison bc libelf-dev cpio rsync build-essential python3 git && bash /project/gx/build-nx.sh"
   ```
   Output files will be in `gx/dist-nx/switch/SwitchFox/`.

## Changelog

See [CHANGELOG.md](CHANGELOG.md) for full release notes and version history.

## Credits & License

- Built upon the **LKL + `gx`** architecture adapted from [shodowlo/chromium-nx](https://github.com/shodowlo/chromium-nx) and [mnnobre/lkl-switch](https://github.com/mnnobre/lkl-switch).
- GPU / OpenGL ES 3.2 & EGL driver for Nintendo Switch (Horizon OS) powered by **Mesa 26.3.1** from [danfromtico/mesa-switch](https://github.com/danfromtico/mesa-switch) (MIT).
- Powered by upstream [Mozilla Firefox ESR](https://www.mozilla.org/firefox/) (MPL-2.0), [Linux Kernel Library (LKL)](https://github.com/lkl/linux) (GPL-2.0), [Mesa](https://www.mesa3d.org/) (MIT), and [devkitPro / libnx](https://devkitpro.org/) (ISC).
- Licensed under the **GNU General Public License v2.0** — see [LICENSE](LICENSE) for full terms. Reproducible build scripts and `gx/docker/Dockerfile` are included in this repository; upstream Debian ARM64, Firefox ESR, and LKL source packages are available from their respective upstream projects.

## Legal & Disclaimer

- **Mozilla** and **Firefox** are trademarks of the **Mozilla Foundation**.
- **Nintendo Switch** is a trademark of **Nintendo Co., Ltd.**
- **SwitchFox** is an independent, community-developed open-source homebrew project and is **not affiliated with, endorsed by, or sponsored by** Mozilla Foundation or Nintendo Co., Ltd.
- This software is provided **"as is"**, without warranty of any kind. No proprietary Nintendo SDK code or console keys are included in this repository.
