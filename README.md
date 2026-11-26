# Firefox2Switch

Browser homebrew native untuk **Nintendo Switch** (`.nro`, Horizon OS via `devkitA64` + `libnx`) yang membawa pengalaman dan desain **Firefox for Android (Fenix)** ke Nintendo Switch dengan dukungan penuh **Joy-Con**, **Pro Controller**, dan **Touchscreen**.

---

## Fitur Utama

- **Desain Ala Firefox for Android (Fenix / Acorn)**
  - Tema **Dark** & **Light** (Acorn palette) yang bisa diganti langsung dari menu.
  - **Bottom Toolbar** sebagai default (seperti Firefox Android) atau bisa dipindah ke atas (**Top Toolbar**).
  - Halaman **New Tab / Home** lengkap dengan kolom pencarian, grid **Shortcuts & Bookmarks**, dan riwayat terbaru.
- **Mode Browsing Hybrid (Native Reader + Switch WebKit)**
  - **Native Built-in Mode (`libcurl` + HTML Parser)**: Mengambil halaman HTTP/HTTPS langsung menggunakan User-Agent Firefox for Android (`Firefox/132.0`), menampilkan artikel, judul, daftar, blok kode, dan tautan yang bisa dinavigasi dengan D-Pad/Touch langsung di dalam `.nro`.
  - **Full WebKit Mode (`Y`)**: Meluncurkan Web Applet bawaan Nintendo Switch (`webPageCreate`) untuk situs berbasis JavaScript/media berat, lalu kembali ke Firefox2Switch dengan mulus.
- **Multi-Tab (hingga 12 tab)** dengan **Tab Tray**, riwayat **Back / Forward** per tab, dan perpindahan cepat via `L` / `R`.
- **Keyboard Native Nintendo Switch (`swkbd`)** untuk mengetik URL atau pencarian (mendukung DuckDuckGo, Google, Wikipedia, dan Bing).
- **Penyimpanan Persisten** di SD Card (`sdmc:/switch/Firefox2Switch/data.json`) untuk Bookmarks, History, dan Settings.

---

## Kontrol Joy-Con / Pro Controller

| Tombol | Fungsi |
| :--- | :--- |
| **D-Pad Atas / Bawah** | Navigasi link / item menu / scroll |
| **Left / Right Stick** | Scroll halaman halus (Right Stick lebih cepat) |
| **A** | Buka link / pilih item |
| **B** | Kembali (Back) / tutup menu atau modal |
| **X** | Buka Address / Search Bar (`swkbd`) |
| **Y** | Buka URL aktif di **Switch Full WebKit Applet** |
| **L / R** | Pindah ke Tab sebelumnya / berikutnya |
| **ZL / ZR** | History Back / Forward |
| **+** (Plus) | Buka Menu & Settings (Tema, Toolbar, Search Engine, Exit) |
| **-** (Minus) | Tambah / hapus Bookmark halaman aktif |
| **Touchscreen** | Tap tombol/link & geser (drag) untuk scroll |

---

## Instalasi di Nintendo Switch

1. Download `Firefox2Switch.nro` dari tab **Actions** (artifact build) atau build sendiri dari source.
2. Salin file ke SD Card Nintendo Switch:
   ```text
   sdmc:/switch/Firefox2Switch/Firefox2Switch.nro
   ```
3. Buka **Homebrew Menu** (disarankan menggunakan **Title Override** — tahan `R` saat membuka game — agar memori penuh dan Switch WebKit Applet bekerja optimal).
4. Jalankan **Firefox2Switch**.

---

## Cara Build dari Source

### Menggunakan Docker (`devkitpro/devkita64`)
```bash
docker run --rm -v "$(pwd):/src" -w /src devkitpro/devkita64:latest make -j$(nproc)
```
Output binary akan dihasilkan di `Firefox2Switch.nro`.

### Menggunakan devkitPro Lokal
Pastikan `devkitA64`, `libnx`, dan portlibs Switch (`switch-sdl2`, `switch-sdl2_ttf`, `switch-curl`, `switch-mbedtls`, `switch-zlib`) sudah terpasang:
```bash
make -j$(nproc)
```

### Menjalankan Unit Test (Linux Host)
```bash
g++ -std=c++17 -Wall -Wextra -Isource \
  tests/test_core.cpp source/html_parser.cpp source/storage.cpp source/browser_state.cpp \
  -x c++ - -o /tmp/test_core -lpthread <<'EOF'
#include "net_client.hpp"
namespace f2s::net {
void init() {}
void shutdown() {}
HttpResponse fetchUrl(const std::string& url) { return {false, 0, url, "", "", "stub"}; }
}
EOF
/tmp/test_core
```

---

## Struktur Proyek

- `source/main.cpp` — Entry point aplikasi
- `source/platform.*` — Abstraksi Nintendo Switch (`romfs`, `socket`, `nifm`, `swkbd`, `webPageCreate`) & fallback desktop
- `source/net_client.*` — Klien HTTP/HTTPS `libcurl` dengan User-Agent Firefox for Android
- `source/html_parser.*` — Parser HTML, decoder entitas, dan resolver URL relatif
- `source/browser_state.*` — Manajemen multi-tab, stack navigasi, dan fetch asynchronous
- `source/storage.*` — Penyimpanan Bookmarks, History, dan Settings
- `source/ui_renderer.*` & `source/theme.hpp` — UI SDL2 + SDL2_ttf bertema Firefox Acorn
- `romfs/fonts/` — Font DejaVu yang dibundel ke RomFS `.nro`
- `icon.jpg` — Ikon 256×256 untuk Homebrew Menu Switch
