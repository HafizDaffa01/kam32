#pragma once

#include <Arduino.h>

// Tampilkan pesan status singkat di bar bawah TFT.
void ui_status(const char* msg, uint32_t ms = 2500);

// Tampilkan daftar foto full-screen selama beberapa detik.
void ui_show_list();

// Tutup layar list (kembali ke kamera).
void ui_hide_list();

// True kalau layar list sedang aktif (kamera dipause).
bool ui_is_fullscreen();

// Gambar bar bawah: hint (default) atau status (kalau ada pesan aktif).
void ui_draw_status();

// Update timeout status/list.
void ui_update();

// True kalau blok gambar berada di area status bar.
bool ui_covers_block(int16_t x, int16_t y, uint16_t width);

// Layar info boot (SSID/password/IP).
void ui_show_boot_info(const char* ssid, const char* pass, const char* ip);

// Layar pause/info saat web file manager aktif.
void ui_show_web_pause(const char* ssid, const char* pass, const char* ip);

// Layar error saat kamera gagal reinit.
void ui_show_camera_error(const char* msg);

// Indikator persisten "AP OFF" di bar bawah TFT.
void ui_set_ap_off(bool off);
