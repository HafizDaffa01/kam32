#pragma once

#include <Arduino_GFX_Library.h>

extern Arduino_ILI9341 tft;

void init_display();

// Callback TJpg_Decoder untuk menggambar blok JPEG ke TFT.
bool send_to_tft(int16_t x, int16_t y, uint16_t width, uint16_t height,
                 uint16_t* bitmap);
