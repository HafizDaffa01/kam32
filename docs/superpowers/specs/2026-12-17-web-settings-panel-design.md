# Web Settings Panel (Kam32) — Design

**Tanggal:** 2026-12-17

## Intent & why
Halaman web AP ESP32-CAM saat ini hanya file manager LittleFS (list/preview/
download/delete foto). Pemilik ingin menjadikannya panel pengaturan lengkap:
kamera, sistem, penyimpanan, tampilan/OSD, diagnostik, dan Wi-Fi AP — semua
bisa diatur dari browser tanpa kabel USB-TTL, dengan setting tersimpan di NVS
supaya bertahan setelah reboot.

## Goals / Non-goals / Anti-goals
- **Goal:** panel web tab `Files | Camera | System | Status` dengan API JSON
  `/api/*`; setting di NVS (`Preferences`) dan diterapkan semaksimal mungkin.
- **Goal:** preset film `Custom` (menggantikan `Cool Antique`) bisa diatur
  brightness/contrast/saturation dari web; resolusi/quality kamera; flash;
  ganti SSID/password AP; info perangkat; reboot; format/hapus foto.
- **Goal:** manajemen storage: gauge terpakai/sisa, jumlah & total ukuran
  foto, multi-select delete, rename, batas jumlah foto / auto-hapus foto
  tertua saat penuh.
- **Goal:** pengaturan OSD/tampilan, halaman Status, log viewer, dan auto-off
  AP saat idle.
- **Non-goal:** OTA firmware, mode STA (tetap AP-only), PWM kecerahan TFT
  (tidak ada pin backlight yang dipakai), SD card, live stream/preview,
  kamera + web berjalan bersamaan.
- **Anti-goal:** jangan menyimpan setting di LittleFS (format foto tidak boleh
  menghapus setting); jangan merusak protokol serial GUI/Nano (`s/l/p/c/f/t/h`,
  SYN/BAUD) maupun perilaku file manager yang sudah ada.

## Constraints
- Board ESP32-CAM AI-Thinker, 4 MB flash, partisi `huge_app.csv` (LittleFS
  ~896 KB, app 3 MB), firmware saat ini ~956 KB.
- Mode eksklusif `MODE_CAM` ↔ `MODE_WEB` dipertahankan: saat klien Wi-Fi
  terhubung, kamera di-deinit. Perubahan setting kamera/sensor disimpan ke
  NVS dan baru diterapkan saat `reinit_camera()` (keluar web mode). Flash
  (GPIO4) dan setting non-sensor berlaku langsung. Setting OSD/tampilan
  berlaku di mode kamera berikutnya (web mode tidak menggambar kamera).
- 1 klien web; RAM terbatas; aset web harus tertanam di firmware (PROGMEM),
  tanpa CDN eksternal (AP tidak punya internet).
- UART0 dipakai bersama Nano; log viewer hanya membaca ring buffer di RAM.
- Default pabrik: SSID `Kam32-2.4Ghz`, password `Kam32-josjis`, efek
  `Default` (B&W Vintage), QVGA, quality 15, flash off, OSD storage & FPS on,
  list rows 19, list timeout 8 detik, hint on.

## Approaches
- **A (dipilih):** modular bertahap di atas kode sekarang. `web_portal.cpp`
  dipecah menjadi modul `settings_store` (bungkus `Preferences` + validasi +
  default), `web_portal` (route + state machine), `web_ui` (HTML tab di
  PROGMEM + API JSON `/api/*`). Mode eksklusif tetap. Setting sensor disimpan
  di NVS lalu diterapkan di `reinit_camera()`.
- **B (ditolak):** SPA + aset di LittleFS — memakan storage foto, ikut hilang
  saat format, menambah kerumitan.
- **C (ditolak):** kamera + web bersamaan untuk live setting — melanggar
  desain awal (PSRAM/arus) dan berisiko.

## Keputusan pemilik
- Tetap **AP-only** (tanpa STA).
- **Tanpa** OTA.
- **Tanpa** PWM kecerahan TFT.
- Auto-off AP saat idle: untuk menyalakan kembali AP, **restart ESP32**
  (tombol reset / cabut-pasang power).

## Arsitektur & modul (Phase 1)
- `src/settings.h/.cpp` — `struct Settings`, `settings_load()`,
  `settings_save()`, `settings_get()`, validasi/clamp, default. Namespace NVS
  `"kam32"`, key `cfg_ver` untuk migrasi. Semua key opsional; jika hilang/
  invalid pakai default.
- `src/web_ui.h/.cpp` — halaman HTML+CSS+JS (PROGMEM) dengan tab
  `Files | Camera | System | Status`, vanilla JS, `fetch('/api/...')`,
  konfirmasi untuk aksi destruktif.
- `src/web_portal.cpp` — route + state machine; daftarkan route API; tetap
  menangani `/view` & `/download`. Route lama `/` diganti shell panel;
  operasi hapus lewat API (endpoint `/delete`, `/delete-all` lama boleh
  dipertahankan sebagai alias atau dihapus — builder pilih yang lebih rapi,
  UI memakai API).
- `src/weblog.h/.cpp` — ring buffer log di RAM (mis. 4 KB), API
  `weblog_printf/println`, semua output log firmware lewat sini (termasuk
  `Serial` log yang ada) supaya bisa dibaca di `/api/logs`. Tidak disimpan
  di NVS.
- `src/version.h` (atau di `config.h`) — konstanta `FIRMWARE_VERSION`
  menggantikan string `v1.5` yang tersebar di `main.cpp`.

### Skema setting di NVS (`namespace "kam32"`)
| Key | Tipe | Default | Range / validasi |
|---|---|---|---|
| `cfg_ver` | u8 | 1 | versi skema |
| `ap_ssid` | string | `Kam32-2.4Ghz` | 1–31 karakter, tidak kosong |
| `ap_pass` | string | `Kam32-josjis` | 8–63 karakter (WPA2) |
| `film` | u8 | 0 | 0=Default, 1=Negative, 2=Custom |
| `cus_bri` | i8 | 0 | -2..2 |
| `cus_con` | i8 | 0 | -2..2 |
| `cus_sat` | i8 | 0 | -2..2 |
| `frame` | u8 | 0 | 0=QVGA, 1=CIF, 2=VGA (lihat catatan builder soal skala TJpgDec) |
| `quality` | u8 | 15 | 10..63 (semakin kecil semakin bagus) |
| `flash` | bool | false | on/off |
| `osd_stor` | bool | true | tampilkan kotak storage OSD |
| `osd_fps` | bool | true | tampilkan kotak FPS OSD |
| `list_rows` | u8 | 19 | 1..19 |
| `list_to` | u16 | 8 | 2..60 detik |
| `hint` | bool | true | label hint bar bawah |
| `max_photos` | u16 | 0 | 0=tanpa batas; 1..9999 |
| `auto_del` | bool | false | auto-hapus foto tertua saat storage penuh |
| `ap_off_min` | u16 | 0 | 0=nonaktif; 1..240 menit idle |

## Perilaku per area

### Tab Files (file manager + storage)
- Daftar foto dari `GET /api/files`: nama, nomor, ukuran, thumbnail via
  `/view?name=`, link download `/download?name=`.
- Gauge LittleFS: total, terpakai, sisa (byte/KB), jumlah foto, total ukuran
  foto; `storage_free_kb()` yang ada dipakai/diperluas.
- Checkbox per foto + "select all" → `POST /api/files/delete` dengan array
  nama; konfirmasi sebelum hapus.
- Rename: `POST /api/files/rename` `{from,to}`, keduanya harus valid pola
  `IMG_#####.JPG`, target tidak boleh sudah ada; setelah rename, `nextPhoto`
  disesuaikan agar tidak menimpa file (minimal `max(nextPhoto, nomorBaru+1)`).
- Hapus semua (`POST /api/storage/delete-all`) dan format LittleFS
  (`POST /api/storage/format`, wajib konfirmasi eksplisit). Format
  me-remount LittleFS dan reset `nextPhoto=1`; setting di NVS tidak tersentuh.
- Kebijakan simpan (`storage.cpp`): jika `max_photos > 0` dan jumlah foto
  sudah mencapai batas, hapus foto tertua (nomor terkecil) sebelum menyimpan.
  Jika `auto_del` aktif dan penyimpanan gagal karena ruang habis, hapus foto
  tertua lalu coba simpan lagi; jika tetap gagal, gagal seperti biasa.

### Tab Camera
- Efek film: `Default`, `Negative`, `Custom` (`Custom` menggantikan slot
  `Cool Antique`; `FilmEffect` jadi `FILM_DEFAULT`, `FILM_NEGATIVE`,
  `FILM_CUSTOM`, tanpa `FILM_COOL`). `Custom` = reset sensor lalu terapkan
  `special_effect=none` + `cus_bri/cus_con/cus_sat`. Serial `t` tetap
  memutar Default → Negative → Custom; bila `Custom` aktif, parameter custom
  dari NVS ikut diterapkan.
- **Pemilik setting (keputusan builder):** serial `t` dan `f` menulis ke
  setting NVS yang sama dengan web, sehingga pilihan bertahan setelah reboot
  dan tampil konsisten di `GET /api/settings`. Saat boot, `init_camera()`
  menerapkan `film` dari NVS (bukan hardcoded `FILM_DEFAULT`), dan GPIO4
  flash diset sesuai `flash`.
- Resolusi & quality disimpan di NVS; `camera_begin_configured()` memakai
  nilai tersebut. Perubahan berlaku saat keluar web (`reinit_camera()`);
  UI memberi catatan bahwa setting kamera aktif setelah web ditutup.
- Brightness/contrast/saturation hanya mengatur profil `Custom` (bukan
  mengubah preset Default/Negative).
- Flash: toggle langsung berlaku (GPIO4) dan disimpan sebagai `flash`;
  disinkronkan dengan perintah serial `f`.
- Semua nilai di-clamp/di-validasi saat load NVS (nilai tersimpan invalid →
  fallback default). Untuk request API yang invalid: **tolak seluruh request
  dengan 400 dan jangan ubah setting apa pun** (atomik), respons
  `{ "error": "..." }`.

### Tab System
- Info perangkat: versi firmware, SSID AP aktif, IP, label storage, sisa/
  terpakai LittleFS, jumlah & total ukuran foto.
- Ganti SSID/password AP: disimpan ke NVS lalu ESP32 di-reboot otomatis
  setelah respons terkirim (klien akan disconnect; layar boot TFT menampilkan
  kredensial baru). Validasi panjang SSID/password di server.
- Reboot: `POST /api/system/reboot` → kirim respons lalu `ESP.restart()`
  (beri jeda singkat).
- Back/restore: `GET /api/settings` mengembalikan semua setting JSON;
  `POST /api/settings/import` menerima JSON (parsial atau penuh), memvalidasi
  tiap key secara atomik (satu key invalid → 400, tidak ada yang diterapkan),
  mengabaikan key tak dikenal, menyimpan, dan bila `ap_ssid`/`ap_pass`
  berubah → reboot otomatis.
- Auto-off AP: bila `ap_off_min > 0` dan berada di `MODE_CAM` tanpa klien,
  hitung mundur sejak boot atau sejak klien terakhir disconnect. Frame kamera
  dan perintah serial **tidak** me-reset timer (aktivitas AP = koneksi
  klien Wi-Fi saja); koneksi klien baru membatalkan/menahan timer selama
  klien terhubung. Saat habis, matikan AP (`WiFi.mode(WIFI_OFF)`/
  `softAPdisconnect`). Tampilkan indikator persisten **"AP OFF"** di bar
  bawah TFT (menggantikan hint, tetap tampil walau `hint=false` sampai
  restart). Kamera & serial tetap jalan; web tidak bisa diakses sampai ESP32
  di-restart.

### Tab Status + log viewer
- `GET /api/status`: versi firmware, uptime (`millis`), free heap, free
  PSRAM (jika tersedia), ukuran flash, IP, SSID, jumlah klien AP, storage
  total/terpakai/sisa, jumlah & total ukuran foto, efek film aktif, resolusi/
  quality aktif, status AP.
- `GET /api/logs` (text/plain) membaca ring buffer `weblog`; UI Status
  menampilkan log dan tombol refresh/auto-refresh. Buffer penuh → data
  terlama tertimpa; tidak disimpan ke flash.

### Tab OSD / Tampilan
- `osd_stor` & `osd_fps`: `draw_osd()` melewati kotak yang dinonaktifkan,
  dan `osd_covers_block()` hanya me-reserve kotak yang aktif — area kotak
  yang dimatikan **dipakai kembali oleh gambar kamera** (bukan lubang hitam).
  Perubahan diterapkan di mode kamera berikutnya: saat kembali dari web,
  `osd_reset()` dipanggil dan frame kamera berikutnya menggambar ulang area
  tersebut, jadi tidak ada teks OSD lama yang tertinggal.
- `list_rows`: jumlah entri foto yang digambar di layar list TFT
  (`draw_list()`), maks 19 karena ukuran layar.
- `list_to`: durasi layar list full-screen (`UI_LIST_MS` → dari setting).
- `hint`: bila false, bar bawah tidak menggambar label hint (area bawah
  tetap di-reserve agar layout tidak melompat).
- PWM kecerahan TFT tidak diimplementasikan.

## API JSON (ringkas)
- `GET /` → HTML shell tab.
- `GET /view?name=`, `GET /download?name=` → tetap.
- `GET /api/settings`, `POST /api/settings` (update parsial; body JSON).
- `POST /api/settings/import`.
- `GET /api/files`, `POST /api/files/delete`, `POST /api/files/rename`.
- `POST /api/storage/delete-all`, `POST /api/storage/format`.
- `POST /api/system/reboot`.
- `GET /api/status`.
- `GET /api/logs`.
Semua respons API `application/json` (kecuali `/api/logs` text/plain dan
stream file); error `{ "error": "..." }` dengan status 400/404/500. Semua
nama file tetap divalidasi ketat pola `IMG_#####.JPG`.

## Fase implementasi
1. **Fondasi + Sistem + Status**: `settings_store`, shell tab + `/api/settings`
   + `/api/status`, log buffer awal, ganti AP creds, reboot, format/hapus
   semua, backup/restore JSON.
2. **Kamera**: preset `Custom` (ganti `Cool Antique`), resolusi/quality,
   brightness/contrast/saturation, flash persist; apply via `reinit_camera()`.
3. **Manajemen storage**: gauge, multi-select, rename, `max_photos`,
   `auto_del`, format.
4. **OSD / tampilan**: toggle OSD storage/FPS, list rows, list timeout, hint.
5. **Diagnostik & AP idle**: log viewer penuh + auto-off AP (wake via restart
   ESP32).

## Verifikasi
- `pio run` sukses tiap fase (firmware tetap di bawah batas partisi).
- Manual di device: connect AP → buka `192.168.4.1` → semua tab tampil;
  setting bertahan setelah reboot; ganti AP creds → reboot → SSID/pass baru;
  ubah efek/quality/resolusi/custom → keluar web → kamera menerapkan; `t`
  serial memutar Default/Negative/Custom; flash dari web & serial sinkron;
  multi-delete/rename/format tidak merusak foto lain & setting; batas foto &
  auto-hapus bekerja saat simpan; toggle OSD/list/hint tampil benar di TFT;
  log viewer menampilkan log; auto-off AP mematikan AP setelah idle dan
  restart menghidupkannya lagi.
- Regresi: perintah serial `s/l/p/c/f/t/h`, handshake GUI/Nano, dan file
  manager (view/download/delete) tetap berfungsi.

## Left to the builder
- Styling detail HTML/CSS (tetap ringan, mobile-friendly, tanpa CDN).
- Nama key JSON API boleh disamakan dengan key NVS atau camelCase; pilih yang
  konsisten dan dokumentasikan di kode.
- Ukuran ring buffer log (mis. 4 KB) dan mekanisme penggantian output
  `Serial` agar tertangkap semua modul.
- Daftar resolusi final yang aman ditampilkan di TFT 320x240 mengingat skala
  decode `TJpgDec` (verifikasi sebelum finalisasi pilihan; QVGA default aman).
- Detail implementasi penggantian `UI_LIST_MS`/baris list dan migrasi enum
  `FilmEffect` (hapus `FILM_COOL`, tambah `FILM_CUSTOM`).
