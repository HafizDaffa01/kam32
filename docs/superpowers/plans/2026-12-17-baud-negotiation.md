# Negosiasi Baud Cepat (Kirim Foto) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Kirim foto (`p <nomor>`) memakai baud cepat **460800 → 921600** (dengan handshake `SYN`/`BAUD`, fallback ke baud sebelumnya kalau gagal), lalu kembali ke 115200; default boot/kontrol/flash tetap 115200.

**Architecture:** Firmware tetap boot 115200 dan hanya menambah perintah `SYN`/`BAUD <rate>` plus watchdog yang selalu mengembalikan ke 115200 saat baud cepat tidak terkonfirmasi, dan auto-balik ke 115200 setelah dump. GUI (`kam32_gui.py`) di-refactor supaya thread pembaca menjadi pemilik tunggal port serial (semua tulis & transfer lewat antrean), lalu ambil foto menaikkan baud (460800 → 921600, fallback ke sebelumnya) dan membaca dump, kemudian balik ke 115200.

**Tech Stack:** C++ (Arduino/ESP32, `Serial.updateBaudRate`), PlatformIO, Python 3 (pyserial, PySide6).

**Spec:** `docs/superpowers/specs/2026-12-17-baud-negotiation-design.md`

## Global Constraints
- Firmware `Serial.begin(115200)` **tetap**; `upload_speed`/`monitor_speed` di `platformio.ini` tetap 115200 (tidak disentuh).
- Tangga fast-baud: `FAST_BAUDS = [460800, 921600]` (pyserial/termios Linux & FT232R mendukung keduanya). 1 Mbps tidak dimasukkan (gain ±8% saja, kejepit baca SD 1 MHz).
- Saat di baud cepat, firmware **hanya** menerima `SYN`, `BAUD`, `p <nomor>`; perintah lain diabaikan (anti-garbage).
- Watchdog firmware selalu revert ke **115200** (bukan "baud sebelumnya"); fallback ke baud sebelumnya dilakukan di sisi GUI (re-establish dari 115200).
- Repo bukan git (tanpa langkah commit). Verifikasi = kompilasi `pio run` (firmware) dan `python -m py_compile` (GUI), plus cek manual hardware.

## Review Focus
1. **Firmware "nyangkut" di baud cepat saat GUI mati mendadak** → watchdog harus mengembalikan ke 115200 dalam ±1,5–5 detik. (Cek manual Task 1.)
2. **Garbage dari probe baud yang salah memicu `c` (hapus semua) / `s` (simpan)** → gate baud cepat menonaktifkan perintah kontrol. (Cek manual Task 1.)
3. **`BAUD-ACK` terpotong saat pindah baud** (GUI gagal baca ACK) → `Serial.flush()` + `delay(2)` sebelum `updateBaudRate`. (Cek manual Task 1 & 2.)
4. **Dump base64 terpotong/korup di baud tinggi** → foto gagal decode. (Cek manual Task 3: preview & file tersimpan valid.)
5. **Fallback saat 921600 gagal** → harus lanjut pakai 460800 (bukan 115200), dan bila 460800 juga gagal → 115200. (Cek manual Task 3.)

---

### Task 1: Firmware — handshake `SYN`/`BAUD`, watchdog, auto-revert, gate

**Files:**
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `Serial` (Arduino), `millis()`, `delay()`, `ui_hide_list()`, `storage_dump(number, Serial)` — semua sudah ada.
- Produces: perintah serial baru `SYN` (→ `SYN-ACK`) dan `BAUD <rate>` (→ `BAUD-ACK <rate>`); tidak ada API publik baru. State internal `currentBaud`, `fastDeadline`.

- [ ] **Step 1: Tambah state baud di namespace anonim**

Di `src/main.cpp`, di dalam `namespace {` (dekat `cmdBuf`/`cmdLen`), tambah:
```cpp
const uint32_t DEFAULT_BAUD = 115200;
uint32_t currentBaud = DEFAULT_BAUD;
uint32_t fastDeadline = 0;   // 0 = sedang di baud default

void switch_baud(uint32_t rate) {
  Serial.flush();
  delay(2);
  Serial.updateBaudRate(rate);
  currentBaud = rate;
}
```
Catatan: bila `Serial.updateBaudRate` tak tersedia di core, fallback ke `Serial.end(); Serial.begin(rate);`.

- [ ] **Step 2: Tambah perintah `SYN` dan `BAUD <rate>` di `handle_command`**

Sisipkan sebagai blok pertama di `handle_command` (setelah `const char c0 = ...`), SEBELUM cabang `l`/`c`/`h`/`p`:
```cpp
// Handshake (berlaku di baud berapa pun).
if (strncasecmp(cmd, "SYN", 3) == 0 && (cmd[3] == '\0' || cmd[3] == ' ')) {
  Serial.println("SYN-ACK");
  if (currentBaud != DEFAULT_BAUD)
    fastDeadline = millis() + 5000;   // beri ruang dump yang akan datang
  return;
}
if (strncasecmp(cmd, "BAUD", 4) == 0) {
  const uint32_t rate = strtoul(cmd + 4, nullptr, 10);
  if (rate == 0 || rate > 5000000) {
    Serial.println("BAUD-ERR");
    return;
  }
  Serial.printf("BAUD-ACK %lu\n", (unsigned long)rate);
  if (rate == currentBaud)
    return;
  switch_baud(rate);
  fastDeadline = (rate == DEFAULT_BAUD) ? 0 : (millis() + 1500);
  return;
}
```

- [ ] **Step 3: Pindahkan cabang `p`/`d` sebelum gate, dan tambah auto-revert**

Pindahkan blok `p`/`d` yang sudah ada ke posisi tepat setelah blok `SYN`/`BAUD`, dan tambah auto-revert setelah `storage_dump`:
```cpp
if (c0 == 'p' || c0 == 'd') {
  const uint32_t number = strtoul(cmd + 1, nullptr, 10);
  if (number == 0) {
    Serial.println("Pakai: p <nomor>");
    return;
  }
  ui_hide_list();
  storage_dump(number, Serial);
  if (currentBaud != DEFAULT_BAUD) {
    switch_baud(DEFAULT_BAUD);
    fastDeadline = 0;
  }
  return;
}

// Perintah kontrol di bawah ini hanya di baud default.
if (currentBaud != DEFAULT_BAUD)
  return;
```
(Pastikan cabang `l`/`c`/`h` dan baris "Perintah tidak dikenal" tetap setelah gate ini.)

- [ ] **Step 4: Gate perintah single-char di `poll_serial`**

Di `poll_serial`, bungkus tiga cabang single-char dengan syarat baud default:
```cpp
if (currentBaud == DEFAULT_BAUD && (c == 's' || c == 'S')) { ... }
if (currentBaud == DEFAULT_BAUD && (c == 'f' || c == 'F')) { ... }
if (currentBaud == DEFAULT_BAUD && (c == 't' || c == 'T')) { ... }
```
(Isi tiap cabang tidak berubah; hanya tambah syarat `currentBaud == DEFAULT_BAUD &&`.)

- [ ] **Step 5: Tambah watchdog revert di `loop()`**

Di awal `loop()` (sebelum `poll_serial()`):
```cpp
if (currentBaud != DEFAULT_BAUD && fastDeadline != 0 &&
    millis() >= fastDeadline) {
  switch_baud(DEFAULT_BAUD);
  fastDeadline = 0;
  Serial.println("Revert baud 115200");
}
```
Watchdog ini TIDAK berjalan selama dump (dump memblok `poll_serial`), jadi aman dari revert di tengah transfer.

- [ ] **Step 6: Kompilasi firmware**

Run: `pio run`
Expected: `SUCCESS` tanpa error/warning baru.

- [ ] **Step 7: Cek manual (opsional, butuh hardware + monitor 115200)**

`pio device monitor` (baud 115200), lalu:
- Ketik `SYN` → `SYN-ACK` muncul.
- Ketik `BAUD 921600` → `BAUD-ACK 921600`; ubah monitor ke 921600; ketik `SYN` → `SYN-ACK`; ketik `p 1` → dump tampil. Setelah dump, firmware kembali ke 115200 diam-diam (tanpa pesan); ubah monitor ke 115200 lalu ketik `SYN` → `SYN-ACK` (bukti sudah balik).
- Ketik `BAUD 921600` (dari 115200) lalu DIAM 2 detik → firmware cetak `Revert baud 115200` (watchdog, karena tidak ada `SYN`/`p` konfirmasi).

---

### Task 2: GUI — `SerialReader` jadi pemilik port + primitif handshake & transfer

**Files:**
- Modify: `kam32_gui.py`

**Interfaces:**
- Consumes: `serial`, `base64`, `threading`, `queue`, `time`; konstanta `BAUD`, `BEGIN_RE`, `END_RE`, `_photo_number` (sudah ada).
- Produces (dipakai Task 3):
  - `SerialReader.open(port)` — buka 115200 + handshake `SYN`; raise `ConnectionError` bila gagal.
  - `SerialReader.send(text)` — antre tulis.
  - `SerialReader.fetch_photo(number)` — antre ambil foto (baud cepat + dump + balik 115200).
  - `SerialReader.close()`, `SerialReader.is_open` — perilaku sama seperti sekarang.
  - Signal baru `baud = Signal(int)` (emit baud aktif).
  - Internal: `_try_baud(ser, rate) -> str`, `_wait_sync(ser) -> bool`, `_read_dump(ser, number)`, `_read_line(ser, timeout) -> bytes`, `_expect(ser, token, timeout) -> bool`, `_write(ser, text)`.

- [ ] **Step 1: Tambah konstanta & state `SerialReader`**

Di atas modul: `FAST_BAUDS = [460800, 921600]`.
Di `SerialReader.__init__`: `self._baud = BAUD`, `self._queue = queue.Queue()`, dan signal `baud = Signal(int)` (dekat deklarasi `line`/`photo`). Import `queue`, `time`.

- [ ] **Step 2: Tambah helper baca/tulis baud-agnostik**

Tambahkan metode internal:
- `_read_line(self, ser, timeout) -> bytes`: simpan `ser.timeout`, set `timeout`, `read_until(b"\n")`, kembalikan `ser.timeout`.
- `_expect(self, ser, token: bytes, timeout: float) -> bool`: loop sampai `timeout`; baca baris via `_read_line` (per baris `min(0.2, sisa)`), return True bila `token in raw`.
- `_write(self, ser, text: str)`: `ser.write(text.encode("utf-8")); ser.flush()`, tangkap error → emit `line`.

- [ ] **Step 3: `_try_baud`, `_wait_sync`, `_switch_to`**

```python
def _try_baud(self, ser, rate):  # -> "ok" | "ack_fail" | "syn_fail"
    self._write(ser, f"BAUD {rate}\n")
    if not self._expect(ser, b"BAUD-ACK", 1.0):
        return "ack_fail"          # tidak ada perubahan baud
    ser.baudrate = rate; self._baud = rate; self.baud.emit(rate)
    if not self._expect(ser, b"SYN-ACK", 1.0):
        return "syn_fail"          # firmware di `rate`, akan watchdog-revert
    return "ok"
```
```python
def _wait_sync(self, ser):  # -> bool; kedua sisi kembali 115200
    ser.baudrate = BAUD; self._baud = BAUD; self.baud.emit(BAUD)
    for _ in range(20):           # total ±2 detik
        self._write(ser, "SYN\n")
        if self._expect(ser, b"SYN-ACK", 0.1):
            return True
    return False
```
```python
def _switch_to(self, ser, rate):
    ser.baudrate = rate; self._baud = rate; self.baud.emit(rate)
```

- [ ] **Step 4: `_read_dump` dan `_transfer`**

`_read_dump(ser, number)`: loop baca baris (timeout 5 detik per baris, break bila `_stop` set); pakai `BEGIN_RE`/`END_RE` untuk kumpulkan base64; pada `END_RE` cocok → decode & `self.photo.emit(_photo_number(name), name, data)` lalu return. Emit `line` tiap baris (sama seperti perilaku lama). Logika identik dengan `_run` versi lama, hanya dipindah ke fungsi ini.

`_transfer(ser, number)` (naik tangga ascending + fallback ke sebelumnya):
```python
def _transfer(self, ser, number):
    working = BAUD
    syn_fail = False
    for rate in FAST_BAUDS:
        r = self._try_baud(ser, rate)
        if r == "ok":
            working = rate
            continue
        if r == "syn_fail":
            syn_fail = True
        break
    if syn_fail:
        self._wait_sync(ser)                  # firmware watchdog-revert → 115200
        if working != BAUD:
            self._try_baud(ser, working)      # re-establish baud sebelumnya
    self._write(ser, f"p {number}\n")
    self._read_dump(ser, number)
    if self._baud != BAUD:
        self._switch_to(ser, BAUD)
```
(`ack_fail` = kedua sisi tetap di `working`, tanpa langkah ekstra.)

- [ ] **Step 5: Refactor `open()` dengan handshake connect**

Di `open(port)`: setelah `ser.open()`, set `self._baud = BAUD`, lalu panggil handshake sinkron (sebelum thread mulai):
```python
for _ in range(10):                 # ±5 detik, menutup jendela watchdog-revert
    self._write(ser, "SYN\n")
    if self._expect(ser, b"SYN-ACK", 0.5):
        break
else:
    ser.close(); self._ser = None
    raise ConnectionError("perangkat tidak menjawab SYN-ACK")
```
Lalu mulai thread `_run` seperti sekarang.

- [ ] **Step 6: Refactor `send()` & `fetch_photo()` + loop `_run` antrean**

```python
def send(self, text):
    self._queue.put(("write", text))

def fetch_photo(self, number):
    self._queue.put(("fetch", number))
```
`_run` menjadi loop pemilik port tunggal:
```python
def _run(self):
    ser = self._ser
    while ser is not None and not self._stop.is_set():
        try:
            kind, arg = self._queue.get_nowait()
        except queue.Empty:
            kind = None
        if kind == "write":
            self._write(ser, arg); continue
        if kind == "fetch":
            self._transfer(ser, arg); continue
        raw = ser.read_until(b"\n")
        if not raw:
            continue
        self.line.emit(raw.decode("utf-8", errors="replace").rstrip("\r\n"))
    if not self._stop.is_set():
        self.line.emit("[terputus]")
```
(Hapus logika `BEGIN`/`END` dari `_run` lama — kini sepenuhnya di `_read_dump`.)

- [ ] **Step 7: Verifikasi sintaks**

Run: `./.venv/bin/python -m py_compile kam32_gui.py`
Expected: tidak ada output (lolos), `__pycache__` diperbarui.

---

### Task 3: GUI — wiring `fetch_photo` di `MainWindow` + tampilan baud

**Files:**
- Modify: `kam32_gui.py`

**Interfaces:**
- Consumes: `SerialReader.fetch_photo`, signal `SerialReader.baud` (dari Task 2).
- Produces: tidak ada API baru; perilaku klik foto & preview pasca-simpan memakai transfer baud cepat.

- [ ] **Step 1: Sambungkan signal `baud` ke label**

Di `_build_ui`, ganti `QLabel("Baud: 115200")` menjadi `self.baud_label = QLabel("Baud: 115200")`, dan di `__init__` sambung `self.reader.baud.connect(self._on_baud)`. Tambah `def _on_baud(self, rate): self.baud_label.setText(f"Baud: {rate}")`.

- [ ] **Step 2: Arahkan klik foto ke `fetch_photo`**

Di `_on_photo_clicked`, ganti `self._send_cmd(f"p {num}")` dengan `self.reader.fetch_photo(num)` (dan pertahankan logging yang relevan, mis. `self._log(f"> p {num} (baud cepat)")`).

- [ ] **Step 3: Arahkan preview pasca-simpan ke `fetch_photo`**

Di `_on_line`, pada cabang "Storage: tersimpan" yang sekarang memanggil `self._send_cmd(f"p {int(m.group(1))}")`, ganti dengan `self.reader.fetch_photo(int(m.group(1)))`. Panggilan `self._send_cmd("l")` (refresh daftar) tetap lewat `send` seperti sekarang.

- [ ] **Step 4: Verifikasi sintaks**

Run: `./.venv/bin/python -m py_compile kam32_gui.py`
Expected: lolos.

- [ ] **Step 5: Cek manual end-to-end (butuh hardware)**

`./.venv/bin/python kam32_gui.py` lalu:
1. Connect → status terhubung, label baud `115200`.
2. `List (l)` → daftar muncul; klik foto → label baud naik ke `460800`/`921600`, preview tampil, file valid tersimpan ke `./photos/` (buka & pastikan bukan korup).
3. Cek kecepatan: kirim foto beberapa kali, amati label baud & waktu transfer.
4. Uji fallback: (opsional) set `FAST_BAUDS` sementara ke nilai yang salah/tak didukung → transfer harus tetap jalan di 115200 tanpa hang.
5. Disconnect → Connect lagi → tetap berfungsi.

---

### Task 4: Dokumentasi

**Files:**
- Modify: `README.md`

**Interfaces:**
- Consumes: perilaku final (default 115200, fast-baud 460800/921600 untuk kirim foto).

- [ ] **Step 1: Perbarui catatan baud di README**

Ganti baris catatan "Baud serial dikunci **115200**" dengan penjelasan: kontrol tetap 115200; kirim foto otomatis menaikkan baud ke **460800 → 921600** (fallback otomatis), lalu kembali ke 115200. Sebutkan dependensi tetap sama.
