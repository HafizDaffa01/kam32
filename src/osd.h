#pragma once

#include <Arduino.h>

// Hitung posisi kotak OSD dan mulai jendela statistik FPS.
void osd_init();

// Paksa redraw OSD pada frame berikutnya.
void osd_reset();

// Catat satu frame yang sudah digambar, lalu perbarui FPS tiap 1 detik.
void osd_tick();

// Gambar ulang teks OSD (hanya jika angkanya berubah).
void draw_osd();

// True jika blok gambar berada di area kotak OSD.
bool osd_covers_block(int16_t x, int16_t y, uint16_t width);
