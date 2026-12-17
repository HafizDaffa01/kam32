# Kam32

Kam32 is a small ESP32-CAM (AI-Thinker) camera project with a desktop controller.  
The firmware captures JPEG photos, stores them on SD card (or LittleFS fallback), shows a live view/OSD on a TFT, and exposes a simple serial command protocol. The desktop GUI can list photos, fetch them over USB-serial, preview them, and save them locally.

This repository includes **two GUI implementations** with the same behavior:
- `kam32_gui.py` — Python (PySide6) version
- `kam32_gui.cpp` — single-file C++ (Qt6 Widgets) version that builds into a native binary

## Project structure

```text
.
├── src/                 # ESP32-CAM firmware (Arduino/PlatformIO)
│   ├── main.cpp         # Serial command loop, baud handshake, control flow
│   ├── camera.cpp/.h    # Camera capture + film effects
│   ├── storage.cpp/.h   # SD/LittleFS storage, list/dump/clear, base64 dump
│   ├── display.cpp/.h   # TFT init/drawing
│   ├── ui.cpp/.h        # On-device UI/status/list screen
│   └── osd.cpp/.h       # On-screen display overlay
├── include/             # PlatformIO include dir
├── docs/                # Design notes / plans
├── platformio.ini       # PlatformIO environment (esp32cam)
├── kam32_gui.py         # Desktop GUI (Python)
├── kam32_gui.cpp        # Desktop GUI (C++, single file)
└── README.md
```

## How it works

### Firmware (ESP32-CAM)
- Boots at **115200 baud** (serial monitor and control always start here).
- Initializes the TFT, camera, and storage (SD preferred, LittleFS fallback).
- Accepts single-character/line commands over serial:
  - `s` — capture and save a photo
  - `l` — list stored photos (also toggles the on-device list view)
  - `p <n>` — dump photo `n` as base64 over serial
  - `c` — delete all stored photos
  - `f` — toggle flash LED
  - `t` — cycle film/theme effect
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

## Web Settings Panel (Wi-Fi AP)

Saat terhubung ke AP Kam32 (`http://192.168.4.1/`), halaman web menyediakan 4 tab:

- **Files** — file manager LittleFS: gauge storage, preview/download, multi-select delete, rename, batas maksimal foto (`max_photos`) dan auto-hapus foto tertua saat penuh (`auto_del`).
- **Camera** — efek film (`Default`, `Negative`, `Custom` dengan brightness/contrast/saturation), resolusi (QVGA/CIF/VGA), quality JPEG, flash LED, serta toggle OSD/list/hint. Setting sensor disimpan di NVS dan baru berlaku setelah keluar web (kamera reinit); flash langsung berlaku.
- **System** — info perangkat, ganti SSID/password AP (reboot otomatis), reboot, hapus semua foto, format LittleFS (setting NVS tidak ikut terhapus), backup/restore setting JSON.
- **Status** — versi firmware, uptime, free heap/PSRAM, info storage, efek aktif, dan log viewer dari ring buffer RAM.

API JSON tersedia di `/api/settings`, `/api/settings/import`, `/api/files`, `/api/files/delete`, `/api/files/rename`, `/api/storage/delete-all`, `/api/storage/format`, `/api/system/reboot`, `/api/status`, dan `/api/logs`.

Semua setting disimpan di NVS namespace `kam32` sehingga bertahan setelah reboot. Auto-off AP idle (`ap_off_min`) mematikan AP setelah tidak ada klien web selama N menit; kamera dan perintah serial tetap jalan, dan AP menyala lagi setelah ESP32 di-restart. Perintah serial `t` dan `f` juga menyimpan pilihan ke NVS.

## License

No license file is included in this repository yet. Add one if you plan to distribute the project.
