#include "settings.h"

#include <Preferences.h>
#include <string.h>

#include "weblog.h"

namespace {

const char* kNamespace = "kam32";
Settings current;

void fill_defaults(Settings& s) {
  memset(&s, 0, sizeof(s));
  snprintf(s.ap_ssid, sizeof(s.ap_ssid), "Kam32-2.4Ghz");
  snprintf(s.ap_pass, sizeof(s.ap_pass), "Kam32-josjis");
  s.film = 0;
  s.cus_bri = 0;
  s.cus_con = 0;
  s.cus_sat = 0;
  s.frame = FRAME_QVGA;
  s.quality = 15;
  s.flash = false;
  s.osd_stor = true;
  s.osd_fps = true;
  s.list_rows = 19;
  s.list_to = 8;
  s.hint = true;
  s.max_photos = 0;
  s.auto_del = false;
  s.ap_off_min = 0;
}

bool fail(String& error, const char* msg) {
  error = msg;
  return false;
}

}  // namespace

void settings_load() {
  Settings s;
  fill_defaults(s);

  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) {
    current = s;
    return;
  }

  if (prefs.isKey("ap_ssid")) {
    String v = prefs.getString("ap_ssid", "");
    if (v.length() >= 1 && v.length() <= 31)
      snprintf(s.ap_ssid, sizeof(s.ap_ssid), "%s", v.c_str());
  }
  if (prefs.isKey("ap_pass")) {
    String v = prefs.getString("ap_pass", "");
    if (v.length() >= 8 && v.length() <= 63)
      snprintf(s.ap_pass, sizeof(s.ap_pass), "%s", v.c_str());
  }
  if (prefs.isKey("film")) {
    uint8_t v = prefs.getUChar("film", s.film);
    if (v <= 2) s.film = v;
  }
  if (prefs.isKey("cus_bri")) {
    int8_t v = prefs.getChar("cus_bri", s.cus_bri);
    if (v >= -2 && v <= 2) s.cus_bri = v;
  }
  if (prefs.isKey("cus_con")) {
    int8_t v = prefs.getChar("cus_con", s.cus_con);
    if (v >= -2 && v <= 2) s.cus_con = v;
  }
  if (prefs.isKey("cus_sat")) {
    int8_t v = prefs.getChar("cus_sat", s.cus_sat);
    if (v >= -2 && v <= 2) s.cus_sat = v;
  }
  if (prefs.isKey("frame")) {
    uint8_t v = prefs.getUChar("frame", s.frame);
    if (v <= FRAME_VGA) s.frame = v;
  }
  if (prefs.isKey("quality")) {
    uint8_t v = prefs.getUChar("quality", s.quality);
    if (v >= 10 && v <= 63) s.quality = v;
  }
  if (prefs.isKey("flash")) s.flash = prefs.getBool("flash", s.flash);
  if (prefs.isKey("osd_stor")) s.osd_stor = prefs.getBool("osd_stor", s.osd_stor);
  if (prefs.isKey("osd_fps")) s.osd_fps = prefs.getBool("osd_fps", s.osd_fps);
  if (prefs.isKey("list_rows")) {
    uint8_t v = prefs.getUChar("list_rows", s.list_rows);
    if (v >= 1 && v <= 19) s.list_rows = v;
  }
  if (prefs.isKey("list_to")) {
    uint16_t v = prefs.getUShort("list_to", s.list_to);
    if (v >= 2 && v <= 60) s.list_to = v;
  }
  if (prefs.isKey("hint")) s.hint = prefs.getBool("hint", s.hint);
  if (prefs.isKey("max_photos")) {
    uint16_t v = prefs.getUShort("max_photos", s.max_photos);
    if (v <= 9999) s.max_photos = v;
  }
  if (prefs.isKey("auto_del")) s.auto_del = prefs.getBool("auto_del", s.auto_del);
  if (prefs.isKey("ap_off_min")) {
    uint16_t v = prefs.getUShort("ap_off_min", s.ap_off_min);
    if (v <= 240) s.ap_off_min = v;
  }

  prefs.end();

  String err;
  if (!settings_validate(s, err)) {
    // Per-key validation di atas sudah memakai default untuk nilai invalid;
    // jangan reset seluruh config hanya karena satu key bermasalah.
    weblog_printf("Settings invalid (%s)\n", err.c_str());
  }
  current = s;
}

const Settings& settings_get() {
  return current;
}

bool settings_validate(const Settings& s, String& error) {
  const size_t ssidLen = strlen(s.ap_ssid);
  if (ssidLen < 1 || ssidLen > 31)
    return fail(error, "ap_ssid harus 1-31 karakter");
  const size_t passLen = strlen(s.ap_pass);
  if (passLen < 8 || passLen > 63)
    return fail(error, "ap_pass harus 8-63 karakter");
  if (s.film > 2)
    return fail(error, "film harus 0-2");
  if (s.cus_bri < -2 || s.cus_bri > 2)
    return fail(error, "cus_bri harus -2..2");
  if (s.cus_con < -2 || s.cus_con > 2)
    return fail(error, "cus_con harus -2..2");
  if (s.cus_sat < -2 || s.cus_sat > 2)
    return fail(error, "cus_sat harus -2..2");
  if (s.frame > FRAME_VGA)
    return fail(error, "frame harus 0-2");
  if (s.quality < 10 || s.quality > 63)
    return fail(error, "quality harus 10-63");
  if (s.list_rows < 1 || s.list_rows > 19)
    return fail(error, "list_rows harus 1-19");
  if (s.list_to < 2 || s.list_to > 60)
    return fail(error, "list_to harus 2-60");
  if (s.max_photos > 9999)
    return fail(error, "max_photos harus 0-9999");
  if (s.ap_off_min > 240)
    return fail(error, "ap_off_min harus 0-240");
  error = "";
  return true;
}

bool settings_apply(const Settings& s, String& error) {
  if (!settings_validate(s, error))
    return false;

  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) {
    error = "Gagal buka NVS";
    return false;
  }
  prefs.putString("ap_ssid", s.ap_ssid);
  prefs.putString("ap_pass", s.ap_pass);
  prefs.putUChar("film", s.film);
  prefs.putChar("cus_bri", s.cus_bri);
  prefs.putChar("cus_con", s.cus_con);
  prefs.putChar("cus_sat", s.cus_sat);
  prefs.putUChar("frame", s.frame);
  prefs.putUChar("quality", s.quality);
  prefs.putBool("flash", s.flash);
  prefs.putBool("osd_stor", s.osd_stor);
  prefs.putBool("osd_fps", s.osd_fps);
  prefs.putUChar("list_rows", s.list_rows);
  prefs.putUShort("list_to", s.list_to);
  prefs.putBool("hint", s.hint);
  prefs.putUShort("max_photos", s.max_photos);
  prefs.putBool("auto_del", s.auto_del);
  prefs.putUShort("ap_off_min", s.ap_off_min);
  prefs.putUChar("cfg_ver", 1);
  prefs.end();

  current = s;
  error = "";
  return true;
}

bool settings_apply_json(JsonObjectConst obj, bool& ap_changed, String& error) {
  Settings next = current;

  for (JsonPairConst kv : obj) {
    const char* key = kv.key().c_str();
    JsonVariantConst v = kv.value();

    if (strcmp(key, "ap_ssid") == 0) {
      if (!v.is<const char*>())
        return fail(error, "ap_ssid harus string");
      const char* s = v.as<const char*>();
      const size_t n = strlen(s);
      if (n < 1 || n > 31)
        return fail(error, "ap_ssid harus 1-31 karakter");
      snprintf(next.ap_ssid, sizeof(next.ap_ssid), "%s", s);
    } else if (strcmp(key, "ap_pass") == 0) {
      if (!v.is<const char*>())
        return fail(error, "ap_pass harus string");
      const char* s = v.as<const char*>();
      const size_t n = strlen(s);
      if (n < 8 || n > 63)
        return fail(error, "ap_pass harus 8-63 karakter");
      snprintf(next.ap_pass, sizeof(next.ap_pass), "%s", s);
    } else if (strcmp(key, "film") == 0) {
      if (!v.is<int>()) return fail(error, "film harus integer");
      const int x = v.as<int>();
      if (x < 0 || x > 2) return fail(error, "film harus 0-2");
      next.film = (uint8_t)x;
    } else if (strcmp(key, "cus_bri") == 0) {
      if (!v.is<int>()) return fail(error, "cus_bri harus integer");
      const int x = v.as<int>();
      if (x < -2 || x > 2) return fail(error, "cus_bri harus -2..2");
      next.cus_bri = (int8_t)x;
    } else if (strcmp(key, "cus_con") == 0) {
      if (!v.is<int>()) return fail(error, "cus_con harus integer");
      const int x = v.as<int>();
      if (x < -2 || x > 2) return fail(error, "cus_con harus -2..2");
      next.cus_con = (int8_t)x;
    } else if (strcmp(key, "cus_sat") == 0) {
      if (!v.is<int>()) return fail(error, "cus_sat harus integer");
      const int x = v.as<int>();
      if (x < -2 || x > 2) return fail(error, "cus_sat harus -2..2");
      next.cus_sat = (int8_t)x;
    } else if (strcmp(key, "frame") == 0) {
      if (!v.is<int>()) return fail(error, "frame harus integer");
      const int x = v.as<int>();
      if (x < 0 || x > 2) return fail(error, "frame harus 0-2");
      next.frame = (uint8_t)x;
    } else if (strcmp(key, "quality") == 0) {
      if (!v.is<int>()) return fail(error, "quality harus integer");
      const int x = v.as<int>();
      if (x < 10 || x > 63) return fail(error, "quality harus 10-63");
      next.quality = (uint8_t)x;
    } else if (strcmp(key, "flash") == 0) {
      if (!v.is<bool>()) return fail(error, "flash harus boolean");
      next.flash = v.as<bool>();
    } else if (strcmp(key, "osd_stor") == 0) {
      if (!v.is<bool>()) return fail(error, "osd_stor harus boolean");
      next.osd_stor = v.as<bool>();
    } else if (strcmp(key, "osd_fps") == 0) {
      if (!v.is<bool>()) return fail(error, "osd_fps harus boolean");
      next.osd_fps = v.as<bool>();
    } else if (strcmp(key, "list_rows") == 0) {
      if (!v.is<int>()) return fail(error, "list_rows harus integer");
      const int x = v.as<int>();
      if (x < 1 || x > 19) return fail(error, "list_rows harus 1-19");
      next.list_rows = (uint8_t)x;
    } else if (strcmp(key, "list_to") == 0) {
      if (!v.is<int>()) return fail(error, "list_to harus integer");
      const int x = v.as<int>();
      if (x < 2 || x > 60) return fail(error, "list_to harus 2-60");
      next.list_to = (uint16_t)x;
    } else if (strcmp(key, "hint") == 0) {
      if (!v.is<bool>()) return fail(error, "hint harus boolean");
      next.hint = v.as<bool>();
    } else if (strcmp(key, "max_photos") == 0) {
      if (!v.is<int>()) return fail(error, "max_photos harus integer");
      const int x = v.as<int>();
      if (x < 0 || x > 9999) return fail(error, "max_photos harus 0-9999");
      next.max_photos = (uint16_t)x;
    } else if (strcmp(key, "auto_del") == 0) {
      if (!v.is<bool>()) return fail(error, "auto_del harus boolean");
      next.auto_del = v.as<bool>();
    } else if (strcmp(key, "ap_off_min") == 0) {
      if (!v.is<int>()) return fail(error, "ap_off_min harus integer");
      const int x = v.as<int>();
      if (x < 0 || x > 240) return fail(error, "ap_off_min harus 0-240");
      next.ap_off_min = (uint16_t)x;
    }
    // Key tak dikenal diabaikan.
  }

  const bool ssidChanged = strcmp(next.ap_ssid, current.ap_ssid) != 0;
  const bool passChanged = strcmp(next.ap_pass, current.ap_pass) != 0;
  if (!settings_apply(next, error)) {
    ap_changed = false;
    return false;
  }
  ap_changed = ssidChanged || passChanged;
  return true;
}

String settings_to_json() {
  JsonDocument doc;
  const Settings& s = current;
  doc["ap_ssid"] = s.ap_ssid;
  doc["ap_pass"] = s.ap_pass;
  doc["film"] = s.film;
  doc["cus_bri"] = s.cus_bri;
  doc["cus_con"] = s.cus_con;
  doc["cus_sat"] = s.cus_sat;
  doc["frame"] = s.frame;
  doc["quality"] = s.quality;
  doc["flash"] = s.flash;
  doc["osd_stor"] = s.osd_stor;
  doc["osd_fps"] = s.osd_fps;
  doc["list_rows"] = s.list_rows;
  doc["list_to"] = s.list_to;
  doc["hint"] = s.hint;
  doc["max_photos"] = s.max_photos;
  doc["auto_del"] = s.auto_del;
  doc["ap_off_min"] = s.ap_off_min;

  String out;
  serializeJson(doc, out);
  return out;
}
