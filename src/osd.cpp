#include "osd.h"

#include "display.h"
#include "settings.h"
#include "FreeMono8pt7b.h"  // font monospace ala console
#include "storage.h"

namespace {

// Layout OSD: dua kotak hitam di pojok atas, disejajarkan ke grid blok JPEG
// supaya area teks tidak pernah ditimpa gambar (menghilangkan kedip).
const int16_t OSD_BOX_H = 32;     // tinggi kotak (2 blok 16px)
const int16_t OSD_LEFT_W = 160;   // lebar kotak kiri (sisa storage)
const int16_t OSD_RIGHT_W = 128;  // lebar kotak kanan (muat "99 fps")

int16_t osdRightX = 192;  // awal kotak kanan, dihitung dari lebar layar

char lastFps[16] = "";
char lastStorage[20] = "";

// Statistik OSD
uint32_t frameCount = 0;
uint32_t fpsWindowStart = 0;
uint16_t fps = 0;

}  // namespace

void osd_init() {
  osdRightX = tft.width() - OSD_RIGHT_W;
  fpsWindowStart = millis();
}

void osd_reset() {
  lastFps[0] = '\0';
  lastStorage[0] = '\0';
  frameCount = 0;
  fps = 0;
  fpsWindowStart = millis();
}

void osd_tick() {
  frameCount++;

  const uint32_t now = millis();
  const uint32_t elapsed = now - fpsWindowStart;
  if (elapsed >= 1000) {
    fps = (uint16_t)((frameCount * 1000UL + elapsed / 2) / elapsed);
    frameCount = 0;
    fpsWindowStart = now;
  }
}

bool osd_covers_block(int16_t x, int16_t y, uint16_t width) {
  if (y >= OSD_BOX_H)
    return false;
  const Settings& s = settings_get();
  const bool left = s.osd_stor && x < OSD_LEFT_W;
  const bool right = s.osd_fps && x + (int16_t)width > osdRightX;
  return left || right;
}

void draw_osd() {
  const int16_t TEXT_LEFT = 4;
  const int16_t TEXT_TOP = 7;
  const int16_t TEXT_RIGHT = tft.width() - 4;

  tft.setFont(&FreeMono8pt7b);
  tft.setTextSize(2);
  tft.setTextColor(WHITE, BLACK);

  int16_t bx, by;
  uint16_t w, h;

  const Settings& cfg = settings_get();

  if (cfg.osd_stor) {
    // Sisa storage aktif dalam KB (atau MB kalau besar)
    char storageBuf[20];
    const uint32_t freeKb = storage_free_kb();
    if (freeKb >= 10000) {
      snprintf(storageBuf, sizeof(storageBuf), "%s %luM",
               storage_label(), (unsigned long)(freeKb / 1024));
    } else {
      snprintf(storageBuf, sizeof(storageBuf), "%s %luK",
               storage_label(), (unsigned long)freeKb);
    }

    // Hanya digambar ulang saat nilainya berubah, supaya tidak berkedip
    if (strcmp(storageBuf, lastStorage) != 0) {
      tft.getTextBounds(storageBuf, 0, 0, &bx, &by, &w, &h);
      tft.fillRect(0, 0, OSD_LEFT_W, OSD_BOX_H, BLACK);
      tft.setCursor(TEXT_LEFT - bx, TEXT_TOP - by);
      tft.print(storageBuf);
      strcpy(lastStorage, storageBuf);
    }
  }

  if (cfg.osd_fps) {
    // FPS di pojok kanan atas
    const uint16_t shownFps = (fps > 99) ? 99 : fps;
    char buf[16];
    snprintf(buf, sizeof(buf), "%u fps", (unsigned int)shownFps);
    if (strcmp(buf, lastFps) != 0) {
      tft.getTextBounds(buf, 0, 0, &bx, &by, &w, &h);
      tft.fillRect(osdRightX, 0, OSD_RIGHT_W, OSD_BOX_H, BLACK);
      tft.setCursor(TEXT_RIGHT - w - bx, TEXT_TOP - by);
      tft.print(buf);
      strcpy(lastFps, buf);
    }
  }
}
