# Firefox2Switch

A native **Mozilla Firefox ESR** web browser for the Nintendo Switch (Homebrew `.nro`), running real **Gecko**, **SpiderMonkey**, and **WebRender** directly on Horizon OS.

## Overview

Firefox2Switch does **not** use the Nintendo Switch's built-in WebKit applet. Instead, it embeds a Linux kernel as a library (**LKL**) inside the `.nro` and executes an unmodified **Debian ARM64 Firefox ESR** binary natively (ARM64-on-ARM64) through the `gx` ELF loader and Wayland compositor, bridged directly to Switch graphics, audio, touch, and controller input.

## Features

- **Real Mozilla Firefox ESR (ARM64)**: Full modern HTML5, CSS, JavaScript (SpiderMonkey), TLS/HTTPS, and WebRender rendering.
- **Native Switch Controls**:
  - **Touchscreen**: Tap to click, drag to scroll, tap the address bar to open the Switch on-screen keyboard.
  - **Left Stick**: Smooth 60 FPS hardware-composited arrow cursor (`A` to click).
  - **Right Stick**: Smooth page scrolling.
  - **`+` Button**: In-browser overlay menu (address bar, tabs, navigation, settings, quit).
- **Custom Launcher & Auto-Updater**: Built-in launcher with bookmarks, quick sites, and one-tap updates via **Settings → Check now**.
- **Animated Startup Splash**: Smooth loading indicator while initializing LKL and Firefox.
- **Dark Mode & Mobile Layout**: Lightweight dark-themed mobile layouts for faster rendering on Switch hardware.

## Installation

1. Download **`Firefox2Switch.nro`** and **`firefox-full.ext4`** from the latest [Releases](https://github.com/ipungsx/Firefox2Switch/releases/latest) page.
2. Copy both files to your SD card at:
   ```text
   sdmc:/switch/Firefox2Switch/Firefox2Switch.nro
   sdmc:/switch/Firefox2Switch/firefox-full.ext4
   ```
3. Launch via **Title Override** (hold `R` while launching a game to open hbmenu with full RAM access) or create a **39-bit Forwarder** using **Sphaira**:
   - Highlight `Firefox2Switch` → press `X` → **Install Forwarder** → **Address Space: `39-bit`** → **Create Forwarder**.
4. *(Optional)* If upgrading from an older version after a crash, deleting `sdmc:/switch/Firefox2Switch/profile.ext4` once will let Firefox recreate a fresh profile on next launch.

> **Note:** Applet Mode (Album) does not provide enough memory or address space. Always run via Title Override or a 39-bit Forwarder.

## Controls

| Input | Action |
| :--- | :--- |
| **Touchscreen Tap** | Left click / focus text field |
| **Touchscreen Drag** | Scroll page vertically |
| **Left Analog Stick** | Move arrow cursor |
| **`A` Button** | Click at cursor position |
| **Right Analog Stick** | Scroll page |
| **`Y` Button** | Open Switch on-screen keyboard |
| **`+` Button** | Open browser overlay menu / Quit |

## Building from Source

The repository includes a reproducible GitHub Actions workflow (`.github/workflows/build.yml`) using Docker:

1. **Build the ARM64 Firefox rootfs (`firefox-full.ext4`)**:
   ```bash
   docker build -t firefox2switch-gx gx/docker
   git clone --depth 1 https://github.com/lkl/linux.git /tmp/f2s-work/linux
   docker run --rm -v "$(pwd):/project" -v /tmp/f2s-work:/work firefox2switch-gx bash -c \
     "set -eu; bash /project/gx/build-lkl.sh && NO_TESTS=1 bash /project/gx/build-pc.sh && NO_TESTS=1 bash /project/gx/build-firefox.sh"
   ```
2. **Build `Firefox2Switch.nro`**:
   ```bash
   docker run --rm -v "$(pwd):/project" -v /tmp/f2s-work:/work devkitpro/devkita64:latest bash -c \
     "set -eu; apt-get update -qq && apt-get install -y -qq flex bison bc libelf-dev cpio rsync build-essential python3 git && bash /project/gx/build-nx.sh"
   ```
   Output files will be in `gx/dist-nx/switch/Firefox2Switch/`.

## Changelog

See [CHANGELOG.md](CHANGELOG.md) for full release notes and version history.

## Credits & License

- Built upon the **LKL + `gx`** architecture adapted from [shodowlo/chromium-nx](https://github.com/shodowlo/chromium-nx) and [mnnobre/lkl-switch](https://github.com/mnnobre/lkl-switch).
- Powered by [Mozilla Firefox ESR](https://www.mozilla.org/firefox/) (MPL-2.0), [Linux Kernel Library (LKL)](https://github.com/lkl/linux) (GPL-2.0), [Mesa](https://www.mesa3d.org/) (MIT), and [devkitPro / libnx](https://devkitpro.org/) (ISC).
- Licensed under the **GNU General Public License v2.0** — see [LICENSE](LICENSE) for full terms. Reproducible build scripts and `gx/docker/Dockerfile` are included in this repository; upstream Debian ARM64, Firefox ESR, and LKL source packages are available from their respective upstream projects.

## Legal & Disclaimer

- **Firefox** is a trademark of the **Mozilla Foundation**.
- **Nintendo Switch** is a trademark of **Nintendo Co., Ltd.**
- **Firefox2Switch** is an independent, community-developed open-source homebrew project and is **not affiliated with, endorsed by, or sponsored by** Mozilla Foundation or Nintendo Co., Ltd.
- This software is provided **"as is"**, without warranty of any kind. No proprietary Nintendo SDK code or console keys are included in this repository.
