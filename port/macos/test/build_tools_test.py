#!/usr/bin/env python3
"""Check Mac build decisions without an Apple SDK. Run python3 -B port/macos/test/build_tools_test.py.

Use small symbol lists and source trees. Stand in for the Mac tools at the command boundary
and check the generated files, diagnostics and order of calls.
"""
from concurrent.futures import ThreadPoolExecutor
import contextlib
import importlib.util
import io
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

MAC = Path(__file__).resolve().parents[1]
ROOT = MAC.parents[1]


def load(script):
    """Load one script without running its main function."""
    spec = importlib.util.spec_from_file_location("mac_tool", MAC / script)
    tool = importlib.util.module_from_spec(spec)
    with patch("subprocess.check_output", return_value="sdk"):
        spec.loader.exec_module(tool)
    return tool


class BuildTools(unittest.TestCase):
    def setUp(self):
        (ROOT / "build").mkdir(exist_ok=True)
        folder = tempfile.TemporaryDirectory(dir=ROOT / "build")
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.out = self.root / "build/port/macos"
        self.out.mkdir(parents=True)
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(ROOT)

    def test_shared_link_script(self):
        """The image and loader both read the PC link's file list, with the loader taking only host C files."""
        host, game = load("build_host.py"), load("link_game.py")
        (self.out / "objects.rsp").touch()
        (self.out / "guest_bias.dylib").touch()
        with patch.dict(os.environ):
            tools = game.load_build_tools(self.out, self.out)
        sources = tools.link.port_link_files()
        self.assertIn("port/runtime/memory.c", sources)
        self.assertIn("port/runtime/input.c", sources)
        self.assertEqual(host.port_files(), [s for s in sources if s.endswith(".c") and not host.LEFT_OUT.search(s)])

    def test_vertex_program(self):
        """The game's built-in vertex program comes from its source, with every word that the array declares."""
        gfx = load("graphics/build.py")
        gfx.OUT = self.out
        gfx.write_game_program()
        text = (self.out / "game_program.h").read_text()
        declared = re.search(r"game_program\[(\d+)\]", text)
        self.assertGreater(int(declared.group(1)), 0)
        self.assertEqual(len(re.findall(r"0x[0-9a-fA-F]+", text)), int(declared.group(1)))

    def test_loader(self):
        host = load("build_host.py")
        host.ROOT = self.root
        (self.root / "port/macos/host").mkdir(parents=True)
        (self.root / "port/macos/host/compat.c").touch()
        host.port_files = lambda: ["port/sound/sample.c"]
        (self.out / "stand_ins.txt").write_text("z ?a~b cos missing z\n")
        commands = []

        def run(cmd, **options):
            commands.append(cmd)
            output = ""
            if cmd[0].endswith("llvm-nm"):
                output = ("z T\n_host_z T\n?a@b D\n" if "-g" in cmd else
                          "?a~b T 10\n?var D ff\n?ignore U\nplain T 50\n")
            return subprocess.CompletedProcess(cmd, 0, output, "many-arguments host_z\nmany-arguments hidden\n")

        for silent in (False, True):
            commands.clear()
            log = io.StringIO()
            with patch.object(sys, "argv", ["build_host.py"] + (["--silent"] if silent else [])), \
                    patch.dict(os.environ), patch("subprocess.run", run), contextlib.redirect_stdout(log):
                host.main()
            obj = self.out / ("host-silent" if silent else "host")
            self.assertEqual((self.out / "image_variables.txt").read_text(), "?var 255\n")
            self.assertEqual((self.out / "lacking.txt").read_text(), "missing\n")
            table = (obj / "table.c").read_text()
            self.assertEqual([line.split('"')[1] for line in table.splitlines() if "__asm__" in line],
                             ["_host_z", "?a@b", "_cos", "_host_z"])
            self.assertTrue(table.endswith("    {0, 0},\n};\n"))
            self.assertEqual(log.getvalue(), "4 Mac functions handed to the image, 1 names still lacking\n"
                             "with more than eight arguments: host_z\n")
            wrappers = next(cmd for cmd in commands if "port/macos/host/compat.c" in cmd)
            self.assertIn("-fpass-plugin=" + str(self.out / "host_bias.dylib"), wrappers)
            self.assertNotIn("-include", wrappers)
            self.assertIn(str(obj / "table.o"), commands[-1])
            self.assertEqual("CoreAudio" in commands[-1], not silent)
            self.assertEqual(commands[-1][-1], str(self.out / ("loader-silent" if silent else "loader")))

    def test_loader_link_failure(self):
        host = load("build_host.py")
        host.ROOT = self.root
        host.port_files = lambda: []
        (self.out / "stand_ins.txt").write_text("")

        def run(cmd, **options):
            if cmd[-1] == str(self.out / "loader"):
                return subprocess.CompletedProcess(cmd, 1, "", '"_z", referenced from\n"_a", referenced from')
            return subprocess.CompletedProcess(cmd, 0, "", "")

        log = io.StringIO()
        with patch.object(sys, "argv", ["build_host.py"]), patch.dict(os.environ), patch("subprocess.run", run), \
                contextlib.redirect_stdout(log), self.assertRaises(SystemExit) as failed:
            host.main()
        self.assertEqual(failed.exception.code, 1)
        self.assertEqual(log.getvalue(), "the program does not link; names it lacks:\n_z _a\n")
        self.assertFalse((self.out / "lacking.txt").exists())

    def test_game_symbols(self):
        game = load("link_game.py")
        aside = self.out / "aside"
        aside.mkdir()
        (aside / "00001_a.o").touch()
        (self.out / "objects.rsp").write_text("00001_a.o 123_b.o b.o\n")
        sources = game.CompiledSources({"b": "b.cpp", "a": "a.cpp"}, {}, set())
        with contextlib.redirect_stdout(io.StringIO()):
            objects = game.collect_objects(self.out, self.out, self.root, sources)
        self.assertEqual([p.stem for p in objects], ["a", "b", "strings"])
        a, b = objects[:2]
        tables = {a: [("strong", "T"), ("weak", "W")], b: [("strong", "D"), ("weak", "C")]}
        weak = {}
        game.mark_duplicates(self.out, objects, tables, game.index_definitions(tables), weak)
        self.assertEqual(weak, {a: ["strong"]})
        game.read_symbols = lambda obj: [("x", "U"), ("x", "w"), ("y", "U"), ("y", "V")]
        with ThreadPoolExecutor(1) as pool:
            missing, data, places = game.find_missing_symbols(pool, [a], [])
        self.assertEqual((missing, data), (["x"], []))
        expected_shared_spacing_bytes = 4096
        self.assertEqual(places["D3D__RenderState"] - places["D3D__pDevice"], expected_shared_spacing_bytes)

    def test_bundle_libraries(self):
        """Visit roots in stack order and copy a shared dependency just once."""
        bundle = load("bundle.py")
        first, second, shared = [self.root / name for name in ("first", "second", "shared")]
        for source in (first, second, shared):
            source.write_text(source.name)
        bundle.roots = lambda: {"one": first, "two": second}
        bundle.links = lambda source: ([], []) if source == shared else (["@loader_path/shared"], [])
        copied = []
        bundle.run = lambda *cmd: copied.append(cmd[-1].name)
        files = bundle.copy_libraries(self.root / "Frameworks")
        self.assertEqual(copied, ["two", "shared", "one"])
        self.assertEqual([file.read_text() for file in files], ["first", "shared", "second"])

    def test_bundle_compilers(self):
        bundle = load("bundle.py")
        bundle.ROOT = self.root
        (self.out / "loader").write_bytes(b"HALO2_PORT_MACOS_LIBRARIES")
        (self.out / "game.elf").touch()
        bundle.copy_libraries = lambda folder: []
        bundle.lowest_system = lambda files: "14.1"
        bundle.icon = lambda *args: None
        commands = []
        bundle.run = lambda *cmd: commands.append(cmd)
        with patch.object(sys, "argv", ["bundle.py"]), contextlib.redirect_stdout(io.StringIO()):
            bundle.main()
        compiles = [cmd for cmd in commands if cmd[0] == "xcrun"]
        self.assertEqual([(cmd[-3].name, cmd[-1].name) for cmd in compiles],
                         [("stub.c", bundle.NAME), ("xiso.c", "xiso")])
        self.assertEqual(compiles[0][:-3], compiles[1][:-3])
        self.assertIn("-mmacosx-version-min=14.1", compiles[0])

    def test_graphics_trials_and_modes(self):
        gfx = load("graphics/build.py")
        gfx.ROOT, gfx.OUT = self.root, self.out
        for name in ("graphics", "platform", "macos"):
            (self.root / "port" / name).mkdir(parents=True)
        shutil.copytree(MAC / "pass", self.root / "port/macos/pass")
        (self.root / "port/platform/game_address.h").write_text("#if defined(__aarch64__)\n#endif\n")
        for name in ("merge", "bad", "levels"):
            (self.root / "port/graphics" / (name + "_test.cpp")).touch()
        (self.root / "port/graphics/helper.cpp").touch()
        self.assertEqual(gfx.game_test_sources(), [Path("port/graphics") / (name + "_test.cpp")
                                                   for name in ("bad", "levels", "merge")])

        def build_pass(cmd):
            if cmd[0].endswith("clang++"):
                source = Path(cmd[-3])
                self.assertEqual(source, self.root / "port/macos/pass/host_bias.cpp")
                self.assertTrue(source.with_name("shared.h").is_file())
            return subprocess.CompletedProcess(cmd, 0, "", "")

        gfx.run = build_pass
        gfx.build_device = lambda *args: "device.a"
        gfx.defined = lambda library: ["D3DTest", "unrelated"]
        gfx.write_game_program = lambda: None
        tried, runs = [], []

        def compile_test(log, where, tests, library, flags):
            (cmd, src), = tests
            header = next(Path(c[2:]) / "string.h" for c in cmd if c.startswith("-I") and
                          (Path(c[2:]) / "string.h").is_file())
            text = header.read_text()
            tried.append(("memcmp" in text, "memset" in text))
            if src.stem == "bad_test" or "memcmp" not in text:
                log.append("failure %d" % len(tried))
                return []
            return [(src, src.stem)]

        gfx.build_tests = compile_test
        gfx.run_test = lambda log, label, exe, args, **env: runs.append((label, args, env))
        log = []
        gfx.translated(log)
        self.assertIn("#if 0", (self.out / "bias/platform/game_address.h").read_text())
        self.assertEqual(tried, [(False, False), (True, False), (True, True), (False, True)] +
                         [(False, False), (True, False)] * 2)
        self.assertEqual((self.out / "bias/aliases.txt").read_text(), "D3DTest _D3DTest\n")
        self.assertEqual(log, ["failure 4", "lp64+bias: 2 game-style test programs built",
                               "== vulkan-check again with MVK_CONFIG_FAST_MATH_ENABLED=0"])
        self.assertEqual([label for label, args, env in runs], [
            "levels_test (software)", "levels_test (vulkan)", "merge_test (software)", "merge_test (vulkan)",
            "merge_test (vulkan-check)", "merge_test (vulkan-check, no fast math)"])
        self.assertEqual(runs[0][1:], (["levels", "2"], {}))
        self.assertEqual(runs[-2][2], dict(HALO2_PORT_RASTER_THREADS="4", HALO2_PORT_VULKAN_TEXTURE_ROOM="256",
                                           HALO2_PORT_GRAPHICS="vulkan", HALO2_PORT_GRAPHICS_CHECK="1"))
        self.assertEqual(runs[-1][2], dict(runs[-2][2], MVK_CONFIG_FAST_MATH_ENABLED="0"))

        gfx.run = lambda cmd: subprocess.CompletedProcess(cmd, 1, "", "compiler error")
        log.clear()
        runs.clear()
        gfx.translated(log)
        self.assertEqual(log, ["the pass did not build: compiler error"])
        self.assertEqual(runs, [])


if __name__ == "__main__":
    unittest.main()
