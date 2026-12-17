# Desain: Label Hint Bawah TFT ("FLASH, CYCLE THEME, LIST, CAPTURE")

**Tanggal:** 2026-12-17

## Intent & why
Pemilik ingin label permanen di tengah-bawah TFT bertuliskan
`FLASH, CYCLE THEME, LIST, CAPTURE`, ukuran font agak kecil. Teks ini adalah
petunjuk tombol cepat yang sudah ada di `main.cpp`: `f` (FLASH), `t` (CYCLE
THEME), `l` (LIST), `s` (CAPTURE).

## Goals / Non-goals / Anti-goals
- **Goal:** label hint tampil permanen di tengah-bawah saat mode kamera.
- **Non-goal:** tidak mengubah teks/perilaku tombol cepat maupun status sementara.
- **Anti-goal:** hint tidak boleh berkedip (ikut pola conditional redraw yang sudah dipakai OSD/status).

## Constraints
- Perubahan hanya di firmware `src/ui.cpp` (tidak ada API publik baru, `ui.h` cukup diperbarui komentarnya).
- Area bawah 32px (`UI_STATUS_H`) menjadi **selalu** di-reserve (`ui_covers_block` tidak lagi bergantung `statusActive`) supaya gambar kamera tidak menimpa hint — konsekuensinya 32px paling bawah kamera ter-crop permanen, konsisten dengan 32px atas yang sudah dipakai OSD.
- Font `FreeMono8pt7b` ukuran 1 (kecil), putih di atas hitam, di tengah bar.

## Approaches
- **A (dipilih):** jadikan hint sebagai isi default bar bawah yang sudah ada. Status sementara menimpanya, lalu hint digambar ulang setelah status habis. Pakai flag `hintDirty`.
- **B:** overlay terpisah di luar bar status — bentrok (sama-sama di bawah), ditolak.
- **C:** hint hanya tampil sesaat setelah boot — bertentangan dengan "label permanen", ditolak.

## How (yang diputuskan)
- Tambah `const char UI_HINT[]` + flag `hintDirty` (awal `true`) di `src/ui.cpp`.
- Tambah fungsi statis `draw_hint()`: `fillRect` hitam area bawah + teks hint ukuran 1, center horizontal & vertikal.
- `ui_draw_status()`: jika status aktif & dirty → gambar status (seperti sekarang); jika tidak aktif & `hintDirty` → gambar hint.
- `ui_update()` & `ui_hide_list()`: set `hintDirty = true` saat status/list berakhir, supaya hint digambar ulang.
- `ui_covers_block()`: kembalikan `y >= tft.height() - UI_STATUS_H` (selalu reserve bar bawah).

## Left to the builder
Penempatan teks presisi (center vertikal pakai `(UI_STATUS_H - h)/2`) diserahkan ke builder; sisanya sudah dijabarkan.
