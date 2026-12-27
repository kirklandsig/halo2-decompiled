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


def test_field_retries_are_counted_per_name():
    """A first rejection drops the address operator. A second drops just that field."""
    import inside

    text = inside.field_text("fields.h", ["first", "second", "third"], [1, 2, 2])
    assert "&(first)" in text
    assert "(second)" in text and "&(second)" not in text
    assert "third" not in text


def test_global_list_caches_an_absent_file(tmp_path, monkeypatch):
    """A tree without a list uses the same empty table until the next load."""
    import inside

    monkeypatch.setattr(inside, "__file__", str(tmp_path / "port/link/inside.py"))
    monkeypatch.setattr(inside, "LISTED", None)
    empty = inside.listed_globals()
    assert empty == {} and inside.listed_globals() is empty


def test_relocation_addends_in_range():
    """Read signed addends from either the field or the record. Ignore missing addends outside the field."""
    import inside
    import object_readers_test as objects
    import whole

    obj = inside.Elf(objects.linux_object(whole.ELF_SYMBOLS))
    obj.write("a\ufffd", 0, struct.pack("<i", -7))
    symbol = obj.named["a\ufffd"] << 8
    start = len(obj.data)
    obj.data += whole.ELF_REL.pack(0, symbol)
    obj.heads.append(whole.ElfSection(0, whole.ELF_REFERENCES, 0, 0, start, whole.ELF_REL.size, obj.table, 1, 4, 0))
    assert obj.references(1, 0, 4) == {0: ("a\ufffd", -7)}

    start = len(obj.data)
    obj.data += whole.ELF_RELA.pack(0, symbol, -3) + whole.ELF_REL.pack(4, symbol)
    obj.heads[-1] = whole.ElfSection(0, whole.ELF_WITH_ADDED, 0, 0, start, 2 * whole.ELF_RELA.size, obj.table, 1, 4, 0)
    assert obj.references(1, 0, 4) == {0: ("a\ufffd", -3)}
    with pytest.raises(struct.error):
        obj.references(1, 4, 4)


def test_relative_branch_boundaries():
    """Count signed backward jumps, skip covered calls and ignore incomplete displacements."""
    import whole

    pieces = whole.Pieces()
    pieces.add_section(1, ".text", True)
    pieces.cut(1, 1)
    pieces.near_calls(1, b"\x90\xeb\xfe\xe8\xf8\xff\xff\xff\xe9", set())
    assert pieces.refs == [(1, 4, None, 1, 0, True), (1, 1, None, 1, 1, True)]
    pieces.refs.clear()
    pieces.near_calls(1, b"\xe8\xfb\xff\xff\xff\xeb", {1})
    assert not pieces.refs


@pytest.mark.parametrize("instruction, operands, implicit", [
    ("cdq", [], True), ("mull", ["%ecx"], True), ("idiv", ["%ecx"], True),
    ("imul", ["%ecx"], True), ("imul", ["%ebx", "%ecx"], False),
])
def test_implicit_register_writes(instruction, operands, implicit):
    """Both the loop walk and its search for constants account for the implicit result registers."""
    import loops

    state = loops.State()
    loops.step_unknown(state, instruction, operands, set())
    writes = loops.registers_written(instruction, operands)
    for register in ("eax", "edx"):
        assert (register in writes) == implicit
        assert (register in state.regs) == implicit


def test_multiply_without_operands():
    """The walk models the implicit writes even when the search for constants lacks an operand."""
    import loops

    state = loops.State()
    loops.step_unknown(state, "mull", [], set())
    assert {"eax", "edx"} <= state.regs.keys()
    assert not loops.registers_written("mull", [])


def test_reach_declarations_and_definitions():
    """Definitions take precedence over earlier declarations. Private and empty globals stay local to the analysis."""
    import reach

    text = """@hidden = private constant i8 1
@empty = global [0 x i8] zeroinitializer
@item = extern_weak global i64
declare i32 @first()
declare i32 @second()
"""
    assert reach.File("caller", text).globals == {"hidden": (1, "internal"), "empty": (0, "shared")}
    caller = reach.shared_names(text)
    assert caller[1] == {"item": (False, 8)}
    owner = reach.shared_names("@item = global i32 0\ndefine i64 @first() {\n}\ndeclare i64 @second()")
    assert reach.disagreements([("caller", caller), ("owner", owner)]) == [
        ("global", "item", "owner", "4 bytes", "8 bytes", ["caller"]),
        ("signature", "first", "owner", "i64 ()", "i32 ()", ["caller"]),
        ("signature", "second", "caller", "i32 ()", "i64 ()", ["owner"]),
    ]


def test_version_padding_between_children():
    """Pad the value and each child only when another child follows."""
    import version_resource

    leaf = version_resource.block("a", b"x")
    assert leaf.endswith(b"x")
    parent = version_resource.block("b", b"y", [leaf, leaf])
    assert parent.endswith(b"y" + bytes(3) + leaf + bytes(3) + leaf)
    assert struct.unpack_from("<H", parent)[0] == len(parent)


def test_random_start_keeps_failure_evidence(tmp_path, monkeypatch):
    """Keep unexpected exits and stray files for inspection, including a stray file on a successful start."""
    import first_start_test as first

    def start(place, *args, **kwargs):
        if place.base.name == "random 0":
            return 99, "", "fault"
        if place.base.name == "random 1":
            (place.base / "stray").touch()
            return 0, "", ""
        return first.NO_COPY, "", ""

    monkeypatch.setattr(first, "OUT", tmp_path)
    (tmp_path / "cases").mkdir()
    monkeypatch.setattr(first.Place, "start", start)
    checks = []
    assert first.check_random(lambda *args: checks.append(args), None, rounds=3) == (1, 3)
    assert checks[0][1:] == (False, [(0, (99, "", "fault"), []), (1, (0, "", ""), ["stray"])])
    assert checks[1][1:] == (True, 1)
    assert sorted(p.name for p in (tmp_path / "cases").glob("random *")) == ["random 0", "random 1"]


def test_copy_advice_spelling():
    """Accept both capitalizations of the instruction and catch a missing first letter."""
    import first_start_test as first

    for verb, expected in (("Copy", True), ("copy", True), ("opy", False)):
        reports = {name: ["END|port link: game data: dirty or damaged disc. %s. %s the game." % (words, verb)]
                   for name, _, words in first.GIVEN_UP}
        results = []
        first.check_given_up(lambda name, good, *seen: results.append(good), "test", lambda name: reports.get(name, []))
        assert results == [expected] * len(reports) + [True]
