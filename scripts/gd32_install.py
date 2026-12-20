#!/usr/bin/env python3
"""Build a sparse first-install HEX for a blank GD32H737VMT6 using matching PlatformIO outputs."""
import argparse
from pathlib import Path
import struct
import zlib

import board_config
import package_image
import vector_table

BASE = 0x08000000
BOOT_BYTES = 128 * 1024
APP = board_config.VECTOR_BASE - package_image.HEADER_BYTES
STAMP = struct.Struct("<8sII")


def recovery_image(raw, board):
    problems = vector_table.problems(raw, BASE)
    if problems or len(raw) + STAMP.size > BOOT_BYTES or len(raw) % 4:
        raise ValueError(f"Invalid GD32 Recovery size or vectors: {problems}")
    return raw + STAMP.pack(b"OSCGDBT1", board.image_board_id, zlib.crc32(raw))


def segments(boot, package, board):
    if boot != recovery_image(boot[:-STAMP.size], board):
        raise ValueError("Wrong board or damaged GD32 Recovery")
    image, resources = package_image.unbundle(package, board)
    if resources:
        raise ValueError("Build with OPENOSC_RELEASE_LANGUAGE=en for first install. Install font packs via Recovery.")
    payload = image[package_image.HEADER_BYTES:]
    marker = package_image.read_trailer(payload)
    if not marker or marker[0] != board.image_board_id or vector_table.problems(payload, board_config.VECTOR_BASE):
        raise ValueError("Invalid GD32 firmware marker or vectors")
    if APP + len(image) > board.flash_end:
        raise ValueError("Application exceeds GD32 flash")
    return [(BASE, boot), (APP, image)]


def record(address, kind, data):
    body = struct.pack(">BHB", len(data), address, kind) + data
    return ":" + body.hex().upper() + f"{-sum(body) & 255:02X}\n"


def write_hex(output, parts):
    # Intel HEX type 04 sets the upper 16 address bits. Leave all reserved sectors absent.
    with output.open("w", encoding="ascii", newline="\n") as out:
        for origin, data in parts:
            for offset in range(0, len(data), 32):
                address = origin + offset
                if (address & 0xffff) == 0:
                    out.write(record(0, 4, struct.pack(">H", address >> 16)))
                out.write(record(address & 0xffff, 0, data[offset:offset + 32]))
        out.write(record(0, 1, b""))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", choices=("zt703s", "zt706s"))
    args = parser.parse_args()
    board = board_config.gd32h737(board_config.load(args.board))
    build = board_config.ROOT / ".pio/build"
    boot = build / (board.id + "_recovery") / f"OpenOSC-Recovery-{board.name}.bin"
    package = build / (board.id + "_firmware") / package_image.image_name(board)
    output = package.with_name(f"OpenOSC-FirstInstall-{board.name}.hex")
    try:
        write_hex(output, segments(boot.read_bytes(), package.read_bytes(), board))
    except (ValueError, OSError) as error:
        parser.error(str(error))
    print(output)


if __name__ == "__main__":
    main()
