#include "web_portal.h"

#include <LittleFS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_wifi.h>

#include "camera.h"
#include "osd.h"
#include "storage.h"
#include "ui.h"
#include "weblog.h"

namespace {

const char* kSsid = "Kam32-2.4Ghz";
const char* kPass = "Kam32-josjis";
const char* kPauseMsg = "this device is paused for a while. Someone is opening the web";

WebServer server(80);
DeviceMode mode = MODE_CAM;
volatile bool pendingEnter = false;
volatile bool pendingExit = false;
bool serverStarted = false;

String htmlEscape(const String& in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    const char c = in[i];
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c; break;
    }
  }
  return out;
}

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
  String html;
  html.reserve(2048);
  html += "<!doctype html><html><head><meta charset='utf-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<title>Kam32 Files</title>";
  html += "<style>body{font-family:sans-serif;max-width:980px;margin:24px auto;padding:0 12px;}";
  html += "table{width:100%;border-collapse:collapse}td,th{padding:8px;border-bottom:1px solid #ddd;text-align:left;vertical-align:middle}";
  html += "img.thumb{width:120px;height:90px;object-fit:cover;border:1px solid #ccc;background:#eee}";
  html += "button{padding:6px 10px}.actions{display:flex;gap:8px;align-items:center;flex-wrap:wrap}</style></head><body>";
  html += "<h2>Kam32 File Manager</h2>";
  html += "<p>Storage: LittleFS</p>";

  File root = LittleFS.open("/");
  if (!root) {
    html += "<p>Gagal buka LittleFS.</p></body></html>";
    server.send(500, "text/html", html);
    return;
  }

  html += "<table><tr><th>Preview</th><th>File</th><th>Size</th><th>Aksi</th></tr>";
  uint32_t count = 0;
  File entry = root.openNextFile();
  while (entry) {
    if (!entry.isDirectory()) {
      char nameBuf[32];
      const char* nm = entry.name();
      snprintf(nameBuf, sizeof(nameBuf), "%s", nm ? nm : "");
      const char* base = strrchr(nameBuf, '/');
      base = base ? base + 1 : nameBuf;
      const uint32_t sz = (unsigned)entry.size();
      uint32_t num = 0;
      if (storage_is_photo_name(base, &num)) {
        const String safe = htmlEscape(String(base));
        html += "<tr><td><a href='/view?name=" + safe + "' target='_blank'><img class='thumb' loading='lazy' src='/view?name=" + safe + "' alt='" + safe + "'></a></td><td>";
        html += safe;
        html += "</td><td>";
        html += String((unsigned)sz);
        html += " B</td><td><div class='actions'>";
        html += "<a href='/view?name=" + safe + "' target='_blank'>Open</a>";
        html += "<a href='/download?name=" + safe + "'>Download</a>";
        html += "<form method='POST' action='/delete' style='display:inline' onsubmit=\"return confirm('Hapus " + safe + "?')\">";
        html += "<input type='hidden' name='name' value='" + safe + "'>";
        html += "<button type='submit'>Delete</button></form></div>";
        html += "</td></tr>";
        count++;
      }
    }
    entry.close();
    entry = root.openNextFile();
  }
  root.close();

  if (count == 0) {
    html += "<tr><td colspan='4'>(kosong)</td></tr>";
  }
  html += "</table>";
  html += "<p>Total: " + String(count) + " foto</p>";
  html += "<form method='POST' action='/delete-all' onsubmit=\"return confirm('Hapus semua foto?')\">";
  html += "<button type='submit'>Delete All</button></form>";
  html += "</body></html>";
  server.send(200, "text/html", html);
  weblog_printf("WEB: / -> listed %lu foto\n", (unsigned long)count);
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
  ui_show_web_pause(kSsid, kPass, WiFi.softAPIP().toString().c_str());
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
  ui_show_web_pause(kSsid, kPass, WiFi.softAPIP().toString().c_str());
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
  WiFi.mode(WIFI_AP);
  WiFi.softAP(kSsid, kPass);
  delay(100);
  WiFi.setTxPower(WIFI_POWER_5dBm);
  WiFi.onEvent(onWiFiEvent);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/view", HTTP_GET, handleView);
  server.on("/download", HTTP_GET, handleDownload);
  server.on("/delete", HTTP_POST, handleDelete);
  server.on("/delete-all", HTTP_POST, handleDeleteAll);
  server.onNotFound([]() {
    weblog_printf("WEB: %s %s (client %s) -> 404\n",
                  (server.method() == HTTP_GET ? "GET" : "REQ"),
                  server.uri().c_str(),
                  server.client().remoteIP().toString().c_str());
    server.send(404, "text/plain", "not found");
  });

  weblog_printf("AP siap: %s IP=%s\n", kSsid, WiFi.softAPIP().toString().c_str());
}

void web_portal_poll() {
  const uint8_t clients = WiFi.softAPgetStationNum();
  pendingEnter = false;
  pendingExit = false;

  if (mode == MODE_CAM) {
    if (clients > 0) {
      enterWebMode();
    }
    return;
  }

  // MODE_WEB
  if (clients == 0) {
    exitWebMode();
    return;
  }

  // Klien ada: kalau server sempat mati (recovery gagal), hidupkan lagi.
  if (!serverStarted) {
    server.begin();
    serverStarted = true;
    ui_show_web_pause(kSsid, kPass, WiFi.softAPIP().toString().c_str());
  }
  server.handleClient();
}

DeviceMode web_portal_mode() { return mode; }
bool web_portal_is_busy() { return mode == MODE_WEB; }
const char* web_portal_ssid() { return kSsid; }
const char* web_portal_pass() { return kPass; }
