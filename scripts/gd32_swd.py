#!/usr/bin/env python3
"""Program a GD32H737VMT6 over OpenOSC Wireless SWD using a verified SRAM loader."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

import board_config
import gd32_install
import package_image

ROOT = board_config.ROOT
CONFIG = ROOT / "src/esp32/gd32h737-swd.cfg"
CODE, RESULT, STAGING, BLOCK = 0x24040000, 0x24042000, 0x24044000, 32768


def loader(directory, board, first):
    tools = Path(os.environ.get("PLATFORMIO_CORE_DIR", Path.home() / ".platformio")) / "packages/toolchain-gccarmnoneeabi/bin"

    def tool(name):
        return shutil.which(name, path=str(tools)) or shutil.which(name) or name

    # Keep the entry at a known address. The loader has no CRT, initialized data or interrupts.
    link = directory / "loader.ld"
    link.write_text(f"""ENTRY(run)
SECTIONS {{
    .text {CODE:#x} : {{ *(.entry) *(.text*) *(.rodata*) }}
    /DISCARD/ : {{ *(.ARM.exidx*) *(.ARM.extab*) }}
    ASSERT(run == {CODE:#x} || run == {CODE + 1:#x}, "Invalid entry")
}}""")
    subprocess.run([tool("arm-none-eabi-g++"), "-std=c++17", "-Os", "-mcpu=cortex-m7", "-mthumb",
                    "-ffreestanding", "-fno-exceptions", "-fno-rtti", "-nostdlib", "-I", ROOT / "include",
                    "-DOPENOSC_GD32H737=1", f"-DOPENOSC_BOARD={board.model}", f"-DFIRST_INSTALL={int(first)}",
                    f"-DRESULT={RESULT}u", f"-DSTAGING={STAGING}u", f"-DBLOCK_BYTES={BLOCK}u",
                    ROOT / "tools/gd32_swd/loader.cpp", "-T", link, "-o", "loader.elf"], cwd=directory, check=True)
    subprocess.run([tool("arm-none-eabi-objcopy"), "-O", "binary", "loader.elf", "loader.bin"],
                   cwd=directory, check=True)
    if not 0 < (directory / "loader.bin").stat().st_size <= RESULT - CODE:
        raise ValueError("Invalid SWD loader size")


def plan(directory, parts, first):
    # All Tcl arguments are fixed names relative to the temporary working directory or integers.
    commands = ["init", "gd32h737_check", "reset halt", "gd32h737_check",
                # Freeze the watchdog during debugger halts (DBG_CTL4.FWDGT_HOLD).
                "mww 0xe00e1054 [expr {[read_memory 0xe00e1054 32 1] | 0x40000}]", "reg xpsr 0x01000000"]
    for base, data in parts:
        if len(data) < 16 or len(data) % 4:
            raise ValueError("Unaligned GD32 image")
        if first or base == gd32_install.BASE:
            expected = b"\xff" * len(data) if first else data
            name = f"check-{base:x}.bin"
            (directory / name).write_bytes(expected)
            commands.append(f"verify_image {name} {base:#x} bin")
    commands += [f"load_image loader.bin {CODE:#x} bin", f"verify_image loader.bin {CODE:#x} bin"]

    def program(address, data, commit):
        name = f"block-{address:x}-{int(commit)}.bin"
        (directory / name).write_bytes(data)
        commands.extend([f"load_image {name} {STAGING:#x} bin", f"verify_image {name} {STAGING:#x} bin",
                         f"mww {RESULT:#x} 0", f"reg msp {STAGING:#x}", f"reg r0 {address:#x}",
                         f"reg r1 {len(data)}", f"reg r2 {int(commit)}", f"resume {CODE:#x}", "wait_halt 15000",
                         f'if {{[read_memory {RESULT:#x} 32 1] != 1}} {{error "FMC failed at {address:#x}"}}',
                         f"verify_image {name} {address:#x} bin"])

    for base, data in parts:
        if not first and base == gd32_install.BASE:
            continue
        # Verify every block on the chip before making the image bootable.
        body = b"\xff" * 16 + data[16:]
        for offset in range(0, len(body), BLOCK):
            program(base + offset, body[offset:offset + BLOCK], False)
        program(base, data[:16], True)
    commands += ["reset run", "sleep 1000", "gd32h737_check", 'echo "GD32 SWD VERIFY OK"', "shutdown"]
    return "\n".join(commands) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", choices=("zt703s", "zt706s"))
    parser.add_argument("--host", required=True, help="Wireless SWD host or 127.0.0.1 for the BLE bridge")
    parser.add_argument("--images", type=Path, help="Directory with the extracted GD32 Recovery BIN and firmware OSC")
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--first-install", action="store_true", help="Blank MCU only. Install Recovery and application.")
    mode.add_argument("--application", action="store_true", help="Require a matching installed Recovery and update only the app.")
    args = parser.parse_args()
    board = board_config.gd32h737(board_config.load(args.board))
    build = ROOT / ".pio/build"
    boot = (args.images or build / (board.id + "_recovery")) / f"OpenOSC-Recovery-{board.name}.bin"
    app = (args.images or build / (board.id + "_firmware")) / package_image.image_name(board)
    try:
        parts = gd32_install.segments(boot.read_bytes(), app.read_bytes(), board)
        with TemporaryDirectory(prefix="openosc-swd-") as tmp:
            directory = Path(tmp)
            loader(directory, board, args.first_install)
            (directory / "install.tcl").write_text(plan(directory, parts, args.first_install))
            ocd = os.environ.get("OPENOSC_OPENOCD", "openocd")
            if os.path.dirname(ocd):
                ocd = str(Path(ocd).resolve())
            subprocess.run([ocd, "-f", CONFIG, "-c", "gdb port disabled", "-c", "cmsis-dap tcp min_timeout 12000",
                            "-f", "install.tcl"], cwd=directory, env={**os.environ, "OPENOSC_DAP_HOST": args.host}, check=True)
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
