# Desain: Negosiasi Baud Cepat untuk Kirim Foto

**Tanggal:** 2026-12-17

## Intent & why
Kirim foto (`p <nomor>`) lewat serial saat ini dikunci 115200 (±6 detik per
foto). Pemilik ingin lebih cepat: firmware tetap boot & kontrol di **115200**
(default semua tempat, termasuk flash Pio), tapi saat kirim gambar GUI
menaikkan baud ke kecepatan cepat (fast-baud), lalu balik lagi ke 115200.
Chip USB-TTL adalah **FT232R** (kuat sampai 3 Mbps), jadi batas nyata ada di
baca SD (SPI 1 MHz ≈ 100 KB/s), bukan di chip.

## Goals / Non-goals / Anti-goals
- **Goal:** transfer foto pakai baud cepat **460800 → 921600** dengan
  *handshake* SYN/SYN-ACK; kalau satu level gagal, fallback ke level
  sebelumnya.
- **Goal:** default tetap 115200 untuk boot, kontrol, monitor, dan flash.
- **Non-goal:** tidak mengubah perintah kontrol (`s`, `l`, `c`, `f`, `t`, `h`)
  maupun format dump base64 (`BEGIN`/`END`).
- **Anti-goal:** firmware tidak boleh "nyangkut" di baud cepat (harus selalu
  bisa balik ke 115200 meski GUI mati mendadak / baud cepat gagal).
- **Anti-goal:** garbage dari probe baud yang salah tidak boleh memicu perintah
  berbahaya (`c` = hapus semua, `s` = simpan, dst.).

## Constraints
- Firmware `Serial.begin(115200)` **tetap**. Flash Pio (`upload_speed`,
  `monitor_speed`) tetap 115200.
- UART0 (`Serial`) dipakai; pindah baud lewat `Serial.updateBaudRate()`.
- Tangga fast-baud: `[460800, 921600]` (standar termios Linux, didukung
  pyserial & ESP32 core). 1 Mbps sengaja tidak dimasukkan (gain ±8% saja,
  kejepit baca SD; bisa ditambah nanti setelah SPI SD dinaikkan).
- Baca SD (SPI 1 MHz) tidak diubah pada pekerjaan ini.

## Approaches
- **A (dipilih):** handshake `SYN`/`BAUD <rate>` digerakkan GUI, firmware hanya
  ikut. Firmware auto-balik ke 115200 setelah dump selesai + watchdog revert
  sebagai pengaman. Default 115200, fast-baud hanya selama transfer.
- **B:** firmware yang inisiatif naik baud sendiri (tanpa perintah GUI) — rawan
  desinkron (GUI tak tahu kapan pindah), ditolak.
- **C:** naik baud sekali saat connect dan dipakai terus — bertentangan dengan
  "default 115200" yang diminta, ditolak.

## How (yang diputuskan)

### Firmware (`src/main.cpp`)
State baud: `currentBaud` (awal 115200), `fastDeadline` (0 = sedang di 115200).

- Perintah baris baru di `handle_command`:
  - `SYN` → `Serial.println("SYN-ACK")`. Bila sedang di fast-baud, perpanjang
    `fastDeadline = now + 5000` (beri ruang dump yang akan datang).
  - `BAUD <rate>` → balas `BAUD-ACK <rate>`, `Serial.flush()`, jeda ±2 ms,
    `Serial.updateBaudRate(rate)`, `currentBaud = rate`,
    `fastDeadline = now + 2000`.
- Jalur `p`/`d` (dump): setelah `storage_dump` selesai, jika
  `currentBaud != 115200` → `Serial.flush()`, jeda ±2 ms,
  `updateBaudRate(115200)`, `currentBaud = 115200`, `fastDeadline = 0`
  (auto-balik).
- **Gate baud cepat:** saat `currentBaud != 115200`, `poll_serial` hanya
  menerima baris `SYN`, `BAUD`, `p <nomor>`; perintah `s`/`f`/`t`/`c`/`l`/`h`
  diabaikan. Ini mencegah garbage probe baud yang salah memicu perintah
  berbahaya.
- **Watchdog revert** di `loop()` (di luar jalur dump): bila
  `currentBaud != 115200 && fastDeadline && millis() >= fastDeadline` →
  `updateBaudRate(115200)`, reset state, cetak `Revert baud 115200`.

### GUI (`kam32_gui.py`)
- `BAUD = 115200` tetap; tambah `FAST_BAUDS = [460800, 921600]`.
- Connect: buka 115200, kirim `SYN`, tunggu `SYN-ACK` (timeout ±1 s, retry
  2–3×) untuk memastikan link hidup.
- Ambil foto (`p <nomor>`):
  1. Naik baud: untuk tiap `rate` di `FAST_BAUDS` (mulai 460800, sambil coba
     naik): kirim `BAUD <rate>` di baud aktif → tunggu `BAUD-ACK` → pindah ke
     `rate` → kirim `SYN` → tunggu `SYN-ACK`. Sukses = pakai `rate`; gagal =
     fallback ke baud sebelumnya (firmware ikut balik lewat watchdog).
  2. Kirim `p <nomor>` di fast-baud, baca dump `BEGIN`…`END` (logika baca yang
     sudah ada, tidak diubah).
  3. Setelah `END` diterima, GUI balik ke 115200 (firmware sudah auto-balik).
- **Konkurensi:** pindah baud + dump harus serial dengan thread pembaca.
  Implementasi lewat rutin transfer yang memegang port & baud selama ambil
  foto; pembaca idle berhenti sementara (detail di plan).

## Left to the builder
- Penempatan `SYN`/`BAUD` di `handle_command` vs helper terpisah; detail gate
  di `poll_serial`; mekanisme rutin transfer di GUI (thread/queue); penanganan
  timeout & retry konkret. Protokol dan state di atas mengikat.
