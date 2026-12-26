#!/usr/bin/env python3
"""scripts/emulator.py: the board option, its build directories, what each build compiles and where libX11 comes
from. The compiler and the emulator itself are stand-ins.

  python3 -m unittest discover -s scripts/tests
"""
import contextlib
import io
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

if sys.platform not in ("linux", "darwin"):
    raise unittest.SkipTest("the emulator runs on Linux and macOS")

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

    def run_main(self, *argv, x11=([], ["-lX11"])):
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
        with mock.patch.object(emulator.subprocess, "run", side_effect=run), \
                mock.patch.object(emulator, "x11_flags", return_value=x11):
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

    def test_x11_flags_in_the_commands(self):
        for board in ("703", "706"):
            compiled, link, _ = self.run_main("--board", board, x11=(["-I/My X11/include"], ["-L/My X11/lib", "-lX11"]))
            self.assertIn("-I/My X11/include", compiled["tools/emulator/main.cpp"])
            self.assertFalse([name for name, args in compiled.items() if name.endswith(".c") and "-I/My X11/include" in args])
            libraries = link.index("-L/My X11/lib")
            self.assertEqual(link[libraries:libraries + 3], ["-L/My X11/lib", "-lX11", "-lm"])
            self.assertTrue(link[libraries - 1].endswith(".o"))


class X11Flags(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def without_pkg_config(self, xquartz, **run):
        with mock.patch.object(emulator, "XQUARTZ", xquartz), mock.patch.object(emulator.subprocess, "run", **run):
            return emulator.x11_flags()

    def test_fallback(self):
        failures = (FileNotFoundError("pkg-config"), PermissionError("pkg-config"),
                    subprocess.CalledProcessError(1, "pkg-config"))
        for failure in failures:
            with self.subTest(failure):
                self.assertEqual(self.without_pkg_config(self.root / "none", side_effect=failure), ([], ["-lX11"]))
                self.assertEqual(self.without_pkg_config(self.root, side_effect=failure),
                                 ([f"-I{self.root}/include"], [f"-L{self.root}/lib", "-lX11"]))
        # The compile flags are known, the link flags are not: neither is used.
        half = (subprocess.CompletedProcess([], 0, "-I/half\n"), subprocess.CalledProcessError(1, "pkg-config"))
        self.assertEqual(self.without_pkg_config(self.root / "none", side_effect=half), ([], ["-lX11"]))

    def test_flag_words(self):
        for text, words in (("\n", []), ("-lX11 \n", ["-lX11"]),
                            ("-I/a/include -I/b/include\n", ["-I/a/include", "-I/b/include"]),
                            ("-L/My\\ X11/lib -lX11", ["-L/My X11/lib", "-lX11"]),
                            ("-L/My own X11/lib -lX11", ["-L/My own X11/lib", "-lX11"]),
                            ("-lX11 -framework Cocoa", ["-lX11", "-framework", "Cocoa"])):
            with self.subTest(text):
                self.assertEqual(emulator.flag_words(text), words)

    @unittest.skipUnless(shutil.which("pkg-config"), "needs pkg-config")
    def test_pkg_config(self):
        for folder in ("X11", "My X11"):
            for quote in ("", '"'):
                prefix = self.root / folder
                (self.root / "x11.pc").write_text(
                    f"prefix={prefix}\nName: X11\nDescription: libX11\nVersion: 1\n"
                    f"Cflags: {quote}-I${{prefix}}/include{quote}\nLibs: {quote}-L${{prefix}}/lib{quote} -lX11\n")
                with self.subTest(folder=folder, quote=quote), mock.patch.dict(os.environ, PKG_CONFIG_PATH=str(self.root)):
                    self.assertEqual(emulator.x11_flags(), ([f"-I{prefix}/include"], [f"-L{prefix}/lib", "-lX11"]))


if __name__ == "__main__":
    unittest.main()
