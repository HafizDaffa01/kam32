#include "display.h"

#include "config.h"
#include "osd.h"
#include "ui.h"

// Define the SPI bus and the object for accessing the TFT
Arduino_ESP32SPI bus = Arduino_ESP32SPI(
    TFT_DC, TFT_CS, TFT_SCK, TFT_MOSI, TFT_MISO);
Arduino_ILI9341 tft = Arduino_ILI9341(&bus);

void init_display() {
  tft.begin();       // Initialize the TFT
  tft.setRotation(1);  // Rotate the display
}

bool send_to_tft(int16_t x, int16_t y,
                 uint16_t width, uint16_t height,
                 uint16_t* bitmap) {
  if (y >= tft.height())
    return false;

  // Lewati blok gambar di area OSD (pojok kiri/kanan atas) agar teks OSD
  // tidak tertimpa gambar setiap frame -> tidak berkedip.
  if (osd_covers_block(x, y, width))
    return true;
  if (ui_covers_block(x, y, width))
    return true;

  // Draw the image
  tft.draw16bitRGBBitmap(x, y, bitmap, width, height);

  return true;
}
