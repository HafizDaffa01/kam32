# Kam32 GUI — C++ port (single-file binary)

**Date:** 2026-12-17

## Intent & why
Owner wants a **single binary** (`g++ kam32_gui.cpp -o kam32_gui`) to control the ESP32-CAM over USB-serial, while **keeping the Python GUI intact**. Both versions should coexist: `kam32_gui.py` (Python, PySide6) and `kam32_gui.cpp` (C++, Qt6).

## Goals / Non-goals / Anti-goals
- **Goal:** feature parity with `kam32_gui.py`: port select, connect/disconnect (115200, DTR/RTS off), commands `s/l/p/c/f/t/h`, photo list, click-to-download preview, auto-save to `./photos/`, "Simpan sebagai...", baud negotiation 460800 → 921600 with fallback.
- **Non-goal:** changing the serial protocol or firmware format. The ESP32-CAM side (`src/`) is untouched.
- **Anti-goal:** Qt `moc`/uic/rcc, CMake, multi-file builds, or extra Qt modules (SerialPort not installed).

## Constraints
- **Single `.cpp` file**, compiled directly with `g++` (no CMake, no `moc`).
- Qt6 Widgets available (6.4.2); Qt6SerialPort **missing** → serial via POSIX `termios`.
- No `Q_OBJECT` classes → cross-thread serial→UI comms via `QCoreApplication::postEvent` + custom `QEvent` subclasses (thread-safe, no moc).
- Serial must not reset ESP32-CAM on connect (DTR/RTS = false, same as Python).
- Build command: `g++ kam32_gui.cpp -o kam32_gui $(pkg-config --cflags --libs Qt6Widgets)`

## Approach (decided)
- **MainWindow** (`QMainWindow`, no `Q_OBJECT`): same layout as Python — port combo, connect button, command buttons, splitter (photo list left / preview + log right), status bar.
- **SerialReader**: `std::thread` doing blocking `termios` reads with timeout; internal command queue (`write` / `fetch`); posts `QEvent`s to MainWindow for each line, photo (JPEG bytes), and baud change.
- **Protocol**: identical to Python — `SYN`→`SYN-ACK` handshake on connect; `BAUD <rate>`→`BAUD-ACK` and switch; `p <n>` dump wrapped in `-----BEGIN/-----END` base64; list lines `p <n> IMG_xxxxx.JPG (<size> byte)`; baud ladder `[460800, 921600]` with watchdog-revert fallback handled by firmware.
- **Image**: `QImage::loadFromData(data, "JPG")` → `QPixmap`, scaled with `Qt::KeepAspectRatio`.
- **File IO**: `QFile` for auto-save to `./photos/` and `QFileDialog::getSaveFileName` for "Simpan sebagai...".

## Left to the builder
None beyond implementation — protocol, UI layout, and behavior are fully specified by the existing Python reference.

---

Please approve this design (or suggest changes) before I implement.