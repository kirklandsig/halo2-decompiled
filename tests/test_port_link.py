"""Check the port's linker, player folder and first start with small synthetic inputs.

For symbol resolution, start with program_of, which builds a reference
graph for one object. See test_walk_resolves_entry_points_and_references
for how the linker follows references and reports missing names.
For the player folder see test_prepared_player_scripts. For first start
see test_random_start_keeps_failure_evidence.

For reach.py, start at test_private_global_through_another_files_pointer.
For loops.py, test_loop_findings checks how results from several paths combine.
To check how the tool classifies loops in compiled code, also run
python3 port/link/loops_test.py from the repository root.

For the object comparison start at test_order_of_object_differences.
For Linux crash reports from name_report.py start at test_linux_crash_addresses.
For the Windows version block see test_version_padding_between_children.
"""

import struct
import sys
from pathlib import Path

import pytest

from image_samples import call


@pytest.fixture(autouse=True)
def link_path(monkeypatch):
    """Make the link tools importable as they are when run from port/link."""
    port = Path(__file__).resolve().parents[1] / "port"
    monkeypatch.syspath_prepend(str(port))
    monkeypatch.syspath_prepend(str(port / "link"))


def test_section_stride_in_player_folder():
    """Check that the folder maker uses the section header stride from the ELF header.

    Even with padding after each header, it must find the required libraries
    and normalize two programs that differ only in build ID and debug checksum
    to the same bytes.
    """
    from folder_tests import common as folders
    import whole

    glibc_minor = 34

    def padded_image(turn):
        image = bytearray(folders.linux_program(turn, version=glibc_minor))
        table, = struct.unpack_from("<I", image, whole.ELF_SECTION_TABLE_OFFSET)
        size, count = struct.unpack_from("<HH", image, whole.ELF_SECTION_STRIDE_OFFSET)
        padding = b"xxxx"
        struct.pack_into("<H", image, whole.ELF_SECTION_STRIDE_OFFSET, size + len(padding))
        return image[:table] + b"".join(image[at:at + size] + padding for at in range(table, table + size * count, size))

    first = folders.maker.settled(padded_image(1))
    assert first == folders.maker.settled(padded_image(2))
    assert folders.maker.linux_needs(first) == ({"libc.so.6", "libm.so.6"}, glibc_minor)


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


def test_player_folder_test_lists_its_parts(monkeypatch, capsys):
    """Help and the error for an unknown part must list the same parts, in order, with game last."""
    import player_folder_test

    monkeypatch.setattr(player_folder_test, "PARTS", ("first", "second"))
    monkeypatch.setattr(player_folder_test, "LACKS", {"missing library": None})
    monkeypatch.setattr(player_folder_test, "OTHERS", {"another system, desktop": None})
    for option, status in (("--help", 0), ("missing", 2)):
        monkeypatch.setattr(sys, "argv", ["player_folder_test.py", option])
        with pytest.raises(SystemExit) as end:
            player_folder_test.main()
        assert end.value.code == status
        output = capsys.readouterr()
        if option == "--help":
            help_text = " ".join(output.out.split())
            assert "first, second or game (default: all but game)" in help_text
            assert "for game: these of missing library; another system, desktop" in help_text
        else:
            assert "the parts are first, second and game" in output.err


def test_player_folder_checks_both_scripts_before_build(monkeypatch, capsys):
    """Even a Windows-only build must stop when the second start script cannot be made."""
    import player_folder as maker

    checked = []

    def refuse_linux(settings, build):
        assert settings == {}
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


def reach_forms(*files):
    """Collect parsed files in the order reach.Program sees them."""
    return [(f.source, (f.globals, f.functions, f.starts, f.loose)) for f in files]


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
    forms = reach_forms(owner, reader)
    rows = reach.Program(forms).rows(forms)
    assert {key: row[:2] for key, row in rows.items()} == {
        ("global", "write", "owner", name, "item"): (16, 17) for name in ("direct", "indirect")
    }


def test_global_pointer_offset():
    """Count a global pointer's initial offset once and keep the call that led to the write."""
    import reach

    file = reach.File("source", """@item = global i32 0
@address = global ptr getelementptr (i8, ptr @item, i32 1)
define void @write(ptr %p) {
  store i32 0, ptr %p, !dbg !1
}
define void @caller() {
  %p = load ptr, ptr @address
  call void @write(ptr %p), !dbg !2
}
!1 = !DILocation(line: 4)
!2 = !DILocation(line: 8)""")
    forms = reach_forms(file)
    assert reach.Program(forms).rows(forms) == {
        ("global", "write", "source", "caller", "item"): (4, 5, "source:4", (("write", "source:8"),)),
    }


def test_by_value_access():
    """A by-value argument reads the caller's storage and gives the callee its own copy."""
    import reach

    file = reach.File("source", """%pair = type { i32, i32 }
define void @take(ptr byval(%pair) %copy) {
  %past = getelementptr i8, ptr %copy, i32 8
  store i8 0, ptr %past, !dbg !1
}
define void @caller() {
  %item = alloca i32
  call void @take(ptr byval(%pair) align 4 %item), !dbg !2
}
!1 = !DILocation(line: 10)
!2 = !DILocation(line: 20)""")
    forms = reach_forms(file)
    assert reach.Program(forms).rows(forms) == {
        ("parameter", "write", "source", "take", "copy"): (8, 9, "source:10", ()),
        ("local", "read", "source", "caller", "item"): (4, 8, "source:20", ()),
    }


def test_function_lookup():
    """Follow calls in the defining file, where a private function can hide a shared one."""
    import reach

    owner = reach.File("owner", """define internal void @set(ptr %p) {
  store i32 0, ptr %p
}
define void @wrapper(ptr %p) {
  call void @set(ptr %p)
}""")
    other = reach.File("other", """define void @set(ptr %p) {
  store i8 0, ptr %p
}""")
    program = reach.Program(reach_forms(owner, other))
    assert program.reach("other", "wrapper", 0)["write"][1] == (4, "owner", (("set", "owner"),))
    assert program.reach("other", "set", 0)["write"][1] == (1, "other", ())
    assert program.reach("other", "missing", 0) == {}


def program_of(pieces):
    """Build a reference graph from one object's pieces without needing a compiler.

    An entry of pieces.defines is (name, strong, section, offset). An entry of pieces.refs is (source section, offset,
    target name, target section, target offset, exact). whole.Pieces explains them."""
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


@pytest.mark.parametrize("code, exact, offset, reaches_last", [
    (False, False, 0, True), (False, False, -4, True), (False, True, 0, False), (True, False, 0, False)
])
def test_walk_follows_uncertain_data_references(code, exact, offset, reaches_last):
    """Check that only an uncertain data reference reaches the rest of the section.

    An offset at or before the first symbol can reach the last table entry.
    An exact reference or a reference into code reaches only the target piece.
    """
    import whole

    pieces = whole.Pieces()
    pieces.add_section(1, ".text", True)
    pieces.add_section(2, ".text" if code else ".data", code)
    pieces.cut(2, 4)
    pieces.defines = [("main", True, 1, 0)]
    pieces.refs = [(1, 0, None, 2, offset, exact), (2, 4, "last", None, 0, True)]
    program = program_of(pieces)
    missing, _ = program.walk(["main"])
    assert ("last" in missing) == reaches_last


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


def test_edited_section_headers():
    """Read back both section tables after giving an uninitialized variable its first bytes."""
    import object_files
    import object_readers_test as objects
    import whole

    elf = object_files.Elf(objects.linux_object(whole.ELF_SYMBOLS))
    elf.write("a\ufffd", 0, b"test")
    elf.define("another_name", "a\ufffd", 1, 1)
    edited = object_files.Elf(elf.bytes())
    assert edited.place("another_name") == (1, 1)
    assert edited.bytes_at(1, 0, 4) == b"test"
    assert edited.heads[1].kind == whole.ELF_PROGBITS

    optional = b"keep"
    section = whole.COFF_SECTION_HEADER.pack(b".bss", 0, 0, 4, 0, 0, 0, 0, 0, object_files.COFF_UNINITIALIZED_DATA)
    table = whole.COFF_HEADER.size + len(optional) + len(section)
    header = whole.COFF_HEADER.pack(whole.COFF_I386, 1, 0, table, 1, len(optional), 0)
    symbol = whole.COFF_SYMBOL.pack(b"a", 0, 1, 0, whole.COFF_EXTERNAL, 0)
    coff = object_files.Coff(header + optional + section + symbol + struct.pack("<I", 4))
    coff.write("a", 0, b"test")
    data = coff.bytes()
    assert data[len(header):len(header) + len(optional)] == optional
    saved = whole.Coff(data).sections[1]
    assert saved.flags == object_files.COFF_DATA
    assert data[saved.start:saved.start + saved.length] == b"test"


def test_relocation_addends_in_range():
    """Read signed addends from either the field or the record. Ignore missing addends outside the field."""
    import object_files
    import object_readers_test as objects
    import whole

    obj = object_files.Elf(objects.linux_object(whole.ELF_SYMBOLS))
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
    nop, jump_to_self = b"\x90", b"\xeb\xfe"
    truncated_jump, truncated_short_jump = b"\xe9", b"\xeb"
    jump_at = len(nop)
    call_at = jump_at + len(jump_to_self)
    call_to_start = call(call_at, 0)
    pieces.cut(1, jump_at)
    pieces.near_calls(1, nop + jump_to_self + call_to_start + truncated_jump, set())
    # A call records the displacement after the opcode. A short jump records the opcode itself.
    assert pieces.refs == [(1, call_at + 1, None, 1, 0, True), (1, jump_at, None, 1, jump_at, True)]

    pieces.refs.clear()
    covered_call = call(0, 0)
    pieces.near_calls(1, covered_call + truncated_short_jump, {1})  # The relocation covers the displacement.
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
    """Check that the walk records eax and edx for mull without operands.

    Given the same empty operand list, the constant search reports no writes.
    """
    import loops

    state = loops.State()
    loops.step_unknown(state, "mull", [], set())
    assert {"eax", "edx"} <= state.regs.keys()
    assert not loops.registers_written("mull", [])


def test_reach_declarations_and_definitions():
    """Check that disagreement reports prefer definitions to earlier declarations.

    Without a definition, the first declaration supplies the reference signature.
    File keeps private and empty globals. shared_names omits both.
    """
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


@pytest.mark.parametrize("program, expected", [("zenity", ("zenity",)), ("kdialog", ("kdialog", "zenity"))])
def test_desktop_programs(monkeypatch, tmp_path, program, expected):
    """Each desktop needs its own dialogs and zenity for progress, each installed just once per start."""
    from types import SimpleNamespace
    from first_start_tests import asking, common

    installs = []

    def desktop(place, answers, *programs):
        installs.append(programs)
        return {}

    monkeypatch.setattr(common, "OUT", tmp_path)
    monkeypatch.setattr(common.Place, "desktop", desktop)
    monkeypatch.setattr(common.Place, "start", lambda place, **settings: (common.NO_COPY, "", ""))
    have = SimpleNamespace(notes="notes", iso="disc.iso", files={})
    asking.check_desktop(lambda *args: None, None, have, program, {})
    assert installs and all(programs == expected for programs in installs)


def test_start_from_complete_copy(tmp_path, monkeypatch):
    """Require a successful start from the copy, with all game files and no unfinished file."""
    from first_start_tests import common, images

    monkeypatch.setattr(common, "OUT", tmp_path)
    files = {"maps/a.map": b"a", "extra": b"skip"}
    place, iso, before = images.make_image_case("copy", None, files, 0, 0)
    assert iso == place.base / "my disc (1).iso" and before == iso.stat().st_mtime_ns
    folder = place.root / "d"
    output = "main ran [%s]\n" % folder
    got = (0, output, "")
    assert not images.ran_with_copy(got, place, files)
    (folder / "maps").mkdir(parents=True)
    (folder / "maps/a.map").write_bytes(b"a")
    assert images.ran_with_copy(got, place, files)
    assert not images.ran_with_copy((1, output, ""), place, files)
    assert not images.ran_with_copy((0, "main ran [%s]\n" % iso, ""), place, files)
    (folder / "a.part").touch()
    assert not images.ran_with_copy(got, place, files)


def test_wrong_image_bytes(tmp_path):
    """Overwrite several files by their literal names, including underscores that could be mistaken for punctuation."""
    from first_start_tests import images
    from test_discs import make_image

    files = {"maps/a__b.map": b"abcd", "maps/a_map": b"efgh"}
    original = tmp_path / "original.iso"
    offsets = make_image(original, files)
    wrong = images.WrongImages(tmp_path)
    wrong.image("unchanged", [], held=files, bytes_at={})
    assert wrong.cases[0][1].read_bytes() == original.read_bytes()
    wrong.image("two changes", [], held=files, bytes_at={"maps/a__b.map": (0, b"X"), "maps/a_map": (3, b"Y")})
    expected = bytearray(original.read_bytes())
    expected[offsets["maps/a__b.map"]] = ord("X")
    expected[offsets["maps/a_map"] + 3] = ord("Y")
    assert wrong.cases[1][1].read_bytes() == expected


def test_random_start_keeps_failure_evidence(tmp_path, monkeypatch):
    """Keep unexpected exits and stray files for inspection, including a stray file on a successful start."""
    from first_start_tests import common as first, images

    def start(place, *args, **kwargs):
        if place.base.name == "random 0":
            return 99, "", "fault"
        if place.base.name == "random 1":
            (place.base / "stray").touch()
            return 0, "", ""
        return first.NO_COPY, "", ""

    monkeypatch.setattr(first, "OUT", tmp_path)
    monkeypatch.setattr(images, "OUT", tmp_path)
    (tmp_path / "cases").mkdir()
    monkeypatch.setattr(first.Place, "start", start)
    checks = []
    assert images.check_random(lambda *args: checks.append(args), None, rounds=3) == (1, 3)
    assert checks[0][1:] == (False, [(0, (99, "", "fault"), []), (1, (0, "", ""), ["stray"])])
    assert checks[1][1:] == (True, 1)
    assert sorted(p.name for p in (tmp_path / "cases").glob("random *")) == ["random 0", "random 1"]


def test_copy_advice_spelling():
    """Accept both capitalizations of the instruction and catch a missing first letter."""
    from first_start_tests import damaged

    for verb, expected in (("Copy", True), ("copy", True), ("opy", False)):
        reports = {name: ["END|port link: game data: dirty or damaged disc. %s. %s the game." % (words, verb)]
                   for name, _, words in damaged.GIVEN_UP}
        results = []
        damaged.check_given_up(lambda name, good, *seen: results.append(good), "test", lambda name: reports.get(name, []))
        assert results == [expected] * len(reports) + [True]


def test_linux_crash_addresses():
    """Only a reported zero address matches a signal at zero. The runtime's callers win a tie."""
    import name_report
    import name_report_test

    zero = "0x00000000"
    runtime = name_report_test.linux_crash_line(zero, "0x00000001")
    signal = "port link: signal 0x0000000b at 0x00000000, address 0x00000010\nport link: frame 0x00000002\n"
    merged = name_report.linux_crashes(runtime + signal)
    assert [(crash.place.at, crash.known) for crash in merged] == [(0, [1])]
    no_address = "port runtime: the game crashed: it stopped itself (signal 6); callers 0x00000001\n"
    separate = name_report.linux_crashes(no_address + signal)
    assert [(crash.place.at, crash.known) for crash in separate] == [(None, [1]), (0, [2])]


def test_partial_register_writes():
    """A second write to the same byte replaces the first, while a write to the other byte keeps it."""
    import loops

    state = loops.State()
    before = state.reg("eax")
    first, second = state.reg("bl"), state.reg("cl")
    state.set_reg("al", first)
    assert state.reg("al") == first
    state.set_reg("al", second)
    assert state.reg("eax") == loops.make("part", "low", second, before)
    low = state.reg("eax")
    state.set_reg("ah", first)
    assert state.reg("ah") == first
    assert state.reg("eax") == loops.make("part", "high", first, low)


def test_instruction_successors():
    """Follow both branches in order, stop at calls and indirect jumps, and keep a jump back to entry."""
    import loops

    code = [(0, "nop", []), (1, "je", ["a"]), (3, "call", ["a"]), (8, "jmp", ["%eax"]), (10, "jmp", ["0"])]
    assert loops.find_successors(code) == [[1], [4, 2], [], [], [0]]


def test_loop_findings():
    """A later wait cannot hide an endless path, even if one entry found nothing."""
    import loops

    for first in (None, "wait", "endless"):
        for second in (None, "wait", "endless"):
            kinds = (first, second)
            expected = next((kind for kind in ("endless", "wait") if kind in kinds), None)
            assert loops.combine_findings(first, second) == expected
    # The missing fall-through or target keeps a conditional jump out of the loop walk.
    for code in ([(0, "je", ["0"])], [(0, "je", ["9"]), (1, "jmp", ["0"])]):
        assert loops.function_loops("jump", code) == ([], 0)


def test_padded_members_and_storage():
    """Check padding of a member, a whole struct, a packed struct and an array of structs."""
    import reach

    types = reach.Types("e-f80:128", {"pair": "{ i8, i24, i8 }"})
    assert types.info("%pair") == (12, 4, ("struct", [(0, "i8"), (4, "i24"), (8, "i8")]))
    assert types.offset("[2 x %pair]", [0, 1, 1]) == 16
    assert types.info("<{ i8, i24, i8 }>") == (6, 1, ("struct", [(0, "i8"), (1, "i24"), (5, "i8")]))
    assert types.size("x86_fp80") == 16
    assert types.info("<4 x i32>") == (16, 16, ("array", "i32", 4))
    assert types.size("<vscale x 4 x i32>") is None
    assert types.size("{}") == 0
    assert types.size("{ i8, %missing }") is None
    assert reach.stack_bytes(("void", ("byval 5", "i32 inreg", "i64"))) == (16, ["i32 inreg"])


def test_inreg_attribute():
    """A type named %inreg still occupies a stack slot. Only the attribute marks a register."""
    import reach

    functions, _ = reach.shared_names("%inreg = type { i32 }\ndeclare void @f(%inreg, i32 inreg, ptr inreg %name)")
    assert reach.stack_bytes(functions["f"][1]) == (4, ["i32 inreg", "ptr inreg"])


def test_first_farthest_access():
    """Keep the first site on equal distances, both within a pass and across passes."""
    import reach

    rows = {}
    key = ("local", "read", "file", "function", "item")
    reach.Program.judge(rows, "local", "file", "function", "item", 4,
                        {"read": ((-6, "first", ()), (6, "last", ()))})
    reach.keep_farthest(rows, key, (4, 6, "another pass", ()))
    assert rows[key] == (4, -6, "first", ())
    reach.keep_farthest(rows, key, (4, 7, "farther", ()))
    assert rows[key] == (4, 7, "farther", ())


def test_included_files(tmp_path):
    """Follow a cycle once and keep an unreadable forced header in the comparison."""
    import same_objects_test as same

    (tmp_path / "a.h").write_text('#include "b.h"\n')
    (tmp_path / "b.h").write_text('#include "a.h"\n')
    tree = same.Tree(tmp_path, same.ROOT)
    tree.forced = ["missing.h"]
    digests = dict(tree.reads("a.h"))
    assert digests.keys() == {"a.h", "b.h", "missing.h"}
    assert digests["missing.h"] == ""
    assert digests["a.h"] and digests["b.h"] and digests["a.h"] != digests["b.h"]
    assert dict(tree.reads("b.h")) == digests


def test_object_report(capsys):
    """Print exactly one newline per line, including when there are no details."""
    import same_objects_test as same

    assert same.report_build(same.GAME, same.Found([], [], {}, {}), True)
    assert capsys.readouterr().out == "ok   game build: 0 files recompiled, every object is the same\n"
    incomplete = same.Found(["a"], ["b"], {}, {"a": "no longer compiles"})
    assert same.build_report_lines(same.GAME, incomplete)[0] == "game build: 1 file recompiled, 2 files could not be compared"
    found = same.Found(["a"], [], {"a": [("new", "f"), ("gone", "g")]}, {})
    assert not same.report_build(same.MATCHING, found, False)
    assert capsys.readouterr().out == (
        "FAIL matching build: 1 file recompiled, 1 object differs\n"
        "  a: f is new\n"
        "  a: g is gone\n"
        "  a change that only writes the code another way may match all the same: tools/check.py on these files says\n"
    )


def test_order_of_object_differences():
    """Compare repeated names in order and record changes to switch tables.

    If the function also changes, omit its table from the printed report.
    """
    import same_objects_test as same

    before = [("lost", 1), ("f", 1), ("f", 2), (".table.f", 0)]
    after = [("g", 2), (".table.f", 1), ("f", 2), ("f", 1)]
    changes = same.differences(before, after)
    assert changes == [("new", "g"), ("another", ".table.f"), ("another", "f"), ("gone", "lost")]
    found = same.Found(["a"], [], {"a": changes}, {})
    assert same.build_report_lines(same.GAME, found)[1:] == ["  a: g is new", "  a: f is another one", "  a: lost is gone"]
    assert same.differences([], []) == []
    assert same.differences(before, before[1:] + before[:1]) == [("order", "")]


@pytest.mark.parametrize("tail, forwarded", [([], []), (["--"], []), (["--", "--jobs", "3", "--"], ["--jobs", "3", "--"])])
def test_player_link_arguments(tail, forwarded):
    """Only the first separator belongs to the folder maker."""
    import player_folder as maker

    args, more, _ = maker.read_options(["--linux", "folder", "--jobs", "2"] + tail)
    assert args.jobs == 2 and more == forwarded


def test_prepared_player_scripts(monkeypatch, tmp_path):
    """Build both folders from the scripts checked before the build, with Linux defaults and an override."""
    from folder_tests import common as folders
    import player_folder as maker

    settings = {"HALO2_PORT_WINDOW_SCALE": "2"}
    windows = maker.windows_start("trial")
    linux = maker.linux_start(dict(maker.LINUX_SETTINGS, **settings), "trial")
    program = folders.windows_program(1) + b"port folder settings:" + bytes(maker.WINDOWS_SETTINGS_CAPACITY)
    scripts = {}
    calls = []

    def build(*args):
        calls.append("build")
        (tmp_path / "windows").mkdir()
        (tmp_path / "windows" / maker.WINDOWS_IMAGE).write_bytes(program)
        (tmp_path / "image-run.elf").write_bytes(folders.linux_program())
        (tmp_path / "pc-check").mkdir()
        (tmp_path / "pc-check" / "make-report.cmd").write_bytes(b"report")

    def collect(system, folder, files, commit):
        scripts[system] = files

    monkeypatch.setattr(sys, "argv", ["player_folder.py", "--windows", "windows", "--linux", "linux",
                                     "--set", "HALO2_PORT_WINDOW_SCALE=2", "--build-name", "trial"])
    monkeypatch.setattr(maker, "TAG", str(tmp_path))
    monkeypatch.setattr(maker, "Commit", lambda: folders.COMMIT)
    monkeypatch.setattr(maker, "windows_start", lambda build: calls.append(("windows", build)) or windows)
    monkeypatch.setattr(maker, "linux_start", lambda options, build: calls.append(("linux", options, build)) or linux)
    monkeypatch.setattr(maker, "link_programs", build)
    monkeypatch.setattr(maker, "pc_check", lambda folder, jobs, build: calls.append(("check", build)) or
                        (folders.windows_program(2), b"list"))
    monkeypatch.setattr(maker, "settings_window", lambda folder, jobs, build: calls.append(("settings", build)) or
                        folders.windows_program(3))
    monkeypatch.setattr(maker, "make_folder", collect)
    assert maker.main() == 0
    assert calls == [("windows", "trial"), ("linux", dict(maker.LINUX_SETTINGS, **settings), "trial"), "build",
                     ("check", "trial"), ("settings", "trial")]
    assert scripts["windows"]["play.cmd"] == (windows.replace("\n", "\r\n").encode(), False)
    assert scripts["windows"]["make-report.cmd"] == (b"report", False)
    settings_program = maker.stamped(folders.windows_program(3), folders.COMMIT.time)
    assert scripts["windows"][maker.WINDOWS_SETTINGS_WINDOW] == (settings_program, True)
    names = list(scripts["windows"])
    assert names.index("play.cmd") < names.index(maker.BY_HAND) < names.index("make-report.cmd")
    assert scripts["linux"]["play.sh"] == (linux.encode(), True)


def test_report_paragraphs():
    """Keep both commands, the privacy notice and the two-game limit on the player pages."""
    import player_page

    for page, command in ((player_page.WINDOWS_PAGE, "double-click make-report.cmd"),
                          (player_page.LINUX_PAGE, 'right-click make-report.sh and choose "Run as a Program",')):
        help_text = " ".join(page["CHECK"].split())
        assert "To ask for help, " + command + " and send the file it leaves here, report.txt:" in help_text
        assert "Your name, your folders and network addresses are left out" in help_text
        assert "Read it before you send it." in help_text
        assert "the words of two games are kept." in help_text


def test_player_page_fields():
    """Underline the filled title, use the player's walk setting and report the first missing field."""
    import player_folder as maker
    import player_page

    demo = maker.demo_module()
    words = player_page.LINUX_PAGE
    page = player_page.page(words, maker.SOURCE, demo)
    title, underline = page.splitlines()[:2]
    assert title.endswith(words["SYSTEM"]) and underline == "=" * len(title)
    assert "\n".join(demo.OPENING_SCENE) in page
    assert "(HALO2_PORT_WINDOW_WALK for another part)" in page and "--walk" not in page
    with pytest.raises(ValueError, match="no words for @FILMS@"):
        player_page.page(player_page.WINDOWS_PAGE, maker.SOURCE, demo)


def test_player_save_folders():
    """Both pages explain the same folders before giving the removal steps for that system."""
    import player_folder as maker
    import player_page

    windows = player_page.WINDOWS_PAGE
    for words in (dict(windows, MUSIC=windows["MUSIC"].replace("@FILMS@", player_page.FILMS[False])),
                  player_page.LINUX_PAGE):
        page = " ".join(player_page.page(words, maker.SOURCE, maker.demo_module()).split())
        places = page.split("Where things are", 1)[1].split("A newer version", 1)[0]
        folders, removal = places.split("To remove everything, delete that folder and this one")
        assert "u has the profiles and saved games" in folders and "d has the files copied" in folders
        assert "cache000 to cache005 in z and n" in folders
        assert ("halo2-port.desktop" in removal) == (words["SYSTEM"] == "Linux")


def test_coff_editor_name_limits():
    """Ignore a local symbol's bad name but reject an external name past the declared table."""
    import object_files
    import whole

    header = whole.COFF_HEADER.pack(whole.COFF_I386, 0, 0, whole.COFF_HEADER.size, 1, 0, 0)
    name = struct.pack("<II", 0, 4)
    strings = struct.pack("<I", 4)
    local = whole.COFF_SYMBOL.pack(name, 0, 0, 0, whole.COFF_STATIC, 0)
    external = whole.COFF_SYMBOL.pack(name, 0, 0, 0, whole.COFF_EXTERNAL, 0)
    assert not object_files.Coff(header + local + strings).named
    with pytest.raises(ValueError):
        object_files.Coff(header + external + strings + b"outside\0")
