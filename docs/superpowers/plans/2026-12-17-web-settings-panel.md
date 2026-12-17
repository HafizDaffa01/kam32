# Web Settings Panel (Kam32) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ubah web AP ESP32-CAM dari file manager saja menjadi panel pengaturan tab `Files | Camera | System | Status` dengan setting di NVS, API JSON `/api/*`, manajemen storage, OSD/tampilan, Status + log viewer, dan auto-off AP idle.

**Architecture:** Modular bertahap di atas firmware sekarang: `settings` (NVS + validasi + JSON), `weblog` (ring buffer log), `flash` (GPIO4 + persist), `web_ui` (HTML tab di PROGMEM), `web_portal` (route + state machine), plus perluasan `camera`, `storage`, `ui`, `osd`, `main`. Mode eksklusif `MODE_CAM` ↔ `MODE_WEB` dipertahankan; setting sensor disimpan di NVS dan diterapkan saat `reinit_camera()`.

**Tech Stack:** Arduino-ESP32 (PlatformIO `esp32cam`), `WebServer.h`, `Preferences` (NVS), `LittleFS`, `ArduinoJson` v7, EloquentEsp32cam, Arduino_GFX/TJpg_Decoder.

**Spec:** `docs/superpowers/specs/2026-12-17-web-settings-panel-design.md`

## Global Constraints

- AP-only; default SSID `Kam32-2.4Ghz`, password `Kam32-josjis`; WPA2 password 8–63 karakter, SSID 1–31 karakter.
- Tanpa OTA, tanpa mode STA, tanpa PWM kecerahan TFT, tanpa SD, tanpa live stream; kamera dan web tidak pernah jalan bersamaan.
- Semua setting disimpan di NVS namespace `"kam32"`, key `cfg_ver` = 1; LittleFS hanya untuk foto.
- Nilai default: `film=0`, `cus_bri/cus_con/cus_sat=0`, `frame=0` (QVGA), `quality=15`, `flash=false`, `osd_stor=true`, `osd_fps=true`, `list_rows=19`, `list_to=8`, `hint=true`, `max_photos=0`, `auto_del=false`, `ap_off_min=0`.
- Nama file ketat pola `IMG_#####.JPG` di semua endpoint.
- Perintah serial GUI/Nano (`s/l/p/c/f/t/h`, `SYN`, `BAUD`) tetap jalan; output protokol serial tidak boleh diubah.
- Request API invalid ditolak `400` `{ "error": "..." }` secara atomik; key JSON tak dikenal diabaikan.
- HTML/JS tertanam di PROGMEM, tanpa CDN eksternal.
- Verifikasi tiap task: `pio run` sukses; cek manual hardware ada di Task 7, 9, 10, 12.

## Review Focus

1. **Path traversal / nama file invalid** di endpoint baru (`/api/files/delete`, `/api/files/rename`, `/view`, `/download`) → tolak 400 tanpa menyentuh filesystem. (Task 8)
2. **JSON setting parsial invalid** → satu key salah/range salah membuat seluruh request 400 dan tidak ada setting/NVS yang berubah; AP berubah hanya men-trigger reboot bila `ap_ssid`/`ap_pass` benar-benar berbeda. (Task 2, 3)
3. **Auto-off AP** tidak boleh mematikan AP saat klien terhubung/mode web; frame kamera & serial tidak me-reset timer; indikator "AP OFF" persisten di bar bawah walau `hint=false`. (Task 11)
4. **Setting kamera dari web** (efek/custom/resolusi/quality) baru berlaku setelah keluar web/`reinit_camera()`; serial `t`/`f` menulis NVS dan sinkron dengan web; boot memakai `film`/`flash` dari NVS. (Task 5, 6, 7)
5. **Kebijakan storage** (`max_photos`, `auto_del`) tidak boleh menghapus saat file masih terbuka, tidak loop tanpa henti saat storage kosong/gagal, rename tidak boleh membuat simpanan berikutnya menimpa file, format tidak menyentuh NVS. (Task 4, 8)

---

## File Structure

- Create `src/version.h` — konstanta `KAM32_VERSION`.
- Create `src/weblog.h/.cpp` — ring buffer log 4 KB di RAM + mirror ke Serial.
- Create `src/settings.h/.cpp` — `Settings`, load/validate/apply, JSON apply/serialize, NVS.
- Create `src/flash.h/.cpp` — GPIO4 init/apply/toggle persist.
- Create `src/web_ui.h/.cpp` — HTML+CSS+JS tab di PROGMEM.
- Modify `platformio.ini` — tambah `bblanchon/ArduinoJson@^7.0.0`.
- Modify `src/web_portal.cpp` — AP dari settings, route API, shell HTML, auto-off AP, apply hook.
- Modify `src/camera.h/.cpp` — `FILM_CUSTOM` ganti `FILM_COOL`, `apply_effect` custom, resolusi/quality dari settings, boot dari NVS.
- Modify `src/storage.h/.cpp` — `storage_stats`, `storage_format`, `storage_rename`, kebijakan `max_photos`/`auto_del`.
- Modify `src/ui.h/.cpp` — list rows/timeout, hint toggle, indikator AP OFF persisten.
- Modify `src/osd.cpp` — toggle kotak OSD + area reserve.
- Modify `src/main.cpp` — urutan boot, settings/weblog/flash, serial `t`/`f` persist.
- Modify `README.md` — dokumentasi panel.

### Task 1: Version, log buffer, dependency JSON

**Files:**
- Create: `src/version.h`, `src/weblog.h`, `src/weblog.cpp`
- Modify: `platformio.ini`, `src/main.cpp`, `src/web_portal.cpp`, `src/camera.cpp`, `src/storage.cpp` (logging calls only)

**Interfaces:**
- Consumes: `Serial`, `millis`.
- Produces: `KAM32_VERSION` (`"v1.6"`); `void weblog_begin()`, `void weblog_printf(const char* fmt, ...)`, `void weblog_println(const char* s)`, `String weblog_snapshot()` (ring buffer 4096 byte, `weblog_printf`/`println` menulis ke `Serial` sekaligus buffer).

- [ ] **Step 1: Tambah dependency & version**

Tambah `bblanchon/ArduinoJson@^7.0.0` di `lib_deps` `platformio.ini`. Buat `src/version.h`:
```cpp
#pragma once
#define KAM32_VERSION "v1.6"
```

- [ ] **Step 2: Implementasi `weblog`**

`weblog.cpp`: buffer statis `char buf[4096]`, `head`, `len`; `weblog_printf` `vsnprintf` ke buffer sementara (mis. 256), tulis ke `Serial`, append ke ring buffer (byte per byte, timpa terlama); `weblog_println` panggil `weblog_printf("%s\n", s)`; `weblog_snapshot` salin urut terlama→terbaru ke `String`. `weblog_begin()` reset buffer.

- [ ] **Step 3: Ganti log `Serial.printf/println` jadi `weblog_*`**

Di `main.cpp`, `web_portal.cpp`, `camera.cpp`, `storage.cpp`: ganti panggilan **log** (`WEB:`, `WiFi ...`, `Camera ...`, `Captured ...`, `Storage: ...`, banner/help bukan log protokol — banner/help biarkan `Serial` atau boleh `weblog_println` selama teks ke Serial tetap sama) dengan `weblog_printf`/`weblog_println`. Jangan ubah panggilan output protokol (`storage_list(Serial)`, `storage_dump(..., Serial)`, `SYN-ACK`, `BAUD-ACK`, respons perintah serial).

- [ ] **Step 4: Build**

Run: `pio run`
Expected: `SUCCESS` (ArduinoJson terpasang).

- [ ] **Step 5: Commit**

```bash
git add platformio.ini src/version.h src/weblog.h src/weblog.cpp src/main.cpp src/web_portal.cpp src/camera.cpp src/storage.cpp
git commit -m "feat: add firmware version and RAM log buffer"
```

### Task 2: Settings store (NVS + validasi + JSON)

**Files:**
- Create: `src/settings.h`, `src/settings.cpp`

**Interfaces:**
- Consumes: `Preferences`, `ArduinoJson`, `weblog_printf`.
- Produces:
```cpp
enum FrameOption : uint8_t { FRAME_QVGA = 0, FRAME_CIF = 1, FRAME_VGA = 2 };
struct Settings {
  char ap_ssid[33]; char ap_pass[64];
  uint8_t film; int8_t cus_bri, cus_con, cus_sat;
  uint8_t frame; uint8_t quality;
  bool flash, osd_stor, osd_fps;
  uint8_t list_rows; uint16_t list_to;
  bool hint; uint16_t max_photos; bool auto_del;
  uint16_t ap_off_min;
};
void settings_load();
const Settings& settings_get();
bool settings_validate(const Settings& s, String& error);
bool settings_apply(const Settings& s, String& error);
bool settings_apply_json(JsonObjectConst obj, bool& ap_changed, String& error);
String settings_to_json();
```
Key JSON/NVS: `ap_ssid`, `ap_pass`, `film`, `cus_bri`, `cus_con`, `cus_sat`, `frame`, `quality`, `flash`, `osd_stor`, `osd_fps`, `list_rows`, `list_to`, `hint`, `max_photos`, `auto_del`, `ap_off_min`.

- [ ] **Step 1: Tulis header & default**

Buat `src/settings.h` dengan struct/fungsi di atas (`#include <Arduino.h>`, `<ArduinoJson.h>`). `settings_load()` isi default sesuai Global Constraints, buka `Preferences` namespace `"kam32"` read-only: key `cfg_ver` (u8, default 1), baca tiap key dengan `getBytes`/`getUChar`/`getChar`/`getBool`/`getUShort` (string: `getString(key, buf, size)`), lalu panggil `settings_validate`; bila gagal untuk key itu pakai default (defensif).

- [ ] **Step 2: Validasi & apply**

`settings_validate(s, error)`: cek `strlen(ap_ssid)` 1–31, `strlen(ap_pass)` 8–63, `film<=2`, `cus_*` -2..2, `frame<=2`, `quality` 10–63, `list_rows` 1–19, `list_to` 2–60, `max_photos<=9999`, `ap_off_min<=240`; jika gagal isi `error` pesan jelas dan return false. `settings_apply(s, error)`: `settings_validate`, lalu tulis semua key ke `Preferences` namespace `"kam32"` (`begin("kam32", false)`, `put*`, `putUChar("cfg_ver",1)`), update salinan statis current, return true.

- [ ] **Step 3: JSON apply atomik + serialize**

`settings_apply_json(obj, ap_changed, error)`: mulai dari salinan `settings_get()`; iterasi `obj`; untuk tiap key dikenal cek tipe ketat (`is<const char*>()`, `is<int>()`, `is<bool>()`) dan range; key salah/tak sesuai → isi error, return false **tanpa** memanggil `settings_apply`. Key tak dikenal diabaikan. Setelah semua key diterapkan: bandingkan `ap_ssid`/`ap_pass` lama vs kandidat → `ap_changed`; panggil `settings_apply(kandidat, error)`. `settings_to_json()` hasilkan JSON semua key (tanpa `cfg_ver`) via `StaticJsonDocument`/`JsonDocument`.

- [ ] **Step 4: Build**

Run: `pio run`
Expected: `SUCCESS`.

- [ ] **Step 5: Commit**

```bash
git add src/settings.h src/settings.cpp
git commit -m "feat: add NVS-backed settings store with validation"
```

### Task 3: Web shell + API settings/status/logs + boot wiring

**Files:**
- Create: `src/web_ui.h`, `src/web_ui.cpp`
- Modify: `src/web_portal.cpp`, `src/main.cpp`

**Interfaces:**
- Consumes: `settings_*`, `weblog_snapshot`, `KAM32_VERSION`, `WiFi`, `WebServer`, `LittleFS`.
- Produces (route): `GET /` → HTML shell PROGMEM tab `Files | Camera | System | Status`; `GET /api/settings`; `POST /api/settings`; `POST /api/settings/import`; `GET /api/status`; `POST /api/system/reboot`; `GET /view`, `GET /download` tetap.
- Produces (web_ui): `const char* web_ui_html()`; helper internal `sendJsonError(int code, const char* msg)`.

- [ ] **Step 1: `web_ui` shell**

Buat `src/web_ui.h/.cpp`: `static const char kHtml[] PROGMEM = R"HTML(...)HTML";` berisi `<meta viewport>`, CSS ringan mobile-friendly (tanpa CDN), 4 tombol tab + 4 panel (`#tab-files`, `#tab-camera`, `#tab-system`, `#tab-status`), JS tab switcher dan helper `api(path, method, body)`. Panel diisi bertahap di task berikutnya; minimal shell + placeholder.

- [ ] **Step 2: Boot wiring di `main.cpp`**

Di `setup()` setelah `Serial.begin(115200)`: `weblog_begin(); settings_load();`. Ganti banner versi `Serial.println("v1.5")` jadi `Serial.println(KAM32_VERSION)` (include `version.h`). `init_camera()`/`init_storage()` tetap.

- [ ] **Step 3: Ganti `handleRoot` & AP dari settings**

Di `web_portal.cpp`: `web_portal_begin()` pakai `settings_get().ap_ssid`/`ap_pass` untuk `WiFi.softAP(...)`; `web_portal_ssid()/pass()` kembalikan dari settings. `handleRoot` → `server.send_P(200, "text/html", web_ui_html())`.

- [ ] **Step 4: Route API settings/status/logs/reboot**

`GET /api/settings` → `server.send(200, "application/json", settings_to_json())`.
`POST /api/settings` dan `POST /api/settings/import`: parse `server.arg("plain")` dengan `JsonDocument`; body bukan object/JSON invalid → 400; panggil `settings_apply_json(doc.as<JsonObjectConst>(), apChanged, err)`; gagal → 400 `{error}` atomik; sukses → respons `{"ok":true,"reboot":<apChanged>,"settings":{...}}`; jika `apChanged` flush lalu `delay(150); ESP.restart()`.
`POST /api/system/reboot`: kirim `{"ok":true}`, flush, `delay(150); ESP.restart()`.
`GET /api/status`: JSON `{version, uptime_ms, heap_free, psram_free (0 jika tidak ada), flash_size, ip, ap_ssid, ap_clients, ap_off, storage:{label,total,used,free,photo_count,photo_bytes}, active:{film,film_name,frame,quality,flash}}` — untuk sementara `storage`/`photo_*` isi 0 bila helper belum ada (Task 4), `active` dari settings + `film_effect_name`.
`GET /api/logs`: `server.send(200, "text/plain", weblog_snapshot())`.
Tambah helper `sendJsonError(int code, const char* msg)` menghasilkan `{"error":"..."}`.

- [ ] **Step 5: Build & commit**

Run: `pio run` → Expected: `SUCCESS`.
```bash
git add src/web_ui.h src/web_ui.cpp src/web_portal.cpp src/main.cpp
git commit -m "feat: add web panel shell and settings/status/log APIs"
```

### Task 4: Storage stats, format, files API, tab System & Status

**Files:**
- Modify: `src/storage.h`, `src/storage.cpp`, `src/web_portal.cpp`, `src/web_ui.cpp`

**Interfaces:**
- Produces (storage):
```cpp
struct StorageStats {
  uint32_t total_bytes, used_bytes, free_bytes, photo_count, photo_bytes;
};
void storage_stats(StorageStats& out);
bool storage_format();
```
- Produces (route): `GET /api/files` → `{storage:{...}, files:[{name,number,size}]}`; `POST /api/storage/delete-all` → `{ok:true, deleted:N}`; `POST /api/storage/format` body `{confirm:true}` wajib → `{ok:true}` atau 400.

- [ ] **Step 1: Implementasi `storage_stats` & `storage_format`**

`storage_stats`: `total=LittleFS.totalBytes()`, `used=LittleFS.usedBytes()`, `free=total-used`; iterasi root hitung file `is_photo_name` → `photo_count`, `photo_bytes += size`; jika `activeFs` null semua 0. `storage_format`: `LittleFS.format()`, `LittleFS.begin(true)`, `nextPhoto=1`, `refresh_free_kb()`, return hasil; hanya foto/LittleFS, NVS tidak disentuh.

- [ ] **Step 2: Route files/storage + status lengkap**

`GET /api/files`: iterasi root seperti `handleRoot` lama, kirim JSON array `{name,number,size}` terurut sesuai iterasi + `storage` dari `storage_stats`. `POST /api/storage/delete-all`: `storage_delete_all()` → `{"ok":true,"deleted":N}`. `POST /api/storage/format`: parse JSON body, wajib `confirm == true` (bool), panggil `storage_format()` → `{"ok":true}`; jika tidak → 400. Update `/api/status` agar `storage` diisi `storage_stats` (hapus placeholder).

- [ ] **Step 3: Isi tab System di `web_ui.cpp`**

Panel System: tampilkan info perangkat (fetch `/api/status`): versi, SSID, IP, storage free/used, jumlah & ukuran foto; form ganti SSID/password (`POST /api/settings` body `{ap_ssid,ap_pass}`) dengan peringatan reboot + redirect pesan "Reconnect ke SSID baru"; tombol Reboot (`POST /api/system/reboot`); tombol Hapus Semua Foto (`POST /api/storage/delete-all` konfirmasi); tombol Format LittleFS (`POST /api/storage/format` body `{confirm:true}`, konfirmasi ganda); tombol Backup (`GET /api/settings` download JSON) dan Restore (file input → `POST /api/settings/import`, peringatan bila reboot).

- [ ] **Step 4: Build & commit**

Run: `pio run` → Expected: `SUCCESS`.
```bash
git add src/storage.h src/storage.cpp src/web_portal.cpp src/web_ui.cpp
git commit -m "feat: add storage stats/format APIs and system tab"
```

### Task 5: Camera presets (Custom), resolution/quality, serial `t` persist

**Files:**
- Modify: `src/camera.h`, `src/camera.cpp`, `src/main.cpp`

**Interfaces:**
- Consumes: `settings_get()`, `settings_apply()`.
- Produces: `enum FilmEffect { FILM_DEFAULT = 0, FILM_NEGATIVE = 1, FILM_CUSTOM = 2, FILM_COUNT };` (hapus `FILM_COOL`); `film_effect_name` → `"Default"`, `"Negative"`, `"Custom"`; `camera_begin_configured()` baca `frame`/`quality` dari settings; `init_camera()` memakai `film` dari NVS; `set_film_effect` runtime-only (tidak menulis NVS).

- [ ] **Step 1: Update enum & apply_effect**

`camera.h`: ganti `FILM_COOL` → `FILM_CUSTOM`. `camera.cpp` `apply_effect`: `FILM_CUSTOM` = reset sensor lalu `set_special_effect(s, 0)`, `set_brightness(s, settings_get().cus_bri)`, `set_contrast(s, settings_get().cus_con)`, `set_saturation(s, settings_get().cus_sat)` (nilai sudah -2..2). Hapus cabang `FILM_COOL`.

- [ ] **Step 2: Resolusi & quality dari settings**

`camera_begin_configured()`: sebelum `camera.begin()`, pilih frame: `FRAME_QVGA`→`camera.qvga()`, `FRAME_CIF`→`camera.cif()`, `FRAME_VGA`→`camera.vga()`; `camera.setQuality(settings_get().quality)`. Catatan builder: verifikasi skala decode `TJpgDec` agar resolusi > QVGA tidak overflow TFT 320x240; jika perlu sesuaikan `setJpgScale` berdasarkan frame, atau batasi pilihan final (QVGA/CIF/VGA) yang aman — catat di komentar.

- [ ] **Step 3: Boot & serial `t` sinkron NVS**

`init_camera()`: `set_film_effect((FilmEffect)settings_get().film)` bukan hardcoded `FILM_DEFAULT`. Di `main.cpp` handler `t`: setelah `film_effect_cycle()`, salin settings (`Settings s = settings_get(); s.film = (uint8_t)theme; String err; settings_apply(s, err);`). Di mode web kamera null, `set_film_effect` tetap update `currentEffect` sehingga diterapkan saat exit.

- [ ] **Step 4: Build & commit**

Run: `pio run` → Expected: `SUCCESS`.
```bash
git add src/camera.h src/camera.cpp src/main.cpp
git commit -m "feat: replace Cool Antique with custom film preset and persist camera settings"
```

### Task 6: Flash module + serial `f` persist

**Files:**
- Create: `src/flash.h`, `src/flash.cpp`
- Modify: `src/main.cpp`, `src/web_portal.cpp`

**Interfaces:**
- Produces: `void flash_init()`, `void flash_apply(bool on)`, `void flash_toggle_persist()`, `bool flash_is_on()` (nilai dari `settings_get().flash`).
- Perilaku: `flash_init()` = `pinMode(FLASH, OUTPUT)` + `digitalWrite` dari settings; `flash_apply(on)` hanya GPIO; `flash_toggle_persist()` balik nilai, simpan via `settings_apply`, lalu `flash_apply`.

- [ ] **Step 1: Implementasi `flash`**

Buat file sesuai interface; `flash_toggle_persist()` pakai `Settings s = settings_get(); s.flash = !s.flash; String err; if (settings_apply(s, err)) flash_apply(s.flash);`.

- [ ] **Step 2: Integrasi boot & serial `f`**

`main.cpp`: hapus variabel `flashOn`; di `setup()` ganti `pinMode/digitalWrite(FLASH, LOW)` dengan `flash_init()` setelah `settings_load()`; handler `f`: `flash_toggle_persist();` lalu print `Flash: ON/OFF` berdasarkan `flash_is_on()` dan `ui_status` seperti sekarang (jika tidak web busy). Handler `t`/`f` tetap `weblog_printf` untuk log.

- [ ] **Step 3: Hook web settings apply**

Di `web_portal.cpp` setelah sukses `settings_apply_json` pada `POST /api/settings`/import: `set_film_effect((FilmEffect)settings_get().film); flash_apply(settings_get().flash);` (sensor apply no-op bila kamera deinit; diterapkan saat reinit; flash langsung).

- [ ] **Step 4: Build & commit**

Run: `pio run` → Expected: `SUCCESS`.
```bash
git add src/flash.h src/flash.cpp src/main.cpp src/web_portal.cpp
git commit -m "feat: persist flash state and apply web camera settings hooks"
```

### Task 7: Tab Camera + cek manual kamera

**Files:**
- Modify: `src/web_ui.cpp`

**Interfaces:**
- Consumes: `GET/POST /api/settings`.
- Produces: UI Camera: pilih efek (`0 Default`, `1 Negative`, `2 Custom`), 3 slider/number `cus_bri/cus_con/cus_sat` (-2..2), pilih frame (`0 QVGA`, `1 CIF`, `2 VGA`), quality (10..63), toggle flash; tombol Simpan; catatan "setting kamera berlaku setelah web ditutup".

- [ ] **Step 1: Isi panel Camera**

Form load dari `/api/settings`, kirim `POST /api/settings` dengan key terkait; tampilkan pesan sukses/error dari JSON. Flash boleh langsung dikirim saat toggle (atau ikut Simpan — pilih ikut Simpan agar atomik; UI menampilkan status tersimpan).

- [ ] **Step 2: Build**

Run: `pio run` → Expected: `SUCCESS`.

- [ ] **Step 3: Cek manual hardware (kamera + flash)**

Checklist laporan ke user: connect AP → tab Camera → ubah film ke Custom + atur brightness/saturation → Simpan → putuskan klien (kamera reinit) → efek Custom terlihat di TFT; serial `t` memutar Default→Negative→Custom; reboot → efek terakhir bertahan; quality/resolusi bertahan; flash toggle dari web dan serial `f` sinkron dan bertahan setelah reboot.

- [ ] **Step 4: Commit**

```bash
git add src/web_ui.cpp
git commit -m "feat: add camera tab UI"
```

### Task 8: Storage rename, multi-delete API, kebijakan simpan

**Files:**
- Modify: `src/storage.h`, `src/storage.cpp`, `src/web_portal.cpp`

**Interfaces:**
- Produces (storage):
```cpp
bool storage_rename(const char* from, const char* to);
```
- Produces (route): `POST /api/files/delete` body `{names:[...]}` → `{ok:true, deleted:N}` (validasi semua nama dulu; invalid → 400 tanpa hapus); `POST /api/files/rename` body `{from,to}` → `{ok:true}` / 400 invalid / 404 sumber tidak ada / 409 target sudah ada.
- Perilaku simpan: `save_jpeg` hormati `settings_get().max_photos` & `auto_del`.

- [ ] **Step 1: Implementasi rename**

`storage_rename`: validasi `from` & `to` dengan `storage_is_photo_name` (dapat nomor `toNum`), tolak bila `from` tidak ada / `to` sudah ada (kecuali sama persis → return true), `activeFs->rename("/"+from, "/"+to)`, update `nextPhoto = max(nextPhoto, toNum+1)`.

- [ ] **Step 2: Kebijakan `max_photos` & `auto_del` di `save_jpeg`**

Helper internal `delete_oldest_photo()`: iterasi root cari file foto dengan nomor terkecil, tutup entry, hapus, refresh free. Di `save_jpeg`: sebelum menulis, selama `max_photos>0` dan jumlah foto `>= max_photos` panggil `delete_oldest_photo()` (berhenti jika gagal/kosong). Jika buka/tulis gagal (termasuk `written != len`) dan `auto_del` aktif: hapus file target yang gagal, panggil `delete_oldest_photo()`, refresh, lalu retry selama masih ada foto dan percobaan wajar (mis. maks 100); jika tidak ada foto tersisa → gagal seperti biasa. Pastikan entry ditutup sebelum `remove` (LittleFS menolak unlink file terbuka).

- [ ] **Step 3: Route delete/rename**

`/api/files/delete`: parse JSON, `names` harus array string; validasi tiap nama `validPhotoNameArg`/`storage_is_photo_name`; bila ada invalid → 400; lalu loop `storage_delete`; kirim `{ok:true, deleted:N}`. `/api/files/rename`: parse `from`/`to`, validasi ketat; cek `storage_exists(from)` → 404, target ada → 409; panggil `storage_rename`; error JSON sesuai.

- [ ] **Step 4: Build & commit**

Run: `pio run` → Expected: `SUCCESS`.
```bash
git add src/storage.h src/storage.cpp src/web_portal.cpp
git commit -m "feat: add file rename, multi-delete, and photo retention policies"
```

### Task 9: Tab Files (gauge, multi-select, rename, kebijakan storage)

**Files:**
- Modify: `src/web_ui.cpp`

**Interfaces:**
- Consumes: `GET /api/files`, `POST /api/files/delete`, `POST /api/files/rename`, `GET/POST /api/settings` (key `max_photos`, `auto_del`), `/view`, `/download`.

- [ ] **Step 1: Isi panel Files**

Tampilkan gauge terpakai/sisa + jumlah & total ukuran foto dari `GET /api/files`; grid/list foto dengan thumbnail `/view?name=`, link `/download?name=`, checkbox + select-all + tombol Delete Selected (konfirmasi → `/api/files/delete`), tombol Rename per foto (prompt nama baru valid `IMG_#####.JPG` → `/api/files/rename`), tombol Delete All & Format (bisa tetap di System juga); input `max_photos` (0=off) & toggle `auto_del` disimpan via `POST /api/settings`; tetap tombol refresh.

- [ ] **Step 2: Build**

Run: `pio run` → Expected: `SUCCESS`.

- [ ] **Step 3: Cek manual hardware (storage)**

Checklist: multi-select hapus 2 foto → sisa benar & gauge update; rename `IMG_00001.JPG`→`IMG_00010.JPG` sukses, target existing ditolak 409, nama invalid ditolak 400; set `max_photos=3` lalu capture serial `s` beberapa kali → foto tertua terhapus otomatis; format LittleFS → foto hilang, setting NVS (AP/efek) tetap; auto_del saat penuh (opsional isi storage).

- [ ] **Step 4: Commit**

```bash
git add src/web_ui.cpp
git commit -m "feat: add files tab with gauge, multi-select, rename, and retention settings"
```

### Task 10: OSD/tampilan dari settings

**Files:**
- Modify: `src/osd.cpp`, `src/ui.cpp`, `src/web_ui.cpp`

**Interfaces:**
- Consumes: `settings_get()` (`osd_stor`, `osd_fps`, `list_rows`, `list_to`, `hint`).
- Perilaku: `osd_covers_block()` hanya me-reserve kotak aktif; `draw_osd()` skip kotak nonaktif; `draw_list()` & `ui_show_list()` pakai `list_rows`/`list_to`; `draw_hint()` kosongkan bar bila `hint=false` (area tetap di-reserve).

- [ ] **Step 1: OSD toggle**

`osd.cpp`: `osd_covers_block(x,y,width)` → `const Settings& s=settings_get(); if (y < OSD_BOX_H) { bool left = s.osd_stor && x < OSD_LEFT_W; bool right = s.osd_fps && x + (int16_t)width > osdRightX; return left || right; } return false;`. `draw_osd()`: gambar kotak kiri hanya jika `osd_stor`, kanan hanya jika `osd_fps` (tidak menggambar/mengisi kotak yang mati). Karena perubahan hanya lewat web (kamera pause), `osd_reset()` di `exitWebMode()` sudah memaksa redraw benar.

- [ ] **Step 2: List rows/timeout & hint**

`ui.cpp`: `ui_show_list()` pakai `listUntil = millis() + (uint32_t)settings_get().list_to * 1000UL;`. `draw_list()`: `rows = constrain(settings_get().list_rows, 1, 19)`; panggil `storage_entries(entries, rows)`; `shown = min(total, rows)`. `draw_hint()`: jika `!settings_get().hint` → `fillRect` bar hitam lalu `hintDirty=false; return;`.

- [ ] **Step 3: Section OSD di tab Camera**

Tambah section "Display & OSD" di panel Camera: toggle `osd_stor`, `osd_fps`, `hint`; number `list_rows` (1–19), `list_to` (2–60); simpan via `POST /api/settings`.

- [ ] **Step 4: Build**

Run: `pio run` → Expected: `SUCCESS`.

- [ ] **Step 5: Cek manual hardware (OSD/tampilan)**

Checklist: matikan `osd_stor` di web → keluar web → pojok kiri atas terisi gambar kamera (bukan kotak hitam); matikan `osd_fps` → pojok kanan terisi gambar; aktifkan lagi → tampil; `list_rows=5` → layar list hanya 5 baris; `list_to=2` → list hilang ±2 detik; `hint=false` → bar bawah hitam tanpa teks.

- [ ] **Step 6: Commit**

```bash
git add src/osd.cpp src/ui.cpp src/web_ui.cpp
git commit -m "feat: drive OSD, list, and hint behavior from settings"
```

### Task 11: Auto-off AP idle + indikator AP OFF

**Files:**
- Modify: `src/web_portal.cpp`, `src/ui.h`, `src/ui.cpp`

**Interfaces:**
- Produces (ui): `void ui_set_ap_off(bool off)`.
- Perilaku: timer idle mulai saat boot / saat klien terakhir disconnect; frame kamera & serial tidak me-reset; klien terhubung menahan timer; saat habis matikan AP (`WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF);`), set flag `apDisabled`, panggil `ui_set_ap_off(true)`, log; wake hanya dengan restart ESP32.

- [ ] **Step 1: Indikator TFT persisten**

`ui.cpp`: state `bool apOff=false;`; `ui_set_ap_off(bool off)` set flag + `hintDirty=true`; di `ui_draw_status()` urutan prioritas: status sementara aktif/dirty → setelahnya jika `apOff` gambar teks `"AP OFF"` di bar bawah (gaya mirip hint/status, `hintDirty=false; return;`) → baru hint. Update `ui.h` deklarasi.

- [ ] **Step 2: State auto-off AP di `web_portal.cpp`**

Tambahkan `bool apDisabled=false; uint32_t apIdleSince=millis();`. Di `web_portal_poll()` versi `MODE_CAM`: jika `!apDisabled && settings_get().ap_off_min>0`: saat `clients>0` reset `apIdleSince=millis()` (lalu tetap masuk `enterWebMode`); saat `clients==0` jika `millis()-apIdleSince >= ap_off_min*60000UL` → `WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF); apDisabled=true; ui_set_ap_off(true); weblog_println("AP idle off"); return;`. Jika `apDisabled` jangan panggil `softAPgetStationNum()`/`enterWebMode`; kamera tetap jalan. Saat keluar web mode (`clients==0`), reset `apIdleSince=millis()`. Pastikan timer tidak menghitung saat `MODE_WEB`. Update handler `/api/status` agar field `ap_off` mengembalikan `apDisabled` (bukan placeholder `false`).

- [ ] **Step 3: Build**

Run: `pio run` → Expected: `SUCCESS`.

- [ ] **Step 4: Cek manual hardware (AP idle)**

Checklist: set `ap_off_min=1` → putuskan klien & tunggu 1 menit → AP hilang, kamera tetap jalan, bar bawah TFT menampilkan `AP OFF` persisten (termasuk saat `hint=false`); serial `s/l` tetap jalan; restart ESP32 → AP kembali; selama klien terhubung di mode web >1 menit AP tidak mati.

- [ ] **Step 5: Commit**

```bash
git add src/web_portal.cpp src/ui.h src/ui.cpp
git commit -m "feat: add idle AP auto-off with persistent TFT indicator"
```

### Task 12: Tab Status + log viewer, README, verifikasi penuh

**Files:**
- Modify: `src/web_ui.cpp`, `README.md`

**Interfaces:**
- Consumes: `GET /api/status`, `GET /api/logs`.

- [ ] **Step 1: Isi panel Status**

Tampilkan field dari `/api/status` (versi, uptime, free heap, free PSRAM, flash size, IP, SSID, jumlah klien, status AP, storage total/used/free, jumlah & total ukuran foto, efek aktif, frame, quality, flash); area `<pre>` log dari `/api/logs` dengan tombol Refresh dan auto-refresh (mis. tiap 2 detik saat tab Status aktif) serta tombol Clear tampilan (client-side).

- [ ] **Step 2: Update README**

Tambahkan bagian singkat panel web: tab Files/Camera/System/Status, API `/api/*`, setting NVS yang bertahan reboot, catatan setting kamera berlaku setelah keluar web, auto-off AP wake via restart.

- [ ] **Step 3: Build final**

Run: `pio run -t clean && pio run`
Expected: `SUCCESS`; firmware di bawah batas partisi `huge_app.csv`.

- [ ] **Step 4: Regresi & checklist penuh hardware**

Checklist laporan: `pio run` sukses; boot TFT tetap normal & AP tampil; shell 4 tab di `192.168.4.1`; ganti SSID/pass → reboot otomatis → connect ke SSID baru; `/api/settings` GET/POST/import valid; request key invalid/range invalid → 400 & setting tidak berubah; restore JSON; reboot; format tidak menghapus setting; semua operasi Files; serial `s/l/p/c/f/t/h` + handshake GUI/Nano tetap jalan; web disconnect → kamera kembali dengan efek tersimpan.

- [ ] **Step 5: Commit**

```bash
git add src/web_ui.cpp README.md
git commit -m "feat: add status tab log viewer and document web settings panel"
```
