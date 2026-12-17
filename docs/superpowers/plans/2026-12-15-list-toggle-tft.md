# List Toggle di TFT (tanpa kirim serial saat hide) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ubah perintah `l` jadi *toggle*: hide daftar TFT tanpa kirim serial, unhide kirim serial + tampilkan.

**Architecture:** Satu blok `if/else` di `handle_command` (`src/main.cpp`) memakai API UI yang sudah ada (`ui_is_fullscreen`/`ui_hide_list`/`ui_show_list`). Tanpa file baru, tanpa perubahan protokol, tanpa sentuh GUI Python.

**Tech Stack:** C++ (Arduino/ESP32), PlatformIO.

**Spec:** `docs/superpowers/specs/2026-12-15-list-toggle-tft-design.md`

## Global Constraints
- Perubahan hanya di firmware `src/main.cpp`.
- Timeout 8 detik (`UI_LIST_MS`) dipertahankan.
- `l` tetap lewat `handle_command` (dengan `\n`), tidak mengubah perintah lain.
- Repo bukan git (tanpa langkah commit); verifikasi = kompilasi `pio run`.

## Review Focus
- Daftar tampil → tekan `l` → daftar hilang dari TFT dan TIDAK ada output serial baru. (Cek manual lewat serial monitor.)
- Daftar tersembunyi (setelah `c`/`p`/`s`/`f`/timeout) → tekan `l` → daftar muncul + output serial dicetak lagi.

---

### Task 1: Jadikan `l` toggle

**Files:**
- Modify: `src/main.cpp:38-42`

**Interfaces:**
- Consumes: `ui_is_fullscreen()` (bool), `ui_hide_list()`, `ui_show_list()`, `storage_list(Print&)` — semua sudah ada.
- Produces: tidak ada API baru.

- [ ] **Step 1: Ganti blok `l` di `handle_command`**

`src/main.cpp`, ganti:
```cpp
  if (c0 == 'l' && cmd[1] == '\0') {
    storage_list(Serial);
    ui_show_list();
    return;
  }
```
menjadi:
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

- [ ] **Step 2: Kompilasi firmware**

Run: `pio run`
Expected: `SUCCESS` tanpa error/warning baru.

- [ ] **Step 3: Cek manual (opsional, butuh hardware + serial monitor)**

`pio device monitor` lalu kirim `l` dua kali berturut-turut:
- `l` pertama → daftar tercetak di serial + tampil di TFT.
- `l` kedua → daftar hilang dari TFT, serial TIDAK mencetak daftar lagi.
