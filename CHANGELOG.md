# Changelog

All notable changes to **Firefox2Switch** are documented in this file.

## [v2.0.5]

### Added
- New glossy HD Firefox2Switch icon for the Nintendo Switch Homebrew Menu and launcher.
- Instant animated loading ring starting at `t = 0` (visible immediately during profile initialization, LKL boot, and Firefox startup with clean EGL handoff).

### Fixed
- **Horizon OS 96-thread limit crash**: Trimmed Firefox background thread pools (disabled IndexedDB, disk cache in favor of RAM cache, hover/urlbar WebRender popups, SafeBrowsing/tracking lists, HTTP/3, Glean telemetry, GMP, and GTK accessibility bridge) and freed 2 unused host debug threads (`display`, `probe`) in Wayland mode.
- **Blurry square cursor & black loader screen**: Fixed vertex shader texture UV mapping so the cursor renders as a razor-sharp arrow pointer and the animated startup ring renders cleanly centered.
- **Touchscreen responsiveness**: Fixed `wl_pointer` coordinate entry order, increased touch-to-scroll slop threshold to 22 px so finger taps register reliably as clicks, and dispatched realistic 25 ms delayed left-click release events.

### Performance
- Re-enabled single-threaded SpiderMonkey Baseline JIT (while keeping Ion JIT disabled) for significantly faster Google Search, YouTube, and Shorts page loading.
- Switched Firefox cache from SD card disk cache to 128 MB RAM cache for faster page loads and fewer I/O threads.

## [v2.0.4]

### Changed
- Replaced CPU full-frame blending with GPU quad compositing for smooth 60 FPS cursor and overlay rendering.
- Translated single-finger touch events to `wl_pointer` click and vertical scroll events.
- Reduced Firefox background worker, prefetch, and connection thread counts.

## [v2.0.3]

### Changed
- Removed the yellow content-sandbox warning banner by dropping `MOZ_DISABLE_CONTENT_SANDBOX=1`.
- Hidden raw startup debug console output during browser launch.
- Enabled Firefox Android Mobile User-Agent and dark theme by default.

## [v2.0.2]

### Changed
- Tuned Firefox for single-core scheduling (`-c1`, `RAYON_NUM_THREADS=1`) and lowered SpiderMonkey memory high-water mark.

## [v2.0.1]

### Fixed
- Bundled `/usr/share/X11/xkb` and `/usr/share/mime` for `xkbcommon` and `GdkPixbuf`.
- Disabled Wayland proxy (`MOZ_DISABLE_WAYLAND_PROXY=1`) to prevent `ioctl(FIONREAD)` hangs.
- Synthesized `/proc/self/maps` stack entries for `pthread_getattr_np()` and masked `memfd_create` flags.
- Patched `libxul.so` single-process e10s gates so Firefox ESR runs cleanly without `fork()`.

## [v2.0.0]

### Added
- Full architecture overhaul from Switch WebKit applet wrapper to native Debian ARM64 Mozilla Firefox ESR running on LKL + `gx` Wayland compositor.
