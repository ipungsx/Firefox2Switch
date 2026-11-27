# Firefox2Switch

**Real Mozilla Firefox (Debian ARM64 Firefox ESR — Gecko + SpiderMonkey + WebRender) running as a native Nintendo Switch homebrew (`.nro`) inside Horizon OS.**

Tidak menggunakan WebKit bawaan Switch. Kernel Linux dijalankan sebagai library (**LKL**) di dalam `.nro`, lalu menjalankan binary **Debian ARM64 Firefox ESR** asli secara native (ARM64-on-ARM64) melalui loader ELF & Wayland compositor (`gx`) yang terhubung langsung ke GPU dan audio Nintendo Switch.

---

## Fitur Utama

- **Engine Firefox Asli (Gecko + SpiderMonkey + WebRender)** — bukan wrapper WebKit bawaan Switch.
- **Profile Persisten (`profile.ext4`)** — cookies, history, bookmark, dan login tersimpan di SD card.
- **Launcher & Overlay Menu (`+`)** — kolom pencarian, shortcut **Firefox**, **YouTube**, **My Sites**, **GitHub**, **Downloads**, **Firefox Settings (`about:preferences`)**, dan pengaturan kontrol.
- **Kontrol Lengkap** — Touchscreen (tap + pinch-to-zoom), Joy-Con / Pro Controller (Left Stick sebagai pointer, `ZR` klik kanan, keyboard layar Switch, keyboard USB).
- **1080p Docked / 720p Handheld**, mode Portrait, dan Dark Theme.
- **Download ke SD Card** — tersimpan otomatis di `sdmc:/switch/Firefox2Switch/Downloads/`.

---

## Cara Instalasi di Nintendo Switch

1. Unduh **`Firefox2Switch.nro`** dan **`firefox-full.ext4`** dari halaman [Releases](https://github.com/ipungsx/Firefox2Switch/releases/latest).
2. Salin keduanya ke SD Card Nintendo Switch:
   ```text
   sdmc:/switch/Firefox2Switch/Firefox2Switch.nro
   sdmc:/switch/Firefox2Switch/firefox-full.ext4
   ```
   *(Jika hanya menyalin `Firefox2Switch.nro`, launcher juga dapat mengunduh `firefox-full.ext4` secara otomatis saat pertama kali dijalankan.)*
3. **Buat Forwarder 39-bit menggunakan Sphaira** *(wajib di Switch agar tersedia ~1,9 GB RAM dan memory mapping Linux bekerja)*:
   - Buka **Sphaira** → sorot `Firefox2Switch.nro`
   - Tekan **X** → **Install Forwarder** → ubah **Address Space** menjadi **39-bit** → **Create Forwarder**
4. Jalankan **Firefox2Switch** langsung dari **HOME Menu** Switch.

---

## Arsitektur

```text
Firefox2Switch.nro
├─ host_nx.c     Horizon OS host: memori, thread, layar, Joy-Con, audio, SD card, jaringan (libnx)
├─ LKL           Linux Kernel Library: filesystem ext4, socket, pipe, epoll
├─ gx            ARM64-on-ARM64 Linux ELF loader & syscall trampoline
│  ├─ gelf.c     memuat ELF & .so guest      gmem.c  manajemen memori guest
│  ├─ gsys.c     terjemahan syscall Linux    tramp.S patching instruksi svc
│  ├─ wl.c       Wayland compositor          glwin.c render window ke GPU Switch
│  ├─ overlay.c  menu overlay tombol +       nat.c   NAT jaringan LKL ke socket Horizon
├─ launcher/     home screen, pengaturan, dan updater GitHub Releases
└─ guest         Debian ARM64 firefox-esr + library-nya (libEGL/libGLESv2/libasound diganti shim gx)
```

---

## Cara Build dari Source

### 1. Build Image Docker (`firefox2switch-gx`)
```bash
docker build -t firefox2switch-gx gx/docker
```

### 2. Clone LKL & Build `liblkl.a`, `gx`, dan `firefox-full-switch.ext4`
```bash
mkdir -p work
git clone --depth 1 https://github.com/lkl/linux.git work/linux
docker run --rm -v "$(pwd):/project" -v "$(pwd)/work:/work" firefox2switch-gx bash -c "
  bash /project/gx/build-lkl.sh &&
  NO_TESTS=1 bash /project/gx/build-pc.sh &&
  NO_TESTS=1 bash /project/gx/build-firefox.sh
"
```

### 3. Build `Firefox2Switch.nro` (Nintendo Switch)
```bash
docker run --rm -v "$(pwd):/project" -v "$(pwd)/work:/work" devkitpro/devkita64:latest bash -c "
  apt-get update && apt-get install -y flex bison bc libelf-dev cpio rsync build-essential python3 git &&
  bash /project/gx/build-nx.sh
"
```
Output SD card siap pakai ada di `gx/dist-nx/switch/Firefox2Switch/`.

---

## Credits & License

- **[shodowlo/chromium-nx](https://github.com/shodowlo/chromium-nx)** — arsitektur `gx` (ARM64 ELF loader, Wayland compositor, GPU/audio shims, launcher) untuk Nintendo Switch.
- **[mnnobre/lkl-switch](https://github.com/mnnobre/lkl-switch)** — proyek asli Linux as a Library (LKL) di dalam `.nro`.
- **[LKL](https://github.com/lkl/linux)**, **[libnx](https://github.com/switchbrew/libnx)** / devkitPro, Mesa, dan **Mozilla Firefox**.

Kernel LKL berlisensi GPL-2.0; lihat [LICENSE](LICENSE) untuk detail lengkap.
