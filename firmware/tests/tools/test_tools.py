"""Run with: python3 -m unittest discover -s tests/tools"""

import csv
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))

import factory_test as ft  # noqa: E402
import finalize_image as fi  # noqa: E402

SERIAL = "31FF67065250383449231643"
INFO = f"board    x rev 0.3\r\nfirmware 1.0.0 (abc)\r\nserial   {SERIAL}\r\n"


def report(failing=(), missing=()):
    names = [n for n in ft.EXPECTED_TESTS if n not in missing]
    lines = [f"TEST {n} {'FAIL' if n in failing else 'PASS'} some note" for n in names]
    lines.append(f"RESULT {'FAIL' if failing else 'PASS'} {len(failing)}/{len(names)}")
    return "\r\n".join(lines) + "\r\n"


class FakeLink:
    """Answers like the firmware, in small pieces."""

    def __init__(self, answers, noise=b""):
        self.answers = answers
        self.pending = noise
        self.in_waiting = 7

    def __enter__(self):
        return self

    def __exit__(self, *_):
        return False

    def reset_input_buffer(self):
        self.pending = b""

    def read(self, size):
        data, self.pending = self.pending[:size], self.pending[size:]
        return data

    def write(self, data):
        if data == b"\x03":
            self.pending += b"^C\r\n> "
        else:
            line = data.decode().rstrip("\r")
            if line in self.answers:
                self.pending += f"{line}\r\n{self.answers[line]}> ".encode()


def ticking_clock():
    now = [0.0]

    def clock():
        now[0] += 0.01
        return now[0]
    return clock


def run(selftest, info=INFO, **options):
    link = FakeLink({"info": info, "selftest": selftest}, noise=b"old output")
    return ft.test_board(ft.Board(link, ticking_clock()), **options)


class FactoryTest(unittest.TestCase):
    def test_good_board_passes(self):
        result = run(report(), firmware="1.0.0")
        self.assertTrue(result.passed)
        self.assertEqual(result.serial, SERIAL)

    def test_failed_test_is_named(self):
        result = run(report(failing=("crystal", "usb")))
        self.assertFalse(result.passed)
        self.assertEqual(result.failed, ["crystal", "usb"])

    def test_missing_test_fails(self):
        self.assertEqual(run(report(missing=("bridges",))).failed, ["bridges"])

    def test_wrong_firmware_fails(self):
        self.assertEqual(run(report(), firmware="1.0.1").failed, ["firmware"])

    def test_truncated_report_is_no_result(self):
        lines = report().splitlines(keepends=True)
        for broken in ("", "".join(lines[:-1]), "".join(lines[1:])):
            with self.assertRaises(ft.StationError):
                run(broken)

    def test_silent_or_garbled_board_is_no_result(self):
        with self.assertRaises(ft.StationError):
            run(report(), info="serial 123\r\n")
        with self.assertRaises(ft.StationError):
            ft.Board(FakeLink({}), ticking_clock()).command("info")

    def test_usb_link(self):
        ports = [SimpleNamespace(device="a", serial_number=None),
                 SimpleNamespace(device="b", serial_number=SERIAL)]
        other = INFO.replace(SERIAL, "0" * 24)
        for available, answer, passed in ((ports, INFO, True), (ports, other, False),
                                          (ports[:1], INFO, False)):
            result = run(report())
            ft.test_usb(result, lambda _, a=answer: FakeLink({"info": a}), lambda p=available: p,
                        sleep=lambda _: None, clock=ticking_clock())
            self.assertEqual(result.passed, passed)

    def test_log_is_appended_with_one_header(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "log.csv"
            ft.append_log(path, run(report()), "A, B")
            ft.append_log(path, run(report(failing=("ram",))), "")
            with path.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
        self.assertEqual([r["result"] for r in rows], ["PASS", "FAIL"])
        self.assertEqual(rows[0]["operator"], "A, B")
        self.assertEqual(rows[1]["failed"], "ram")


class FinalizeImage(unittest.TestCase):
    def image(self, size=0x203):
        data = bytearray(range(256)) * (size // 256 + 1)
        struct.pack_into("<I", data, fi.HEADER, fi.MAGIC)
        return bytes(data[:size])

    def test_size_and_checksum(self):
        done = fi.finalize(self.image())
        self.assertEqual(len(done), 0x204)
        size, crc = struct.unpack_from("<II", done, fi.SIZE_OFFSET)
        self.assertEqual(size, len(done))
        blank = done[:fi.CRC_OFFSET] + bytes(4) + done[fi.CRC_OFFSET + 4:]
        self.assertEqual(crc, zlib.crc32(blank))

    def test_rejects_foreign_and_oversized_images(self):
        for bad in (b"", bytes(0x400), self.image(fi.FLASH_SIZE + 1)):
            with self.assertRaises(ValueError):
                fi.finalize(bad)

    def test_hex_file(self):
        data = bytes(range(256)) * 257  # crosses a 64 KB boundary
        memory, upper = {}, 0
        for line in fi.intel_hex(data, fi.FLASH_START).splitlines():
            record = bytes.fromhex(line[1:])
            self.assertEqual(sum(record) & 0xFF, 0)
            count, address, kind = struct.unpack_from(">BHB", record)
            if kind == 4:
                upper = struct.unpack_from(">H", record, 4)[0]
            elif kind == 0:
                for i in range(count):
                    memory[(upper << 16) + address + i] = record[4 + i]
        self.assertEqual(bytes(memory[fi.FLASH_START + i] for i in range(len(data))), data)


if __name__ == "__main__":
    unittest.main()
