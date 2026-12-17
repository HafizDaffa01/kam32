#include "ui.h"

#include "display.h"
#include "FreeMono8pt7b.h"
#include "settings.h"
#include "storage.h"

namespace {

const int16_t UI_STATUS_H = 32;
const uint32_t UI_STATUS_MS = 2500;
const uint32_t UI_LIST_MS = 8000;

bool hintDirty = true;  // true = hint perlu digambar ulang

char statusBuf[40] = "";
bool statusActive = false;
bool statusDirty = false;
uint32_t statusUntil = 0;

bool listActive = false;
uint32_t listUntil = 0;

bool apOff = false;

void draw_text_at(int16_t x, int16_t y, const char* text, uint8_t size) {
  tft.setTextSize(size);
  int16_t bx, by;
  uint16_t w, h;
  tft.getTextBounds(text, 0, 0, &bx, &by, &w, &h);
  tft.setCursor(x - bx, y - by);
  tft.print(text);
}

void draw_list() {
  tft.fillScreen(BLACK);
  tft.setFont(&FreeMono8pt7b);
  tft.setTextColor(WHITE, BLACK);

  StorageEntry entries[19];
  const uint8_t rows = constrain(settings_get().list_rows, 1, 19);
  const uint32_t total = storage_entries(entries, rows);

  char line[40];
  snprintf(line, sizeof(line), "PHOTOS %lu", (unsigned long)total);
  draw_text_at(4, 4, line, 2);

  if (total == 0) {
    draw_text_at(4, 30, "(kosong)", 2);
    return;
  }

  const uint32_t shown = total < rows ? total : rows;
  for (uint32_t i = 0; i < shown; i++) {
    snprintf(line, sizeof(line), "p %-3lu IMG_%05lu %luB",
             (unsigned long)entries[i].number,
             (unsigned long)entries[i].number,
             (unsigned long)entries[i].size);
    draw_text_at(4, 28 + i * 10, line, 1);
  }

  if (total > shown) {
    snprintf(line, sizeof(line), "+%lu lagi", (unsigned long)(total - shown));
    draw_text_at(4, 28 + shown * 10, line, 1);
  }
}

void draw_hint() {
  const int16_t y = tft.height() - UI_STATUS_H;
  tft.fillRect(0, y, tft.width(), UI_STATUS_H, BLACK);

  // Font FreeMono8pt7b ukuran 1 (lebih besar dari font bawaan 6x8).
  tft.setFont(&FreeMono8pt7b);
  tft.setTextSize(1);
  tft.setTextColor(WHITE, BLACK);

  if (!settings_get().hint) {
    hintDirty = false;
    return;
  }

  // Sekat antar-item pakai karakter "|" (satu string, dicetak center).
  static const char HINT[] = "FLASH | THEME | LIST | CAPTURE";
  int16_t bx, by;
  uint16_t w, h;
  tft.getTextBounds(HINT, 0, 0, &bx, &by, &w, &h);
  tft.setCursor((tft.width() - w) / 2 - bx, y + (UI_STATUS_H - h) / 2 - by);
  tft.print(HINT);

  hintDirty = false;
}

}  // namespace

void ui_status(const char* msg, uint32_t ms) {
  strncpy(statusBuf, msg, sizeof(statusBuf) - 1);
  statusBuf[sizeof(statusBuf) - 1] = '\0';
  statusActive = true;
  statusDirty = true;
  statusUntil = millis() + ms;
}

void ui_show_list() {
  listActive = true;
  listUntil = millis() + (uint32_t)settings_get().list_to * 1000UL;
  draw_list();
}

void ui_hide_list() {
  listActive = false;
  hintDirty = true;
}

bool ui_is_fullscreen() {
  return listActive;
}

void ui_draw_status() {
  if (statusActive && statusDirty) {
    const int16_t y = tft.height() - UI_STATUS_H;
    tft.fillRect(0, y, tft.width(), UI_STATUS_H, BLACK);

    tft.setFont(&FreeMono8pt7b);
    tft.setTextSize(2);
    tft.setTextColor(WHITE, BLACK);

    int16_t bx, by;
    uint16_t w, h;
    tft.getTextBounds(statusBuf, 0, 0, &bx, &by, &w, &h);
    tft.setCursor((tft.width() - w) / 2 - bx, y + 4 - by);
    tft.print(statusBuf);

    statusDirty = false;
    return;
  }

  if (!statusActive && apOff) {
    const int16_t y = tft.height() - UI_STATUS_H;
    tft.fillRect(0, y, tft.width(), UI_STATUS_H, BLACK);

    tft.setFont(&FreeMono8pt7b);
    tft.setTextSize(2);
    tft.setTextColor(WHITE, BLACK);

    static const char AP_OFF[] = "AP OFF";
    int16_t bx, by;
    uint16_t w, h;
    tft.getTextBounds(AP_OFF, 0, 0, &bx, &by, &w, &h);
    tft.setCursor((tft.width() - w) / 2 - bx, y + 4 - by);
    tft.print(AP_OFF);

    hintDirty = false;
    return;
  }

  if (!statusActive && hintDirty)
    draw_hint();
}

void ui_set_ap_off(bool off) {
  apOff = off;
  hintDirty = true;
}

void ui_update() {
  const uint32_t now = millis();

  if (listActive && now >= listUntil) {
    listActive = false;
    hintDirty = true;
  }
  if (statusActive && now >= statusUntil) {
    statusActive = false;
    hintDirty = true;
  }
}

bool ui_covers_block(int16_t x, int16_t y, uint16_t width) {
  (void)x;
  (void)width;
  return y >= tft.height() - UI_STATUS_H;
}

void ui_show_boot_info(const char* ssid, const char* pass, const char* ip) {
  tft.fillScreen(BLACK);
  tft.setFont(&FreeMono8pt7b);
  tft.setTextColor(WHITE, BLACK);

  draw_text_at(10, 10, "Kam32 WiFi AP", 2);
  tft.setTextSize(1);

  char line[64];
  snprintf(line, sizeof(line), "SSID: %s", ssid ? ssid : "-");
  draw_text_at(10, 60, line, 1);
  snprintf(line, sizeof(line), "PASS: %s", pass ? pass : "-");
  draw_text_at(10, 85, line, 1);
  snprintf(line, sizeof(line), "IP  : %s", ip ? ip : "-");
  draw_text_at(10, 110, line, 1);
  draw_text_at(10, 150, "Buka browser ke IP", 1);
  draw_text_at(10, 170, "untuk file manager.", 1);
  draw_text_at(10, 210, "Masuk kamera...", 1);
}

void ui_show_web_pause(const char* ssid, const char* pass, const char* ip) {
  tft.fillScreen(BLACK);
  tft.setFont(&FreeMono8pt7b);
  tft.setTextColor(WHITE, BLACK);

  draw_text_at(10, 8, "WEB MODE", 2);
  tft.setTextSize(1);

  char line[64];
  snprintf(line, sizeof(line), "SSID: %s", ssid ? ssid : "-");
  draw_text_at(10, 55, line, 1);
  snprintf(line, sizeof(line), "PASS: %s", pass ? pass : "-");
  draw_text_at(10, 75, line, 1);
  snprintf(line, sizeof(line), "IP  : %s", ip ? ip : "-");
  draw_text_at(10, 95, line, 1);
  draw_text_at(10, 115, "WiFi power: HIGH", 1);

  draw_text_at(10, 155, "Camera paused", 1);
  draw_text_at(10, 175, "temporarily.", 1);
  draw_text_at(10, 200, "Web file manager", 1);
  draw_text_at(10, 220, "is in use.", 1);
}

void ui_show_camera_error(const char* msg) {
  tft.fillScreen(BLACK);
  tft.setFont(&FreeMono8pt7b);
  tft.setTextColor(WHITE, BLACK);
  draw_text_at(10, 20, "CAM ERROR", 2);
  tft.setTextSize(1);
  draw_text_at(10, 80, msg ? msg : "camera reinit failed", 1);
  draw_text_at(10, 110, "Retrying...", 1);
}
