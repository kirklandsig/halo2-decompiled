#!/usr/bin/env python3
"""Check the link's object readers, loop walk and inputs to the object comparison.

    python3 port/link/object_readers_test.py
"""

import struct
import tempfile
import unittest
from pathlib import Path

import object_files
import loops
import past
import same_objects_test
import whole


def linux_object(*tables):
    """Make a 32-bit ELF object with one global and the requested kinds of symbol tables."""
    data_section, string_table = 1, 2
    header = bytearray(whole.ELF_HEADER_SIZE)
    header[:7] = b"\x7fELF\x01\x01\x01"
    names = b"\0a\xff\0"
    symbols = bytes(whole.ELF_SYMBOL.size) + whole.ELF_SYMBOL.pack(1, 0, 4, object_files.ELF_GLOBAL_OBJECT, 0, data_section)
    # A head has whole.ElfSection's fields: title, kind, flags, address, start, length, link, of, alignment, entry.
    # The first is empty. The variable's section and the names follow.
    heads = [(0,) * 10, (0, whole.ELF_NO_BYTES, whole.ELF_IN_PROGRAM | object_files.ELF_WRITABLE, 0, 0, 4, 0, 0, 4, 0),
             (0, whole.ELF_STRING_TABLE, 0, 0, len(header), len(names), 0, 0, 1, 0)]
    for kind in tables:
        heads.append((0, kind, 0, 0, len(header) + len(names), len(symbols), string_table, 1, 4, whole.ELF_SYMBOL.size))
    struct.pack_into("<I", header, whole.ELF_SECTION_TABLE_OFFSET, len(header) + len(names) + len(symbols))
    struct.pack_into("<HHH", header, whole.ELF_SECTION_STRIDE_OFFSET, whole.ELF_SECTION_HEADER.size, len(heads), string_table)
    return header + names + symbols + b"".join(whole.ELF_SECTION_HEADER.pack(*h) for h in heads)


class ElfTables(unittest.TestCase):
    def test_bad_headers(self):
        data = linux_object()
        for read in (object_files.Elf, past.read):
            with self.assertRaisesRegex(ValueError, "not a 32-bit ELF object"):
                read(b"")
            with self.assertRaisesRegex(ValueError, "no section table this can read"):
                read(data[:whole.ELF_SECTION_STRIDE_OFFSET].ljust(whole.ELF_HEADER_SIZE, b"\0"))

    def test_symbol_table_selection(self):
        # object_files.Elf, which edits objects, requires exactly one ordinary symbol
        # table and rejects extended section indices. past.read, which serves
        # the bounds check, reads the first ordinary symbol table it finds and
        # accepts an object without one.
        for extra in (whole.ELF_SYMBOLS, object_files.ELF_EXTENDED_INDICES):
            data = linux_object(whole.ELF_SYMBOLS, extra)
            self.assertEqual(past.read(data), ({"a\xff": 4}, []))
            with self.assertRaisesRegex(ValueError, "no symbol table"):
                object_files.Elf(data)
        self.assertEqual(past.read(linux_object()), ({}, []))
        with self.assertRaisesRegex(ValueError, "no symbol table"):
            object_files.Elf(linux_object())

    def test_name_decoding(self):
        data = linux_object(whole.ELF_SYMBOLS)
        self.assertIn("a\ufffd", object_files.Elf(data).named)
        self.assertEqual(past.read(data), ({"a\xff": 4}, []))

    def test_padding(self):
        for alignment in (4, 16):
            data = bytearray(b"a")
            self.assertEqual(object_files.append_aligned(data, b"b", alignment), alignment)
            self.assertEqual(data, b"a" + bytes(alignment - 1) + b"b")
            data = bytearray(alignment)
            self.assertEqual(object_files.append_aligned(data, b"", alignment), alignment)
            self.assertEqual(len(data), alignment)


class CoffReferences(unittest.TestCase):
    def test_more_than_the_header_counts(self):
        # The header's count has 16 bits. Past it the count stands in the first reference.
        header_most = 0xffff
        start = whole.COFF_HEADER.size + whole.COFF_SECTION_HEADER.size
        for many, flags in ((3, 0), (header_most + 5, whole.COFF_MANY_REFERENCES)):
            rows = [(4 * i, i, 20) for i in range(many)]
            table = [(many + 1, 0, 0)] + rows if flags else rows
            end = start + whole.COFF_REFERENCE.size * len(table)
            data = whole.COFF_HEADER.pack(whole.COFF_I386, 1, 0, end, 0, 0, 0) + whole.COFF_SECTION_HEADER.pack(
                b".text", 0, 0, 0, 0, start, 0, min(len(table), header_most), 0, whole.COFF_CODE | flags)
            coff = whole.Coff(data + b"".join(whole.COFF_REFERENCE.pack(*row) for row in table))
            self.assertEqual(list(coff.references(coff.sections[1])), rows)


class ComparisonInputs(unittest.TestCase):
    @unittest.skipUnless((same_objects_test.ROOT / ".git").exists(), "needs a Git checkout")
    def test_archived_inputs(self):
        """The archive includes conditional headers and moving it leaves the compile commands unchanged."""
        same_objects_test.OUT.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=same_objects_test.OUT) as folder:
            original, moved = Path(folder) / "original", Path(folder) / "moved"
            self.assertIsNotNone(same_objects_test.commit_tree("HEAD", original))
            tree = same_objects_test.Tree(original)
            with self.subTest("Mac header included by the platform layer"):
                self.assertIn("guest_bias.h", dict(tree.reads("port/platform/game_address.h")))
            original.rename(moved)
            other = same_objects_test.Tree(moved)
            for build, command in tree.commands.items():
                with self.subTest(build):
                    self.assertEqual(command, other.commands[build])


class LoopValues(unittest.TestCase):
    def test_load_and_lea(self):
        state = loops.State()
        operand = "4(%eax,%edx,2)"
        for depth in range(1, loops.MAX_DEPTH + 1):
            place = loops.address(state, operand)
            self.assertEqual(place[:2], ("at", depth))
            self.assertEqual(loops.read(state, operand), ("op", depth, "load", place[2:]))
            self.assertEqual(loops.address_value(place), ("op", depth, "lea", place[2:]))
            state.set_reg("edx", loops.make("inc", state.reg("edx")))
        with self.assertRaises(loops.GiveUp):
            loops.address(state, operand)
        with self.assertRaises(loops.GiveUp):
            loops.make("inc", state.reg("edx"))


if __name__ == "__main__":
    unittest.main()
