"""Check the link's file readers and decisions, the player's folder and the first start on small inputs, without a game.

For the link start at program_of, which makes the graph of references of one made-up object, and at
test_walk_resolves_entry_points_and_references: the link follows the references from the entry points and tells which
names it misses. For the player's folder start at test_prepared_player_scripts, and for the check of a first start at
test_random_start_keeps_failure_evidence."""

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


def test_order_of_object_differences():
    """Compare repeated names in order and omit a changed function's own switch table."""
    import same_objects_test as same

    before = [("lost", 1), ("f", 1), ("f", 2), (".table.f", 0)]
    after = [("g", 2), (".table.f", 1), ("f", 2), ("f", 1)]
    changes = same.differences(before, after)
    assert changes == [("new", "g"), ("another", ".table.f"), ("another", "f"), ("gone", "lost")]
    found = same.Found(["a"], [], {"a": changes}, {})
    assert same.told(same.GAME, found)[1:] == ["  a: g is new", "  a: f is another one", "  a: lost is gone"]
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
    monkeypatch.setattr(maker, "pc_check", lambda folder: (folders.windows_program(2), b"list"))
    monkeypatch.setattr(maker, "make_folder", collect)
    assert maker.main() == 0
    assert calls == [("windows", "trial"), ("linux", dict(maker.LINUX_SETTINGS, **settings), "trial"), "build"]
    assert scripts["windows"]["play.cmd"] == (windows.replace("\n", "\r\n").encode(), False)
    assert scripts["windows"]["make-report.cmd"] == (b"report", False)
    names = list(scripts["windows"])
    assert names.index("play.cmd") < names.index(maker.BY_HAND) < names.index("make-report.cmd")
    assert scripts["linux"]["play.sh"] == (linux.encode(), True)


def test_report_paragraphs():
    """Keep both commands, the privacy notice and the two-game limit on the player pages."""
    import player_folder as maker

    for page, command in ((maker.WINDOWS_PAGE, "double-click make-report.cmd"),
                          (maker.LINUX_PAGE, 'right-click make-report.sh and choose "Run as a Program",')):
        help_text = " ".join(page["CHECK"].split())
        assert "To ask for help, " + command + " and send the file it leaves here, report.txt:" in help_text
        assert "Your name, your folders and network addresses are left out" in help_text
        assert "Read it before you send it." in help_text
        assert "the words of two games are kept." in help_text


def test_coff_editor_name_limits():
    """Ignore a local symbol's bad name but reject an external name past the declared table."""
    import inside
    import whole

    header = whole.COFF_HEADER.pack(whole.COFF_I386, 0, 0, whole.COFF_HEADER.size, 1, 0, 0)
    name = struct.pack("<II", 0, 4)
    strings = struct.pack("<I", 4)
    local = whole.COFF_SYMBOL.pack(name, 0, 0, 0, whole.COFF_STATIC, 0)
    external = whole.COFF_SYMBOL.pack(name, 0, 0, 0, whole.COFF_EXTERNAL, 0)
    assert not inside.Coff(header + local + strings).named
    with pytest.raises(ValueError):
        inside.Coff(header + external + strings + b"outside\0")
