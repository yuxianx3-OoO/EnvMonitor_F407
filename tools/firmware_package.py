import argparse
import os
from pathlib import Path
import struct
import tempfile
import zlib


HEADER = struct.Struct("<4sIIIII")
FLASH_START = 0x08000000
SETTINGS_START = 0x080C0000
APP_START = 0x08020000
APP_END = 0x08040000
CHUNK = 1024


def validate_vectors(base, length, vectors):
    if (base not in (FLASH_START, APP_START) or length < 8 or
            base + length > (APP_END if base == APP_START else SETTINGS_START)):
        raise ValueError("Image falls outside the application flash area")
    stack, reset = struct.unpack("<II", vectors)
    if stack % 8 or not any(low < stack <= high for low, high in
                            ((0x20000000, 0x20020000), (0x10000000, 0x10010000))):
        raise ValueError("Invalid initial stack pointer")
    if not reset & 1 or not base + 8 <= (reset & ~1) < base + length:
        raise ValueError("Reset handler outside image or missing Thumb bit")


def inspect(stream):
    raw = stream.read(HEADER.size)
    if len(raw) != HEADER.size:
        raise ValueError("Incomplete header")
    magic, version, base, length, checksum, header_crc = HEADER.unpack(raw)
    if magic != b"ENV1" or zlib.crc32(raw[:-4]) != header_crc:
        raise ValueError("Invalid package header")
    vectors = stream.read(8)
    if len(vectors) != 8:
        raise ValueError("Incomplete vector table")
    validate_vectors(base, length, vectors)
    crc = zlib.crc32(vectors)
    remaining = length - 8
    while remaining:
        block = stream.read(min(remaining, CHUNK))
        if not block:
            raise ValueError("Truncated firmware")
        crc = zlib.crc32(block, crc)
        remaining -= len(block)
    if crc != checksum or stream.read(1):
        raise ValueError("Firmware CRC or length mismatch")
    return version, base, length, checksum


def pack(source, destination, base, version):
    if source.resolve() == destination.resolve():
        raise ValueError("Choose a distinct package output path")
    if not 0 <= version <= 0xFFFFFFFF:
        raise ValueError("Version must fit a 32-bit unsigned integer")
    with source.open("rb") as firmware, tempfile.NamedTemporaryFile(
            dir=destination.parent, delete=False) as output:
        temp = Path(output.name)
        try:
            output.write(bytes(HEADER.size))
            length = crc = 0
            while block := firmware.read(CHUNK):
                output.write(block)
                crc = zlib.crc32(block, crc)
                length += len(block)
            header = struct.pack("<4sIIII", b"ENV1", version, base, length, crc)
            output.seek(0)
            output.write(header + struct.pack("<I", zlib.crc32(header)))
            output.close()
            with temp.open("rb") as check:
                result = inspect(check)
            os.replace(temp, destination)
            return result
        finally:
            output.close()
            temp.unlink(missing_ok=True)


def main():
    cli = argparse.ArgumentParser()
    commands = cli.add_subparsers(dest="action", required=True)
    create = commands.add_parser("pack")
    create.add_argument("binary", type=Path)
    create.add_argument("package", type=Path)
    create.add_argument("--base", type=lambda value: int(value, 0), default=APP_START)
    create.add_argument("--version", type=int, required=True)
    commands.add_parser("verify").add_argument("package", type=Path)
    args = cli.parse_args()
    try:
        if args.action == "pack":
            values = pack(args.binary, args.package, args.base, args.version)
        else:
            with args.package.open("rb") as source:
                values = inspect(source)
    except (OSError, ValueError, struct.error) as error:
        cli.exit(1, f"{error}\n")
    print("version=%d base=0x%08X bytes=%d crc32=%08X" % values)


if __name__ == "__main__":
    main()
