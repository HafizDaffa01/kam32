# Kam32

Kam32 is a small ESP32-CAM (AI-Thinker) camera project with a desktop controller and a built-in web interface.  
The firmware captures JPEG photos, stores them on LittleFS, shows a live view/OSD on a TFT, exposes a simple serial command protocol, and serves a Wi-Fi AP web panel for managing photos and device settings. The desktop GUI can list photos, fetch them over USB-serial, preview them, and save them locally.

This repository includes **two GUI implementations** with the same behavior:
- `kam32_gui.py` — Python (PySide6) version
- `kam32_gui.cpp` — single-file C++ (Qt6 Widgets) version that builds into a native binary

## Project structure

```text
.
├── src/                 # ESP32-CAM firmware (Arduino/PlatformIO)
│   ├── main.cpp         # Serial command loop, baud handshake, control flow
│   ├── camera.cpp/.h    # Camera capture, resolution/quality + film effects
│   ├── storage.cpp/.h   # LittleFS storage, stats, rename, retention policies
│   ├── display.cpp/.h   # TFT init/drawing
│   ├── ui.cpp/.h        # On-device UI/status/list screen + AP OFF indicator
│   ├── osd.cpp/.h       # On-screen display overlay
│   ├── settings.cpp/.h  # NVS-backed settings store (namespace "kam32")
│   ├── web_portal.cpp/.h# Wi-Fi AP state machine + REST/API routes
│   ├── web_ui.cpp/.h    # Web panel HTML/CSS/JS (PROGMEM)
│   ├── weblog.cpp/.h    # RAM log ring buffer (mirrored to Serial)
│   ├── flash.cpp/.h     # Flash LED control + persistence
│   └── version.h        # Firmware version constant
├── include/             # PlatformIO include dir
├── docs/                # Design notes / plans
├── platformio.ini       # PlatformIO environment (esp32cam)
├── kam32_gui.py         # Desktop GUI (Python)
├── kam32_gui.cpp        # Desktop GUI (C++, single file)
├── LICENSE              # MIT License
└── README.md
```

## How it works

### Firmware (ESP32-CAM)
- Boots at **115200 baud** (serial monitor and control always start here).
- Initializes the TFT, camera, and LittleFS storage.
- Starts the Wi-Fi AP `Kam32-2.4Ghz` (default password `Kam32-josjis`, IP `192.168.4.1`) for the web interface; AP tx power is low while idle and raised when a web client connects. When a client connects, the camera is paused and the web server runs; when all clients disconnect, the camera reinitializes with the saved settings.
- Accepts single-character/line commands over serial:
  - `s` — capture and save a photo
  - `l` — list stored photos (also toggles the on-device list view)
  - `p <n>` — dump photo `n` as base64 over serial
  - `c` — delete all stored photos
  - `f` — toggle flash LED (persisted to NVS)
  - `t` — cycle film effect: Default -> Negative -> Custom (persisted to NVS)
  - `h` — help
- For photo transfer, the firmware supports a fast-baud handshake:
  - `SYN` -> `SYN-ACK`
  - `BAUD <rate>` -> `BAUD-ACK <rate>`, then switches baud
  - After `p <n>` dump completes, firmware returns to 115200
  - A watchdog reverts to 115200 if a fast baud is not confirmed (safety)

### Photo transfer protocol
When the GUI requests a photo (`p <n>`), the firmware streams:
```text
-----BEGIN IMG_00001.JPG-----
<base64 lines>
-----END IMG_00001.JPG-----
```
The GUI decodes the base64 payload into a JPEG, previews it, and auto-saves it to `./photos/`.

### Desktop GUI
Both GUIs provide the same workflow:
1. Select a serial port and connect (DTR/RTS kept low so the ESP32-CAM does not reset into flashing mode).
2. Send commands (`Save`, `List`, `Clear`, `Flash`, `Theme`, `Help`).
3. Click a photo entry to fetch it. The GUI negotiates a faster baud (`460800` -> `921600`, with fallback) for transfer, then returns to `115200`.
4. Preview the image and auto-save it to `./photos/` (or use "Save as...").

## Requirements

### Firmware
- [PlatformIO](https://platformio.org/) (CLI or VS Code extension)
- ESP32-CAM (AI-Thinker) + USB-TTL adapter (as configured in `platformio.ini`)

### Python GUI
- Python 3
- Packages: `pyserial`, `Pillow`, `PySide6`

### C++ GUI
- `g++` (C++17)
- Qt6 Widgets development package (`Qt6Widgets` / `Qt6Core` / `Qt6Gui`)
- POSIX/Linux serial headers (`termios`) — used for serial I/O (no `QtSerialPort` module required)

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

### 2) Python GUI

```bash
python3 -m venv .venv
./.venv/bin/python -m pip install pyserial Pillow PySide6
./.venv/bin/python kam32_gui.py
```

### 3) C++ GUI (single-file build)

```bash
g++ -std=c++17 -Wall -Wextra -O2 kam32_gui.cpp -o kam32_gui $(pkg-config --cflags --libs Qt6Widgets)
./kam32_gui
```

The C++ GUI is intentionally a single `.cpp` file so it can be built directly with `g++` (no CMake/moc).

### 4) Release binaries

Prebuilt release files for the current version (`v1.6`) are in `release/Kam32-v1.6-esp32cam/` (zipped as `release/Kam32-v1.6-esp32cam.zip`):

- `Kam32-v1.6-esp32cam-merged.bin` — ESP32-CAM full flash image (offset `0x0`)
- `firmware.bin`, `bootloader.bin`, `boot_app0.bin`, `partitions.bin` — ESP32-CAM split images
- `nano_control-v1.6.hex` — Arduino Nano button-panel firmware
- `FLASHING.md` + `SHA256SUMS.txt`

## Flashing Tutorial

### ESP32-CAM (AI-Thinker, 4 MB flash, Arduino framework)

ESP32-CAM has no onboard USB; flash it through a USB-TTL adapter wired to UART0:

| USB-TTL | ESP32-CAM | Keterangan |
|---|---|---|
| TX | U0R (GPIO3) | silang TX/RX |
| RX | U0T (GPIO1) | 3.3V logic |
| GND | GND | common ground |
| 5V | 5V | supply 5V (cukup kuat) |

Untuk masuk mode flash: hubungkan **GPIO0 ke GND** saat power-on/reset, lalu lepas setelah upload selesai dan reset board.

**Cara 1 — PlatformIO (dari source):**
```bash
pio run                                      # build
pio run -t upload --upload-port /dev/ttyUSB0 # flash (pastikan GPIO0 ke GND saat mulai)
```
Build ada di `.pio/build/esp32cam/` (`bootloader.bin`, `partitions.bin`, `firmware.bin`).

**Cara 2 — esptool (pakai file release, paling mudah):**
```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 \
  write_flash 0x0 release/Kam32-v1.6-esp32cam/Kam32-v1.6-esp32cam-merged.bin
```

**Cara 3 — esptool terpisah** (alamat flash):

| File | Offset |
|---|---|
| `bootloader.bin` | `0x1000` |
| `boot_app0.bin` | `0xe000` |
| `partitions.bin` | `0x8000` |
| `firmware.bin` (app saja) | `0x10000` |

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 write_flash \
  0x1000 bootloader.bin 0xe000 boot_app0.bin 0x8000 partitions.bin 0x10000 firmware.bin
```
Gunakan `--flash_mode dio --flash_freq 40m --flash_size 4MB` bila perlu (sudah tertanam di header image).

> ESP32 memakai format `.bin` (bukan `.hex`). Upload bisa juga lewat Arduino IDE dengan board **AI Thinker ESP32-CAM**, Flash Size 4MB, Partition Scheme Huge APP, jika source/board sudah disiapkan.

### Arduino Nano (panel tombol `nano_control`)

Firmware Nano ada di `nano_control/` (ATmega328P, 4 tombol: D2 `s`, D3 `l`, D4 `t`, D5 `f`). Saat upload Nano, **lepas kabel TX/RX ke ESP32** (atau tahan RESET ESP32) agar tidak bentrok.

**Cara 1 — PlatformIO:**
```bash
cd nano_control
pio run -t upload --upload-port /dev/ttyUSB1
# Clone dengan bootloader lama (57600):
pio run -e nano_old -t upload --upload-port /dev/ttyUSB1
```

**Cara 2 — avrdude / `.hex` release:**
```bash
avrdude -c arduino -p m328p -P /dev/ttyUSB1 -b 115200 \
  -U flash:w:release/Kam32-v1.6-esp32cam/nano_control-v1.6.hex:i
```
Untuk Nano clone dengan bootloader lama, ganti `-b 115200` menjadi `-b 57600`. File `.hex` juga bisa diupload lewat Arduino IDE (paste/import hex) atau XLoader/AVRDUDESS.

## Pinout & Wiring

### ESP32-CAM ↔ TFT ILI9341 (SPI)

Pin TFT mengikuti `src/config.h`:

| Sinyal TFT | GPIO ESP32-CAM | Keterangan |
|---|---|---|
| SCK / CLK | GPIO14 | SPI clock |
| MOSI / SDI | GPIO13 | SPI data ke TFT |
| MISO / SDO | GPIO12 | SPI data dari TFT |
| CS | GPIO15 | chip select |
| DC / RS | GPIO2 | data/command |
| RST | 3.3V / EN | tidak dikontrol firmware (tie high) |
| LED / BL | 3.3V | backlight selalu nyala (tidak ada PWM) |
| VCC | 3.3V | jangan 5V |
| GND | GND | common ground |

- MicroSD slot pada modul TFT tidak dipakai; `SD_CS` di `config.h` = GPIO33 hanya referensi (tidak diinisialisasi).
- Pastikan modul TFT mendukung 3.3V logic.

### ESP32-CAM ↔ kamera OV2640 (AI-Thinker, internal)

Pin kamera sudah ditetapkan oleh board AI-Thinker (dari `EloquentEsp32cam` `aithinker()`):

| Sinyal kamera | GPIO | Sinyal kamera | GPIO |
|---|---|---|---|
| D0 | 5 | D1 | 18 |
| D2 | 19 | D3 | 21 |
| D4 | 36 | D5 | 39 |
| D6 | 34 | D7 | 35 |
| XCLK | 0 | PCLK | 22 |
| VSYNC | 25 | HREF | 23 |
| SIOD (SDA) | 26 | SIOC (SCL) | 27 |
| PWDN | 32 | RESET | tidak tersambung |

- Flash LED onboard: **GPIO4** (active HIGH), dikontrol dari serial `f` atau tab Camera web.
- UART0 untuk serial/Nano/USB-TTL: **GPIO1 (TX/U0T)** dan **GPIO3 (RX/U0R)**.
- GPIO0 dipakai XCLK kamera sekaligus pin bootstrap; tarik ke GND hanya saat masuk mode flash.
- Slot microSD onboard tidak dipakai (firmware hanya memakai LittleFS di flash internal).

### Arduino Nano ↔ ESP32-CAM

Mengikuti `nano_control/src/main.cpp`:

| Nano | Terhubung ke | Keterangan |
|---|---|---|
| D2 | tombol 1 → GND | `s` simpan foto |
| D3 | tombol 2 → GND | `l` list foto |
| D4 | tombol 3 → GND | `t` cycle theme (Default/Negative/Custom) |
| D5 | tombol 4 → GND | `f` toggle flash |
| D1 (TX, 5V) | 1kΩ → ESP32 GPIO3 (U0R) | node 1k/2k juga dihubungkan ke GND via 2kΩ (pembagi 5V→3.3V) |
| D0 (RX) | ESP32 GPIO1 (U0T) | langsung, 3.3V logic aman |
| GND | ESP32 GND | common ground |
| 5V | ESP32 5V / supply 5V | catu daya bersama |

Tombol memakai `INPUT_PULLUP` (tidak perlu resistor eksternal). Skema pembagi pada TX Nano: `Nano D1 --[1k]--+-- ESP32 GPIO3`, titik tengah `+--[2k]-- GND`.

## Usage

1. Flash the firmware and connect the ESP32-CAM via USB-TTL.
2. Open either GUI (`kam32_gui.py` or `kam32_gui`).
3. Click **Refresh**, select the port (e.g. `/dev/ttyUSB0`), then **Connect**.
4. Use the command buttons:
   - **Save (s)** — capture and store a photo on the device
   - **List (l)** — fetch the photo list
   - **Flash (f)** — toggle the flash LED
   - **Theme (t)** — cycle the film effect
   - **Clear (c)** — delete all photos (destructive)
   - **Help (h)** — print firmware help
5. Click a photo in the list to download and preview it. Downloaded photos are saved to `./photos/`.

## Notes

- Default control baud is **115200**. Fast baud is used only during photo transfer.
- If fast-baud negotiation fails, the GUI falls back to a lower/working baud; the firmware watchdog returns to 115200 for safety.
- The C++ binary is dynamically linked against Qt6 on the build machine.
- `photos/`, `.venv/`, `.pio/`, and build caches are ignored by git (see `.gitignore`).

## Web Interface (Wi-Fi AP)

The firmware exposes an always-on Wi-Fi access point:

- **SSID:** `Kam32-2.4Ghz` (default; can be changed from the web UI)
- **Password:** `Kam32-josjis` (default; 8–63 characters)
- **URL:** `http://192.168.4.1/`

The TFT shows the current SSID/password/IP on boot and while web mode is active. The camera and web server never run simultaneously: connecting a web client pauses the camera, and disconnecting (or closing the browser tab) reinitializes the camera with the saved settings.

### Tabs

- **Files** — LittleFS file manager: storage gauge (used/free, photo count and total size), thumbnail preview, download, multi-select delete (with select-all), rename (`IMG_#####.JPG`), delete-all, and retention settings (`max_photos` = 0 for unlimited, `auto_del` = delete oldest photo when storage is full).
- **Camera** — film effect (`Default` = B&W Vintage, `Negative`, `Custom` with adjustable brightness/contrast/saturation), resolution (`QVGA`, `CIF`, `VGA`), JPEG quality (10–63), flash LED toggle, and display/OSD settings (OSD storage, OSD FPS, bottom hint bar, list rows 1–19, list timeout 2–60s). Sensor settings are stored in NVS and applied after web mode ends (camera reinit); flash applies immediately.
- **System** — device info (firmware version, SSID, IP, storage usage, photo count), change AP SSID/password (saves to NVS and reboots the ESP32), reboot, delete-all photos, format LittleFS (does not erase NVS settings), and backup/restore settings as JSON.
- **Status** — firmware version, uptime, free heap/PSRAM, flash size, IP, AP SSID/client count/AP state, storage stats, active film effect/resolution/quality/flash, plus a log viewer fed by a 4 KB RAM ring buffer (auto-refreshes while the tab is open).

### API

JSON endpoints (all responses are JSON except `/api/logs`, file streams, and the HTML shell):

| Method | Path | Purpose |
|---|---|---|
| GET | `/` | Web panel HTML |
| GET | `/api/settings` | Current settings JSON |
| POST | `/api/settings` | Update settings (partial JSON; atomic, invalid → 400) |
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

All settings live in NVS (`Preferences`, namespace `kam32`) and survive reboot; formatting LittleFS only removes photos. Invalid API values are rejected atomically with HTTP 400. Filenames are strictly validated as `IMG_#####.JPG`.

### Settings fields

`ap_ssid`, `ap_pass`, `film` (0 Default, 1 Negative, 2 Custom), `cus_bri` / `cus_con` / `cus_sat` (-2..2), `frame` (0 QVGA, 1 CIF, 2 VGA), `quality` (10..63), `flash`, `osd_stor`, `osd_fps`, `list_rows` (1..19), `list_to` (2..60 seconds), `hint`, `max_photos` (0 = off, up to 9999), `auto_del`, `ap_off_min` (0 = off, 1..240 minutes).

### Notes

- Changing AP SSID/password triggers an automatic reboot; reconnect to the new SSID afterwards.
- `ap_off_min` turns the AP off after the configured number of minutes with no web client (camera and serial keep running). While AP is off, the TFT shows a persistent `AP OFF` indicator; restart the ESP32 to bring the AP back.
- Serial commands `t` and `f` write to the same NVS settings, so web and serial stay in sync and choices survive reboot.
- OSD/hint/list settings take effect when returning to camera mode; disabled OSD boxes are reclaimed by the camera image.

## License

MIT License — see [LICENSE](LICENSE).

Copyright (c) 2026 Hafiz Daffa Wahyutama
