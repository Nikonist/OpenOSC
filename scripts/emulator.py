#!/usr/bin/env python3
"""Desktop emulator for the ZT703S and ZT706S multimeter and scope screens on Linux or macOS with X11.
Builds with gcc, g++ (Apple Clang on macOS) and the libX11 development headers, including for headless use.
On macOS the window needs XQuartz, which also has libX11. With pkg-config, libX11 can come from Homebrew or MacPorts.
It uses the firmware's views and the same source lists as scripts/test_ui_screens.py.
The multimeter has the ranges and the bar graph scale of the board. Each board has its own build directory.
The preview does not display or validate the device's external BMP icons.

  python3 scripts/emulator.py                           # build the ZT703S screens and open the window
  python3 scripts/emulator.py --board 706               # the ZT706S screens
  python3 scripts/emulator.py --dump-theme my.json      # write the stock theme.json to start from
  python3 scripts/emulator.py --theme my.json           # use my.json, reloaded every time it is saved
  python3 scripts/emulator.py --script m,h --shot a.png # headless: apply keys, write the screen, no window

Keys: m scope/meter, F1-F4 (or 1-4) meter function, Up/Down value (scope: CH1 frequency), o OL,
h HOLD, d meter display, f digits face, b bar graph, a statistics (both off: large reading),
j jitter, r restart the statistics, l language, t reload theme, q quit,
s screenshot (build/emulator/shots, for the ZT706S build/emulator-706/shots).
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import fcntl
from functools import cache
import hashlib
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import cmsis_dsp  # noqa: E402
import ui_sources  # noqa: E402

BUILD = ROOT / "build/emulator"
XQUARTZ = Path("/opt/X11")
DEFAULT_BOARD = "703"
FLAGS = ["-O1", "-g", "-DLV_CONF_INCLUDE_SIMPLE=1", "-DOPENOSC_TEXT_DIAGNOSTICS=1",
         "-Itest/support", "-Ivendor/lvgl", "-Iinclude", "-Ivendor/arduinojson/src", f"-I{cmsis_dsp.INCLUDE}",
         "-Ivendor/cmsis", *[f"-D{d}" for d in cmsis_dsp.DEFINES]]
CC = ["gcc", "-std=c99", *FLAGS]
CXX = ["g++", "-std=c++17", "-Wall", "-Wextra", *FLAGS]

# theme.json: the firmware's parser, encoder and migration, and the JSON helpers they use.
THEME = ["src/settings/theme_parser.cpp", "src/settings/theme_json.cpp", "src/settings/theme_migration.cpp",
         "src/settings/json_workspace.cpp", "src/settings/json_input.cpp", "src/settings/plot_json.cpp",
         "src/settings/plot_parser.cpp"]


def build_directory(board):
    """The views differ by OPENOSC_BOARD, so each board keeps its own objects, binary and screenshots."""
    return BUILD if board == DEFAULT_BOARD else BUILD.with_name(f"{BUILD.name}-{board}")


def flag_words(text):
    """The flags pkg-config printed. A space in a path is escaped if the .pc file quotes the path, and bare if not."""
    words = []
    for word in shlex.split(text):
        if words and not word.startswith("-") and words[-1].startswith(("-I", "-L")):
            words[-1] += f" {word}"
        else:
            words.append(word)
    return words


def x11_flags():
    """The compile and the link flags of libX11: from pkg-config, else XQuartz's own folder, else the default paths."""
    try:
        return tuple(flag_words(subprocess.run(["pkg-config", option, "x11"], capture_output=True, text=True,
                                               check=True).stdout) for option in ("--cflags", "--libs"))
    except (OSError, subprocess.CalledProcessError):
        if XQUARTZ.is_dir():
            return [f"-I{XQUARTZ}/include"], [f"-L{XQUARTZ}/lib", "-lX11"]
        return [], ["-lX11"]


@cache
def dependency_time(name):
    path = re.sub(r"\\(.)", r"\1", name).replace("$$", "$")
    try:
        return os.stat(os.path.join(ROOT, path)).st_mtime_ns
    except FileNotFoundError:
        return None


def plan_object(build, command, source):
    """Locate an object and decide if its source, headers or compile flags changed."""
    source = Path(source) if Path(source).is_absolute() else ROOT / source
    output = build / "objects" / source.relative_to(ROOT).with_suffix(".o")
    depends, stamp = output.with_suffix(".d"), output.with_suffix(".cmd")
    digest = hashlib.sha256("\0".join(command).encode()).hexdigest()
    if output.exists() and depends.exists() and stamp.exists() and stamp.read_text() == digest:
        built = output.stat().st_mtime_ns
        dependencies = depends.read_text().replace("\\\n", " ").split(":", 1)[1]
        inputs = re.findall(r"(?:\\.|[^\s\\])+", dependencies)
        if all((changed := dependency_time(name)) is not None and changed <= built for name in inputs):
            return output, None
    return output, (command, source, output, depends, stamp, digest)


def compile_object(job):
    command, source, output, depends, stamp, digest = job
    output.parent.mkdir(parents=True, exist_ok=True)
    stamp.unlink(missing_ok=True)
    subprocess.run([*command, "-MMD", "-MF", str(depends), "-c", str(source), "-o", str(output)], cwd=ROOT, check=True)
    stamp.write_text(digest)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--board", choices=sorted(ui_sources.BOARDS), default=DEFAULT_BOARD,
                        help="instrument to show: 703 (ZT703S, default) or 706 (ZT706S)")
    parser.add_argument("--theme", help="theme.json to use; reloaded whenever the file is saved")
    output = parser.add_mutually_exclusive_group()
    output.add_argument("--dump-theme", help="write the stock theme.json to this path and exit")
    parser.add_argument("--script", help="comma-separated keys to apply headless")
    output.add_argument("--shot", help="write the screen to this PNG after --script, without a window")
    args = parser.parse_args(argv)
    if args.script is not None and not args.shot:
        parser.error("--script requires --shot")
    if args.dump_theme and args.theme:
        parser.error("--dump-theme writes the stock theme and cannot be combined with --theme")
    build = build_directory(args.board)
    x11_compile, x11_link = x11_flags()
    cc, cxx = ([*command, f"-DOPENOSC_BOARD={args.board}"] for command in (CC, [*CXX, *x11_compile]))
    c_sources = ui_sources.lvgl(ROOT) + list(cmsis_dsp.SOURCES)
    cpp_sources = ([ROOT / "tools/emulator/main.cpp"] + ui_sources.ui(ROOT) + ui_sources.COMMON + ui_sources.RESULTS
                   + [s for s in THEME if s not in ui_sources.COMMON] + ui_sources.BOARDS[args.board])
    build.mkdir(parents=True, exist_ok=True)
    binary = build / "emulator"
    with (build / "build.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        dependency_time.cache_clear()
        plans = [plan_object(build, command, source) for command, sources in ((cc, c_sources), (cxx, cpp_sources))
                 for source in sources]
        with ThreadPoolExecutor() as pool:
            list(pool.map(compile_object, (job for _, job in plans if job)))
        objects = [output for output, _ in plans]
        linked = binary.with_suffix(".tmp")
        subprocess.run([*cxx, *map(str, objects), *x11_link, "-lm", "-o", str(linked)], cwd=ROOT, check=True)
        linked.replace(binary)
    shots = build / "shots"
    shots.mkdir(parents=True, exist_ok=True)
    command = [str(binary), "--shots", str(shots)]
    if args.dump_theme:
        command += ["--dump-theme", str(Path(args.dump_theme).resolve())]
    if args.theme:
        command += ["--theme", str(Path(args.theme).resolve())]
    if args.shot:
        command += ["--script", args.script or "", "--shot", str(Path(args.shot).resolve())]
    return subprocess.run(command, cwd=ROOT).returncode


if __name__ == "__main__":
    sys.exit(main())
