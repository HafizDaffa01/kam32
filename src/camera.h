#pragma once

// Preset "old film roll" / nostalgic yang diterapkan langsung di sensor
// (saturation, contrast, brightness, white-balance, special_effect).
enum FilmEffect {
  FILM_DEFAULT = 0,  // B&W Vintage (default)
  FILM_NEGATIVE = 1, // negatif roll film (inverted)
  FILM_CUSTOM = 2,   // profil custom dari settings (brightness/contrast/saturation)
  FILM_COUNT
};

// Inisialisasi kamera dan decoder JPEG.
void init_camera();

// Matikan kamera dan lepas buffer/frame buffer.
void deinit_camera();

// Nyalakan ulang kamera dan terapkan preset film yang sedang aktif.
bool reinit_camera();

// Terapkan preset efek film ke sensor dan jadikan sebagai efek aktif (runtime saja, tidak menulis NVS).
void set_film_effect(FilmEffect effect);

// Efek yang sedang aktif.
FilmEffect film_effect_current();

// Maju ke preset berikutnya (memutar balik ke FILM_DEFAULT setelah preset terakhir),
// terapkan, lalu kembalikan efek yang baru aktif.
FilmEffect film_effect_cycle();

// Nama singkat efek untuk ditampilkan di serial/TFT.
const char* film_effect_name(FilmEffect effect);

// Ambil gambar, render ke TFT, dan opsional simpan JPEG ke SD.
// Return false jika pengambilan gambar gagal.
bool take_picture(bool save = false);
