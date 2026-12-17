# Tutorial Kam32 (Bahasa Indonesia)

[English](TUTORIAL.md) | **Bahasa Indonesia**

Panduan ini membahas wiring hardware, build dan flashing firmware, penggunaan GUI desktop, serta cara mengoperasikan panel web Kam32. Untuk ringkasan proyek dan referensi fitur, lihat [README.md](README.md).

## Daftar isi

1. [Yang dibutuhkan](#1-yang-dibutuhkan)
2. [Wiring dan pinout](#2-wiring-dan-pinout)
3. [Instalasi tools](#3-instalasi-tools)
4. [Build dan flash ESP32-CAM](#4-build-dan-flash-esp32-cam)
5. [Build dan flash Arduino Nano](#5-build-dan-flash-arduino-nano)
6. [Build dan jalankan GUI desktop](#6-build-dan-jalankan-gui-desktop)
7. [Boot pertama dan perintah serial](#7-boot-pertama-dan-perintah-serial)
8. [Gunakan panel web Wi-Fi](#8-gunakan-panel-web-wi-fi)
9. [Referensi API web dan pengaturan](#9-referensi-api-web-dan-pengaturan)
10. [Troubleshooting](#10-troubleshooting)
11. [File rilis dan verifikasi](#11-file-rilis-dan-verifikasi)

## 1. Yang dibutuhkan

### Hardware

- **ESP32-CAM (AI-Thinker)** dengan kamera OV2640 dan flash 4 MB.
- **Adapter USB-TTL** (logic 3.3V, mampu menyuplai 5V) untuk flashing dan kontrol serial.
- **Layar TFT ILI9341** yang dihubungkan lewat SPI.
- Kabel jumper, breadboard atau sambungan solder, dan catu daya 5V yang stabil.
- Opsional: **Arduino Nano** (ATmega328P) dan empat tombol tekan untuk panel kontrol hardware.
- Opsional: kartu microSD **tidak** dipakai oleh firmware ini; foto disimpan di LittleFS pada flash internal ESP32.

> **Peringatan daya dan logic:** ESP32-CAM dan modul TFT memakai logic 3.3V. Jangan menyuplai TFT dengan 5V. ESP32-CAM bisa disuplai dari 5V, tetapi pastikan catu daya mampu memberikan arus yang cukup (catu daya 5V yang lemah menyebabkan brownout dan kegagalan inisialisasi kamera).

### Software

- [PlatformIO](https://platformio.org/) (CLI atau ekstensi VS Code) untuk build dari source.
- `esptool.py` (atau `python3 -m esptool`) untuk flashing file `.bin` siap pakai.
- `avrdude` untuk flashing file `.hex` Nano siap pakai.
- Python 3 dan paket `pyserial`, `Pillow`, `PySide6` untuk GUI Python.
- `g++` (C++17) dan paket pengembangan Qt6 Widgets untuk GUI C++.

## 2. Wiring dan pinout

### 2.1 USB-TTL ke ESP32-CAM

ESP32-CAM tidak memiliki konektor USB onboard. Hubungkan adapter USB-TTL ke UART0:

| USB-TTL | ESP32-CAM | Keterangan |
|---|---|---|
| TX | U0R (GPIO3) | Silang TX/RX |
| RX | U0T (GPIO1) | Logic 3.3V |
| GND | GND | Common ground |
| 5V | 5V | Suplai 5V dengan arus cukup |

Untuk masuk ke **mode flash**, hubungkan **GPIO0 ke GND** saat menyalakan atau me-reset board. Setelah upload selesai, lepaskan GPIO0 dari GND dan reset board.

> GPIO0 juga merupakan pin XCLK kamera dan pin bootstrap ESP32. Tarik ke GND hanya saat masuk mode flash.

### 2.2 ESP32-CAM ke TFT ILI9341 (SPI)

Pin TFT mengikuti `src/config.h`:

| Sinyal TFT | GPIO ESP32-CAM | Keterangan |
|---|---|---|
| SCK / CLK | GPIO14 | Clock SPI |
| MOSI / SDI | GPIO13 | Data SPI ke TFT |
| MISO / SDO | GPIO12 | Data SPI dari TFT |
| CS | GPIO15 | Chip select |
| DC / RS | GPIO2 | Data/command |
| RST | 3.3V / EN | Tidak dikontrol firmware (tie high) |
| LED / BL | 3.3V | Backlight selalu menyala (tanpa PWM) |
| VCC | 3.3V | Jangan pakai 5V |
| GND | GND | Common ground |

- Slot microSD pada modul TFT tidak dipakai. `SD_CS` di `config.h` adalah GPIO33 dan hanya sebagai referensi (tidak diinisialisasi).
- Pastikan modul TFT mendukung logic 3.3V.

### 2.3 ESP32-CAM ke kamera OV2640 (internal)

Pin kamera sudah ditetapkan oleh board AI-Thinker (dari `EloquentEsp32cam` `aithinker()`):

| Sinyal kamera | GPIO | Sinyal kamera | GPIO |
|---|---|---|---|
| D0 | 5 | D1 | 18 |
| D2 | 19 | D3 | 21 |
| D4 | 36 | D5 | 39 |
| D6 | 34 | D7 | 35 |
| XCLK | 0 | PCLK | 22 |
| VSYNC | 25 | HREF | 23 |
| SIOD (SDA) | 26 | SIOC (SCL) | 27 |
| PWDN | 32 | RESET | Tidak tersambung |

- Flash LED onboard: **GPIO4** (active HIGH), dikontrol dari serial `f` atau tab **Camera** di panel web.
- UART0 untuk serial/Nano/USB-TTL: **GPIO1 (TX/U0T)** dan **GPIO3 (RX/U0R)**.
- GPIO0 dipakai bersama oleh XCLK kamera dan bootstrap; tarik ke GND hanya untuk flashing.
- Slot microSD onboard tidak dipakai (firmware hanya memakai LittleFS di flash internal).

### 2.4 Arduino Nano ke ESP32-CAM (panel tombol)

Mengikuti `nano_control/nano_control.ino`:

| Nano | Terhubung ke | Keterangan |
|---|---|---|
| D2 | Tombol 1 -> GND | `s` simpan foto |
| D3 | Tombol 2 -> GND | `l` daftar foto |
| D4 | Tombol 3 -> GND | `t` ganti theme (Default/Negative/Custom) |
| D5 | Tombol 4 -> GND | `f` toggle flash |
| D1 (TX, 5V) | 1 kOhm -> ESP32 GPIO3 (U0R) | Titik tengah juga dihubungkan lewat 2 kOhm ke GND (pembagi 5V ke 3.3V) |
| D0 (RX) | ESP32 GPIO1 (U0T) | Langsung; logic 3.3V aman |
| GND | ESP32 GND | Common ground |
| 5V | ESP32 5V / suplai 5V | Catu daya bersama |

Tombol memakai `INPUT_PULLUP` (tidak perlu resistor eksternal). Pembagi pada TX Nano: `Nano D1 --[1k]--+-- ESP32 GPIO3`, dengan titik tengah `+--[2k]-- GND`.

> **Konflik upload:** lepaskan kabel TX/RX Nano ke ESP32 (atau tahan ESP32 dalam kondisi reset) saat mengupload Nano. Saat mengupload ESP32, lepaskan kabel TX Nano atau tahan Nano dalam kondisi reset.

## 3. Instalasi tools

### PlatformIO

Instal PlatformIO Core atau ekstensi VS Code, lalu verifikasi:

```bash
pio --version
```

### esptool

Jika `esptool.py` belum terpasang:

```bash
python3 -m pip install esptool
```

Gunakan `esptool.py` pada perintah di bawah; jika instalasi Anda hanya menyediakan bentuk modul, gunakan `python3 -m esptool`.

### Dependensi GUI Python

```bash
python3 -m venv .venv
./.venv/bin/python -m pip install pyserial Pillow PySide6
```

### Dependensi GUI C++

Contoh di Debian/Ubuntu:

```bash
sudo apt install g++ pkg-config qt6-base-dev
```

Verifikasi paket Qt6 pkg-config tersedia:

```bash
pkg-config --cflags --libs Qt6Widgets
```

### Izin port serial (Linux)

Jika muncul error izin saat membuka `/dev/ttyUSB0`:

```bash
sudo usermod -aG dialout "$USER"
```

Logout lalu login kembali setelah mengubah grup.

## 4. Build dan flash ESP32-CAM

Konfigurasi board: **AI-Thinker ESP32-CAM**, framework Arduino, flash 4 MB, skema partisi `huge_app.csv` (sekitar 896 KB LittleFS ditambah aplikasi 3 MB), dikonfigurasi di `platformio.ini`.

### Masuk mode flash

1. Hubungkan USB-TTL ke ESP32-CAM seperti pada [bagian 2.1](#21-usb-ttl-ke-esp32-cam).
2. Hubungkan **GPIO0 ke GND**.
3. Nyalakan atau reset board.
4. Jalankan salah satu metode flashing di bawah.
5. Setelah upload selesai, lepaskan GPIO0 dari GND dan reset board.

### Cara A — PlatformIO (dari source)

```bash
pio run
pio run -t upload --upload-port /dev/ttyUSB0
pio device monitor -b 115200
```

Hasil build ada di `.pio/build/esp32cam/` (`bootloader.bin`, `partitions.bin`, `firmware.bin`). Ganti `/dev/ttyUSB0` dengan port Anda yang sebenarnya (`/dev/ttyUSB1`, `/dev/ttyACM0`, `COM3`, dst.).

### Cara B — esptool dengan image merged rilis (paling mudah)

Dari root repositori:

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 \
  write_flash 0x0 release/Kam32-v1.6-esp32cam/Kam32-v1.6-esp32cam-merged.bin
```

### Cara C — esptool dengan image terpisah

Alamat flash:

| File | Offset |
|---|---|
| `bootloader.bin` | `0x1000` |
| `boot_app0.bin` | `0xe000` |
| `partitions.bin` | `0x8000` |
| `firmware.bin` (aplikasi saja) | `0x10000` |

```bash
cd release/Kam32-v1.6-esp32cam
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 write_flash \
  0x1000 bootloader.bin 0xe000 boot_app0.bin 0x8000 partitions.bin 0x10000 firmware.bin
```

Tambahkan `--flash_mode dio --flash_freq 40m --flash_size 4MB` bila perlu (nilai ini sudah tertanam di header image).

> ESP32 memakai format `.bin` (bukan `.hex`). Anda juga bisa mengupload lewat Arduino IDE dengan board **AI Thinker ESP32-CAM**, Flash Size 4 MB, dan Partition Scheme Huge APP jika source dan dukungan board sudah terpasang.

### Setelah flashing

Buka serial monitor pada **baud 115200**. LittleFS akan diformat otomatis saat boot pertama bila diperlukan. Wi-Fi AP default:

- SSID: `Kam32-2.4Ghz`
- Password: `Kam32-josjis`
- Panel web: `http://192.168.4.1/`

## 5. Build dan flash Arduino Nano

Firmware Nano ada di `nano_control/` (ATmega328P, empat tombol: D2 `s`, D3 `l`, D4 `t`, D5 `f`). Lepaskan kabel TX/RX Nano dari ESP32 atau tahan ESP32 dalam kondisi reset sebelum upload.

### Cara A — PlatformIO

```bash
cd nano_control
pio run -t upload --upload-port /dev/ttyUSB1
```

Untuk clone Nano dengan bootloader lama (baud 57600):

```bash
pio run -e nano_old -t upload --upload-port /dev/ttyUSB1
```

Sesuaikan `/dev/ttyUSB1` dengan port Nano Anda.

### Cara B — avrdude dengan `.hex` rilis

```bash
avrdude -c arduino -p m328p -P /dev/ttyUSB1 -b 115200 \
  -U flash:w:release/Kam32-v1.6-esp32cam/nano_control-v1.6.hex:i
```

Untuk clone Nano dengan bootloader lama, ganti `-b 115200` menjadi `-b 57600`. Anda juga bisa mengupload `.hex` lewat Arduino IDE, XLoader, atau AVRDUDESS.

## 6. Build dan jalankan GUI desktop

### GUI Python

```bash
python3 -m venv .venv
./.venv/bin/python -m pip install pyserial Pillow PySide6
./.venv/bin/python kam32_gui.py
```

### GUI C++ (build satu file)

```bash
g++ -std=c++17 -Wall -Wextra -O2 kam32_gui.cpp -o kam32_gui $(pkg-config --cflags --libs Qt6Widgets)
./kam32_gui
```

GUI C++ sengaja dibuat satu file `.cpp` agar bisa dibuild langsung dengan `g++` tanpa CMake atau moc.

### Gunakan GUI

1. Pastikan adapter USB-TTL terhubung ke ESP32-CAM dan tidak ada program lain yang memakai port serial.
2. Buka salah satu GUI.
3. Klik **Refresh**, pilih port (misalnya `/dev/ttyUSB0`), lalu klik **Connect**. GUI menahan DTR/RTS rendah agar ESP32-CAM tidak reset ke mode flashing.
4. Gunakan tombol perintah:
   - **Save (s)** — ambil dan simpan foto di perangkat
   - **List (l)** — ambil daftar foto
   - **Flash (f)** — toggle flash LED
   - **Theme (t)** — ganti efek film
   - **Clear (c)** — hapus semua foto (destruktif)
   - **Help (h)** — tampilkan bantuan firmware
5. Klik foto di daftar untuk mengambilnya. GUI menegosiasikan baud lebih cepat (`460800` -> `921600`, dengan fallback) untuk transfer lalu kembali ke `115200`.
6. Gambar ditampilkan sebagai pratinjau dan disimpan otomatis ke `./photos/`. Anda juga bisa memakai **Save as...**.

## 7. Boot pertama dan perintah serial

Firmware mulai pada **baud 115200** dan menerima perintah berikut lewat serial:

| Perintah | Aksi |
|---|---|
| `s` | Ambil dan simpan foto |
| `l` | Tampilkan daftar foto tersimpan (juga mengubah tampilan daftar di TFT) |
| `p <n>` | Dump foto `n` sebagai base64 lewat serial |
| `c` | Hapus semua foto tersimpan |
| `f` | Toggle flash LED (disimpan ke NVS) |
| `t` | Ganti efek film: Default -> Negative -> Custom (disimpan ke NVS) |
| `h` | Tampilkan bantuan |

### Handshake baud cepat

Transfer foto bisa menegosiasikan baud yang lebih cepat:

1. Kirim `SYN` -> firmware membalas `SYN-ACK`.
2. Kirim `BAUD <rate>` -> firmware membalas `BAUD-ACK <rate>` dan berpindah ke baud tersebut.
3. Kirim `p <n>` -> firmware mengalirkan foto lalu kembali ke 115200.
4. Watchdog otomatis mengembalikan ke 115200 jika baud cepat tidak terkonfirmasi.

### Format transfer foto

```text
-----BEGIN IMG_00001.JPG-----
<baris base64>
-----END IMG_00001.JPG-----
```

GUI desktop mendekode payload base64 menjadi JPEG, menampilkan pratinjau, dan menyimpannya ke `./photos/`.

## 8. Gunakan panel web Wi-Fi

1. Nyalakan ESP32-CAM dan tunggu AP mulai berjalan.
2. Di ponsel atau komputer, sambungkan ke jaringan Wi-Fi:
   - **SSID:** `Kam32-2.4Ghz`
   - **Password:** `Kam32-josjis`
3. Buka `http://192.168.4.1/` di browser.

Saat klien web terhubung, kamera dijeda dan server web berjalan. Perintah serial `s` mengembalikan `Busy: web mode active` selama waktu ini. Ketika semua klien web terputus (atau tab browser ditutup), kamera diinisialisasi ulang dengan pengaturan yang tersimpan.

### Tab Files

- Grafik penyimpanan: ruang terpakai/bebas, jumlah foto, dan total ukuran.
- Pratinjau thumbnail, unduh, hapus multi-pilih (dengan pilih semua), rename (`IMG_#####.JPG`), dan hapus semua.
- Pengaturan retensi:
  - `max_photos` — jumlah maksimum foto; `0` berarti tanpa batas.
  - `auto_del` — hapus foto tertua saat penyimpanan penuh.

### Tab Camera

- Efek film: `Default` (B&W Vintage), `Negative`, atau `Custom` dengan kecerahan, kontras, dan saturasi yang bisa diatur.
- Resolusi: `QVGA`, `CIF`, atau `VGA`.
- Kualitas JPEG: 10–63 (10 paling bagus, 63 paling rendah).
- Toggle flash LED (berlaku langsung).
- Tampilan/OSD: OSD storage, OSD FPS, bottom hint bar, baris daftar 1–19, timeout daftar 2–60 detik.
- Pengaturan sensor disimpan ke NVS dan diterapkan setelah mode web selesai (saat kamera diinisialisasi ulang).

### Tab System

- Info perangkat: versi firmware, SSID, IP, penggunaan penyimpanan, jumlah foto.
- Ubah SSID/password AP: disimpan ke NVS dan reboot ESP32; sambungkan kembali ke SSID baru setelahnya.
- Reboot.
- Hapus semua foto.
- Format LittleFS (hanya menghapus foto; pengaturan NVS tidak terhapus).
- Backup/restore pengaturan dalam format JSON.

### Tab Status

- Versi firmware, uptime, heap/PSRAM bebas, ukuran flash, IP.
- SSID AP, jumlah klien, dan status AP.
- Statistik penyimpanan serta efek film, resolusi, kualitas, dan status flash yang aktif.
- Log viewer dari ring buffer RAM 4 KB (refresh otomatis selama tab terbuka).

### Auto-off AP

`ap_off_min` mematikan AP setelah jumlah menit yang dikonfigurasi tanpa klien web (`0` menonaktifkan fitur ini). Kamera dan kontrol serial tetap berjalan. Saat AP mati, TFT menampilkan indikator `AP OFF` secara permanen. Restart ESP32 untuk menyalakan AP kembali.

## 9. Referensi API web dan pengaturan

Semua respons berupa JSON kecuali `/api/logs` (teks biasa), stream file, dan shell HTML.

| Method | Path | Tujuan |
|---|---|---|
| GET | `/` | HTML panel web |
| GET | `/api/settings` | JSON pengaturan saat ini |
| POST | `/api/settings` | Perbarui pengaturan (JSON parsial; atomik, invalid -> HTTP 400) |
| POST | `/api/settings/import` | Restore JSON pengaturan (atomik; key tak dikenal diabaikan) |
| GET | `/api/files` | Statistik penyimpanan + daftar foto |
| POST | `/api/files/delete` | Hapus file: `{ "names": ["IMG_00001.JPG"] }` |
| POST | `/api/files/rename` | Rename file: `{ "from": "...", "to": "..." }` |
| POST | `/api/storage/delete-all` | Hapus semua foto |
| POST | `/api/storage/format` | Format LittleFS: `{ "confirm": true }` |
| POST | `/api/system/reboot` | Reboot ESP32 |
| GET | `/api/status` | JSON status perangkat |
| GET | `/api/logs` | Ring buffer log (text/plain) |
| GET | `/view?name=`, `/download?name=` | Stream/tampilkan foto |

Pengaturan tersimpan di NVS (`Preferences`, namespace `kam32`) dan bertahan setelah reboot. Nilai API yang invalid ditolak secara atomik dengan HTTP 400. Nama file divalidasi ketat dengan pola `IMG_#####.JPG`.

### Field pengaturan

| Field | Rentang / nilai |
|---|---|
| `ap_ssid` | 1–31 karakter |
| `ap_pass` | 8–63 karakter |
| `film` | `0` Default, `1` Negative, `2` Custom |
| `cus_bri`, `cus_con`, `cus_sat` | `-2` sampai `2` |
| `frame` | `0` QVGA, `1` CIF, `2` VGA |
| `quality` | `10` sampai `63` |
| `flash` | boolean |
| `osd_stor`, `osd_fps` | boolean |
| `list_rows` | `1` sampai `19` |
| `list_to` | `2` sampai `60` detik |
| `hint` | boolean |
| `max_photos` | `0` (nonaktif) sampai `9999` |
| `auto_del` | boolean |
| `ap_off_min` | `0` (nonaktif) sampai `240` menit |

## 10. Troubleshooting

### Upload ESP32-CAM gagal atau tidak bisa terhubung

- Pastikan TX/RX disilang: USB-TTL TX -> ESP32 U0R (GPIO3), USB-TTL RX -> ESP32 U0T (GPIO1).
- Pastikan GND USB-TTL dan GND ESP32-CAM terhubung.
- Hubungkan **GPIO0 ke GND** saat menyalakan atau me-reset board sebelum memulai upload. Lepaskan setelah upload.
- Gunakan catu daya 5V dengan arus yang cukup; catu daya lemah menyebabkan brownout.
- Coba baud lebih rendah untuk flashing, misalnya `--baud 115200`.
- Tutup serial monitor atau program lain yang memakai port tersebut.

### Upload Nano gagal

- Lepaskan TX/RX Nano dari ESP32 atau tahan ESP32 dalam kondisi reset selama upload.
- Jika muncul "programmer is not responding", gunakan environment PlatformIO `nano_old` atau ubah avrdude ke `-b 57600`.
- Periksa port: Nano mungkin berada di `/dev/ttyUSB1`, bukan `/dev/ttyUSB0`.

### Upload ESP32 gagal saat Nano terhubung

Lepaskan kabel TX Nano atau tahan Nano dalam kondisi reset saat mengupload ESP32.

### Serial monitor menampilkan karakter acak atau tidak ada respons

- Set baud rate ke **115200**.
- Pilih port yang benar.
- Pastikan common ground antara USB-TTL dan ESP32-CAM.
- Pastikan tidak ada klien web yang aktif jika Anda mengharapkan perintah kamera berjalan; `s` mengembalikan `Busy: web mode active` saat mode web aktif.

### GUI tidak bisa membuka port serial

- Tutup serial monitor, Arduino IDE, atau GUI lain yang memakai port tersebut.
- Di Linux, tambahkan user Anda ke grup `dialout` lalu login kembali.
- Klik **Refresh** setelah mencolokkan adapter USB-TTL.

### Kamera tidak selesai-selesai inisialisasi

- Periksa posisi dan dudukan kabel ribbon kamera.
- Pastikan catu daya stabil dan mampu memberikan arus yang cukup.
- Pastikan board adalah **AI-Thinker ESP32-CAM** (sesuai konfigurasi di `platformio.ini`).
- Firmware mencoba ulang inisialisasi kamera dan mencatat `Retry camera init...` ke serial.

### TFT tetap kosong

- Verifikasi wiring SPI terhadap [bagian 2.2](#22-esp32-cam-ke-tft-ili9341-spi).
- Suplai TFT dari 3.3V dan hubungkan common ground.
- Tie RST high (3.3V/EN) dan LED backlight ke 3.3V.
- Pastikan modul TFT mendukung logic 3.3V.

### AP web tidak terlihat

- Tunggu beberapa detik setelah boot agar AP mulai berjalan.
- Jika `ap_off_min` dikonfigurasi, AP mungkin sudah auto-off; restart ESP32 untuk menyalakannya kembali.
- Jika SSID/password AP diubah, cari SSID yang baru.
- Pastikan board tidak tertahan di mode flash (GPIO0 tidak boleh terhubung ke GND saat operasi normal).

### Pengaturan kamera dari panel web tidak langsung berlaku

Pengaturan sensor (efek film, resolusi, kualitas, OSD/tampilan) disimpan ke NVS dan diterapkan saat mode web selesai dan kamera diinisialisasi ulang. Toggle flash LED berlaku langsung. Jika perlu, tutup semua klien web dan buka kembali panel, atau reboot perangkat.

### Transfer baud cepat gagal

GUI otomatis fallback ke baud yang berfungsi, dan watchdog firmware kembali ke 115200 jika baud cepat tidak terkonfirmasi. Anda tetap bisa memakai GUI; transfer foto tetap berjalan pada baud fallback.

### Saya perlu mereset foto atau pengaturan

- **Delete all photos** atau **Format LittleFS** hanya menghapus foto; pengaturan NVS tetap tersimpan.
- Untuk mereset pengaturan, ubah kembali dari panel web atau gunakan backup/restore di **System**.
- `Clear` (`c`) menghapus semua foto dan bersifat destruktif.

## 11. File rilis dan verifikasi

File siap pakai untuk v1.6 ada di `release/Kam32-v1.6-esp32cam/` dan dizip menjadi `release/Kam32-v1.6-esp32cam.zip`:

| File | Offset / kegunaan |
|---|---|
| `Kam32-v1.6-esp32cam-merged.bin` | `0x0` — image flash lengkap ESP32-CAM (direkomendasikan) |
| `bootloader.bin` | `0x1000` — bootloader ESP32 |
| `boot_app0.bin` | `0xe000` — data boot OTA/Arduino |
| `partitions.bin` | `0x8000` — tabel partisi `huge_app.csv` (LittleFS ~896 KB) |
| `firmware.bin` | `0x10000` — aplikasi utama saja |
| `nano_control-v1.6.hex` | Firmware panel tombol Arduino Nano |
| `FLASHING.md` | Catatan flashing rilis singkat |
| `SHA256SUMS.txt` | Checksum SHA-256 |

Verifikasi file rilis dari dalam direktori rilis:

```bash
cd release/Kam32-v1.6-esp32cam
sha256sum -c SHA256SUMS.txt
```

Tidak ada jalur update OTA; perbarui firmware lewat serial/USB-TTL.

## Dokumentasi lainnya

- [README.md](README.md) — ringkasan proyek, referensi fitur, API, dan pengaturan dalam Bahasa Indonesia.
- [README_EN.md](README_EN.md) — ringkasan proyek dalam bahasa Inggris.
- [TUTORIAL.md](TUTORIAL.md) — Tutorial lengkap dalam bahasa Inggris.
