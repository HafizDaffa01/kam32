# Wi-Fi File Manager (LittleFS) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an exclusive Wi-Fi AP + LittleFS web file manager mode to the ESP32-CAM firmware so photos can be listed/downloaded/deleted from a browser without running camera+web at the same time.

**Architecture:** A two-mode state machine (`MODE_CAM` / `MODE_WEB`) in `loop()` switches on Wi-Fi AP station connect/disconnect events. Camera is deinited before the web server starts and reinited after all clients leave; AP tx power is low when idle and high when a client is connected. Storage becomes LittleFS-only.

**Tech Stack:** Arduino-ESP32 (PlatformIO `esp32cam`), `WiFi.h` softAP, `WebServer.h`, `LittleFS`, EloquentEsp32cam / `esp_camera_deinit()`, existing Arduino_GFX/TJpg_Decoder UI.

**Spec:** `docs/superpowers/specs/2026-12-17-wifi-file-manager-design.md`

## Global Constraints

- SSID: `Kam32-2.4Ghz`
- Password: `Kam32-josjis`
- AP IP shown on boot: `192.168.4.1` (from `WiFi.softAPIP()`)
- Tx power low: `WIFI_POWER_5dBm`; tx power high: `WIFI_POWER_19_5dBm`
- Pause message (exact): `this device is paused for a while. Someone is opening the web`
- Camera and web server never run at the same time.
- No SD usage; SD code paths remain as commented reference (`// SD (tidak dipakai, disimpan untuk referensi)`).
- Keep existing serial protocol/commands (`s/l/p/c/f/t/h`, `SYN`, `BAUD`) working; no GUI/Nano protocol changes.
- Photos are LittleFS files matching `/IMG_#####.JPG`.

## Review Focus

- Mode transition safety: client connect/disconnect during boot or during a transition must not deinit/init camera twice or leave server running when no clients remain (guard on `WiFi.softAPgetStationNum() == 0`).
- Camera reinit: after `esp_camera_deinit()`, reinit reapplies the saved film preset; a failed reinit shows a TFT error and retries after a short delay instead of looping silently.
- File name validation: web delete/download accepts only `IMG_#####.JPG` basenames (no path traversal, no arbitrary LittleFS paths).
- Serial behavior in web mode: `s` does not touch camera; `p/l/c` still operate on storage; `t` records preset for next reinit.
- Partition/app size: firmware with WiFi+WebServer must fit the selected partition; LittleFS partition must exist.

---

## File Structure

- Modify: `platformio.ini` — set `board_build.partitions = huge_app.csv` and `board_build.filesystem = littlefs` so app has 3MB and LittleFS has ~896KB.
- Modify: `src/storage.h` — LittleFS-only API, add delete/open helpers for web.
- Modify: `src/storage.cpp` — remove SD mount/use, keep SD snippets as commented reference, implement delete helpers.
- Modify: `src/camera.h` / `src/camera.cpp` — add `deinit_camera()` and `reinit_camera()`; preserve current effect across reinit.
- Modify: `src/ui.h` / `src/ui.cpp` — add boot info screen and web pause screen.
- Create: `src/web_portal.h` / `src/web_portal.cpp` — AP config/constants, mode state, Wi-Fi event flags, web server routes, enter/exit mode functions.
- Modify: `src/main.cpp` — boot sequence, mode state machine, serial handling rules per mode.

### Task 1: Partition and filesystem config

**Files:**
- Modify: `platformio.ini`

- [ ] **Step 1: Update PlatformIO config**

Set:
```ini
board_build.partitions = huge_app.csv
board_build.filesystem = littlefs
```
Keep existing libs, upload/monitor speed unchanged.

- [ ] **Step 2: Build to verify config is accepted**

Run: `pio run`
Expected: build completes (or progresses past config parsing); no "partition" config error.

- [ ] **Step 3: Commit**

```bash
git add platformio.ini
git commit -m "build: configure huge_app partition for LittleFS"
```

### Task 2: LittleFS-only storage + web helpers

**Files:**
- Modify: `src/storage.h`
- Modify: `src/storage.cpp`

**Interfaces:**
- Produces: `bool init_storage()` (LittleFS only), `bool storage_delete(const char* name)`, `uint32_t storage_delete_all()`, `bool storage_exists(const char* name)`, existing `save_jpeg/list/dump/clear/entries/free_kb/label/last_saved/last_cleared` still work.
- Produces: `bool storage_is_photo_name(const char* name, uint32_t* number = nullptr)` for strict filename validation (reuses existing pattern).

- [ ] **Step 1: Update storage header**

Add declarations:
```cpp
bool storage_delete(const char* name);
uint32_t storage_delete_all();
bool storage_exists(const char* name);
bool storage_is_photo_name(const char* name, uint32_t* number = nullptr);
```
Keep existing declarations.

- [ ] **Step 2: Make storage LittleFS-only in `storage.cpp`**

- Remove SD include/use and `mount_sd()` call path; keep the old SD mount block commented with `// SD (tidak dipakai, disimpan untuk referensi)`.
- `init_storage()` mounts LittleFS only (`LittleFS.begin(true)`), sets `activeFs=&LittleFS`, `activeName="LittleFS"`, `usingLittleFS=true`.
- `storage_label()` returns `"FS"` when active.
- Expose existing `is_photo_name` as `storage_is_photo_name`.

- [ ] **Step 3: Implement delete helpers**

```cpp
bool storage_delete(const char* name);
uint32_t storage_delete_all();
bool storage_exists(const char* name);
```
- `storage_delete` validates with `storage_is_photo_name`, builds `/<name>`, removes, refreshes free KB.
- `storage_delete_all()` reuses clear logic (returns count). Keep `storage_clear(Print&)` as a wrapper that prints.
- `storage_exists` validates name and checks `activeFs->exists(path)`.

- [ ] **Step 4: Build**

Run: `pio run`
Expected: PASS (compiles).

- [ ] **Step 5: Commit**

```bash
git add src/storage.h src/storage.cpp
git commit -m "refactor: make storage LittleFS-only and add web helpers"
```

### Task 3: Camera deinit/reinit

**Files:**
- Modify: `src/camera.h`
- Modify: `src/camera.cpp`

**Interfaces:**
- Produces: `void deinit_camera()`, `bool reinit_camera()` (reinit + reapply current film effect), existing `init_camera()` keeps boot behavior.

- [ ] **Step 1: Add declarations in `camera.h`**

```cpp
void deinit_camera();
bool reinit_camera();
```

- [ ] **Step 2: Implement in `camera.cpp`**

- `deinit_camera()`: call `esp_camera_deinit()`; guard/log minimally.
- Factor camera config+begin into a helper used by `init_camera()` and `reinit_camera()`.
- `init_camera()`: configure + begin + set decoder callback + apply `FILM_DEFAULT` (existing boot behavior).
- `reinit_camera()`: configure + begin + set decoder callback + `apply_effect(film_effect_current())` (do not reset to default). Return `false` on begin failure.

- [ ] **Step 3: Build**

Run: `pio run`
Expected: PASS.

- [ ] **Step 4: Commit**

```bash
git add src/camera.h src/camera.cpp
git commit -m "feat: add camera deinit and reinit with preset restore"
```

### Task 4: Boot info and web pause UI

**Files:**
- Modify: `src/ui.h`
- Modify: `src/ui.cpp`

**Interfaces:**
- Produces: `void ui_show_boot_info(const char* ssid, const char* pass, const char* ip)`, `void ui_show_web_pause()`.

- [ ] **Step 1: Add declarations in `ui.h`**

```cpp
void ui_show_boot_info(const char* ssid, const char* pass, const char* ip);
void ui_show_web_pause();
```

- [ ] **Step 2: Implement screens in `ui.cpp`**

- `ui_show_boot_info`: clear screen, draw SSID/password/IP labels and values using existing font helpers/colors; keep it readable on 320x240.
- `ui_show_web_pause`: clear screen and draw the exact pause message: `this device is paused for a while. Someone is opening the web` (wrap to fit).

- [ ] **Step 3: Build**

Run: `pio run`
Expected: PASS.

- [ ] **Step 4: Commit**

```bash
git add src/ui.h src/ui.cpp
git commit -m "feat: add boot info and web pause TFT screens"
```

### Task 5: Web portal module

**Files:**
- Create: `src/web_portal.h`
- Create: `src/web_portal.cpp`
- Modify: `src/config.h` (only if shared constants are needed; prefer portal-local constants)

**Interfaces:**
- Produces:
```cpp
enum DeviceMode { MODE_CAM, MODE_WEB };
void web_portal_begin();      // configure AP + events + server routes, start AP low power
void web_portal_poll();       // handle pending transitions + server.handleClient()
DeviceMode web_portal_mode();
bool web_portal_is_busy();    // true in MODE_WEB (for serial 's')
const char* web_portal_ssid();
const char* web_portal_pass();
```
- Consumes: `deinit_camera()/reinit_camera()/film_effect_current()/apply...` via camera API, `ui_show_web_pause()`, storage helpers.

- [ ] **Step 1: Create `web_portal.h`**

Declare enum/functions above. Include Arduino headers as needed.

- [ ] **Step 2: Implement `web_portal.cpp`**

- Constants: `kSsid="Kam32-2.4Ghz"`, `kPass="Kam32-josjis"`.
- State: `volatile bool pendingEnter/pendingExit` (or simple bools set from event), `DeviceMode mode`, `WebServer server(80)`.
- `onWiFiEvent`: on `ARDUINO_EVENT_WIFI_AP_STACONNECTED` set `pendingEnter=true`; on `ARDUINO_EVENT_WIFI_AP_STADISCONNECTED` set `pendingExit=true`. No heavy work.
- `web_portal_begin()`: `WiFi.mode(WIFI_AP); WiFi.softAP(kSsid,kPass); WiFi.setTxPower(WIFI_POWER_5dBm); WiFi.onEvent(onWiFiEvent);` register routes.
- Routes:
  - `/` builds simple HTML page listing photos from `storage_entries()`/LittleFS iteration; escape names; show size; download link `/download?name=...`; delete form/button; delete-all form with `confirm()`.
  - `/download`: validate `name` with `storage_is_photo_name`; stream file with content-type `image/jpeg`.
  - `/delete` (POST): validate, `storage_delete`, redirect `/`.
  - `/delete-all` (POST): `storage_delete_all()`, redirect `/`.
- `enterWebMode()` (internal): guard if already in web or no clients; `WiFi.setTxPower(WIFI_POWER_19_5dBm); deinit_camera(); ui_show_web_pause(); server.begin(); mode=MODE_WEB;`
- `exitWebMode()` (internal): guard if not web or clients still present; `server.stop(); WiFi.setTxPower(WIFI_POWER_5dBm);` reinit camera with retry (small delay, show error on TFT on failure, retry a few times); restore normal screen state (`ui_hide_list()`/hint dirty as needed) then `mode=MODE_CAM;`
- `web_portal_poll()`: if pendingEnter and clients>=1 -> enter; if pendingExit and clients==0 -> exit; clear flags appropriately; if `mode==MODE_WEB` call `server.handleClient()`.

- [ ] **Step 3: Build**

Run: `pio run`
Expected: PASS.

- [ ] **Step 4: Commit**

```bash
git add src/web_portal.h src/web_portal.cpp
git commit -m "feat: add Wi-Fi AP web file manager portal"
```

### Task 6: Integrate state machine into main

**Files:**
- Modify: `src/main.cpp`

**Interfaces:**
- Consumes: `web_portal_begin/poll/mode/is_busy/ssid/pass`.
- Preserves: existing serial command behavior.

- [ ] **Step 1: Update boot sequence in `setup()`**

Order:
- pinMode flash.
- `Serial.begin(115200)`.
- `init_display(); boot_splash();`
- `init_storage();`
- `web_portal_begin();`
- `ui_show_boot_info(web_portal_ssid(), web_portal_pass(), WiFi.softAPIP().toString().c_str()); delay(5000);`
- `init_camera(); osd_init();`
- print help.

- [ ] **Step 2: Update `loop()` for mode handling**

- Keep baud watchdog.
- Call `web_portal_poll()` first (so mode transitions happen promptly).
- `poll_serial()` always runs (so p/l/c/f/t/h/s can be handled by rules).
- If `web_portal_mode()==MODE_WEB`: do not take picture / draw OSD camera frame; just return after poll/serial.
- Else run existing camera frame path.

- [ ] **Step 3: Update serial command rules**

- `s` save: if `web_portal_is_busy()` print `Busy: web mode active` (or similar) and do not set pendingSave.
- `t` theme: in web mode, call `film_effect_cycle()` is unsafe because camera sensor is deinit; instead store/cycle the selected effect value without touching sensor, or guard by mode. Simplest: add `film_effect_cycle_pending()`/set currentEffect only when deinited, or make `set_film_effect()` no-op on sensor when sensor is null but still update `currentEffect`. (Pick one and make it consistent.)
- `f` flash: keep working.
- `p/l/c/h`: keep working.

- [ ] **Step 4: Build**

Run: `pio run`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add src/main.cpp src/camera.cpp src/camera.h
git commit -m "feat: integrate Wi-Fi web mode state machine"
```

### Task 7: Verification

**Files:**
- No code changes expected (unless build fixes needed).

- [ ] **Step 1: Clean build**

Run: `pio run -t clean && pio run`
Expected: PASS, firmware links.

- [ ] **Step 2: Confirm partition/filesystem settings present**

Run: `grep -n "board_build.partitions\|board_build.filesystem" platformio.ini`
Expected: shows `huge_app.csv` and `littlefs`.

- [ ] **Step 3: Manual device checklist (report to user)**

Verify on hardware:
- Boot shows SSID `Kam32-2.4Ghz`, password `Kam32-josjis`, IP; then camera view starts.
- Phone sees AP; with no client camera runs normally.
- Connect phone: TFT shows pause message; camera stops; browser at `http://192.168.4.1/` lists photos.
- Download and delete work; delete-all confirms.
- Disconnect phone: returns to camera view with previous film preset.
- Serial `l/p/c/h/f/t` behave safely; `s` reports busy in web mode.

- [ ] **Step 4: Commit any final fixups**

```bash
git add -A
git commit -m "fix: address wifi file manager verification issues"
```
(Only if there were fixups.)
