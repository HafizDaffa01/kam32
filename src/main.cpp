#include <Arduino.h>
#include <WiFi.h>
#include <strings.h>

#include "camera.h"
#include "config.h"
#include "display.h"
#include "settings.h"
#include "osd.h"
#include "splash.h"
#include "storage.h"
#include "ui.h"
#include "version.h"
#include "web_portal.h"
#include "weblog.h"

namespace {

bool pendingSave = false;
bool flashOn = false;

char cmdBuf[24];
uint8_t cmdLen = 0;

const uint32_t DEFAULT_BAUD = 115200;
uint32_t currentBaud = DEFAULT_BAUD;
uint32_t fastDeadline = 0;  // 0 = sedang di baud default

void switch_baud(uint32_t rate) {
  Serial.flush();
  delay(2);
  Serial.updateBaudRate(rate);
  currentBaud = rate;
}

void print_help() {
  Serial.println("Perintah:");
  Serial.println("  s          simpan foto");
  Serial.println("  l          list foto (juga tampil di TFT)");
  Serial.println("  p <nomor>  dump foto ke serial (base64)");
  Serial.println("  c          hapus semua foto");
  Serial.println("  f          toggle flash LED");
  Serial.println("  t          ganti theme (Default, Negative, Cool Antique)");
  Serial.println("  h          bantuan");
}

void handle_command(char* cmd) {
  while (*cmd == ' ')
    cmd++;

  if (*cmd == '\0')
    return;

  const char c0 = (char)tolower(cmd[0]);

  // Handshake (berlaku di baud berapa pun).
  if (strncasecmp(cmd, "SYN", 3) == 0 && (cmd[3] == '\0' || cmd[3] == ' ')) {
    Serial.println("SYN-ACK");
    return;
  }

  if (strncasecmp(cmd, "BAUD", 4) == 0) {
    const uint32_t rate = strtoul(cmd + 4, nullptr, 10);
    if (rate == 0 || rate > 5000000) {
      Serial.println("BAUD-ERR");
      return;
    }
    Serial.printf("BAUD-ACK %lu\n", (unsigned long)rate);
    if (rate == currentBaud)
      return;
    switch_baud(rate);
    fastDeadline = (rate == DEFAULT_BAUD) ? 0 : (millis() + 2000);
    return;
  }

  // Dump foto (berlaku di baud berapa pun), dengan auto-balik ke default.
  if (c0 == 'p' || c0 == 'd') {
    const uint32_t number = strtoul(cmd + 1, nullptr, 10);
    if (number == 0) {
      Serial.println("Pakai: p <nomor>");
      return;
    }
    ui_hide_list();
    storage_dump(number, Serial);
    if (currentBaud != DEFAULT_BAUD) {
      switch_baud(DEFAULT_BAUD);
      fastDeadline = 0;
    }
    return;
  }

  // Perintah kontrol di bawah ini hanya di baud default.
  if (currentBaud != DEFAULT_BAUD)
    return;

  if (c0 == 'l' && cmd[1] == '\0') {
    if (web_portal_is_busy()) {
      storage_list(Serial);  // web mode: kirim serial saja
    } else if (ui_is_fullscreen()) {
      ui_hide_list();        // hide: tanpa kirim serial
    } else {
      storage_list(Serial);  // unhide: kirim serial + tampilkan
      ui_show_list();
    }
    return;
  }

  if (c0 == 'c' && cmd[1] == '\0') {
    storage_clear(Serial);
    if (!web_portal_is_busy()) {
      ui_hide_list();

      char msg[32];
      snprintf(msg, sizeof(msg), "Cleared %lu", (unsigned long)storage_last_cleared());
      ui_status(msg);
    }
    return;
  }

  if (c0 == 'h' && cmd[1] == '\0') {
    print_help();
    return;
  }

  Serial.println("Perintah tidak dikenal. Ketik h.");
}

void poll_serial() {
  while (Serial.available() > 0) {
    const char c = (char)Serial.read();

    // 's' (huruf kecil) langsung eksekusi; 'S' kapital dicadangkan untuk
    // perintah handshake "SYN" (jangan dimakan oleh save).
    if (currentBaud == DEFAULT_BAUD && c == 's') {
      if (web_portal_is_busy()) {
        Serial.println("Busy: web mode active");
      } else {
        pendingSave = true;
        ui_hide_list();
      }
      cmdLen = 0;
      continue;
    }

    if (currentBaud == DEFAULT_BAUD && (c == 'f' || c == 'F')) {
      flashOn = !flashOn;
      digitalWrite(FLASH, flashOn ? HIGH : LOW);
      Serial.printf("Flash: %s\n", flashOn ? "ON" : "OFF");
      if (!web_portal_is_busy()) {
        ui_hide_list();
        ui_status(flashOn ? "Flash ON" : "Flash OFF");
      }
      cmdLen = 0;
      continue;
    }

    if (currentBaud == DEFAULT_BAUD && (c == 't' || c == 'T')) {
      const FilmEffect theme = film_effect_cycle();
      Settings s = settings_get();
      s.film = (uint8_t)theme;
      String err;
      if (!settings_apply(s, err))
        weblog_printf("Settings: gagal simpan film (%s)\n", err.c_str());
      if (!web_portal_is_busy()) {
        ui_hide_list();
        ui_status(film_effect_name(theme));
      }
      cmdLen = 0;
      continue;
    }

    if (c == '\r' || c == '\n') {
      cmdBuf[cmdLen] = '\0';
      if (cmdLen > 0)
        handle_command(cmdBuf);
      cmdLen = 0;
      continue;
    }

    if (cmdLen < sizeof(cmdBuf) - 1)
      cmdBuf[cmdLen++] = c;
  }
}

}  // namespace

void setup(void) {
  pinMode(FLASH, OUTPUT);
  digitalWrite(FLASH, LOW);  // flash mati saat boot

  Serial.begin(115200);
  weblog_begin();
  settings_load();
  Serial.println();
  Serial.println(" _  __               _________  ");
  Serial.println("| |/ /__ _ _ __ ___ |___ |___ \\ ");
  Serial.println("| ' // _` | '_ ` _ \\  |_ \\ __) |");
  Serial.println("| . | (_| | | | | | |___) / __/ ");
  Serial.println("|_|\\_\\__,_|_| |_| |_|____|_____|");
  Serial.println();
  Serial.println("Made by: Hafiz Daffa Wahyutama @ 2026");
  Serial.println(KAM32_VERSION);

  // TFT diinisialisasi lebih dulu supaya splash screen langsung tampil
  init_display();
  boot_splash();

  init_storage();
  web_portal_begin();
  ui_show_boot_info(web_portal_ssid(), web_portal_pass(), WiFi.softAPIP().toString().c_str());
  delay(5000);

  init_camera();

  // Posisi kotak OSD + mulai hitung FPS setelah boot selesai
  osd_init();

  Serial.println("Ketik 'h' untuk bantuan.");
}

void loop() {
  // Watchdog: baud cepat yang tak terkonfirmasi dikembalikan ke default.
  if (currentBaud != DEFAULT_BAUD && fastDeadline != 0 &&
      millis() >= fastDeadline) {
    switch_baud(DEFAULT_BAUD);
    fastDeadline = 0;
    Serial.println("Revert baud 115200");
  }

  web_portal_poll();
  poll_serial();

  // Mode web: kamera pause, server ditangani oleh web_portal_poll().
  if (web_portal_mode() == MODE_WEB) {
    pendingSave = false;  // jangan simpan aksi lama setelah kembali dari web
    ui_update();
    delay(1);
    return;
  }

  // Layar list full-screen: kamera dipause sampai timeout.
  if (ui_is_fullscreen()) {
    ui_update();
    return;
  }

  const bool save = pendingSave;
  pendingSave = false;

  if (!take_picture(save)) {
    if (save)
      ui_status("Capture failed");
    ui_update();
    return;
  }

  osd_tick();
  draw_osd();

  if (save) {
    const char* name = storage_last_saved();
    if (name && *name) {
      char msg[32];
      snprintf(msg, sizeof(msg), "Saved %s", name);
      ui_status(msg);
    } else {
      ui_status("Save failed");
    }
  }

  ui_draw_status();
  ui_update();
}
