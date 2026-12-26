#!/usr/bin/env python3
"""scripts/emulator.py: the board option, its build directories and what each build compiles. The compiler and
the emulator itself are stand-ins.

  python3 -m unittest discover -s scripts/tests
"""
import contextlib
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

if not sys.platform.startswith("linux"):
    raise unittest.SkipTest("the emulator runs on Linux")

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import emulator  # noqa: E402

MODULE = {"src/generator/module_wave.cpp", "src/generator/frame_codec.cpp"}


class Emulator(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.build = Path(folder.name) / "emulator"
        patcher = mock.patch.object(emulator, "BUILD", self.build)
        patcher.start()
        self.addCleanup(patcher.stop)

    def run_main(self, *argv):
        """Runs main() and returns the compiled sources with their commands, the link command and the program's."""
        compiled, others = {}, []

        def run(args, **kwargs):
            if "-c" in args:
                source = Path(args[args.index("-c") + 1])
                Path(args[args.index("-MF") + 1]).write_text(f"x.o: {source}\n")
                compiled[source.relative_to(ROOT).as_posix()] = args
            else:
                others.append(args)
            if "-o" in args:
                Path(args[args.index("-o") + 1]).write_bytes(b"")
            return subprocess.CompletedProcess(args, 0)
        with mock.patch.object(emulator.subprocess, "run", side_effect=run):
            self.assertEqual(emulator.main(list(argv)), 0)
        link, program = others
        return compiled, link, program

    def check(self, folder, board, result):
        compiled, link, program = result
        other = {"703": "706", "706": "703"}[board]
        for args in (*compiled.values(), link):
            self.assertIn(f"-DOPENOSC_BOARD={board}", args)
            self.assertNotIn(f"-DOPENOSC_BOARD={other}", args)
            self.assertTrue(Path(args[args.index("-o") + 1]).is_relative_to(folder))
        for name in link:
            if name.endswith(".o"):
                self.assertTrue(Path(name).is_relative_to(folder / "objects"))
        self.assertEqual(program[:3], [str(folder / "emulator"), "--shots", str(folder / "shots")])
        self.assertTrue((folder / "emulator").is_file() and (folder / "shots").is_dir())

    def test_default_is_the_zt703s(self):
        default = self.run_main()
        self.check(self.build, "703", default)
        self.assertIn("tools/emulator/main.cpp", default[0])
        self.assertFalse(MODULE & default[0].keys())
        self.assertEqual([path.name for path in self.build.parent.iterdir()], ["emulator"])
        # The same build as --board 703: nothing to compile again.
        compiled, link, program = self.run_main("--board", "703")
        self.assertEqual((compiled, link, program), ({}, default[1], default[2]))

    def test_zt706s(self):
        result = self.run_main("--board", "706", "--script", "2", "--shot", "a.png")
        self.check(self.build.with_name("emulator-706"), "706", result)
        self.assertLessEqual(MODULE, result[0].keys())
        self.assertEqual(result[2][3:], ["--script", "2", "--shot", str(Path("a.png").resolve())])
        self.assertFalse(self.build.exists())

    def test_switching_keeps_both_builds(self):
        first = self.run_main("--board", "703")[0]
        second = self.run_main("--board", "706")[0]
        self.assertEqual(second.keys() - first.keys(), MODULE)
        self.assertFalse(first.keys() - second.keys())
        for board in ("703", "706", "703"):
            self.assertEqual(self.run_main("--board", board)[0], {})

    def test_unknown_board(self):
        for argv in (["--board", "707"], ["--board", "ZT706S"], ["--board", ""], ["--board"]):
            error = io.StringIO()
            with self.subTest(argv), mock.patch.object(emulator.subprocess, "run") as run, \
                    contextlib.redirect_stderr(error), self.assertRaises(SystemExit) as stop:
                emulator.main(argv)
            self.assertEqual(stop.exception.code, 2)
            self.assertIn("--board", error.getvalue())
            run.assert_not_called()
        self.assertEqual(list(self.build.parent.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
