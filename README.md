# Kam32

**Bahasa Indonesia** | [English](README_EN.md)

> **Tutorial:** <a href="TUTORIAL.md">Tutorial lengkap (English) — flashing, wiring, dan penggunaan</a> · <a href="TUTORIAL_ID.md">Tutorial lengkap (Bahasa Indonesia)</a>

Kam32 adalah proyek kamera ESP32-CAM (AI-Thinker) kecil dengan pengontrol desktop dan antarmuka web bawaan. Firmware mengambil foto JPEG, menyimpannya di LittleFS, menampilkan live view dan OSD di TFT, menyediakan protokol perintah serial sederhana, serta menjalankan panel web melalui Wi-Fi AP untuk mengelola foto dan pengaturan perangkat. GUI desktop dapat menampilkan daftar foto, mengambilnya lewat USB-serial, menampilkan pratinjau, dan menyimpannya secara lokal.

Versi firmware saat ini adalah **v1.6**.

## Fitur

- **Firmware ESP32-CAM** — pengambilan JPEG, penyimpanan LittleFS, live view TFT dengan OSD, tampilan daftar, dan indikator status.
- **Panel web Wi-Fi AP** — antarmuka bertab untuk file, pengaturan kamera, kontrol sistem, serta status/log.
- **Kontrol serial** — perintah satu karakter ditambah handshake baud cepat untuk transfer foto.
- **Penyimpanan pengaturan** — pengaturan disimpan di NVS (`Preferences`, namespace `kam32`) dan bertahan setelah reboot.
- **Dua GUI desktop** dengan perilaku yang sama:
  - `kam32_gui.py` — versi Python (PySide6)
  - `kam32_gui.cpp` — versi C++ satu file (Qt6 Widgets) yang dibuild menjadi binary native
- **Opsi panel tombol hardware** — firmware Arduino Nano ada di `nano_control/`.
- **Rilis siap pakai** — binary ESP32-CAM dan Nano v1.6 ada di `release/`.

## Struktur proyek

```text
.
├── src/                  # Firmware ESP32-CAM (Arduino/PlatformIO)
│   ├── main.cpp          # Loop perintah serial, handshake baud, alur kontrol
│   ├── camera.cpp/.h     # Pengambilan kamera, resolusi/kualitas + efek film
│   ├── storage.cpp/.h    # Penyimpanan LittleFS, statistik, rename, kebijakan retensi
│   ├── display.cpp/.h    # Inisialisasi dan penggambaran TFT
│   ├── ui.cpp/.h         # UI/status/daftar di perangkat + indikator AP OFF
│   ├── osd.cpp/.h        # Overlay on-screen display
│   ├── settings.cpp/.h   # Penyimpanan pengaturan berbasis NVS (namespace "kam32")
│   ├── web_portal.cpp/.h # State machine Wi-Fi AP + route REST/API
│   ├── web_ui.cpp/.h     # HTML/CSS/JS panel web (PROGMEM)
│   ├── weblog.cpp/.h     # Ring buffer log di RAM (dicerminkan ke Serial)
│   ├── flash.cpp/.h      # Kontrol flash LED + persistensi
│   └── version.h         # Konstanta versi firmware
├── include/              # Direktori include PlatformIO
├── docs/                 # Catatan desain dan rencana implementasi
├── nano_control/         # Firmware panel 4 tombol Arduino Nano
├── release/              # File rilis v1.6 siap pakai
├── platformio.ini        # Environment PlatformIO (esp32cam)
├── kam32_gui.py          # GUI desktop (Python)
├── kam32_gui.cpp         # GUI desktop (C++, satu file)
├── TUTORIAL.md           # Tutorial lengkap (English)
├── TUTORIAL_ID.md        # Tutorial lengkap (Bahasa Indonesia)
├── README.md             # README (Bahasa Indonesia)
├── README_EN.md          # README (English)
└── LICENSE               # Lisensi MIT
```

## Cara kerja

### Firmware (ESP32-CAM)

- Boot pada **baud 115200** (serial monitor dan kontrol selalu dimulai di sini).
- Menginisialisasi TFT, kamera, dan penyimpanan LittleFS.
- Menjalankan Wi-Fi AP `Kam32-2.4Ghz` (password default `Kam32-josjis`, IP `192.168.4.1`) untuk antarmuka web. Daya pancar AP rendah saat idle dan dinaikkan ketika klien web terhubung. Saat klien terhubung, kamera dijeda dan server web berjalan; ketika semua klien terputus, kamera diinisialisasi ulang dengan pengaturan yang tersimpan.
- Menerima perintah satu karakter/baris lewat serial:

  | Perintah | Aksi |
  |---|---|
  | `s` | Ambil dan simpan foto |
  | `l` | Tampilkan daftar foto tersimpan (juga mengubah tampilan daftar di TFT) |
  | `p <n>` | Dump foto `n` sebagai base64 lewat serial |
  | `c` | Hapus semua foto tersimpan |
  | `f` | Toggle flash LED (disimpan ke NVS) |
  | `t` | Ganti efek film: Default -> Negative -> Custom (disimpan ke NVS) |
  | `h` | Tampilkan bantuan |

- Transfer foto memakai handshake baud cepat:
  - `SYN` -> `SYN-ACK`
  - `BAUD <rate>` -> `BAUD-ACK <rate>`, lalu firmware berpindah baud
  - Setelah dump `p <n>` selesai, firmware kembali ke 115200
  - Watchdog mengembalikan ke 115200 jika baud cepat tidak terkonfirmasi (keamanan)

### Protokol transfer foto

Ketika GUI meminta foto (`p <n>`), firmware mengalirkan:

```text
-----BEGIN IMG_00001.JPG-----
<baris base64>
-----END IMG_00001.JPG-----
```

GUI mendekode payload base64 menjadi JPEG, menampilkan pratinjau, dan menyimpannya otomatis ke `./photos/`.

### GUI desktop

Kedua GUI menyediakan alur yang sama:

1. Pilih port serial dan hubungkan (DTR/RTS ditahan rendah agar ESP32-CAM tidak reset ke mode flashing).
2. Kirim perintah (`Save`, `List`, `Clear`, `Flash`, `Theme`, `Help`).
3. Klik entri foto untuk mengambilnya. GUI menegosiasikan baud lebih cepat (`460800` -> `921600`, dengan fallback) untuk transfer, lalu kembali ke `115200`.
4. Tampilkan pratinjau gambar dan simpan otomatis ke `./photos/` (atau gunakan **Save as...**).

### Antarmuka web

Firmware menjalankan Wi-Fi access point yang selalu aktif:

- **SSID:** `Kam32-2.4Ghz` (default; bisa diubah dari UI web)
- **Password:** `Kam32-josjis` (default; 8–63 karakter)
- **URL:** `http://192.168.4.1/`

TFT menampilkan SSID/password/IP saat boot dan selama mode web aktif. Kamera dan server web tidak pernah berjalan bersamaan: menghubungkan klien web menjeda kamera, dan memutus koneksi (atau menutup tab browser) menginisialisasi ulang kamera dengan pengaturan yang tersimpan.

#### Tab

- **Files** — manajer file LittleFS: grafik penyimpanan (terpakai/bebas, jumlah foto, total ukuran), pratinjau thumbnail, unduh, hapus multi-pilih (dengan pilih semua), rename (`IMG_#####.JPG`), hapus semua, dan pengaturan retensi (`max_photos` = 0 untuk tanpa batas, `auto_del` = hapus foto tertua saat penyimpanan penuh).
- **Camera** — efek film (`Default` = B&W Vintage, `Negative`, `Custom` dengan kecerahan/kontras/saturasi yang bisa diatur), resolusi (`QVGA`, `CIF`, `VGA`), kualitas JPEG (10–63), toggle flash LED, dan pengaturan tampilan/OSD (OSD storage, OSD FPS, bottom hint bar, jumlah baris daftar 1–19, timeout daftar 2–60 detik). Pengaturan sensor disimpan di NVS dan diterapkan setelah mode web selesai (inisialisasi ulang kamera); flash berlaku langsung.
- **System** — info perangkat (versi firmware, SSID, IP, penggunaan penyimpanan, jumlah foto), ubah SSID/password AP (disimpan ke NVS dan reboot ESP32), reboot, hapus semua foto, format LittleFS (tidak menghapus pengaturan NVS), serta backup/restore pengaturan dalam format JSON.
- **Status** — versi firmware, uptime, heap/PSRAM bebas, ukuran flash, IP, SSID AP/jumlah klien/status AP, statistik penyimpanan, efek film/resolusi/kualitas/flash yang aktif, serta log viewer dari ring buffer RAM 4 KB (refresh otomatis selama tab terbuka).

#### API

Endpoint JSON (semua respons berupa JSON kecuali `/api/logs`, stream file, dan shell HTML):

| Method | Path | Tujuan |
|---|---|---|
| GET | `/` | HTML panel web |
| GET | `/api/settings` | JSON pengaturan saat ini |
| POST | `/api/settings` | Perbarui pengaturan (JSON parsial; atomik, invalid -> 400) |
| POST | `/api/settings/import` | Restore JSON pengaturan (atomik; key tak dikenal diabaikan) |
| GET | `/api/files` | Statistik penyimpanan + daftar foto |
| POST | `/api/files/delete` | `{ "names": ["IMG_00001.JPG", ...] }` |
| POST | `/api/files/rename` | `{ "from": "...", "to": "..." }` |
| POST | `/api/storage/delete-all` | Hapus semua foto |
| POST | `/api/storage/format` | `{ "confirm": true }` — format LittleFS |
| POST | `/api/system/reboot` | Reboot ESP32 |
| GET | `/api/status` | JSON perangkat/status |
| GET | `/api/logs` | Ring buffer log (text/plain) |
| GET | `/view?name=`, `/download?name=` | Stream/tampilkan foto |

Semua pengaturan tersimpan di NVS (`Preferences`, namespace `kam32`) dan bertahan setelah reboot; memformat LittleFS hanya menghapus foto. Nilai API yang invalid ditolak secara atomik dengan HTTP 400. Nama file divalidasi ketat dengan pola `IMG_#####.JPG`.

#### Field pengaturan

`ap_ssid`, `ap_pass`, `film` (0 Default, 1 Negative, 2 Custom), `cus_bri` / `cus_con` / `cus_sat` (-2..2), `frame` (0 QVGA, 1 CIF, 2 VGA), `quality` (10..63), `flash`, `osd_stor`, `osd_fps`, `list_rows` (1..19), `list_to` (2..60 detik), `hint`, `max_photos` (0 = nonaktif, maksimal 9999), `auto_del`, `ap_off_min` (0 = nonaktif, 1..240 menit).

#### Catatan web

- Mengubah SSID/password AP memicu reboot otomatis; sambungkan kembali ke SSID baru setelahnya.
- `ap_off_min` mematikan AP setelah jumlah menit yang dikonfigurasi tanpa klien web (kamera dan serial tetap berjalan). Saat AP mati, TFT menampilkan indikator `AP OFF` secara permanen; restart ESP32 untuk menyalakan AP kembali.
- Perintah serial `t` dan `f` menulis ke pengaturan NVS yang sama, sehingga web dan serial tetap sinkron dan pilihan bertahan setelah reboot.
- Pengaturan OSD/hint/daftar berlaku saat kembali ke mode kamera; kotak OSD yang dinonaktifkan diambil kembali oleh gambar kamera.

## Kebutuhan

### Firmware

- [PlatformIO](https://platformio.org/) (CLI atau ekstensi VS Code)
- ESP32-CAM (AI-Thinker) + adapter USB-TTL (sesuai konfigurasi di `platformio.ini`)

### GUI Python

- Python 3
- Paket: `pyserial`, `Pillow`, `PySide6`

### GUI C++

- `g++` (C++17)
- Paket pengembangan Qt6 Widgets (`Qt6Widgets` / `Qt6Core` / `Qt6Gui`)
- Header serial POSIX/Linux (`termios`) — dipakai untuk I/O serial (tidak memerlukan modul `QtSerialPort`)

## Build & jalankan

### 1) Firmware (PlatformIO)

Build:

```bash
pio run
```

Upload (sesuaikan environment/port jika perlu):

```bash
pio run -t upload
```

Serial monitor (115200):

```bash
pio device monitor -b 115200
```

### 2) GUI Python

```bash
python3 -m venv .venv
./.venv/bin/python -m pip install pyserial Pillow PySide6
./.venv/bin/python kam32_gui.py
```

### 3) GUI C++ (build satu file)

```bash
g++ -std=c++17 -Wall -Wextra -O2 kam32_gui.cpp -o kam32_gui $(pkg-config --cflags --libs Qt6Widgets)
./kam32_gui
```

GUI C++ sengaja dibuat satu file `.cpp` agar bisa dibuild langsung dengan `g++` (tanpa CMake atau moc).

### 4) Binary rilis

File rilis siap pakai untuk versi saat ini (`v1.6`) ada di `release/Kam32-v1.6-esp32cam/` (dizip menjadi `release/Kam32-v1.6-esp32cam.zip`):

- `Kam32-v1.6-esp32cam-merged.bin` — image flash lengkap ESP32-CAM (offset `0x0`)
- `firmware.bin`, `bootloader.bin`, `boot_app0.bin`, `partitions.bin` — image terpisah ESP32-CAM
- `nano_control-v1.6.hex` — firmware panel tombol Arduino Nano
- `FLASHING.md` + `SHA256SUMS.txt`

## Penggunaan singkat

1. Flash firmware dan hubungkan ESP32-CAM lewat USB-TTL.
2. Buka salah satu GUI (`kam32_gui.py` atau `kam32_gui`).
3. Klik **Refresh**, pilih port (misalnya `/dev/ttyUSB0`), lalu **Connect**.
4. Gunakan tombol perintah:
   - **Save (s)** — ambil dan simpan foto di perangkat
   - **List (l)** — ambil daftar foto
   - **Flash (f)** — toggle flash LED
   - **Theme (t)** — ganti efek film
   - **Clear (c)** — hapus semua foto (destruktif)
   - **Help (h)** — tampilkan bantuan firmware
5. Klik foto di daftar untuk mengunduh dan menampilkan pratinjaunya. Foto yang diunduh disimpan ke `./photos/`.
6. Untuk memakai panel web, sambungkan ke jaringan Wi-Fi `Kam32-2.4Ghz` (password `Kam32-josjis`) dan buka `http://192.168.4.1/`.

Untuk diagram wiring, instruksi flashing, troubleshooting, dan panduan detail lainnya, baca [tutorial lengkap dalam Bahasa Indonesia](TUTORIAL_ID.md) atau <a href="TUTORIAL.md">tutorial lengkap dalam bahasa Inggris</a>.

## Catatan

- Baud kontrol default adalah **115200**. Baud cepat hanya dipakai saat transfer foto.
- Jika negosiasi baud cepat gagal, GUI fallback ke baud yang lebih rendah/berfungsi; watchdog firmware kembali ke 115200 untuk keamanan.
- Binary C++ ditautkan secara dinamis terhadap Qt6 di mesin build.
- `photos/`, `.venv/`, `.pio/`, dan cache build diabaikan oleh git (lihat `.gitignore`).
- Saat mode web aktif, perintah serial `s` mengembalikan `Busy: web mode active`; tutup semua klien web untuk kembali ke mode kamera.

## Lisensi

Lisensi MIT — lihat [LICENSE](LICENSE).

Copyright (c) 2026 Hafiz Daffa Wahyutama
