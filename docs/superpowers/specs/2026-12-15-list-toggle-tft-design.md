# Desain: Toggle List di TFT (tanpa kirim serial saat hide)

**Tanggal:** 2026-12-15

## Intent & why
Perintah `l` (list) saat ini selalu mencetak daftar foto ke serial DAN menampilkannya di TFT. Pemilik ingin `l` menjadi *toggle*: saat menyembunyikan daftar dari TFT tidak perlu mengirim apa pun ke serial; serial hanya dikirimi saat *unhide* (menampilkan daftar).

## Goals / Non-goals / Anti-goals
- **Goal:** `l` men-toggle tampilan daftar di TFT.
  - Daftar tersembunyi → `l` = *unhide*: tampilkan di TFT + kirim daftar ke serial.
  - Daftar tampil → `l` = *hide*: sembunyikan dari TFT, TANPA kirim serial.
- **Non-goal:** tidak mengubah perilaku perintah lain (`s`, `f`, `c`, `p`, `h`).
- **Anti-goal:** jangan sampai `hide` ikut memancarkan daftar ke serial.

## Constraints
- Perubahan hanya di firmware (`src/main.cpp`), GUI Python (`kam32_gui.py`) tidak disentuh.
- Timeout 8 detik (`UI_LIST_MS`) dipertahankan: daftar menutup sendiri, `l` berikutnya *unhide* lagi.
- `l` tetap lewat `handle_command` (dengan `\n`), sama seperti sebelumnya.

## Approaches
- **A (dipilih):** jadikan `l` toggle berdasarkan `ui_is_fullscreen()`.
- **B:** perintah baru terpisah (mis. `L`) — lebih rumit, mengubah protokol; ditolak karena tidak diminta.
- **C:** timpa timeout — tidak diminta, keluar dari lingkup.

## How (yang diputuskan)
Di `handle_command`, kasus `l`:
```cpp
if (c0 == 'l' && cmd[1] == '\0') {
    if (ui_is_fullscreen()) {
        ui_hide_list();        // hide: tanpa kirim serial
    } else {
        storage_list(Serial);  // unhide: kirim serial + tampilkan
        ui_show_list();
    }
    return;
}
```

## Left to the builder
Tidak ada; perubahan satu blok di satu fungsi, memakai API `ui_is_fullscreen`/`ui_hide_list`/`ui_show_list` yang sudah ada.
