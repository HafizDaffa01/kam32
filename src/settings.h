#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

enum FrameOption : uint8_t { FRAME_QVGA = 0, FRAME_CIF = 1, FRAME_VGA = 2 };

struct Settings {
  char ap_ssid[33];
  char ap_pass[64];
  uint8_t film;  // 0 Default, 1 Negative, 2 Custom
  int8_t cus_bri;
  int8_t cus_con;
  int8_t cus_sat;
  uint8_t frame;    // FrameOption
  uint8_t quality;  // 10..63
  bool flash;
  bool osd_stor;
  bool osd_fps;
  uint8_t list_rows;    // 1..19
  uint16_t list_to;     // 2..60 detik
  bool hint;
  uint16_t max_photos;  // 0 = tanpa batas, 1..9999
  bool auto_del;
  uint16_t ap_off_min;  // 0 = nonaktif, 1..240 menit
};

void settings_load();
const Settings& settings_get();
bool settings_validate(const Settings& s, String& error);
bool settings_apply(const Settings& s, String& error);
bool settings_apply_json(JsonObjectConst obj, bool& ap_changed, String& error);
String settings_to_json();
