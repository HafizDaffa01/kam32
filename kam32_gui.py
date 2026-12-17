#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Kam32 GUI — kontrol ESP32-CAM lewat USB-serial.

Fitur:
  - Pilih port USB, connect/disconnect (baud 115200).
  - Kirim perintah firmware: s (simpan), l (list), p <nomor> (dump),
    c (hapus semua), f (toggle flash), t (ganti theme), h (bantuan).
  - Lihat daftar foto hasil "l", klik untuk ambil & tampilkan preview.
  - Foto otomatis disimpan ke ./photos/ (juga bisa "Simpan sebagai...").

Cara pakai:  python kam32_gui.py
Dependensi:  pip install pyserial Pillow PySide6
"""

import base64
import os
import queue
import re
import threading
import time

import serial
from serial.tools import list_ports

from PySide6.QtCore import QObject, Qt, Signal
from PySide6.QtGui import QPixmap
from PySide6.QtWidgets import (
    QApplication,
    QComboBox,
    QFileDialog,
    QHBoxLayout,
    QLabel,
    QListWidget,
    QListWidgetItem,
    QMainWindow,
    QMessageBox,
    QPlainTextEdit,
    QPushButton,
    QSplitter,
    QVBoxLayout,
    QWidget,
)

BAUD = 115200
FAST_BAUDS = [460800, 921600]   # baud cepat untuk kirim foto (naik tangga, fallback)
PHOTO_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "photos")

# Pola baris hasil "l":  p 1   IMG_00001.JPG (12345 byte)
LIST_RE = re.compile(r"^p\s+(\d+)\s+(IMG_\d+\.JPG)\s+\((\d+)\s+byte\)")
BEGIN_RE = re.compile(r"^-----BEGIN (IMG_\d+\.JPG)-----$")
END_RE = re.compile(r"^-----END (IMG_\d+\.JPG)-----$")


class SerialReader(QObject):
    """Membaca serial di background thread, memancarkan sinyal ke UI."""

    line = Signal(str)                      # baris teks normal
    photo = Signal(int, str, bytes)         # nomor, nama, data JPEG
    baud = Signal(int)                      # baud aktif saat ini

    def __init__(self):
        super().__init__()
        self._ser = None
        self._stop = threading.Event()
        self._thread = None
        self._baud = BAUD
        self._queue = queue.Queue()

    def open(self, port: str) -> None:
        self.close()
        # Mirip `pio device monitor --dtr 0 --rts 0`: jangan toggle DTR/RTS
        # saat open, supaya ESP32-CAM tidak reset / masuk mode flashing.
        ser = serial.serial_for_url(port, BAUD, do_not_open=True)
        ser.dtr = False
        ser.rts = False
        ser.timeout = 0.2
        ser.open()
        self._ser = ser
        self._baud = BAUD
        self._stop.clear()

        # Handshake connect: pastikan perangkat menjawab di 115200.
        # Retry ±5 detik untuk menutup jendela watchdog-revert firmware.
        synced = False
        for _ in range(10):
            self._write(ser, "SYN\n")
            if self._expect(ser, b"SYN-ACK", 0.5):
                synced = True
                break
        if not synced:
            self._ser = None
            try:
                ser.close()
            except Exception:
                pass
            raise ConnectionError("perangkat tidak menjawab SYN-ACK")

        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def close(self) -> None:
        self._stop.set()
        ser = self._ser
        self._ser = None
        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass
        t = self._thread
        if t is not None and t.is_alive() and t is not threading.current_thread():
            t.join(timeout=1.0)
        self._thread = None

    @property
    def is_open(self) -> bool:
        return self._ser is not None and self._ser.is_open

    def send(self, text: str) -> None:
        self._queue.put(("write", text))

    def fetch_photo(self, number: int) -> None:
        self._queue.put(("fetch", number))

    # --------------------------------------------------- bantuan serial

    def _read_line(self, ser, timeout: float) -> bytes:
        old = ser.timeout
        ser.timeout = timeout
        try:
            return ser.read_until(b"\n")
        finally:
            ser.timeout = old

    def _expect(self, ser, token: bytes, timeout: float) -> bool:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline and not self._stop.is_set():
            raw = self._read_line(ser, min(0.2, deadline - time.monotonic()))
            if raw and token in raw:
                return True
        return False

    def _write(self, ser, text: str) -> None:
        try:
            ser.write(text.encode("utf-8"))
            ser.flush()
        except Exception as e:  # pragma: no cover
            self.line.emit(f"[kirim gagal] {e}")

    def _switch_to(self, ser, rate: int) -> None:
        ser.baudrate = rate
        self._baud = rate
        self.baud.emit(rate)

    def _try_baud(self, ser, rate: int) -> str:
        """Naik ke `rate`; return "ok" | "ack_fail" | "syn_fail"."""
        self._write(ser, f"BAUD {rate}\n")
        if not self._expect(ser, b"BAUD-ACK", 1.0):
            return "ack_fail"          # tidak ada perubahan baud
        self._switch_to(ser, rate)
        time.sleep(0.02)               # tunggu firmware settle di baud baru
        for _ in range(3):             # retry SYN kalau ACK pertama terpotong
            self._write(ser, "SYN\n")
            if self._expect(ser, b"SYN-ACK", 0.5):
                return "ok"
        return "syn_fail"              # firmware di `rate`, akan watchdog-revert

    def _wait_sync(self, ser) -> bool:
        """Kembalikan kedua sisi ke 115200 (tunggu firmware settle)."""
        self._switch_to(ser, BAUD)
        for _ in range(30):            # ±3 detik, menutup jendela watchdog-revert
            self._write(ser, "SYN\n")
            if self._expect(ser, b"SYN-ACK", 0.1):
                return True
        return False

    def _read_dump(self, ser, number: int) -> None:
        collecting = False
        name = ""
        b64 = []
        while not self._stop.is_set():
            raw = self._read_line(ser, 5.0)
            if not raw:
                self.line.emit("[timeout dump]")
                break
            line = raw.decode("utf-8", errors="replace").rstrip("\r\n")
            self.line.emit(line)
            if collecting:
                m = END_RE.match(line)
                if m:
                    try:
                        data = base64.b64decode("".join(b64))
                    except Exception as e:
                        self.line.emit(f"[decode error] {e}")
                    else:
                        self.photo.emit(_photo_number(name), name, data)
                    return
                b64.append(line.strip())
                continue
            m = BEGIN_RE.match(line)
            if m:
                name = m.group(1)
                collecting = True
                b64 = []

    def _transfer(self, ser, number: int) -> None:
        working = BAUD
        syn_fail = False
        for rate in FAST_BAUDS:
            r = self._try_baud(ser, rate)
            if r == "ok":
                working = rate
                continue
            if r == "syn_fail":
                syn_fail = True
            break
        if syn_fail:
            if not self._wait_sync(ser):           # firmware watchdog-revert → 115200
                self.line.emit("[gagal sinkron baud, transfer dibatalkan]")
                return
            if working != BAUD and self._try_baud(ser, working) != "ok":
                self._wait_sync(ser)
                self.line.emit("[gagal naik baud, transfer dibatalkan]")
                return
        self._write(ser, f"p {number}\n")
        self._read_dump(ser, number)
        if self._baud != BAUD:
            self._switch_to(ser, BAUD)

    def _run(self) -> None:
        ser = self._ser
        while ser is not None and not self._stop.is_set():
            try:
                kind, arg = self._queue.get_nowait()
            except queue.Empty:
                kind = None
            if kind == "write":
                self._write(ser, arg)
                continue
            if kind == "fetch":
                try:
                    self._transfer(ser, arg)
                except Exception as e:
                    self.line.emit(f"[transfer error] {e}")
                continue

            try:
                raw = ser.read_until(b"\n")
            except Exception as e:
                if not self._stop.is_set():
                    self.line.emit(f"[baca error] {e}")
                break
            if not raw:
                continue
            self.line.emit(raw.decode("utf-8", errors="replace").rstrip("\r\n"))

        # Koneksi putus (port dicabut dsb.)
        if not self._stop.is_set():
            self.line.emit("[terputus]")


def _photo_number(name: str) -> int:
    m = re.search(r"IMG_(\d+)\.JPG", name)
    return int(m.group(1)) if m else 0


class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("Kam32 GUI")
        self.resize(960, 640)

        self.reader = SerialReader()
        self.reader.line.connect(self._on_line)
        self.reader.photo.connect(self._on_photo)
        self.reader.baud.connect(self._on_baud)

        self._photos = {}       # nomor -> (nama, size)
        self._current_jpeg = None
        self._current_name = None
        self._refresh_after_clear = False
        self._refresh_after_save = False

        self._build_ui()
        self._refresh_ports()
        self._log("Siap. Pilih port lalu Connect.")

    # ---------------------------------------------------------------- UI

    def _build_ui(self) -> None:
        central = QWidget()
        self.setCentralWidget(central)
        root = QVBoxLayout(central)

        # --- Baris koneksi ---
        conn = QHBoxLayout()
        conn.addWidget(QLabel("Port:"))
        self.port_combo = QComboBox()
        self.port_combo.setMinimumWidth(180)
        conn.addWidget(self.port_combo)
        self.refresh_btn = QPushButton("Refresh")
        self.refresh_btn.clicked.connect(self._refresh_ports)
        conn.addWidget(self.refresh_btn)
        self.connect_btn = QPushButton("Connect")
        self.connect_btn.clicked.connect(self._toggle_connect)
        conn.addWidget(self.connect_btn)
        self.baud_label = QLabel("Baud: 115200")
        conn.addWidget(self.baud_label)
        conn.addStretch(1)
        root.addLayout(conn)

        # --- Baris tombol perintah ---
        cmds = QHBoxLayout()
        self.btn_save = self._cmd_button("Simpan (s)", "s", no_newline=True)
        self.btn_list = self._cmd_button("List (l)", "l")
        self.btn_clear = self._cmd_button("Hapus Semua (c)", "c")
        self.btn_flash = self._cmd_button("Flash (f)", "f", no_newline=True)
        self.btn_theme = self._cmd_button("Theme (t)", "t", no_newline=True)
        self.btn_help = self._cmd_button("Help (h)", "h")
        for b in (self.btn_save, self.btn_list, self.btn_clear,
                  self.btn_flash, self.btn_theme, self.btn_help):
            cmds.addWidget(b)
        cmds.addStretch(1)
        root.addLayout(cmds)

        # --- Splitter: kiri daftar foto, kanan preview + log ---
        split = QSplitter(Qt.Horizontal)

        left = QWidget()
        left_l = QVBoxLayout(left)
        left_l.addWidget(QLabel("Foto tersimpan (klik untuk ambil):"))
        self.photo_list = QListWidget()
        self.photo_list.itemClicked.connect(self._on_photo_clicked)
        left_l.addWidget(self.photo_list)

        self.save_btn = QPushButton("Simpan sebagai...")
        self.save_btn.clicked.connect(self._save_as)
        self.save_btn.setEnabled(False)
        left_l.addWidget(self.save_btn)
        split.addWidget(left)

        right = QWidget()
        right_l = QVBoxLayout(right)

        self.preview_title = QLabel("Belum ada foto dipreview")
        self.preview_title.setStyleSheet("font-weight:bold; padding:2px;")
        right_l.addWidget(self.preview_title)

        self.preview = QLabel("Preview foto")
        self.preview.setAlignment(Qt.AlignCenter)
        self.preview.setMinimumSize(320, 240)
        self.preview.setStyleSheet("background:#222; color:#888;")
        right_l.addWidget(self.preview, 1)

        self.log = QPlainTextEdit()
        self.log.setReadOnly(True)
        self.log.setMaximumBlockCount(10000)
        right_l.addWidget(self.log, 2)

        split.addWidget(right)
        split.setStretchFactor(0, 1)
        split.setStretchFactor(1, 2)
        root.addWidget(split, 1)

        self.status = QLabel("Belum terhubung")
        root.addWidget(self.status)

        self._set_connected(False)

    def _cmd_button(self, text: str, cmd: str, no_newline: bool = False):
        b = QPushButton(text)
        b.clicked.connect(lambda: self._send_cmd(cmd, no_newline))
        return b

    # ------------------------------------------------------------ Port

    def _refresh_ports(self) -> None:
        self.port_combo.clear()
        ports = list(list_ports.comports())
        for p in ports:
            desc = f"{p.device} — {p.description}" if p.description else p.device
            self.port_combo.addItem(desc, p.device)
        if not ports:
            self.port_combo.addItem("(tidak ada port)", None)
            return
        idx = self._auto_select(ports)
        if idx is not None and 0 <= idx < self.port_combo.count():
            self.port_combo.setCurrentIndex(idx)
            self.status.setText(f"Port otomatis: {self.port_combo.currentData()}")

    def _auto_select(self, ports) -> int | None:
        """Pilih port yang paling mungkin ESP32-CAM (adaptor USB-TTL).

        Prioritas: deskripsi NYATA (bukan "n/a"/kosong) — port "n/a" biasanya
        port built-in lain (ttyS0, bluetooth, dsb.), bukan ESP32.
        """
        # 1) Deskripsi nyata + chip USB-TTL umum (CH340 / CP210x / FTDI / ...).
        for i, p in enumerate(ports):
            desc = (p.description or "").strip().lower()
            if not desc or desc == "n/a":
                continue
            blob = f"{p.description or ''} {p.hwid or ''}".lower()
            if any(k in blob for k in ("ch340", "cp210", "ftdi",
                                       "silicon labs", "usb serial",
                                       "usb2.0-serial", "wch")):
                return i
        # 2) Deskripsi nyata apa pun (bukan "n/a"/kosong).
        for i, p in enumerate(ports):
            desc = (p.description or "").strip().lower()
            if desc and desc != "n/a":
                return i
        # 3) Fallback: port serial USB/ACM pertama.
        for i, p in enumerate(ports):
            if "/dev/ttyUSB" in p.device or "/dev/ttyACM" in p.device:
                return i
        # 4) Fallback terakhir: port pertama.
        return 0

    def _toggle_connect(self) -> None:
        if self.reader.is_open:
            self.reader.close()
            self._set_connected(False)
            self._log("Terputus.")
            return

        device = self.port_combo.currentData()
        if not device:
            QMessageBox.warning(self, "Kam32", "Tidak ada port dipilih.")
            return
        try:
            self.reader.open(device)
        except Exception as e:
            QMessageBox.critical(self, "Kam32", f"Gagal buka {device}:\n{e}")
            return
        self._set_connected(True)
        self._log(f"Terhubung ke {device} ({BAUD} baud).")

    def _set_connected(self, connected: bool) -> None:
        self.connect_btn.setText("Disconnect" if connected else "Connect")
        for b in (self.btn_save, self.btn_list, self.btn_clear,
                  self.btn_flash, self.btn_theme, self.btn_help):
            b.setEnabled(connected)
        self.port_combo.setEnabled(not connected)
        self.refresh_btn.setEnabled(not connected)
        self.status.setText("Terhubung" if connected else "Belum terhubung")

    def _on_baud(self, rate: int) -> None:
        self.baud_label.setText(f"Baud: {rate}")

    # ---------------------------------------------------------- Perintah

    def _send_cmd(self, cmd: str, no_newline: bool = False) -> None:
        self.reader.send(cmd + ("" if no_newline else "\n"))
        if cmd == "l":
            self._photos.clear()
            self.photo_list.clear()
            self._log("> l  (mengambil daftar foto...)")
        elif cmd == "c":
            self._refresh_after_clear = True
            self._log("> c  (hapus semua, lalu refresh daftar...)")
        elif cmd == "s":
            self._refresh_after_save = True
            self._log("> s  (simpan foto, lalu refresh daftar...)")
        else:
            self._log(f"> {cmd}")

    def _on_photo_clicked(self, item: QListWidgetItem) -> None:
        num = item.data(Qt.UserRole)
        self._log(f"> p {num}  (baud cepat)")
        self.reader.fetch_photo(num)

    # -------------------------------------------------------- Dari serial

    def _on_line(self, text: str) -> None:
        m = LIST_RE.match(text)
        if m:
            num = int(m.group(1))
            name = m.group(2)
            size = int(m.group(3))
            self._photos[num] = (name, size)
            self._rebuild_list()

        # Setelah "hapus semua" selesai (firmware cetak "Dihapus N foto"),
        # otomatis ambil daftar terbaru.
        if self._refresh_after_clear and (
                text.startswith("Dihapus") or text == "Storage tidak aktif"):
            self._refresh_after_clear = False
            self._send_cmd("l")

        # Setelah "simpan" selesai, otomatis ambil daftar + preview fotonya.
        if self._refresh_after_save:
            m = re.search(r"IMG_(\d+)\.JPG", text)
            if text.startswith("Storage: tersimpan") and m:
                self._refresh_after_save = False
                self.reader.fetch_photo(int(m.group(1)))  # preview (baud cepat)
                self._send_cmd("l")                       # refresh daftar
            elif (text.startswith("Storage: tidak aktif")
                  or text.startswith("Storage: gagal")
                  or text.startswith("Storage: tulis gagal")
                  or text == "Fail to take a picture!"):
                self._refresh_after_save = False
                self._send_cmd("l")

        # Firmware mencetak "Film effect: <nama>" saat theme diganti.
        if text.startswith("Film effect:"):
            self.status.setText(text)

        self._log(text)

    def _on_photo(self, num: int, name: str, data: bytes) -> None:
        self._current_jpeg = data
        self._current_name = name
        self.preview_title.setText(f"Preview: {name}")

        pix = QPixmap()
        if not pix.loadFromData(data, "JPG"):
            self.preview.setText("Gagal render JPEG")
            self.status.setText(f"{name}: gagal render JPEG")
            return

        scaled = pix.scaled(
            self.preview.size(), Qt.KeepAspectRatio, Qt.SmoothTransformation)
        self.preview.setPixmap(scaled)

        # Simpan otomatis ke ./photos/
        try:
            os.makedirs(PHOTO_DIR, exist_ok=True)
            path = os.path.join(PHOTO_DIR, name)
            with open(path, "wb") as f:
                f.write(data)
            self.status.setText(
                f"{name}: {len(data)} byte — tersimpan ke {path}")
        except Exception as e:
            self.status.setText(f"{name}: {len(data)} byte — gagal simpan: {e}")

        self.save_btn.setEnabled(True)

    def _save_as(self) -> None:
        if not self._current_jpeg:
            return
        path, _ = QFileDialog.getSaveFileName(
            self, "Simpan gambar", self._current_name or "IMG_00001.JPG",
            "JPEG (*.jpg *.jpeg)")
        if not path:
            return
        try:
            with open(path, "wb") as f:
                f.write(self._current_jpeg)
            self.status.setText(f"Tersimpan ke {path}")
        except Exception as e:
            QMessageBox.critical(self, "Kam32", f"Gagal simpan:\n{e}")

    def _rebuild_list(self) -> None:
        self.photo_list.clear()
        for num in sorted(self._photos):
            name, size = self._photos[num]
            item = QListWidgetItem(f"IMG_{num:05d}.JPG  —  {size} byte")
            item.setData(Qt.UserRole, num)
            self.photo_list.addItem(item)

    def _log(self, text: str) -> None:
        self.log.appendPlainText(text)

    def closeEvent(self, event) -> None:
        self.reader.close()
        super().closeEvent(event)


def main() -> None:
    app = QApplication([])
    win = MainWindow()
    win.show()
    app.exec()


if __name__ == "__main__":
    main()
