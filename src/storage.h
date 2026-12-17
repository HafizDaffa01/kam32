#pragma once

#include <Arduino.h>

// Mount storage: coba SD dulu, fallback ke LittleFS.
// Return false kalau keduanya gagal (firmware tetap jalan).
bool init_storage();

// Tulis buffer JPEG ke storage aktif. Return false kalau gagal.
bool save_jpeg(const uint8_t* buf, size_t len);

// Sisa ruang storage aktif dalam KB (di-cache, diperbarui setelah simpan).
uint32_t storage_free_kb();

// Label singkat storage aktif: "SD", "FS", atau "--".
const char* storage_label();

// Cetak daftar foto ke serial.
void storage_list(Print& out);

// Cetak satu foto sebagai base64 dengan header/footer ke serial.
bool storage_dump(uint32_t number, Print& out);

// Hapus semua foto IMG_*.JPG.
void storage_clear(Print& out);

// Entri untuk ditampilkan di TFT.
struct StorageEntry {
  uint32_t number;
  uint32_t size;
};

// Isi out dengan maksimal max entri, return total foto (bisa > max).
uint32_t storage_entries(StorageEntry* out, uint32_t max);

// Nama file terakhir yang berhasil disimpan ("" kalau gagal).
const char* storage_last_saved();

// Jumlah foto yang terhapus pada clear terakhir.
uint32_t storage_last_cleared();
