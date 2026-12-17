#include "splash.h"

#include <Arduino.h>

#include "display.h"
#include "FreeMono8pt7b.h"  // font monospace ala console

void boot_splash() {
  const uint16_t BG = BLACK;
  const uint16_t TITLE_COLOR = ORANGE;
  const uint16_t BAR_COLOR = BLUE;
  const uint32_t FILL_MS = 1700;

  tft.fillScreen(BG);

  // Judul "Kam32" di tengah layar, font monospace ala console
  tft.setFont(&FreeMono8pt7b);
  tft.setTextSize(3);
  tft.setTextColor(TITLE_COLOR, BG);

  int16_t bx, by;
  uint16_t bw, bh;
  tft.getTextBounds("Kam32", 0, 0, &bx, &by, &bw, &bh);

  const int16_t titleTop = 82;
  tft.setCursor((tft.width() - bw) / 2 - bx, titleTop - by);
  tft.print("Kam32");

  // Progress bar biru di bawah judul, terisi penuh dalam 2,5 detik
  const int16_t barW = bw;
  const int16_t barX = (tft.width() - barW) / 2;
  const int16_t barY = titleTop + bh + 34;
  const int16_t barH = 12;

  tft.drawRect(barX - 3, barY - 3, barW + 6, barH + 6, TITLE_COLOR);
  tft.fillRect(barX, barY, barW, barH, BG);

  const uint32_t start = millis();
  int16_t filled = 0;

  while (millis() - start < FILL_MS) {
    const int16_t target = (int32_t)barW * (millis() - start) / FILL_MS;
    if (target > filled) {
      tft.fillRect(barX + filled, barY, target - filled, barH, BAR_COLOR);
      filled = target;
    }
    delay(2);
  }

  // Pastikan bar terisi penuh saat waktu habis
  tft.fillRect(barX + filled, barY, barW - filled, barH, BAR_COLOR);
}
