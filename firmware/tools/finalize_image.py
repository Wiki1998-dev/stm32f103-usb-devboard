#!/usr/bin/env python3
"""Write size and checksum into the image header, and create .bin and .hex files."""

import struct
import sys
import zlib
from pathlib import Path

FLASH_START = 0x08000000
FLASH_SIZE = 128 * 1024
HEADER = 0x100
MAGIC = 0x31474D49
SIZE_OFFSET = HEADER + 8
CRC_OFFSET = HEADER + 12


def finalize(image: bytes) -> bytes:
    if len(image) < CRC_OFFSET + 4 or struct.unpack_from("<I", image, HEADER)[0] != MAGIC:
        raise ValueError("no image header at offset 0x100")
    data = bytearray(image)
    data += b"\xff" * (-len(data) % 4)
    if len(data) > FLASH_SIZE:
        raise ValueError(f"image has {len(data)} bytes, flash has {FLASH_SIZE}")
    struct.pack_into("<II", data, SIZE_OFFSET, len(data), 0)
    struct.pack_into("<I", data, CRC_OFFSET, zlib.crc32(data))
    return bytes(data)


def intel_hex(data: bytes, start: int) -> str:
    def record(kind: int, address: int, payload: bytes) -> str:
        body = struct.pack(">BHB", len(payload), address, kind) + payload
        return f":{body.hex().upper()}{-sum(body) & 0xFF:02X}"

    lines = []
    upper = None
    for offset in range(0, len(data), 16):
        address = start + offset
        if address >> 16 != upper:
            upper = address >> 16
            lines.append(record(4, 0, struct.pack(">H", upper)))
        lines.append(record(0, address & 0xFFFF, data[offset:offset + 16]))
    lines.append(record(1, 0, b""))
    return "\n".join(lines) + "\n"


def main() -> int:
    if len(sys.argv) != 4:
        print(f"usage: {sys.argv[0]} input.raw output.bin output.hex", file=sys.stderr)
        return 2
    source, binary, hexfile = map(Path, sys.argv[1:])
    try:
        image = finalize(source.read_bytes())
    except ValueError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    binary.write_bytes(image)
    hexfile.write_text(intel_hex(image, FLASH_START), encoding="ascii")
    print(f"{binary}: {len(image)} bytes, CRC {struct.unpack_from('<I', image, CRC_OFFSET)[0]:08x}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
