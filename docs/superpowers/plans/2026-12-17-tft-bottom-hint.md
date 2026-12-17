# Label Hint Bawah TFT ("FLASH, CYCLE THEME, LIST, CAPTURE") — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Tambah label hint permanen di tengah-bawah TFT bertuliskan `FLASH, CYCLE THEME, LIST, CAPTURE` (font kecil), sebagai isi default bar bawah mode kamera.

**Architecture:** Hint hidup di bar bawah 32px yang sudah ada (`UI_STATUS_H`). Bar itu dibuat selalu di-reserve dari gambar kamera, hint digambar saat boot / setelah status atau list berakhir lewat flag `hintDirty`, dan status sementara tetap menimpanya seperti sekarang. Semua di `src/ui.cpp`; tidak ada API publik baru.

**Tech Stack:** C++ (Arduino/ESP32), PlatformIO, font `FreeMono8pt7b`.

**Spec:** `docs/superpowers/specs/2026-12-17-tft-bottom-hint-design.md`

## Global Constraints
- Perubahan hanya di `src/ui.cpp` (+ komentar di `src/ui.h`, tidak ada deklarasi baru).
- Area bawah 32px (`UI_STATUS_H`) selalu di-reserve; font hint `FreeMono8pt7b` ukuran 1, putih di atas hitam.
- Status sementara (`ui_status`) tetap tampil menimpa hint dan kembali ke hint setelah habis.
- Repo bukan git (tanpa langkah commit); verifikasi = kompilasi `pio run`.

## Review Focus
- Hint harus terlihat tanpa berkedip saat kamera live jalan (tidak tertimpa gambar tiap frame).
- Saat status sementara muncul ("Saved IMG_…", "Flash ON", nama theme), hint tertutup, lalu muncul lagi setelah timeout.
- Setelah layar list (`l`) ditutup (perintah atau timeout), hint tergambar lagi (list sempat `fillScreen(BLACK)`).

---

### Task 1: Hint permanen di bar bawah

**Files:**
- Modify: `src/ui.cpp`
- Modify: `src/ui.h` (hanya komentar `ui_draw_status`)

**Interfaces:**
- Consumes: `tft` (dari `display.h`), `FreeMono8pt7b`, konstanta `UI_STATUS_H`, `millis()`. Semua sudah ada.
- Produces: tidak ada API publik baru; perilaku `ui_draw_status`, `ui_update`, `ui_hide_list`, `ui_covers_block` diperluas.

- [ ] **Step 1: Tambah konstanta hint dan flag `hintDirty`**

Di `src/ui.cpp`, di dalam `namespace {` (dekat konstanta `UI_STATUS_H`/`UI_STATUS_MS`), tambah:
```cpp
const char UI_HINT[] = "FLASH, CYCLE THEME, LIST, CAPTURE";
bool hintDirty = true;  // true = hint perlu digambar ulang
```

- [ ] **Step 2: Tambah fungsi statis `draw_hint()`**

Di `src/ui.cpp`, setelah `draw_list()` (masih di dalam `namespace {`), tambah:
```cpp
void draw_hint() {
  const int16_t y = tft.height() - UI_STATUS_H;
  tft.fillRect(0, y, tft.width(), UI_STATUS_H, BLACK);

  tft.setFont(&FreeMono8pt7b);
  tft.setTextSize(1);  // kecil
  tft.setTextColor(WHITE, BLACK);

  int16_t bx, by;
  uint16_t w, h;
  tft.getTextBounds(UI_HINT, 0, 0, &bx, &by, &w, &h);
  tft.setCursor((tft.width() - w) / 2 - bx, y + (UI_STATUS_H - h) / 2 - by);
  tft.print(UI_HINT);

  hintDirty = false;
}
```

- [ ] **Step 3: Perluas `ui_draw_status()` untuk menggambar hint**

Di `src/ui.cpp`, ganti isi `ui_draw_status()`:
```cpp
void ui_draw_status() {
  if (statusActive && statusDirty) {
    // ... gambar status (kode lama, tidak diubah) ...
    statusDirty = false;
    return;
  }

  if (!statusActive && hintDirty)
    draw_hint();
}
```
(Pertahankan body gambar status yang sudah ada persis; hanya tambahkan cabang hint di bawahnya dan `return` setelah status digambar.)

- [ ] **Step 4: Tandai `hintDirty` saat status/list berakhir**

Di `src/ui.cpp`, ubah `ui_update()`:
```cpp
void ui_update() {
  const uint32_t now = millis();

  if (listActive && now >= listUntil) {
    listActive = false;
    hintDirty = true;
  }
  if (statusActive && now >= statusUntil) {
    statusActive = false;
    hintDirty = true;
  }
}
```
Dan `ui_hide_list()`:
```cpp
void ui_hide_list() {
  listActive = false;
  hintDirty = true;
}
```

- [ ] **Step 5: Reserve permanen bar bawah di `ui_covers_block()`**

Di `src/ui.cpp`, ganti body `ui_covers_block()`:
```cpp
bool ui_covers_block(int16_t x, int16_t y, uint16_t width) {
  (void)x;
  (void)width;
  return y >= tft.height() - UI_STATUS_H;
}
```

- [ ] **Step 6: Perbarui komentar di `ui.h`**

Di `src/ui.h`, ganti komentar di atas `ui_draw_status()` menjadi:
```cpp
// Gambar bar bawah: hint (default) atau status (kalau ada pesan aktif).
```

- [ ] **Step 7: Kompilasi firmware**

Run: `pio run`
Expected: `SUCCESS` tanpa error/warning baru.

- [ ] **Step 8: Cek manual (opsional, butuh hardware + serial monitor)**

`pio device monitor` lalu amati:
- Saat boot & kamera live → hint `FLASH, CYCLE THEME, LIST, CAPTURE` tampil di tengah-bawah, tidak berkedip.
- Kirim `f`/`t`/`s` → status sementara menimpa hint, lalu hint muncul lagi setelah ~2,5 detik.
- Kirim `l` dua kali → list tampil lalu tertutup, hint tergambar lagi.
