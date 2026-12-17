#include "flash.h"

#include <Arduino.h>

#include "config.h"
#include "settings.h"
#include "weblog.h"

void flash_init() {
  pinMode(FLASH, OUTPUT);
  flash_apply(settings_get().flash);
}

void flash_apply(bool on) {
  digitalWrite(FLASH, on ? HIGH : LOW);
}

void flash_toggle_persist() {
  Settings s = settings_get();
  s.flash = !s.flash;
  String err;
  if (settings_apply(s, err)) {
    flash_apply(s.flash);
  } else {
    weblog_printf("Settings: gagal simpan flash (%s)\n", err.c_str());
  }
}

bool flash_is_on() {
  return settings_get().flash;
}
