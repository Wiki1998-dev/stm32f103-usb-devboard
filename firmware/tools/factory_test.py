#!/usr/bin/env python3
"""Production test of the devboard.

The board is connected through J3 with a 3.3 V USB-serial adapter. The program
checks the firmware version, runs the self-test on the board and, with --usb,
repeats the communication through the board's own USB connector. Every run is
appended to a CSV file.

Exit code: 0 passed, 1 failed, 2 the test could not be carried out.
"""

import argparse
import csv
import re
import sys
import time
from dataclasses import dataclass, field
from datetime import datetime, timezone
from pathlib import Path

BAUD = 115200
PROMPT = "\r\n> "
SERIAL_NUMBER = re.compile(r"[0-9A-F]{24}")

# A board that skips a test must not pass.
EXPECTED_TESTS = (
    "flash", "flash_size", "ram", "crystal", "supply", "temperature",
    "boot1", "i2c_pullups", "i2c_bus", "usb", "bridges",
)
CSV_FIELDS = ("time_utc", "operator", "serial", "firmware", "result", "failed", "details")


class StationError(Exception):
    """The test could not be carried out; says nothing about the board."""


@dataclass
class Result:
    serial: str = ""
    firmware: str = ""
    tests: dict = field(default_factory=dict)  # name -> (passed, note)

    @property
    def failed(self):
        return [name for name, (passed, _) in self.tests.items() if not passed]

    @property
    def passed(self):
        return bool(self.tests) and not self.failed


class Board:
    """Command line of the firmware on an open serial port."""

    def __init__(self, link, clock=time.monotonic):
        self.link = link
        self.clock = clock

    def _read_until_prompt(self, timeout):
        end = self.clock() + timeout
        text = ""
        while not text.endswith(PROMPT):
            if self.clock() > end:
                raise StationError(f"no answer from the board, received {text[-80:]!r}")
            text += self.link.read(max(1, self.link.in_waiting)).decode("ascii", "replace")
        return text

    def connect(self, timeout=3.0):
        """Discards old output and waits for a fresh prompt."""
        self.link.reset_input_buffer()
        self.link.write(b"\x03")
        self._read_until_prompt(timeout)

    def command(self, line, timeout=5.0):
        self.link.write(line.encode("ascii") + b"\r")
        text = self._read_until_prompt(timeout)
        echo, _, answer = text.partition("\r\n")
        if echo != line:
            raise StationError(f"sent {line!r}, the board received {echo!r}")
        return answer.removesuffix(PROMPT.removeprefix("\r\n")).splitlines()


def parse_info(lines):
    values = {}
    for line in lines:
        name, _, value = line.partition(" ")
        values[name] = value.strip()
    if not SERIAL_NUMBER.fullmatch(values.get("serial", "")) or "firmware" not in values:
        raise StationError("the answer to 'info' is incomplete")
    return values


def parse_selftest(lines):
    """Returns {name: (passed, note)} and cross-checks the summary line."""
    tests = {}
    summary = None
    for line in lines:
        words = line.split(" ", 3)
        if words[0] == "TEST" and len(words) >= 3 and words[2] in ("PASS", "FAIL"):
            tests[words[1]] = (words[2] == "PASS", words[3] if len(words) > 3 else "")
        elif words[0] == "RESULT" and len(words) == 3:
            summary = (words[1], words[2])
    failed = sum(not passed for passed, _ in tests.values())
    if summary != ("FAIL" if failed else "PASS", f"{failed}/{len(tests)}"):
        raise StationError("the self-test report is incomplete")
    for name in EXPECTED_TESTS:
        tests.setdefault(name, (False, "test missing in the firmware"))
    return tests


def test_board(board, firmware=None):
    result = Result()
    board.connect()
    info = parse_info(board.command("info"))
    result.serial = info["serial"]
    result.firmware = info["firmware"]
    result.tests = parse_selftest(board.command("selftest", timeout=15.0))
    if firmware is not None:
        version = result.firmware.split(" ")[0]
        result.tests["firmware"] = (version == firmware, f"{version}, expected {firmware}")
    return result


def find_usb_port(serial, list_ports, timeout=10.0, sleep=time.sleep, clock=time.monotonic):
    """Waits for the port whose USB serial number is that of the board."""
    end = clock() + timeout
    while clock() < end:
        for port in list_ports():
            if (port.serial_number or "").upper() == serial:
                return port.device
        sleep(0.2)
    return None


def test_usb(result, open_port, list_ports, **wait):
    """The board must appear on USB and be the same one as on J3."""
    device = find_usb_port(result.serial, list_ports, **wait)
    if device is None:
        result.tests["usb_link"] = (False, "not found on USB")
        return
    try:
        with open_port(device) as link:
            board = Board(link)
            board.connect()
            seen = parse_info(board.command("info"))["serial"]
        result.tests["usb_link"] = (seen == result.serial, f"serial number {seen}")
    except (StationError, OSError) as error:
        result.tests["usb_link"] = (False, str(error))


def append_log(path, result, operator, now=None):
    now = now or datetime.now(timezone.utc)
    new = not path.exists() or path.stat().st_size == 0
    details = "; ".join(f"{name}={note}" for name, (_, note) in result.tests.items())
    with path.open("a", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        if new:
            writer.writerow(CSV_FIELDS)
        writer.writerow((now.isoformat(timespec="seconds"), operator, result.serial,
                         result.firmware, "PASS" if result.passed else "FAIL",
                         " ".join(result.failed), details))


def print_result(result):
    print(f"serial   {result.serial}\nfirmware {result.firmware}")
    for name, (passed, note) in result.tests.items():
        print(f"  {'ok  ' if passed else 'FAIL'} {name:<12} {note}")
    print("PASS" if result.passed else "FAIL: " + ", ".join(result.failed))


def main(argv=None):
    parser = argparse.ArgumentParser(description="Production test of the devboard")
    parser.add_argument("port", help="serial adapter on J3, for example COM5 or /dev/ttyUSB0")
    parser.add_argument("--firmware", metavar="X.Y.Z", help="required firmware version")
    parser.add_argument("--usb", action="store_true", help="also test the USB connector J1")
    parser.add_argument("--operator", default="", help="name for the log")
    parser.add_argument("--log", type=Path, default=Path("factory_log.csv"))
    args = parser.parse_args(argv)

    try:
        import serial
        from serial.tools import list_ports
    except ImportError:
        print("error: pyserial is missing, install it with: pip install pyserial", file=sys.stderr)
        return 2

    def open_port(device):
        return serial.Serial(device, BAUD, timeout=0.05, write_timeout=2.0)

    try:
        with open_port(args.port) as link:
            result = test_board(Board(link), args.firmware)
        if args.usb:
            test_usb(result, open_port, list_ports.comports)
        append_log(args.log, result, args.operator)
    except (StationError, OSError) as error:  # SerialException is an OSError
        print(f"error: {error}", file=sys.stderr)
        return 2
    print_result(result)
    return 0 if result.passed else 1


if __name__ == "__main__":
    sys.exit(main())
