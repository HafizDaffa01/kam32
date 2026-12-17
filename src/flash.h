#pragma once

// Inisialisasi pin flash (GPIO4) dan terapkan state dari settings.
void flash_init();

// Set GPIO flash saja (tanpa menulis NVS).
void flash_apply(bool on);

// Balik state flash, simpan ke settings/NVS, lalu terapkan ke GPIO.
void flash_toggle_persist();

// State flash tersimpan.
bool flash_is_on();
