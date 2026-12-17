#pragma once

#include <Arduino.h>

// Pin TFT (SPI)
const byte TFT_SCK = 14;
const byte TFT_MOSI = 13;
const byte TFT_MISO = 12;
const byte TFT_CS = 15;
const byte TFT_DC = 2;

// Pin LED flash (tidak dipakai firmware, tapi jangan sampai bentrok)
const byte FLASH = 4;

// CS microSD modul TFT -> GPIO33 (LED merah onboard, active low)
const byte SD_CS = 33;
