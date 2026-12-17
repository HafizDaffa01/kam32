# Wi-Fi File Manager (LittleFS) — Design

## Intent
Memungkinkan pengambilan/penghapusan foto dari ESP32-CAM lewat browser HP/laptop tanpa kabel, tanpa membebani PSRAM/arus. Kamera dan web tidak berjalan bersamaan; mode eksklusif.

## Goals
- File manager web untuk LittleFS: list, download, delete per file, delete all (dengan konfirmasi).
- AP selalu aktif: tx power rendah saat idle, dinaikkan saat ada klien.
- Saat klien connect: kamera dimatikan, TFT menampilkan pesan pause, web server aktif.
- Saat semua klien disconnect: web stop, tx power turun, kamera + preset film kembali normal.

## Non-goals / Anti-goals
- Tidak ada live stream / preview kamera di web.
- Tidak ada mode kamera+web bersamaan.
- Tidak mengubah protokol serial GUI/Nano (`s/l/p/c/f/t/h`, SYN/BAUD handshake).
- SD card tidak dipakai.

## Constraints
- Board: ESP32-CAM AI-Thinker, TFT ILI9341 SPI (GPIO12-15, GPIO2), flash LED GPIO4, UART0 GPIO1/3 dipakai Nano/serial.
- SD code path ada di storage saat ini tapi tidak dipakai; jangan dihapus total — beri komentar/jejak `// SD (tidak dipakai, disimpan untuk referensi)`.
- Kamera pakai EloquentEsp32cam (`Cam`); reinit harus lewat alur yang rapi (`esp_camera_deinit()` lalu init ulang + apply preset).
- `platformio.ini` saat ini tanpa partisi custom; butuh partisi dengan LittleFS yang cukup.
- File foto kecil (~4–8 KB), 1 klien.

## Chosen Approach
State machine dua mode via flag di `loop()`, dipicu event Wi-Fi + guard jumlah klien:
- `MODE_CAM` (default)
- `MODE_WEB`

Kerja berat (deinit/init kamera, start/stop server, gambar TFT) dilakukan di `loop()`, bukan di callback Wi-Fi. Callback hanya set flag.

Alternatif ditolak:
- Kamera + web bersamaan: boros PSRAM/arus (masalah utama).
- Polling-only tanpa event: kurang rapi; event tetap dipakai, `softAPgetStationNum()` dipakai sebagai guard.

## Behavior

### Boot
1. Init TFT, tampilkan splash/boot.
2. Init LittleFS storage.
3. Start WiFi AP: SSID `Kam32-2.4Ghz`, password `Kam32-josjis`, tx power rendah (`WIFI_POWER_5dBm`).
4. Tampilkan layar info ~5 detik: SSID, password, IP (`WiFi.softAPIP()`, umumnya `192.168.4.1`).
5. Init kamera, apply preset film default/tersimpan.
6. Masuk `MODE_CAM`.

### MODE_CAM
- Loop kamera normal: ambil frame, render TFT, OSD/UI, serial commands seperti sekarang.
- AP tetap aktif dengan tx power rendah.

### Transisi MODE_CAM -> MODE_WEB (klien >= 1)
Trigger: `ARDUINO_EVENT_WIFI_AP_STACONNECTED` set flag; loop melihat `pendingEnterWeb` dan `WiFi.softAPgetStationNum() >= 1`.
1. Set tx power tinggi (`WIFI_POWER_19_5dBm`).
2. `esp_camera_deinit()` (bebaskan buffer kamera).
3. Gambar pesan statis TFT: `"this device is paused for a while. Someone is opening the web"`.
4. Start `WebServer` (port 80) dengan route LittleFS.
5. Set mode `MODE_WEB`.

### MODE_WEB
- `loop()` memanggil `server.handleClient()` dan poll serial.
- TFT statis (tidak redraw terus).
- Serial: `p/l/c` tetap jalan (storage saja). `s` membalas busy/web mode. `t` menyimpan pilihan preset untuk diterapkan saat reinit. `f` toggle flash GPIO4 tetap jalan. `h` tetap jalan.
- Web routes:
  - `GET /` — HTML daftar foto LittleFS (`/IMG_*.JPG`, ukuran), link download, tombol delete per file, tombol delete all.
  - `GET /download?name=IMG_00001.JPG` — kirim file.
  - `POST /delete?name=IMG_00001.JPG` — hapus satu file, redirect ke `/`.
  - `POST /delete-all` — hapus semua foto, redirect ke `/`.
  - Nama file divalidasi ketat (hanya pola `IMG_#####.JPG`).

### Transisi MODE_WEB -> MODE_CAM (klien == 0)
Trigger: `ARDUINO_EVENT_WIFI_AP_STADISCONNECTED` set flag; loop melihat klien == 0.
1. Stop web server.
2. Turunkan tx power (`WIFI_POWER_5dBm`).
3. `esp_camera_init()` ulang; jika gagal, tampilkan error di TFT dan retry setelah jeda singkat.
4. Apply preset film tersimpan.
5. Bersihkan layar / redraw normal, masuk `MODE_CAM`.

## Implementation Notes (for planner)
- Tambah modul kecil untuk WiFi/web mode (mis. `wifi_manager` / `web_ui`) agar `main.cpp` tetap jelas.
- Storage: tambah helper untuk delete satu file by name dan list untuk web; reuse pola validasi nama yang ada. Komentari jalur SD di `storage.cpp`/`init_storage()` dengan jejak referensi.
- Camera: expose `deinit_camera()`/`reinit_camera()` yang aman; pastikan `apply_effect()` bekerja setelah reinit.
- UI: fungsi untuk gambar layar info boot dan layar pause web.
- PlatformIO: pilih partisi dengan LittleFS; verifikasi build.
- Verifikasi: build `pio run`; cek manual di device (boot info, connect AP, buka web, download/delete, disconnect kembali ke kamera, serial commands). 
