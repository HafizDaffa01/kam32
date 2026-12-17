# Kam32 Tutorial (English)

**English** | [Bahasa Indonesia](TUTORIAL_ID.md)

This guide covers hardware wiring, building and flashing the firmware, using the desktop GUIs, and operating the Kam32 web panel. For a project overview and feature reference, see [README_EN.md](README_EN.md).

## Table of contents

1. [What you need](#1-what-you-need)
2. [Wiring and pinout](#2-wiring-and-pinout)
3. [Install the tools](#3-install-the-tools)
4. [Build and flash the ESP32-CAM](#4-build-and-flash-the-esp32-cam)
5. [Build and flash the Arduino Nano](#5-build-and-flash-the-arduino-nano)
6. [Build and run the desktop GUI](#6-build-and-run-the-desktop-gui)
7. [First boot and serial commands](#7-first-boot-and-serial-commands)
8. [Use the Wi-Fi web panel](#8-use-the-wi-fi-web-panel)
9. [Web API and settings reference](#9-web-api-and-settings-reference)
10. [Troubleshooting](#10-troubleshooting)
11. [Release files and verification](#11-release-files-and-verification)

## 1. What you need

### Hardware

- **ESP32-CAM (AI-Thinker)** with OV2640 camera and 4 MB flash.
- **USB-TTL adapter** (3.3V logic, 5V supply capability) for flashing and serial control.
- **ILI9341 TFT display** wired over SPI.
- Jumper wires, a breadboard or soldered connections, and a stable 5V power supply.
- Optional: **Arduino Nano** (ATmega328P) and four push buttons for the hardware control panel.
- Optional: a microSD card is **not** used by this firmware; photos are stored in LittleFS on the ESP32's internal flash.

> **Power and logic warning:** ESP32-CAM and TFT modules use 3.3V logic. Do not power the TFT from 5V. The ESP32-CAM can be supplied from 5V, but make sure the supply can deliver enough current (a weak 5V supply causes brownouts and camera init failures).

### Software

- [PlatformIO](https://platformio.org/) (CLI or the VS Code extension) for building from source.
- `esptool.py` (or `python3 -m esptool`) for flashing prebuilt `.bin` files.
- `avrdude` for flashing the prebuilt Nano `.hex` file.
- Python 3 and the packages `pyserial`, `Pillow`, `PySide6` for the Python GUI.
- `g++` (C++17) and the Qt6 Widgets development package for the C++ GUI.

## 2. Wiring and pinout

### 2.1 USB-TTL to ESP32-CAM

The ESP32-CAM has no onboard USB connector. Connect a USB-TTL adapter to UART0:

| USB-TTL | ESP32-CAM | Notes |
|---|---|---|
| TX | U0R (GPIO3) | Cross TX/RX |
| RX | U0T (GPIO1) | 3.3V logic |
| GND | GND | Common ground |
| 5V | 5V | Supply 5V with enough current |

To enter **flash mode**, connect **GPIO0 to GND** while powering on or resetting the board. After the upload finishes, disconnect GPIO0 from GND and reset the board.

> GPIO0 is also the camera XCLK pin and an ESP32 bootstrap pin. Only pull it to GND when entering flash mode.

### 2.2 ESP32-CAM to TFT ILI9341 (SPI)

TFT pins follow `src/config.h`:

| TFT signal | ESP32-CAM GPIO | Notes |
|---|---|---|
| SCK / CLK | GPIO14 | SPI clock |
| MOSI / SDI | GPIO13 | SPI data to TFT |
| MISO / SDO | GPIO12 | SPI data from TFT |
| CS | GPIO15 | Chip select |
| DC / RS | GPIO2 | Data/command |
| RST | 3.3V / EN | Not controlled by firmware (tie high) |
| LED / BL | 3.3V | Backlight always on (no PWM) |
| VCC | 3.3V | Do not use 5V |
| GND | GND | Common ground |

- The microSD slot on the TFT module is not used. `SD_CS` in `config.h` is GPIO33 and is only a reference (it is not initialized).
- Make sure the TFT module supports 3.3V logic.

### 2.3 ESP32-CAM to OV2640 camera (internal)

The camera pins are fixed by the AI-Thinker board (from `EloquentEsp32cam` `aithinker()`):

| Camera signal | GPIO | Camera signal | GPIO |
|---|---|---|---|
| D0 | 5 | D1 | 18 |
| D2 | 19 | D3 | 21 |
| D4 | 36 | D5 | 39 |
| D6 | 34 | D7 | 35 |
| XCLK | 0 | PCLK | 22 |
| VSYNC | 25 | HREF | 23 |
| SIOD (SDA) | 26 | SIOC (SCL) | 27 |
| PWDN | 32 | RESET | Not connected |

- Onboard flash LED: **GPIO4** (active HIGH), controlled by serial `f` or the **Camera** tab in the web panel.
- UART0 for serial/Nano/USB-TTL: **GPIO1 (TX/U0T)** and **GPIO3 (RX/U0R)**.
- GPIO0 is shared between camera XCLK and the boot strap; pull it to GND only for flashing.
- The onboard microSD slot is not used (the firmware uses LittleFS on internal flash only).

### 2.4 Arduino Nano to ESP32-CAM (button panel)

Follow `nano_control/nano_control.ino`:

| Nano | Connected to | Notes |
|---|---|---|
| D2 | Button 1 -> GND | `s` save photo |
| D3 | Button 2 -> GND | `l` list photos |
| D4 | Button 3 -> GND | `t` cycle theme (Default/Negative/Custom) |
| D5 | Button 4 -> GND | `f` toggle flash |
| D1 (TX, 5V) | 1 kOhm -> ESP32 GPIO3 (U0R) | Also connect the midpoint through 2 kOhm to GND (5V to 3.3V divider) |
| D0 (RX) | ESP32 GPIO1 (U0T) | Direct connection; 3.3V logic is safe |
| GND | ESP32 GND | Common ground |
| 5V | ESP32 5V / 5V supply | Shared power supply |

Buttons use `INPUT_PULLUP` (no external resistors needed). The TX divider is: `Nano D1 --[1k]--+-- ESP32 GPIO3`, with the midpoint `+--[2k]-- GND`.

> **Upload conflict:** disconnect the Nano TX/RX wires to the ESP32 (or hold the ESP32 in reset) while uploading the Nano. While uploading the ESP32, disconnect the Nano TX wire or hold the Nano in reset.

## 3. Install the tools

### PlatformIO

Install PlatformIO Core or the VS Code extension, then verify:

```bash
pio --version
```

### esptool

If `esptool.py` is not installed:

```bash
python3 -m pip install esptool
```

You can use `esptool.py` in the commands below; if your installation only provides the module form, use `python3 -m esptool` instead.

### Python GUI dependencies

```bash
python3 -m venv .venv
./.venv/bin/python -m pip install pyserial Pillow PySide6
```

### C++ GUI dependencies

On Debian/Ubuntu, for example:

```bash
sudo apt install g++ pkg-config qt6-base-dev
```

Verify the Qt6 pkg-config packages are available:

```bash
pkg-config --cflags --libs Qt6Widgets
```

### Serial port permissions (Linux)

If you get a permission error opening `/dev/ttyUSB0`:

```bash
sudo usermod -aG dialout "$USER"
```

Log out and back in after changing the group.

## 4. Build and flash the ESP32-CAM

Board configuration: **AI-Thinker ESP32-CAM**, Arduino framework, 4 MB flash, partition scheme `huge_app.csv` (about 896 KB LittleFS plus a 3 MB app), configured in `platformio.ini`.

### Enter flash mode

1. Connect USB-TTL to the ESP32-CAM as shown in [section 2.1](#21-usb-ttl-to-esp32-cam).
2. Connect **GPIO0 to GND**.
3. Power on or reset the board.
4. Run one of the flashing methods below.
5. After upload completes, disconnect GPIO0 from GND and reset the board.

### Method A — PlatformIO (from source)

```bash
pio run
pio run -t upload --upload-port /dev/ttyUSB0
pio device monitor -b 115200
```

Build output is in `.pio/build/esp32cam/` (`bootloader.bin`, `partitions.bin`, `firmware.bin`). Change `/dev/ttyUSB0` to your actual port (`/dev/ttyUSB1`, `/dev/ttyACM0`, `COM3`, etc.).

### Method B — esptool with the merged release image (easiest)

From the repository root:

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 \
  write_flash 0x0 release/Kam32-v1.6-esp32cam/Kam32-v1.6-esp32cam-merged.bin
```

### Method C — esptool with split images

Flash addresses:

| File | Offset |
|---|---|
| `bootloader.bin` | `0x1000` |
| `boot_app0.bin` | `0xe000` |
| `partitions.bin` | `0x8000` |
| `firmware.bin` (app only) | `0x10000` |

```bash
cd release/Kam32-v1.6-esp32cam
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 write_flash \
  0x1000 bootloader.bin 0xe000 boot_app0.bin 0x8000 partitions.bin 0x10000 firmware.bin
```

Add `--flash_mode dio --flash_freq 40m --flash_size 4MB` if needed (these values are already embedded in the image header).

> ESP32 uses the `.bin` format (not `.hex`). You can also upload through the Arduino IDE with board **AI Thinker ESP32-CAM**, Flash Size 4 MB, and Partition Scheme Huge APP if the source and board support are installed.

### After flashing

Open the serial monitor at **115200 baud**. LittleFS is formatted automatically on first boot if needed. The default Wi-Fi AP is:

- SSID: `Kam32-2.4Ghz`
- Password: `Kam32-josjis`
- Web panel: `http://192.168.4.1/`

## 5. Build and flash the Arduino Nano

The Nano firmware is in `nano_control/` (ATmega328P, four buttons: D2 `s`, D3 `l`, D4 `t`, D5 `f`). Disconnect the Nano TX/RX wires from the ESP32 or hold the ESP32 in reset before uploading.

### Method A — PlatformIO

```bash
cd nano_control
pio run -t upload --upload-port /dev/ttyUSB1
```

For a Nano clone with the old bootloader (57600 baud):

```bash
pio run -e nano_old -t upload --upload-port /dev/ttyUSB1
```

Adjust `/dev/ttyUSB1` to the Nano's port.

### Method B — avrdude with the release `.hex`

```bash
avrdude -c arduino -p m328p -P /dev/ttyUSB1 -b 115200 \
  -U flash:w:release/Kam32-v1.6-esp32cam/nano_control-v1.6.hex:i
```

For a Nano clone with the old bootloader, replace `-b 115200` with `-b 57600`. You can also upload the `.hex` through the Arduino IDE, XLoader, or AVRDUDESS.

## 6. Build and run the desktop GUI

### Python GUI

```bash
python3 -m venv .venv
./.venv/bin/python -m pip install pyserial Pillow PySide6
./.venv/bin/python kam32_gui.py
```

### C++ GUI (single-file build)

```bash
g++ -std=c++17 -Wall -Wextra -O2 kam32_gui.cpp -o kam32_gui $(pkg-config --cflags --libs Qt6Widgets)
./kam32_gui
```

The C++ GUI is intentionally a single `.cpp` file so it builds directly with `g++` without CMake or moc.

### Use the GUI

1. Make sure the USB-TTL adapter is connected to the ESP32-CAM and no other program is using the serial port.
2. Open either GUI.
3. Click **Refresh**, select the port (for example `/dev/ttyUSB0`), then click **Connect**. The GUI keeps DTR/RTS low so the ESP32-CAM does not reset into flashing mode.
4. Use the command buttons:
   - **Save (s)** — capture and store a photo on the device
   - **List (l)** — fetch the photo list
   - **Flash (f)** — toggle the flash LED
   - **Theme (t)** — cycle the film effect
   - **Clear (c)** — delete all photos (destructive)
   - **Help (h)** — print firmware help
5. Click a photo in the list to fetch it. The GUI negotiates a faster baud rate (`460800` -> `921600`, with fallback) for the transfer and returns to `115200` afterwards.
6. The image is previewed and auto-saved to `./photos/`. You can also use **Save as...**.

## 7. First boot and serial commands

The firmware starts at **115200 baud** and accepts these commands over serial:

| Command | Action |
|---|---|
| `s` | Capture and save a photo |
| `l` | List stored photos (also toggles the list view on the TFT) |
| `p <n>` | Dump photo `n` as base64 over serial |
| `c` | Delete all stored photos |
| `f` | Toggle the flash LED (persisted to NVS) |
| `t` | Cycle film effect: Default -> Negative -> Custom (persisted to NVS) |
| `h` | Print help |

### Fast-baud handshake

Photo transfer can negotiate a faster baud rate:

1. Send `SYN` -> firmware replies `SYN-ACK`.
2. Send `BAUD <rate>` -> firmware replies `BAUD-ACK <rate>` and switches to that rate.
3. Send `p <n>` -> the firmware streams the photo and then returns to 115200.
4. A watchdog automatically reverts to 115200 if a fast baud rate is not confirmed.

### Photo transfer format

```text
-----BEGIN IMG_00001.JPG-----
<base64 lines>
-----END IMG_00001.JPG-----
```

The desktop GUI decodes the base64 payload into a JPEG, previews it, and saves it to `./photos/`.

## 8. Use the Wi-Fi web panel

1. Power the ESP32-CAM and wait for the AP to start.
2. On a phone or computer, join the Wi-Fi network:
   - **SSID:** `Kam32-2.4Ghz`
   - **Password:** `Kam32-josjis`
3. Open `http://192.168.4.1/` in a browser.

While a web client is connected, the camera is paused and the web server runs. The serial `s` command returns `Busy: web mode active` during this time. When all web clients disconnect (or the browser tab is closed), the camera reinitializes with the saved settings.

### Files tab

- Storage gauge: used/free space, photo count, and total size.
- Thumbnail preview, download, multi-select delete (with select-all), rename (`IMG_#####.JPG`), and delete-all.
- Retention settings:
  - `max_photos` — maximum number of photos; `0` means unlimited.
  - `auto_del` — delete the oldest photo when storage is full.

### Camera tab

- Film effect: `Default` (B&W Vintage), `Negative`, or `Custom` with adjustable brightness, contrast, and saturation.
- Resolution: `QVGA`, `CIF`, or `VGA`.
- JPEG quality: 10–63 (10 is best, 63 is lowest).
- Flash LED toggle (applies immediately).
- Display/OSD: OSD storage, OSD FPS, bottom hint bar, list rows 1–19, list timeout 2–60 seconds.
- Sensor settings are saved to NVS and applied after web mode ends (when the camera reinitializes).

### System tab

- Device info: firmware version, SSID, IP, storage usage, photo count.
- Change AP SSID/password: saves to NVS and reboots the ESP32; reconnect to the new SSID afterwards.
- Reboot.
- Delete all photos.
- Format LittleFS (removes photos only; NVS settings are not erased).
- Backup/restore settings as JSON.

### Status tab

- Firmware version, uptime, free heap/PSRAM, flash size, IP.
- AP SSID, client count, and AP state.
- Storage stats and active film effect, resolution, quality, and flash state.
- Log viewer fed by a 4 KB RAM ring buffer (auto-refreshes while the tab is open).

### AP auto-off

`ap_off_min` turns the AP off after the configured number of minutes with no web client (`0` disables it). The camera and serial control keep running. While the AP is off, the TFT shows a persistent `AP OFF` indicator. Restart the ESP32 to bring the AP back.

## 9. Web API and settings reference

All responses are JSON except `/api/logs` (plain text), file streams, and the HTML shell.

| Method | Path | Purpose |
|---|---|---|
| GET | `/` | Web panel HTML |
| GET | `/api/settings` | Current settings JSON |
| POST | `/api/settings` | Update settings (partial JSON; atomic, invalid -> HTTP 400) |
| POST | `/api/settings/import` | Restore settings JSON (atomic; unknown keys ignored) |
| GET | `/api/files` | Storage stats + photo list |
| POST | `/api/files/delete` | Delete files: `{ "names": ["IMG_00001.JPG"] }` |
| POST | `/api/files/rename` | Rename file: `{ "from": "...", "to": "..." }` |
| POST | `/api/storage/delete-all` | Delete all photos |
| POST | `/api/storage/format` | Format LittleFS: `{ "confirm": true }` |
| POST | `/api/system/reboot` | Reboot the ESP32 |
| GET | `/api/status` | Device status JSON |
| GET | `/api/logs` | Log ring buffer (text/plain) |
| GET | `/view?name=`, `/download?name=` | Stream/view a photo |

Settings are stored in NVS (`Preferences`, namespace `kam32`) and survive reboots. Invalid API values are rejected atomically with HTTP 400. Filenames are strictly validated as `IMG_#####.JPG`.

### Settings fields

| Field | Range / values |
|---|---|
| `ap_ssid` | 1–31 characters |
| `ap_pass` | 8–63 characters |
| `film` | `0` Default, `1` Negative, `2` Custom |
| `cus_bri`, `cus_con`, `cus_sat` | `-2` to `2` |
| `frame` | `0` QVGA, `1` CIF, `2` VGA |
| `quality` | `10` to `63` |
| `flash` | boolean |
| `osd_stor`, `osd_fps` | boolean |
| `list_rows` | `1` to `19` |
| `list_to` | `2` to `60` seconds |
| `hint` | boolean |
| `max_photos` | `0` (off) to `9999` |
| `auto_del` | boolean |
| `ap_off_min` | `0` (off) to `240` minutes |

## 10. Troubleshooting

### ESP32-CAM upload fails or cannot connect

- Verify TX/RX are crossed: USB-TTL TX -> ESP32 U0R (GPIO3), USB-TTL RX -> ESP32 U0T (GPIO1).
- Make sure USB-TTL GND and ESP32 GND are connected.
- Hold **GPIO0 to GND** while powering on or resetting before starting the upload. Release it after the upload.
- Use a 5V supply with enough current; weak supplies cause brownouts.
- Try a lower baud rate for flashing, for example `--baud 115200`.
- Close the serial monitor or any other program using the port.

### Nano upload fails

- Disconnect Nano TX/RX from the ESP32 or hold the ESP32 in reset during the upload.
- If you see "programmer is not responding", use the `nano_old` PlatformIO environment or change avrdude to `-b 57600`.
- Check the port: the Nano may be on `/dev/ttyUSB1` instead of `/dev/ttyUSB0`.

### ESP32 upload fails while the Nano is connected

Disconnect the Nano TX wire or hold the Nano in reset while uploading the ESP32.

### Serial monitor shows garbage or no response

- Set the baud rate to **115200**.
- Select the correct port.
- Check common ground between USB-TTL and ESP32-CAM.
- Make sure a web client is not active if you expect a camera command to run; `s` returns `Busy: web mode active` during web mode.

### GUI cannot open the serial port

- Close any serial monitor, Arduino IDE, or other GUI that is using the port.
- On Linux, add your user to the `dialout` group and log back in.
- Click **Refresh** after plugging in the USB-TTL adapter.

### Camera never finishes initializing

- Check the camera ribbon cable seating and orientation.
- Make sure the power supply is stable and can deliver enough current.
- Confirm the board is **AI-Thinker ESP32-CAM** (configured in `platformio.ini`).
- The firmware retries camera initialization and logs `Retry camera init...` to serial.

### TFT stays blank

- Verify SPI wiring against [section 2.2](#22-esp32-cam-to-tft-ili9341-spi).
- Power the TFT from 3.3V and connect common ground.
- Tie RST high (3.3V/EN) and backlight LED to 3.3V.
- Make sure the TFT module supports 3.3V logic.

### Web AP is not visible

- Wait a few seconds after boot for the AP to start.
- If `ap_off_min` was configured, the AP may have auto-off; restart the ESP32 to bring it back.
- If the AP SSID/password was changed, look for the new SSID.
- Verify the board is not held in flash mode (GPIO0 must not be tied to GND in normal operation).

### Camera settings from the web panel do not apply immediately

Sensor settings (film effect, resolution, quality, OSD/display) are saved to NVS and applied when web mode ends and the camera reinitializes. The flash LED toggle applies immediately. If needed, close all web clients and reopen the panel, or reboot the device.

### Fast baud transfer fails

The GUI automatically falls back to a working baud rate, and the firmware watchdog returns to 115200 if a fast rate is not confirmed. You can keep using the GUI; photo transfer still works at the fallback rate.

### I need to reset photos or settings

- **Delete all photos** or **Format LittleFS** removes photos only; NVS settings remain.
- To reset settings, change them back from the web panel or use **System** backup/restore.
- `Clear` (`c`) deletes all photos and is destructive.

## 11. Release files and verification

Prebuilt files for v1.6 are in `release/Kam32-v1.6-esp32cam/` and zipped as `release/Kam32-v1.6-esp32cam.zip`:

| File | Offset / purpose |
|---|---|
| `Kam32-v1.6-esp32cam-merged.bin` | `0x0` — full ESP32-CAM flash image (recommended) |
| `bootloader.bin` | `0x1000` — ESP32 bootloader |
| `boot_app0.bin` | `0xe000` — OTA/Arduino boot data |
| `partitions.bin` | `0x8000` — `huge_app.csv` partition table (LittleFS ~896 KB) |
| `firmware.bin` | `0x10000` — main application only |
| `nano_control-v1.6.hex` | Arduino Nano button-panel firmware |
| `FLASHING.md` | Short release flashing notes |
| `SHA256SUMS.txt` | SHA-256 checksums |

Verify the release files from inside the release directory:

```bash
cd release/Kam32-v1.6-esp32cam
sha256sum -c SHA256SUMS.txt
```

There is no OTA update path; update the firmware over serial/USB-TTL.

## More documentation

- [README_EN.md](README_EN.md) — English project overview, feature reference, API, and settings.
- [README.md](README.md) — Indonesian project overview.
- [TUTORIAL_ID.md](TUTORIAL_ID.md) — Tutorial lengkap dalam Bahasa Indonesia.
