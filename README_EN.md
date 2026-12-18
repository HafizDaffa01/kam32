# Kam32

**English** | [Bahasa Indonesia](README.md)

> **Tutorial:** <a href="TUTORIAL.md">Full tutorial (English) — flashing, wiring, and usage</a> · <a href="TUTORIAL_ID.md">Tutorial (Bahasa Indonesia)</a>

Kam32 is a small ESP32-CAM (AI-Thinker) camera project with a built-in web interface and serial control via PlatformIO. The firmware captures JPEG photos, stores them on LittleFS, shows a live view and OSD on a TFT, exposes a simple serial command protocol, and serves a Wi-Fi AP web panel for managing photos and device settings.

The current firmware version is **v1.6**.

## Features

- **ESP32-CAM firmware** — JPEG capture, LittleFS storage, TFT live view with OSD, list view, and status indicators.
- **Wi-Fi AP web panel** — tabbed interface for files, camera settings, system controls, and status/logs.
- **Serial control** — single-character commands plus a fast-baud handshake for photo transfer.
- **Persistence** — settings are stored in NVS (`Preferences`, namespace `kam32`) and survive reboots.
- **Hardware button panel option** — Arduino Nano firmware in `nano_control/`.
- **Prebuilt release** — v1.6 ESP32-CAM and Nano binaries in `release/`.

## Project structure

```text
.
├── src/                  # ESP32-CAM firmware (Arduino/PlatformIO)
│   ├── main.cpp          # Serial command loop, baud handshake, control flow
│   ├── camera.cpp/.h     # Camera capture, resolution/quality + film effects
│   ├── storage.cpp/.h    # LittleFS storage, stats, rename, retention policies
│   ├── display.cpp/.h    # TFT init/drawing
│   ├── ui.cpp/.h         # On-device UI/status/list screen + AP OFF indicator
│   ├── osd.cpp/.h        # On-screen display overlay
│   ├── settings.cpp/.h   # NVS-backed settings store (namespace "kam32")
│   ├── web_portal.cpp/.h # Wi-Fi AP state machine + REST/API routes
│   ├── web_ui.cpp/.h     # Web panel HTML/CSS/JS (PROGMEM)
│   ├── weblog.cpp/.h     # RAM log ring buffer (mirrored to Serial)
│   ├── flash.cpp/.h      # Flash LED control + persistence
│   └── version.h         # Firmware version constant
├── include/              # PlatformIO include directory
├── docs/                 # Design notes and implementation plans
├── nano_control/         # Arduino Nano 4-button panel firmware
├── release/              # Prebuilt v1.6 release files
├── platformio.ini        # PlatformIO environment (esp32cam)
├── TUTORIAL.md           # Full tutorial (English)
├── TUTORIAL_ID.md        # Full tutorial (Bahasa Indonesia)
├── README.md             # README (Bahasa Indonesia)
├── README_EN.md          # README (English)
└── LICENSE               # MIT License
```

## How it works

### Firmware (ESP32-CAM)

- Boots at **115200 baud** (serial monitor and control always start here).
- Initializes the TFT, camera, and LittleFS storage.
- Starts the Wi-Fi AP `Kam32-2.4Ghz` (default password `Kam32-josjis`, IP `192.168.4.1`) for the web interface. AP transmit power is low while idle and raised when a web client connects. While a client is connected, the camera is paused and the web server runs; when all clients disconnect, the camera reinitializes with the saved settings.
- Accepts single-character/line commands over serial:

  | Command | Action |
  |---|---|
  | `s` | Capture and save a photo |
  | `l` | List stored photos (also toggles the on-device list view) |
  | `p <n>` | Dump photo `n` as base64 over serial |
  | `c` | Delete all stored photos |
  | `f` | Toggle the flash LED (persisted to NVS) |
  | `t` | Cycle film effect: Default -> Negative -> Custom (persisted to NVS) |
  | `h` | Print help |

- Photo transfer uses a fast-baud handshake:
  - `SYN` -> `SYN-ACK`
  - `BAUD <rate>` -> `BAUD-ACK <rate>`, then the firmware switches baud rate
  - After a `p <n>` dump completes, the firmware returns to 115200
  - A watchdog reverts to 115200 if a fast baud rate is not confirmed (safety)

### Photo transfer protocol

When a photo is requested over serial (`p <n>`), the firmware streams:

```text
-----BEGIN IMG_00001.JPG-----
<base64 lines>
-----END IMG_00001.JPG-----
```

The base64 payload can be decoded into a JPEG. The web panel provides photo previews and downloads directly.

### Web interface

The firmware exposes an always-on Wi-Fi access point:

- **SSID:** `Kam32-2.4Ghz` (default; can be changed from the web UI)
- **Password:** `Kam32-josjis` (default; 8–63 characters)
- **URL:** `http://192.168.4.1/`

The TFT shows the current SSID/password/IP on boot and while web mode is active. The camera and web server never run simultaneously: connecting a web client pauses the camera, and disconnecting (or closing the browser tab) reinitializes the camera with the saved settings.

#### Tabs

- **Files** — LittleFS file manager: storage gauge (used/free, photo count and total size), thumbnail preview, download, multi-select delete (with select-all), rename (`IMG_#####.JPG`), delete-all, and retention settings (`max_photos` = 0 for unlimited, `auto_del` = delete the oldest photo when storage is full).
- **Camera** — film effect (`Default` = B&W Vintage, `Negative`, `Custom` with adjustable brightness/contrast/saturation), resolution (`QVGA`, `CIF`, `VGA`), JPEG quality (10–63), flash LED toggle, and display/OSD settings (OSD storage, OSD FPS, bottom hint bar, list rows 1–19, list timeout 2–60s). Sensor settings are stored in NVS and applied after web mode ends (camera reinit); flash applies immediately.
- **System** — device info (firmware version, SSID, IP, storage usage, photo count), change AP SSID/password (saves to NVS and reboots the ESP32), reboot, delete-all photos, format LittleFS (does not erase NVS settings), and backup/restore settings as JSON.
- **Status** — firmware version, uptime, free heap/PSRAM, flash size, IP, AP SSID/client count/AP state, storage stats, active film effect/resolution/quality/flash, plus a log viewer fed by a 4 KB RAM ring buffer (auto-refreshes while the tab is open).

#### API

JSON endpoints (all responses are JSON except `/api/logs`, file streams, and the HTML shell):

| Method | Path | Purpose |
|---|---|---|
| GET | `/` | Web panel HTML |
| GET | `/api/settings` | Current settings JSON |
| POST | `/api/settings` | Update settings (partial JSON; atomic, invalid -> 400) |
| POST | `/api/settings/import` | Restore settings JSON (atomic; unknown keys ignored) |
| GET | `/api/files` | Storage stats + photo list |
| POST | `/api/files/delete` | `{ "names": ["IMG_00001.JPG", ...] }` |
| POST | `/api/files/rename` | `{ "from": "...", "to": "..." }` |
| POST | `/api/storage/delete-all` | Delete all photos |
| POST | `/api/storage/format` | `{ "confirm": true }` — format LittleFS |
| POST | `/api/system/reboot` | Reboot ESP32 |
| GET | `/api/status` | Device/status JSON |
| GET | `/api/logs` | Log ring buffer (text/plain) |
| GET | `/view?name=`, `/download?name=` | Stream/view photo |

All settings live in NVS (`Preferences`, namespace `kam32`) and survive reboots; formatting LittleFS only removes photos. Invalid API values are rejected atomically with HTTP 400. Filenames are strictly validated as `IMG_#####.JPG`.

#### Settings fields

`ap_ssid`, `ap_pass`, `film` (0 Default, 1 Negative, 2 Custom), `cus_bri` / `cus_con` / `cus_sat` (-2..2), `frame` (0 QVGA, 1 CIF, 2 VGA), `quality` (10..63), `flash`, `osd_stor`, `osd_fps`, `list_rows` (1..19), `list_to` (2..60 seconds), `hint`, `max_photos` (0 = off, up to 9999), `auto_del`, `ap_off_min` (0 = off, 1..240 minutes).

#### Web notes

- Changing AP SSID/password triggers an automatic reboot; reconnect to the new SSID afterwards.
- `ap_off_min` turns the AP off after the configured number of minutes with no web client (camera and serial keep running). While AP is off, the TFT shows a persistent `AP OFF` indicator; restart the ESP32 to bring the AP back.
- Serial commands `t` and `f` write to the same NVS settings, so web and serial stay in sync and choices survive reboot.
- OSD/hint/list settings take effect when returning to camera mode; disabled OSD boxes are reclaimed by the camera image.

## Requirements

### Firmware

- [PlatformIO](https://platformio.org/) (CLI or VS Code extension)
- ESP32-CAM (AI-Thinker) + USB-TTL adapter (as configured in `platformio.ini`)

## Build & run

### 1) Firmware (PlatformIO)

Build:

```bash
pio run
```

Upload (adjust environment/port as needed):

```bash
pio run -t upload
```

Serial monitor (115200):

```bash
pio device monitor -b 115200
```

### 2) Release binaries

Prebuilt release files for the current version (`v1.6`) are in `release/Kam32-v1.6-esp32cam/` (zipped as `release/Kam32-v1.6-esp32cam.zip`):

- `Kam32-v1.6-esp32cam-merged.bin` — ESP32-CAM full flash image (offset `0x0`)
- `firmware.bin`, `bootloader.bin`, `boot_app0.bin`, `partitions.bin` — ESP32-CAM split images
- `nano_control-v1.6.hex` — Arduino Nano button-panel firmware
- `FLASHING.md` + `SHA256SUMS.txt`

## Quick usage

1. Flash the firmware and connect the ESP32-CAM via USB-TTL.
2. For serial control, run `pio device monitor -b 115200` and type commands:
   - `s` — capture and store a photo on the device
   - `l` — list saved photos
   - `p <n>` — dump photo `n` as base64
   - `f` — toggle the flash LED
   - `t` — cycle the film effect
   - `c` — delete all photos (destructive)
   - `h` — print firmware help
3. To manage photos and settings via the web, join the `Kam32-2.4Ghz` Wi-Fi network (password `Kam32-josjis`) and open `http://192.168.4.1/`.

For wiring diagrams, flashing instructions, troubleshooting, and detailed walkthroughs, read the [full tutorial](TUTORIAL.md).

## Notes

- Default control baud is **115200**. Fast baud is used only during photo transfer over serial.
- The firmware watchdog returns to 115200 if a fast baud rate is not confirmed.
- `.pio/` and build caches are ignored by git (see `.gitignore`).
- While web mode is active, serial `s` returns `Busy: web mode active`; close all web clients to return to camera mode.

## License

MIT License — see [LICENSE](LICENSE).

Copyright (c) 2026 Hafiz Daffa Wahyutama
