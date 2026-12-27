#!/usr/bin/env python3
"""The boot credits: the firmware's renderer (include/openosc/display/boot_credits.hpp) with the tables
scripts/boot_splash.py generates draws the same pixels as compose() for the same names. Needs g++.

  python3 -m unittest discover -s scripts/tests
"""
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import boot_splash as splash  # noqa: E402

ASSETS = ROOT / "config/boot_splash"
FONT = splash.credit_font(ASSETS)
IMAGE = struct.Struct(f"<{splash.WIDTH * splash.HEIGHT}H")
SEEDS = (0x7531C201, 0x26CA21DF, 0x31415926)
DRIVER = r"""
#include "openosc/display/boot_splash.hpp"
#include "openosc/display/boot_credits.hpp"
#include "boot_splash_images.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>
int main(int argc, char **argv) {
    using namespace openosc::boot_splash;
    static uint16_t panels[320 * 240], pixels[320 * 240];
    if (std::fread(panels, sizeof panels, 1, stdin) != 1) return 1;
    for (int i = 1; i < argc; ++i) {
        uint32_t seed = std::strtoul(argv[i], nullptr, 10);
        std::copy(std::begin(panels), std::end(panels), pixels);
        for (const auto &group : Credits)
            drawCredits<CreditSlots>(group, pixels, seed, CreditColumns, CreditColumnWidth, CreditRowStride);
        if (std::fwrite(pixels, sizeof pixels, 1, stdout) != 1) return 1;
    }
}
"""


def shuffled(credits, seed):
    """The order drawCredits() gives the names, one random word for each."""
    ordered = []
    for names in credits:
        left, group = list(names), []
        while left:
            seed ^= seed << 13 & 0xFFFFFFFF
            seed ^= seed >> 17
            seed ^= seed << 5 & 0xFFFFFFFF
            pick = seed * len(left) >> 32
            group.append(left[pick])
            left[pick] = left[-1]
            left.pop()
        ordered.append(group)
    return ordered


def names_of(characters):
    """Names that show all the characters, none of them shortened, for both lists."""
    names, name = [], ""
    for char in characters:
        if name and splash.fitted(name + char, FONT) != name + char:
            names.append(name)
            name = ""
        name += char
    names.append(name)
    return names[:16], names[16:]


class BootCredits(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        (self.root / "config").mkdir()
        (self.root / "config/boot_splash").symlink_to(ASSETS, target_is_directory=True)

    def generate(self, contributors, donors):
        path = self.root / "config/boot_credits.json"
        path.write_text(json.dumps({"contributors": contributors, "donors": donors}), encoding="utf-8")
        header = self.root / "boot_splash_images.hpp"
        splash.generate(self.root, header, True)
        return splash.load_credits(path), header.read_text(encoding="utf-8")

    def drawn_like_composed(self, contributors, donors):
        credits, header = self.generate(contributors, donors)
        program = self.root / "credits"
        subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-fsanitize=address,undefined",
                        f"-I{ROOT / 'include'}", f"-I{self.root}", "-x", "c++", "-", "-o", str(program)],
                       input=DRIVER.encode(), check=True)
        panels = IMAGE.pack(*splash.compose(ASSETS, ((), ())))
        frames = subprocess.run([program, *map(str, SEEDS)], input=panels, stdout=subprocess.PIPE, check=True).stdout
        self.assertEqual(len(SEEDS) * IMAGE.size, len(frames))
        for i, seed in enumerate(SEEDS):
            expected = IMAGE.pack(*splash.compose(ASSETS, shuffled(credits, seed)))
            self.assertTrue(expected == frames[i * IMAGE.size:(i + 1) * IMAGE.size], f"seed {seed:#x}")
        return header

    def test_current_names(self):
        names = json.loads((ROOT / "config/boot_credits.json").read_text(encoding="utf-8"))
        self.drawn_like_composed(names["contributors"], names["donors"])

    def test_every_character_of_the_font(self):
        # The narrowest ones first: more than 256 of them fit in one set of names and need wider indices.
        characters = sorted((char for char in FONT if not char.isspace()), key=lambda char: (FONT[char][0], char))
        fit = 300
        header = self.drawn_like_composed(*names_of(characters[:fit]))
        self.assertIn("CreditGroup<uint16_t>", header)
        header = self.drawn_like_composed(*names_of(characters[fit:]))
        self.assertIn("CreditGroup<uint8_t>", header)

    def test_spaces_wide_names_and_an_empty_list(self):
        self.drawn_like_composed([], ["Timo T.", "a\u00a0b\u00adc", "WWWWWWWWWWWW", "llllllllllllllllllllllllllll", "A\u030angstro\u0308m"])
        self.assertNotIn("CreditFont", self.drawn_like_composed([], []))

    def test_only_names_wider_than_a_slot_are_shortened(self):
        for name, shown in (("n" * 10, "n" * 10), ("n" * 11, "n" * 8 + "…"), ("W" * 12, "W" * 5 + "…")):
            self.assertEqual(shown, splash.fitted(name, FONT))

    def test_soft_hyphens_take_no_flash(self):
        hyphen = "\u00ad"
        long = "A" + hyphen * 65536 + "B"
        self.assertEqual("AB", splash.stored(long, FONT))
        self.assertEqual(hyphen, splash.stored(hyphen * 3, FONT))
        self.assertEqual("W" * 5 + "…", splash.stored(("W" + hyphen) * 12, FONT))
        header = self.drawn_like_composed([long, hyphen * 3, "n", ("W" + hyphen) * 12], [hyphen])
        self.assertIn("CreditStarts + 0, 27857, 4}", header)  # The invisible names keep their places.
        self.assertIn("CreditStarts + 4, 28013, 1}", header)
        self.drawn_like_composed([hyphen], [])  # No table is empty.
        with self.assertRaisesRegex(ValueError, r"unsupported character U\+0416"):
            self.generate(["A" + hyphen + "Ж"], [])

    def test_each_character_is_stored_once(self):
        _, header = self.generate(["Anna", "Hanna"], ["Nathan"])
        records = re.search(r"CreditGlyphs\[\] = \{\n(.*?)\};", header, re.DOTALL).group(1).splitlines()
        self.assertEqual(len(set("AnnaHannaNathan")), len(records))

    def test_unsupported_character(self):
        with self.assertRaisesRegex(ValueError, r"unsupported character U\+0416"):
            self.generate(["Ж"], [])


if __name__ == "__main__":
    unittest.main()
