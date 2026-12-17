#include "web_portal.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_wifi.h>

#include "camera.h"
#include "flash.h"
#include "osd.h"
#include "settings.h"
#include "storage.h"
#include "ui.h"
#include "version.h"
#include "web_ui.h"
#include "weblog.h"

namespace {

WebServer server(80);
DeviceMode mode = MODE_CAM;
volatile bool pendingEnter = false;
volatile bool pendingExit = false;
bool serverStarted = false;
bool apDisabled = false;
uint32_t apIdleSince = 0;

bool validPhotoNameArg(const String& name) {
  if (name.length() == 0 || name.indexOf('/') >= 0 || name.indexOf('\\') >= 0)
    return false;
  const char* base = name.c_str();
  const char* slash = strrchr(base, '/');
  base = slash ? slash + 1 : base;
  if (strcmp(base, name.c_str()) != 0)
    return false;
  return storage_is_photo_name(name.c_str(), nullptr);
}

void handleRoot() {
  weblog_printf("WEB: GET / (client %s)\n", server.client().remoteIP().toString().c_str());
  server.send_P(200, "text/html", web_ui_html());
}

void sendJsonError(int code, const char* msg) {
  JsonDocument doc;
  doc["error"] = msg ? msg : "error";
  String out;
  serializeJson(doc, out);
  server.send(code, "application/json", out);
}

void handleSettingsGet() {
  server.send(200, "application/json", settings_to_json());
}

void handleSettingsPost() {
  if (!server.hasArg("plain")) {
    sendJsonError(400, "body JSON kosong");
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc.is<JsonObjectConst>()) {
    sendJsonError(400, "JSON object tidak valid");
    return;
  }
  bool apChanged = false;
  String error;
  JsonObjectConst obj = doc.as<JsonObjectConst>();
  if (!settings_apply_json(obj, apChanged, error)) {
    sendJsonError(400, error.c_str());
    return;
  }
  set_film_effect((FilmEffect)settings_get().film);
  flash_apply(settings_get().flash);

  String out = "{\"ok\":true,\"reboot\":";
  out += apChanged ? "true" : "false";
  out += ",\"settings\":";
  out += settings_to_json();
  out += "}";
  server.send(200, "application/json", out);
  weblog_printf("WEB: settings updated (client %s), reboot=%d\n",
                server.client().remoteIP().toString().c_str(), apChanged ? 1 : 0);
  if (apChanged) {
    server.client().flush();
    delay(150);
    ESP.restart();
  }
}

void handleReboot() {
  server.send(200, "application/json", "{\"ok\":true}");
  weblog_println("WEB: reboot requested");
  server.client().flush();
  delay(150);
  ESP.restart();
}

void handleStatus() {
  const Settings& s = settings_get();
  JsonDocument doc;
  doc["version"] = KAM32_VERSION;
  doc["uptime_ms"] = millis();
  doc["heap_free"] = ESP.getFreeHeap();
  doc["psram_free"] = ESP.getFreePsram();
  doc["flash_size"] = ESP.getFlashChipSize();
  doc["ip"] = WiFi.softAPIP().toString();
  doc["ap_ssid"] = s.ap_ssid;
  doc["ap_clients"] = WiFi.softAPgetStationNum();
  doc["ap_off"] = apDisabled;
  StorageStats stats;
  storage_stats(stats);
  JsonObject st = doc["storage"].to<JsonObject>();
  st["label"] = storage_label();
  st["total"] = stats.total_bytes;
  st["used"] = stats.used_bytes;
  st["free"] = stats.free_bytes;
  st["photo_count"] = stats.photo_count;
  st["photo_bytes"] = stats.photo_bytes;
  JsonObject ac = doc["active"].to<JsonObject>();
  ac["film"] = s.film;
  ac["film_name"] = film_effect_name((FilmEffect)s.film);
  ac["frame"] = s.frame;
  ac["quality"] = s.quality;
  ac["flash"] = s.flash;
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void handleLogs() {
  server.send(200, "text/plain", weblog_snapshot());
}

void handleFilesGet() {
  JsonDocument doc;
  StorageStats stats;
  storage_stats(stats);
  JsonObject st = doc["storage"].to<JsonObject>();
  st["label"] = storage_label();
  st["total"] = stats.total_bytes;
  st["used"] = stats.used_bytes;
  st["free"] = stats.free_bytes;
  st["photo_count"] = stats.photo_count;
  st["photo_bytes"] = stats.photo_bytes;

  JsonArray files = doc["files"].to<JsonArray>();
  File root = LittleFS.open("/");
  if (root) {
    File entry = root.openNextFile();
    while (entry) {
      if (!entry.isDirectory()) {
        char nameBuf[32];
        const char* nm = entry.name();
        snprintf(nameBuf, sizeof(nameBuf), "%s", nm ? nm : "");
        const char* base = strrchr(nameBuf, '/');
        base = base ? base + 1 : nameBuf;
        uint32_t num = 0;
        if (storage_is_photo_name(base, &num)) {
          JsonObject f = files.add<JsonObject>();
          f["name"] = base;
          f["number"] = num;
          f["size"] = (uint32_t)entry.size();
        }
      }
      entry.close();
      entry = root.openNextFile();
    }
    root.close();
  }

  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void handleStorageDeleteAll() {
  weblog_printf("WEB: POST /api/storage/delete-all (client %s)\n",
                server.client().remoteIP().toString().c_str());
  const uint32_t count = storage_delete_all();
  weblog_printf("WEB: /api/storage/delete-all -> deleted %lu foto\n",
                (unsigned long)count);
  JsonDocument doc;
  doc["ok"] = true;
  doc["deleted"] = count;
  String out;
  serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void handleFilesDelete() {
  if (!server.hasArg("plain")) {
    sendJsonError(400, "body JSON kosong");
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["names"].is<JsonArrayConst>()) {
    sendJsonError(400, "names harus array");
    return;
  }
  JsonArrayConst names = doc["names"].as<JsonArrayConst>();
  for (JsonVariantConst v : names) {
    if (!v.is<const char*>()) {
      sendJsonError(400, "nama file invalid");
      return;
    }
    const String name = v.as<const char*>();
    if (!validPhotoNameArg(name)) {
      sendJsonError(400, "nama file invalid");
      return;
    }
  }
  uint32_t deleted = 0;
  for (JsonVariantConst v : names) {
    if (storage_delete(v.as<const char*>()))
      deleted++;
  }
  weblog_printf("WEB: /api/files/delete -> deleted %lu\n", (unsigned long)deleted);
  String out = "{\"ok\":true,\"deleted\":" + String((unsigned long)deleted) + "}";
  server.send(200, "application/json", out);
}

void handleFilesRename() {
  if (!server.hasArg("plain")) {
    sendJsonError(400, "body JSON kosong");
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["from"].is<const char*>() || !doc["to"].is<const char*>()) {
    sendJsonError(400, "from/to wajib string");
    return;
  }
  const String from = doc["from"].as<const char*>();
  const String to = doc["to"].as<const char*>();
  if (!validPhotoNameArg(from) || !validPhotoNameArg(to)) {
    sendJsonError(400, "nama file invalid");
    return;
  }
  if (from == to) {
    server.send(200, "application/json", "{\"ok\":true}");
    return;
  }
  if (!storage_exists(from.c_str())) {
    sendJsonError(404, "sumber tidak ada");
    return;
  }
  if (storage_exists(to.c_str())) {
    sendJsonError(409, "target sudah ada");
    return;
  }
  if (!storage_rename(from.c_str(), to.c_str())) {
    sendJsonError(500, "rename gagal");
    return;
  }
  weblog_printf("WEB: rename %s -> %s\n", from.c_str(), to.c_str());
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleStorageFormat() {
  if (!server.hasArg("plain")) {
    sendJsonError(400, "confirm wajib true");
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err || !doc["confirm"].is<bool>() || !doc["confirm"].as<bool>()) {
    sendJsonError(400, "confirm wajib true");
    return;
  }
  if (!storage_format()) {
    sendJsonError(500, "format LittleFS gagal");
    return;
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleView() {
  if (!server.hasArg("name")) {
    weblog_printf("WEB: GET /view (client %s) -> missing name\n", server.client().remoteIP().toString().c_str());
    server.send(400, "text/plain", "missing name");
    return;
  }
  const String name = server.arg("name");
  if (!validPhotoNameArg(name)) {
    weblog_printf("WEB: GET /view (client %s) -> invalid name '%s'\n", server.client().remoteIP().toString().c_str(), name.c_str());
    server.send(400, "text/plain", "invalid name");
    return;
  }
  weblog_printf("WEB: GET /view %s (client %s)\n", name.c_str(), server.client().remoteIP().toString().c_str());
  const String path = "/" + name;
  File f = LittleFS.open(path, "r");
  if (!f) {
    weblog_printf("WEB: /view %s -> not found\n", name.c_str());
    server.send(404, "text/plain", "not found");
    return;
  }
  weblog_printf("WEB: /view %s -> sending %u byte\n", name.c_str(), (unsigned)f.size());
  server.streamFile(f, "image/jpeg");
  f.close();
}

void handleDownload() {
  if (!server.hasArg("name")) {
    weblog_printf("WEB: GET /download (client %s) -> missing name\n", server.client().remoteIP().toString().c_str());
    server.send(400, "text/plain", "missing name");
    return;
  }
  const String name = server.arg("name");
  if (!validPhotoNameArg(name)) {
    weblog_printf("WEB: GET /download (client %s) -> invalid name '%s'\n", server.client().remoteIP().toString().c_str(), name.c_str());
    server.send(400, "text/plain", "invalid name");
    return;
  }
  weblog_printf("WEB: GET /download %s (client %s)\n", name.c_str(), server.client().remoteIP().toString().c_str());

  const String path = "/" + name;
  File f = LittleFS.open(path, "r");
  if (!f) {
    weblog_printf("WEB: /download %s -> not found\n", name.c_str());
    server.send(404, "text/plain", "not found");
    return;
  }
  weblog_printf("WEB: /download %s -> sending %u byte\n", name.c_str(), (unsigned)f.size());
  server.sendHeader("Content-Disposition", "attachment; filename=\"" + name + "\"");
  server.streamFile(f, "image/jpeg");
  f.close();
}

void handleDelete() {
  if (!server.hasArg("name")) {
    weblog_printf("WEB: POST /delete (client %s) -> missing name\n", server.client().remoteIP().toString().c_str());
    server.send(400, "text/plain", "missing name");
    return;
  }
  const String name = server.arg("name");
  if (!validPhotoNameArg(name)) {
    weblog_printf("WEB: POST /delete (client %s) -> invalid name '%s'\n", server.client().remoteIP().toString().c_str(), name.c_str());
    server.send(400, "text/plain", "invalid name");
    return;
  }
  const bool ok = storage_delete(name.c_str());
  weblog_printf("WEB: POST /delete %s (client %s) -> %s\n", name.c_str(), server.client().remoteIP().toString().c_str(), ok ? "deleted" : "failed");
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "ok");
}

void handleDeleteAll() {
  weblog_printf("WEB: POST /delete-all (client %s)\n", server.client().remoteIP().toString().c_str());
  const uint32_t count = storage_delete_all();
  weblog_printf("WEB: /delete-all -> deleted %lu foto\n", (unsigned long)count);
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "ok");
}

void onWiFiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  (void)info;
  if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED) {
    pendingEnter = true;
  } else if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) {
    pendingExit = true;
  }
}

void enterWebMode() {
  if (mode == MODE_WEB)
    return;
  if (WiFi.softAPgetStationNum() == 0)
    return;

  weblog_println("WiFi client connected: masuk MODE_WEB");
  WiFi.setTxPower(WIFI_POWER_19_5dBm);
  deinit_camera();
  ui_show_web_pause(settings_get().ap_ssid, settings_get().ap_pass, WiFi.softAPIP().toString().c_str());
  if (!serverStarted) {
    server.begin();
    serverStarted = true;
  }
  mode = MODE_WEB;
}

bool tryReinitCamera() {
  for (int i = 0; i < 5; i++) {
    if (reinit_camera())
      return true;
    weblog_println("Camera reinit gagal, retry...");
    delay(300);
  }
  return false;
}

void showCameraError() {
  // Pesan error sederhana di TFT.
  ui_show_web_pause(settings_get().ap_ssid, settings_get().ap_pass, WiFi.softAPIP().toString().c_str());
}

void exitWebMode() {
  if (mode != MODE_WEB)
    return;
  if (WiFi.softAPgetStationNum() != 0)
    return;

  weblog_println("WiFi client disconnected: kembali MODE_CAM");
  if (serverStarted) {
    server.stop();
    serverStarted = false;
  }
  WiFi.setTxPower(WIFI_POWER_5dBm);

  if (!tryReinitCamera()) {
    weblog_println("Camera reinit gagal, akan retry...");
    ui_show_camera_error("camera reinit failed");
    // Tetap di MODE_WEB (server sudah stop) agar poll bisa retry dengan aman.
    return;
  }

  // Bersihkan state UI/OSD agar layar kamera normal.
  osd_reset();
  ui_hide_list();
  mode = MODE_CAM;
}

}  // namespace

void web_portal_begin() {
  const Settings& s = settings_get();
  WiFi.mode(WIFI_AP);
  WiFi.softAP(s.ap_ssid, s.ap_pass);
  delay(100);
  WiFi.setTxPower(WIFI_POWER_5dBm);
  WiFi.onEvent(onWiFiEvent);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/view", HTTP_GET, handleView);
  server.on("/download", HTTP_GET, handleDownload);
  server.on("/delete", HTTP_POST, handleDelete);
  server.on("/delete-all", HTTP_POST, handleDeleteAll);
  server.on("/api/settings", HTTP_GET, handleSettingsGet);
  server.on("/api/settings", HTTP_POST, handleSettingsPost);
  server.on("/api/settings/import", HTTP_POST, handleSettingsPost);
  server.on("/api/system/reboot", HTTP_POST, handleReboot);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/logs", HTTP_GET, handleLogs);
  server.on("/api/files", HTTP_GET, handleFilesGet);
  server.on("/api/storage/delete-all", HTTP_POST, handleStorageDeleteAll);
  server.on("/api/storage/format", HTTP_POST, handleStorageFormat);
  server.on("/api/files/delete", HTTP_POST, handleFilesDelete);
  server.on("/api/files/rename", HTTP_POST, handleFilesRename);
  server.onNotFound([]() {
    weblog_printf("WEB: %s %s (client %s) -> 404\n",
                  (server.method() == HTTP_GET ? "GET" : "REQ"),
                  server.uri().c_str(),
                  server.client().remoteIP().toString().c_str());
    server.send(404, "text/plain", "not found");
  });

  apIdleSince = millis();
  weblog_printf("AP siap: %s IP=%s\n", s.ap_ssid, WiFi.softAPIP().toString().c_str());
}

void web_portal_poll() {
  pendingEnter = false;
  pendingExit = false;

  if (apDisabled) {
    // AP mati; kamera & serial tetap jalan, wake hanya dengan restart ESP32.
    return;
  }

  const uint8_t clients = WiFi.softAPgetStationNum();

  if (mode == MODE_CAM) {
    if (clients > 0) {
      apIdleSince = millis();
      enterWebMode();
    } else if (settings_get().ap_off_min > 0 &&
               millis() - apIdleSince >=
                   (uint32_t)settings_get().ap_off_min * 60000UL) {
      weblog_println("AP idle off");
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_OFF);
      apDisabled = true;
      ui_set_ap_off(true);
    }
    return;
  }

  // MODE_WEB
  if (clients == 0) {
    exitWebMode();
    if (mode == MODE_CAM)
      apIdleSince = millis();
    return;
  }

  // Klien ada: kalau server sempat mati (recovery gagal), hidupkan lagi.
  if (!serverStarted) {
    server.begin();
    serverStarted = true;
    ui_show_web_pause(settings_get().ap_ssid, settings_get().ap_pass, WiFi.softAPIP().toString().c_str());
  }
  server.handleClient();
}

DeviceMode web_portal_mode() { return mode; }
bool web_portal_is_busy() { return mode == MODE_WEB; }
const char* web_portal_ssid() { return settings_get().ap_ssid; }
const char* web_portal_pass() { return settings_get().ap_pass; }
