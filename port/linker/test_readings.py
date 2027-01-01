"""Run python3 -B port/linker/test_readings.py for the link's readers and diagnostics."""

import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

PORT_FOLDER = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(PORT_FOLDER), str(PORT_FOLDER / "link")]
from linker import linux_names as bridge
from linker.compiler_errors import first_error
from linker.definitions import find_duplicates
from linker.fault_report import runtime_overflow_words
from linker.names import other_variant
from linker.objects import Symbols, read_elf_object
from linker.run_files import traced_files
from linker.source_index import SourceIndex
from linker.windows_objects import windows_map_symbols


class Readings(unittest.TestCase):
    def setUp(self):
        """Keep each listing in a fresh folder under build."""
        build = PORT_FOLDER.parent / "build"
        build.mkdir(exist_ok=True)
        folder = tempfile.TemporaryDirectory(dir=build)
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.file = self.root / "listing"

    def test_stack_pointer_within_page(self):
        """Measure from the exact pointer even when the fault is on its page."""
        row = dict(thread=4, main=False, ip=0x20000, address=0x1103c, esp=0x11040, low=None)
        self.assertIn("4 bytes below", runtime_overflow_words(row))

    def test_source_path(self):
        """A colon can be part of the compiler's file name."""
        self.assertEqual(first_error("file:name.c:3:1: error: msg"), ("file:name.c", 3, "msg"))

    def test_weak_function_pointer(self):
        """Reading the name must preserve a weak object's size conflict."""
        name = "?callback@@3P6AXXZA"
        symbols = Symbols({"a": [(name, "V", 4)], "b": [(name, "V", 8)]})
        for plain in ({}, {name: "void (__cdecl *callback)(void)"}):
            self.assertEqual(len(find_duplicates(SimpleNamespace(symbols=symbols, plain=plain))), 1)

    def test_base_line(self):
        """The line of the blank before a class is too early."""
        text = "int x;\n\nstruct A : virtual B {};"
        self.assertEqual(text[:bridge.VIRTUAL_BASE_RE.search(text).start()].count("\n"), 2)

    def test_short_classification(self):
        """A new label ends the previous record even if a word is missing."""
        self.file.write_text("port_link_abi_check_0:\n.long 5\n.long 8\n.long 0\n"
                             "port_link_abi_check_1:\n.long 5\n.long 4\n.long 0\n.long 1\n")
        got = bridge.Bridge.read_check(None, self.file, "a", ["x", "y"])
        self.assertEqual(got["x"][1], "not classified")
        self.assertEqual(got["y"][1], [5, 4, 0, 1])

    def test_data_survives_assembly_failure(self):
        """Only the jump depends on the assembler."""
        b = bridge.Bridge.__new__(bridge.Bridge)
        b.folder, b.tables, b.aside, b.jumps = self.root, [], {}, [("f", "g")]
        b.data = {"a": "b"}
        b.rows = {"b": bridge.Row("b", "b", "a", bridge.CC_NAMES[bridge.CC_DATA], status="bridged"),
                  "f": bridge.Row("f", "f", "g", status="bridged")}
        with patch.object(bridge, "assemble_command", return_value=["as"]), \
                patch.object(bridge, "run", return_value=SimpleNamespace(returncode=1, stderr="error: failed")):
            b.assemble()
        self.assertEqual(b.rows["b"].status, "bridged")
        self.assertNotEqual(b.rows["f"].status, "bridged")

    def test_variant(self):
        """Change the variant of a constructor while leaving ordinary identifiers alone."""
        self.assertEqual(other_variant("_ZN1AC1Ev"), "_ZN1AC2Ev")
        for parameter in ("3C1E", "3C2E", "4xC1E"):
            with self.subTest(parameter=parameter):
                self.assertEqual(other_variant("_ZN1AC2E" + parameter), "_ZN1AC1E" + parameter)
        for name in ("_Z4aC1Ev", "_ZN1A3aC1Ev"):
            with self.subTest(name=name):
                self.assertIsNone(other_variant(name))

    def test_short_object(self):
        """Try every truncation from the magic through the last byte of the header."""
        for length in range(4, 52):
            self.file.write_bytes(b"\x7fELF\x01\x01".ljust(52, b"\0")[:length])
            self.assertIsNone(read_elf_object(self.file))

    @patch.dict("os.environ", clear=True)
    def test_relative_trace(self):
        """The run folder is the child's working directory."""
        self.file.write_text('123 openat(AT_FDCWD, "root/d/file", O_RDONLY) = 4\n')
        link = self.root / "link"
        link.symlink_to(self.root, target_is_directory=True)
        rows, other = traced_files(link / self.file.name, link / "run" / "root")
        self.assertEqual((other, [r[:2] for r in rows]), (0, [("d", "file")]))

    @patch.dict("os.environ", clear=True)
    def test_custom_root_does_not_move_the_child(self):
        """A custom drive root changes the mapping alone."""
        self.file.write_text('123 openat(AT_FDCWD, "root/d/file", O_RDONLY) = 4\n')
        self.assertEqual(traced_files(self.file, self.root / "root"), ([], 1))

    def test_declarations(self):
        """Check the linkage and full type of each affected declaration."""
        for source, name, kind in (("int *const p = 0, q = 1;", "q", "int q"),
                                   ("extern int (*fp)() = 0;", "fp", "int (*fp)()"),
                                   ("void (*f)(int), (*g)(int);", "g", "void (*g)(int)"),
                                   ("void *(*f)(int), (*g)(int);", "g", "void (*g)(int)"),
                                   ("void (*f)(int), *(*g)(int);", "g", "void *(*g)(int)"),
                                   ("void (*handlers[4])(int);", "handlers", "void (*handlers[4])(int)"),
                                   ("void (**fp)(int);", "fp", "void (**fp)(int)"),
                                   ("struct S { int x; } (*fp)(int);", "fp", "struct S {} (*fp)(int)")):
            with self.subTest(name=name):
                index = SourceIndex()
                index.scan_file("a.cpp", source)
                self.assertTrue(index.defs[name])
                self.assertNotIn("void", index.decls)
                self.assertEqual(tuple(index.defs[name][0])[-2:], ("external", kind))

        index = SourceIndex()
        index.scan_file("a.cpp", "int (*const fp)() = 0;")
        self.assertEqual(tuple(index.defs["fp"][0])[-2:], ("internal", "int (*const fp)()"))

    def test_section_length_and_symbol(self):
        """Even a symbol that looks like a section length can name data."""
        for name in ("_endsH", "ABCH"):
            self.file.write_text("0002:00000000 00000004H .data DATA\n0002:00000000 %s 00402000 example.obj\n" % name)
            self.assertEqual(list(windows_map_symbols(self.file)), [(0x402000, name, "example.obj", True)])


if __name__ == "__main__":
    unittest.main()
