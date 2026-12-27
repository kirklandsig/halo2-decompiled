"""Check the link's file readers and decisions on small inputs without running a game."""

import struct
import sys
from pathlib import Path

import pytest


@pytest.fixture(autouse=True)
def link_path(monkeypatch):
    """Make the link tools importable as they are when run from port/link."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[1] / "port" / "link"))


def test_section_stride_in_player_folder():
    """Leave padding between section headers, including those for the build ID and library list."""
    from folder_tests import common as folders
    import whole

    def padded_image(turn):
        image = bytearray(folders.linux_program(turn))
        table, = struct.unpack_from("<I", image, whole.ELF_SECTION_TABLE_OFFSET)
        size, count = struct.unpack_from("<HH", image, whole.ELF_SECTION_STRIDE_OFFSET)
        padding = b"xxxx"
        struct.pack_into("<H", image, whole.ELF_SECTION_STRIDE_OFFSET, size + len(padding))
        return image[:table] + b"".join(image[at:at + size] + padding for at in range(table, table + size * count, size))

    first = folders.maker.settled(padded_image(1))
    assert first == folders.maker.settled(padded_image(2))
    assert folders.maker.linux_needs(first) == ({"libc.so.6", "libm.so.6"}, 34)


def test_comparisons_require_a_symbol_table(tmp_path):
    """The link can skip a stripped object, but an object comparison would silently miss differences."""
    from folder_tests import common as folders
    import same_objects_test
    import two_programs_test
    import whole

    image = folders.linux_program()
    path = tmp_path / "no-symbols.o"
    path.write_bytes(image)
    assert not whole.elf_pieces(image).defines
    with pytest.raises(StopIteration):
        same_objects_test.parts(image)
    with pytest.raises(StopIteration):
        two_programs_test.elf_functions(path)


def test_player_folder_checks_both_scripts_before_build(monkeypatch, capsys):
    """Even a Windows-only build must stop when the second start script cannot be made."""
    import player_folder as maker

    checked = []

    def refuse_linux(settings, build):
        checked.append("linux")
        raise maker.Refused("changed start script")

    monkeypatch.setattr(sys, "argv", ["player_folder.py", "--windows", "folder"])
    monkeypatch.setattr(maker, "Commit", object)
    monkeypatch.setattr(maker, "windows_start", lambda build: checked.append("windows"))
    monkeypatch.setattr(maker, "linux_start", refuse_linux)
    monkeypatch.setattr(maker, "link_programs", lambda *args: pytest.fail("started a build"))
    assert maker.main() == 1
    assert checked == ["windows", "linux"]
    assert capsys.readouterr().err == "player_folder.py: changed start script\n"


def test_private_global_through_another_files_pointer():
    """Use the private object's size both locally and through a pointer passed to a different file."""
    import reach

    layout = 'target datalayout = "e-i64:64"\n%pair = type { i8, i64 }\n'
    _, variables = reach.shared_names(layout + "@item = global %pair zeroinitializer")
    assert variables["item"] == (True, 16)
    owner = reach.File("owner", layout + """@item = internal global %pair zeroinitializer
@address = global ptr @item
define void @direct() {
  %end = getelementptr i8, ptr @item, i32 16
  store i8 0, ptr %end
}
""")
    reader = reach.File("reader", """@item = global [32 x i8] zeroinitializer
define void @indirect() {
  %p = load ptr, ptr @address
  %end = getelementptr i8, ptr %p, i32 16
  store i8 0, ptr %end
}
""")
    forms = [(f.source, (f.globals, f.functions, f.starts, f.loose)) for f in (owner, reader)]
    rows = reach.Program(forms).rows(forms)
    assert {key: row[:2] for key, row in rows.items()} == {
        ("global", "write", "owner", name, "item"): (16, 17) for name in ("direct", "indirect")
    }


def program_of(pieces):
    """Build a reference graph from one object's pieces without needing a compiler."""
    import whole

    program = whole.Program([])
    program._add("object", pieces, str)
    return program


def test_walk_resolves_entry_points_and_references():
    """A missing entry stays a root. A definition without a piece never counts as missing."""
    import whole

    pieces = whole.Pieces()
    pieces.add_section(1, ".text", True)
    pieces.defines = [("main", True, 1, 0), ("absolute", True, None, 0)]
    pieces.refs = [(1, 0, name, None, 0, True) for name in ("absolute", "entry", "missing")]
    program = program_of(pieces)
    missing, came = program.walk(["main", "absolute", "entry"])
    assert missing == {"entry": None, "missing": program.definition("main")}
    assert came == {program.definition("main"): None}


@pytest.mark.parametrize("code, exact, offset, both", [
    (False, False, 0, True), (False, False, -4, True), (False, True, 0, False), (True, False, 0, False)
])
def test_walk_follows_uncertain_data_references(code, exact, offset, both):
    """Even an offset at the first symbol can reach the rest of a table."""
    import whole

    pieces = whole.Pieces()
    pieces.add_section(1, ".text", True)
    pieces.add_section(2, ".text" if code else ".data", code)
    pieces.cut(2, 4)
    pieces.defines = [("main", True, 1, 0)]
    pieces.refs = [(1, 0, None, 2, offset, exact), (2, 4, "last", None, 0, True)]
    program = program_of(pieces)
    missing, _ = program.walk(["main"])
    assert ("last" in missing) == both
