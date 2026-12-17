#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Uji protokol negosiasi baud SerialReader (tanpa hardware).

Menjalankan:  ./.venv/bin/python -m unittest test.test_baud -v
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import kam32_gui  # noqa: E402


class FakeSerial:
    """Serial palsu: mencatat write, membalas read berdasarkan perintah terakhir.

    Tidak membalas SYN-ACK kecuali `respond_syn` True — ini yang memastikan
    test menangkap bug "lupa kirim SYN" (tanpa SYN yang benar, tak ada balasan).
    """

    def __init__(self, respond_syn=True):
        self.respond_syn = respond_syn
        self.writes = []
        self.baudrate = kam32_gui.BAUD
        self.timeout = 0.2

    def write(self, data):
        self.writes.append(data.decode("utf-8"))

    def flush(self):
        pass

    def read_until(self, expected=b"\n"):
        last = self.writes[-1] if self.writes else ""
        if last.startswith("BAUD "):
            return f"BAUD-ACK {last.split()[1]}\n".encode()
        if last == "SYN\n" and self.respond_syn:
            return b"SYN-ACK\n"
        return b""


class TestTryBaud(unittest.TestCase):
    def _reader(self):
        return kam32_gui.SerialReader()

    def test_try_baud_sends_syn_and_succeeds(self):
        ser = FakeSerial(respond_syn=True)
        r = self._reader()
        result = r._try_baud(ser, 460800)
        self.assertEqual(result, "ok")
        self.assertIn("BAUD 460800\n", ser.writes)
        self.assertIn("SYN\n", ser.writes)
        self.assertEqual(ser.baudrate, 460800)

    def test_try_baud_syn_fail_when_no_ack(self):
        ser = FakeSerial(respond_syn=False)  # SYN-ACK tak pernah datang
        r = self._reader()
        result = r._try_baud(ser, 921600)
        self.assertEqual(result, "syn_fail")


if __name__ == "__main__":
    unittest.main()
