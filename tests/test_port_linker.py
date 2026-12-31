"""Check linker decisions and report text without starting a game or running target code.

Start at test_indirect_call_lengths for the calls that a report finds on a stack, at test_game_defines for what the link
is given, and at test_frame_chain_stops for what is read out of a run."""

import hashlib
import io
import signal
import struct
import subprocess
from types import SimpleNamespace
from unittest.mock import Mock

import pytest

if not hasattr(signal, "SIGBUS"):
    pytest.skip("The Linux thread reader requires SIGBUS", allow_module_level=True)

from port.linker import (
    call_chains, commands, compare, doubled, fault_report, host_link, inline_units, joined_names, linux_names,
    missing_code, missing_globals, names, port_files, progress, replacements, report, reuse, run_files, run_names,
    run_report, run_threads, runtime_calls, sample_report, scripts, tools_needed,
)


def test_missing_tool_packages(monkeypatch):
    """The tool check and the build should both tell a new reader what to install."""
    rows = [("readelf", None, "reads groups", True), ("g++", None, "finds libraries", True),
            ("llvm-objcopy", None, "copies objects", False)]
    monkeypatch.setattr(tools_needed, "link_tools", lambda args, probe: rows)
    lines, missing = tools_needed.tool_report(SimpleNamespace(), None)
    for report in (lines, missing):
        assert "package binutils" in report[0]
        assert "package g++-multilib" in report[1]
    assert "package llvm" in lines[2] and "(optional)" in lines[2]
    assert len(missing) == 2 and "not checked" in lines[-1]

    rows[:] = [("g++", "g++", "finds libraries", True)]
    monkeypatch.setattr(tools_needed, "host_link_files", lambda args: ["crt1.o"])
    lines, missing = tools_needed.tool_report(SimpleNamespace(), None)
    for line in (lines[-1], missing[0]):
        assert "g++ -m32 does not find crt1.o" in line and "package g++-multilib" in line


def test_indirect_call_lengths():
    """A scale-index-base byte needs space of its own and may require a four-byte displacement."""
    longest_call = 7        # bytes: the code before a return address is read back so far
    code = call_chains.ImageCode.__new__(call_chains.ImageCode)
    for sequence, valid in (("ff14", False), ("ff1424", True), ("ff1425", False),
                            ("ff142500000000", True), ("ff942400000000", True), ("ff9424000000", False)):
        window = bytes.fromhex(sequence).rjust(longest_call, b"\0")
        code.read = lambda address, size: window
        assert code.call_before(100) == (("indirect", None) if valid else None), sequence


def test_stack_searches():
    """Both searches skip stray words and calls with no caller, then judge indirect calls separately."""
    code = call_chains.ImageCode.__new__(call_chains.ImageCode)
    inner, outer = (10, "inner", ""), (20, "outer", "")
    code.function = {10: inner, 20: outer, 30: (30, "top", "")}.get
    code.call_before = {8: ("direct", 10), 21: ("direct", 10), 31: ("indirect", None)}.get
    code.leads_outside = lambda address: False
    words = [8, 19, 21, 31]
    assert code.calls_among(words, inner, False) == ([(21, "call")], outer)
    assert code.callers_among(words, 10) == [(21, True), (31, False)]


def test_coff_nm_records(monkeypatch):
    """GNU nm can omit the space after the colon. A directory name can contain both."""
    from port.linker import windows_objects

    obj = "a: b/c.obj"
    symbols = [f"{obj}:00000000 T _code", f"{obj}: 00000004 D _data", f"{obj}: U _outside"]
    run = Mock(return_value=SimpleNamespace(stdout="\n".join(symbols)))
    monkeypatch.setattr(windows_objects, "run", run)
    assert windows_objects.coff_symbols_of("nm", [obj]) == {obj: ({"_code", "_data"}, {"_outside"})}
    assert windows_objects.coff_undefined("nm", [obj]) == [(obj, "_outside")]
    run.assert_called_with(["nm", "-A", "-u", obj])


def test_game_reach_sources(tmp_path, monkeypatch):
    """Check the same nested sources as the linker and reject an empty game."""
    from port.linker.tests import case, code_lists
    import source_tree

    args = SimpleNamespace(compiler="clang", target="msvc-elf", no_game_reach=False, jobs=1)
    link = case.Package()
    link.game_command = lambda *args: (["clang"], "test")
    link.list_signatures = lambda step: step.tell("loops", "no disagreements")
    link.reach_rows = Mock(return_value=([], "2 files read, 0 not"))
    files = ["src/one/a.cpp", "src/two/b.cpp"]
    monkeypatch.setattr(source_tree, "sources", lambda: files)
    assert code_lists.check_game_reach(link, None, args, tmp_path) == 0
    assert [name for name, command in link.reach_rows.call_args.args[0]] == files

    link.reach_rows.return_value = ([], "0 files read, 0 not")
    assert code_lists.check_game_reach(link, None, args, tmp_path) == 1
    files.clear()
    link.reach_rows.reset_mock()
    assert code_lists.check_game_reach(link, None, args, tmp_path) == 1
    link.reach_rows.assert_not_called()


def test_game_defines():
    """The command puts definitions first and the description puts them last."""
    args = SimpleNamespace(compiler="clang", target="linux", game_build=False, no_game_build=False,
                           define=["A", "B=two words", "A"], flag=["-w"])
    probe = SimpleNamespace(command=lambda *args: ["clang", "@FILE@"])
    command, description = commands.game_command(args, probe)
    assert command == ["clang", "-fsyntax-only", "-DA", "-DB=two words", "-DA", "-w"]
    assert description.endswith(", with -w, with -DA -DB=two words -DA")


def test_earlier_names(tmp_path):
    """Compare by mangled name even when two rows have the same readable name."""
    (tmp_path / "results.json").write_text('{"files":[]}')
    table = tmp_path / "undefined.tsv"
    table.write_text("heading\ngame\tf\t_one\t1\tx\ty\t\t%s\nplatform\tf\t_two\t1\tx\ty\t\tgame\textra\n"
                     % compare.NAMED_BY_PORT)
    assert compare.earlier_link(tmp_path) == (set(), {"_one": ("game", False), "_two": ("platform", True)})
    table.write_text("heading\nshort\n")
    with pytest.raises(IndexError, match="list index out of range"):
        compare.earlier_link(tmp_path)


def test_loop_summary(tmp_path, monkeypatch):
    """Keep the indentation and the first six names in the summary and every change in the file."""
    link = SimpleNamespace(args=SimpleNamespace(compare="old"), out=tmp_path, built=[], rows=[], tell=Mock())
    monkeypatch.setattr(compare, "earlier_link", lambda folder: (set(), {}))
    details = ["gone\tf.cpp\tf%d" % i for i in range(7)]
    for result, expected in [((None, []), ""), (("loops", []), "  loops"),
                             (("loops", details), "  loops (f0; f1; f2; f3; f4; f5)")]:
        monkeypatch.setattr(compare, "compare_loops", lambda path, rows: result)
        compare.compare(link, [])
        assert link.tell.call_args.args[-1] == expected
    assert details[-1] in (tmp_path / "compare.txt").read_text()


def test_qualified_names():
    """Only symbols for the class itself return a class name in the third field."""
    for text, symbol, expected in [
            ("A::B::`vftable'", "??_7B@A@@6B@", ("A::B", "B", "A::B")),
            ("vtable for A::B", "_ZTVN1A1BE", ("A::B", "B", "A::B")),
            ("public: int A::operator int(void)", "?op", ("A::operator int", "operator int", None)),
            ("void (__cdecl *A::callback)(int)", "?ptr", ("A::callback", "callback", None)),
            ("A::B::call(int)", "_Zcall", ("A::B::call", "call", None))]:
        assert names.name_parts(text, symbol) == expected


def test_global_names(tmp_path, monkeypatch):
    """Measure with scopes intact and find declarations by the last identifier, including decorated C names."""
    plain = {"?i@A@@3HA": "int A::i", "_ZN1B1jE": "B::j", "_k@4": "k", "scope::k": "scope::k"}
    users = {name: ["caller.o"] for name in plain}
    link = SimpleNamespace(out=tmp_path, args=SimpleNamespace(jobs=1), plain=plain, compile_cmd=[], rows=[],
                           symbols=SimpleNamespace(asked_by=users), port_objects=set(), file_of=lambda obj: "caller.cpp",
                           index=SimpleNamespace(var_decls={"k": []}), write_list=Mock())
    measure, declarations = Mock(return_value={}), Mock(return_value=("", ""))
    monkeypatch.setattr(missing_globals, "files_to_try", lambda link, ident, files: files)
    monkeypatch.setattr(missing_globals, "global_sizes", measure)
    monkeypatch.setattr(missing_globals, "data_offsets", lambda objects, names: {})
    monkeypatch.setattr(missing_globals, "declared_at", declarations)
    missing_globals.stand_in_globals(link, plain)
    assert [name for _, name, _ in measure.call_args.args[2]] == ["A::i", "B::j", "k", "scope::k"]
    assert [call.args[1] for call in declarations.call_args_list] == ["i", "j", "k", "k"]


def test_bridge_rows(tmp_path):
    """A refusal can lack a target. Both decisions name the callers, but only a match adds a jump."""
    game = [{"object": "b", "file": "b.cpp"}, {"object": "a", "file": "a.cpp"}]
    tables = {obj: [("entry", "U", None)] for obj in ("a", "b")}
    bridge = linux_names.Bridge(None, [], tmp_path, game, [], tables, SimpleNamespace(runtime={}, helper={}), 1)
    candidate = linux_names.Candidate("entry", "entry", None, "C")
    bridge.refuse(candidate, "unknown")
    row = bridge.rows["entry"]
    assert (row.asked_in, row.target_name, row.status) == ("a.cpp, b.cpp", "", "not bridged: unknown")
    assert not bridge.jumps
    candidate.target_name = "_entry@4"
    bridge.bridge(candidate, bridge.jumps, convention="__stdcall")
    assert bridge.rows["entry"] == row._replace(target_name="_entry@4", status="bridged", convention="__stdcall")
    assert bridge.jumps == [("entry", "_entry@4")]


def test_bridge_target_heading(tmp_path, monkeypatch):
    """The target column also holds a Linux name when the port refers to a game global."""
    game = [{"object": "g", "file": "g.cpp"}]
    port = [{"object": "p", "file": "p.c"}]
    tables = {"p": [("?level@@3HA", "U", None)], "g": [("level", "D", 4)]}
    monkeypatch.setattr(linux_names, "demangle_all", lambda names: {"?level@@3HA": "int level"})
    bridge = linux_names.Bridge(None, [], tmp_path, game, port, tables, SimpleNamespace(runtime={}, helper={}), 1)
    bridge.make()
    headings, row = (tmp_path / "linux-names.tsv").read_text().splitlines()
    assert headings.split("\t")[2] == "target symbol"
    assert row.split("\t")[2] == "level"
    assert bridge.data == {"?level@@3HA": "level"} and bridge.made is None


def test_replacement_sources():
    """Name the file on each side and weaken only the game's object."""
    tables = {"p": [("port_link_replaces_f", "D", 1), ("f", "T", 8)], "g": [("f", "T", 4)]}
    rows, weaken = replacements.port_replacements(tables, [{"file": "g.cpp", "object": "g"}],
                                                  [{"file": "p.c", "object": "p"}])
    assert rows == [["f", "p.c", "8", "g.cpp", "4", "replaced (the sizes differ)"]]
    assert weaken == {"g": {"f"}}


def test_source_digest(monkeypatch):
    """Preserve the order, separators and undecodable file name bytes of an existing reuse record."""
    files = [(reuse.ROOT / "z\udcff", "first"), (reuse.ROOT / "a", "last")]
    monkeypatch.setattr(reuse, "source_files", lambda path, own: files)
    assert reuse.source_state("z") == hashlib.sha1(b"z\xff\tfirst\na\tlast").hexdigest()
    files.clear()
    assert reuse.source_state("z") == hashlib.sha1(b"").hexdigest()


def test_inline_variants(tmp_path, monkeypatch):
    """The names counted for an attempt and the rows of keep.tsv must agree.

    This check pairs C1 with C2 for constructors and D1 with D2 for destructors. An object that emits the
    other variant counts too. The exact name wins when both are present."""
    ctor, dtor = "_ZN1AC1Ev", "_ZN1AD1Ev"
    symbols = [(name, "W", 1) for name in ("_ZN1AC2Ev", "_ZN1AD2Ev", dtor)]
    link = SimpleNamespace(out=tmp_path, symbols_of_file={"a.cpp": []})
    monkeypatch.setattr(inline_units, "made_of", lambda file: "digest")
    unit = inline_units.Unit(link, "a.cpp", [(n, n, n) for n in (ctor, dtor, "absent")], [])
    assert unit.wanted_in(symbols) == {ctor, dtor}
    unit.source.parent.mkdir()
    unit.kept_try(0).touch()
    monkeypatch.setattr(inline_units, "write_record", lambda *args: None)
    unit.take(inline_units.Try(0, {ctor: "typed", dtor: "plain"}, False, symbols, {}, "", "", ""))
    assert [row[-1] for row in unit.rows] == [
        "kept (typed form) as its other variant _ZN1AC2Ev (the Linux-names bridge jumps to it)",
        "kept", "not kept: the unit does not emit it"]


def test_field_retries(tmp_path, monkeypatch):
    """Retry a rejected header through its source, skipping files without fields."""
    header, source = tmp_path / "x.h", tmp_path / "a.cpp"
    header.write_text("#define g_48574c record.x\n")
    source.write_text('#include "x.h"\n')
    monkeypatch.setattr(joined_names, "made_of", lambda f: "digest")
    monkeypatch.setattr(joined_names, "source_files", lambda f: [(f, "digest")])
    monkeypatch.setattr(joined_names, "WRITTEN", {})
    calls = Mock(return_value=SimpleNamespace(returncode=1, stderr=""))
    monkeypatch.setattr(joined_names, "run", calls)
    files = [str(header), str(source), str(header)]
    out = tmp_path / "fields"
    assert joined_names.inside_fields(files, [], out, 1)[2:] == ([files[0]] * 2, [files[0]] * 2)
    assert calls.call_count == 4
    unit = next(out.glob("*.cpp")).read_text()
    assert str(source) in unit and "g_48574c" in unit


def test_compiler_record(tmp_path):
    """The compiler must emit the final word. The reader needs all four, even for data."""
    bridge = linux_names.Bridge.__new__(linux_names.Bridge)
    bridge.folder = tmp_path
    data = linux_names.Candidate("item", "item", "item", "data")
    source = tmp_path / "check.cpp"
    bridge.write_check(source, "trial.cpp", [data])
    words = linux_names.ABI_CHECK_WORDS
    kind = linux_names.CC_DATA
    final = linux_names.ABI_CHECK_FINAL_WORD
    assert (words, kind, final) == (4, 5, 1)
    # Data records leave the third word unused.
    declaration = f"port_link_abi_check_0[{words}] = {{ {kind}, (int)sizeof(::item), 0, {final} }};\n"
    assert source.read_text().endswith(declaration)
    listing = tmp_path / "check.s"
    size = 8
    record = f"port_link_abi_check_0:\n.long {kind}\n.long {size}\n.long 0\n"
    listing.write_text(record)
    assert bridge.read_check(listing, "trial.cpp", [data])[data][1] == "not classified"
    listing.write_text(record + f".long {final}\n")
    assert bridge.read_check(listing, "trial.cpp", [data])[data][1] == [kind, size, 0, final]


def test_fastcall_qualifiers():
    """Check how callee_pops counts const and volatile arguments under __fastcall.

    A const float or double uses four or eight stack bytes respectively. A pointer goes in a register.
    Only the four-byte type check ignores volatile, so volatile float counts as zero stack bytes
    and volatile double gives an unknown count (None).
    """
    for argument, expected in (("const float", 4), ("volatile float", 0), ("double const", 8),
                               ("volatile double", None), ("const double *", 0)):
        assert missing_code.callee_pops("?f", "void __fastcall f(%s)" % argument, True, False) == (expected, False)


def test_table_replacement(tmp_path, monkeypatch):
    """A pointer into the port's definition counts only for a file with that definition."""
    monkeypatch.setattr(replacements, "data_symbols", lambda image: [(10, 4, "ptr"), (20, 4, "table")])
    monkeypatch.setattr(replacements, "image_reader", lambda image: lambda at, size: (21).to_bytes(4, "little"))
    rows = [["ptr", file, "", "", "", "replaced"] for file in ("a.c", "missing.c")]
    tables = {"a.o": [("table", "D", 4)]}
    built = [{"file": "a.c", "object": "a.o"}]
    assert replacements.replaced_in_image(tmp_path, rows, tables, built, {}) == 1
    assert [r[-2:] for r in rows] == [["table+1", "the port's (a.c)"], ["table+1", "NOT the port's"]]


def test_left_out_cells(tmp_path):
    """Keep a compiler error with tabs and line breaks in one cell."""
    path = tmp_path / "left.tsv"
    row = port_files.LeftOut("linux", "x.c", "", fails="yes", error="one\ttwo\nthree")
    port_files.write_left_out(path, [row])
    assert path.read_text().splitlines()[1] == "linux\tx.c\t\tyes\t\tone two three\t"


def test_allowed_omissions(tmp_path):
    """Always write the list. A Windows requirement still fails a link with --allow-left-out."""
    link = SimpleNamespace(out=tmp_path, left_out=[], args=SimpleNamespace(allow_left_out=True),
                           needed_left_out=[], tell=Mock())
    assert report.say_left_out(link) is False
    assert (tmp_path / "port-left-out.tsv").read_text().splitlines() == ["\t".join(port_files.LEFT_OUT_COLUMNS)]
    link.tell.assert_not_called()
    link.left_out.append(port_files.LeftOut("windows", "entry.c", "failed", "yes"))
    assert report.say_left_out(link) is False
    link.needed_left_out.append("entry.c")
    assert report.say_left_out(link) is True
    assert "every Windows image needs entry.c" in link.tell.call_args.args[-1]


def test_work_call_names():
    """A call's name is found as plain C, as Microsoft's stdcall and fastcall and as C++ on Linux spell it, and only as a
    whole."""
    for name in ("work", "_work@0", "@work@8", "_Z4workv"):
        assert runtime_calls.work_call_name(name, "work")
    for name in ("", "_work@", "_Z5workv", "worker"):
        assert not runtime_calls.work_call_name(name, "work")
    assert not runtime_calls.work_call_name("", "")


def test_frame_chain_stops(monkeypatch):
    """The chain includes a caller at the last executable byte, and ends at the first address that is no caller.

    The byte before each address is looked up. 9 leads to a byte before the first symbol, 11 into a stand-in of the
    link and 31 past the executable bytes."""
    monkeypatch.setattr(run_names, "text_symbols", lambda image: [(10, "port_link_test"), (20, "outer")])
    monkeypatch.setattr(run_names, "exec_ranges", lambda image: [(5, 30)])
    monkeypatch.setattr(run_names, "demangle_all", lambda names: {})
    names = run_names.RunNames("image")
    for stop in (9, 11, 31):
        text = "".join("port link: frame 0x%08x\n" % n for n in (30, stop, 21))
        assert fault_report.frame_chain(names, text) == [names.where(29)]


def test_library_frames(monkeypatch):
    """Keep each different address in a library's code once and in order, also two in one exported function, until the
    stand-in that ends the frame chain. One with no exported name just before it is left out."""
    monkeypatch.setattr(run_names, "dynamic_symbols", lambda path: [(2, "entry")])
    names = run_names.RunNames.__new__(run_names.RunNames)
    names.syms, names.ranges, names.image = [(20, "port_link_test")], [(20, 30)], "image"
    names.maps = [(0, 10, "r-xp", 0, "/sample.so"), (10, 20, "r--p", 10, "/sample.so")]
    assert names.host_frames([1, 3, 3, 12, 4, 21, 5]) == [
        "0x00000002 (the host library sample.so+0x2 (after its exported entry+0x0))",
        "0x00000003 (the host library sample.so+0x3 (after its exported entry+0x1))"]


def test_trace_completion_order(tmp_path, monkeypatch):
    """The files come in the order in which their first call ends, also one that fails. An unfinished call ends where it
    resumes: a file whose call ended meanwhile comes before it."""
    monkeypatch.setattr(run_files, "drive_folders", lambda root: {"a": str(root)})
    trace = tmp_path / "trace"
    trace.write_text('1 openat(AT_FDCWD, "%s/later", O_RDONLY <unfinished ...>\n'
                     '2 openat(AT_FDCWD, "%s/first", O_RDWR) = -1 EACCES\n'
                     '1 <... openat resumed>) = 4\n'
                     '2 openat(AT_FDCWD, "%s/first", O_RDONLY) = 5\n' % (tmp_path, tmp_path, tmp_path))
    rows, other = run_files.traced_files(trace, tmp_path)
    assert not other
    assert [row[1:6] for row in rows] == [("first", 2, 1, 1, "EACCES"), ("later", 1, 0, 0, "")]


def test_drive_sizes(tmp_path, monkeypatch):
    """Select the unit before rounding and omit the size only for a mapped drive."""
    monkeypatch.setattr(run_files, "mapped_drive", lambda drive: drive == "b")
    assert run_files.files_summary([]) == ""
    for size, expected in [(0, "0.0 KB"), (999_999, "1000.0 KB"), (1_000_000, "1.0 MB"),
                           (999_999_999, "1000.0 MB"), (1_000_000_000, "1.00 GB")]:
        rows = [(drive, "file", 1, 0, 0, "", size, "file") for drive in "ab"]
        assert run_files.files_summary(rows) == "a: 1 file opened (%s), b: 1 file opened" % expected
    (tmp_path / "a").mkdir()
    (tmp_path / "a/file").write_bytes(b"x")
    assert run_files.drive_summary(tmp_path) == "a: 1 file, 0.0 MB nominal"


def test_empty_frame(tmp_path):
    """A zero-height bitmap has no percentage. A negative height denotes a top-down image."""
    link = SimpleNamespace(out=tmp_path, args=SimpleNamespace(run=1, frame=0), run_note="")
    writer = run_report.Report(link, SimpleNamespace(ended={}), tmp_path, (None,) * 3)
    frame = tmp_path / "frame.bmp"
    header = bytearray(run_files.BMP_HEADER_BYTES)
    header[:2] = b"BM"
    struct.pack_into("<I", header, run_files.BMP_PIXEL_OFFSET, len(header))
    struct.pack_into("<iiHH", header, run_files.BMP_WIDTH_OFFSET, 1, 0, 1, 32)
    frame.write_bytes(header)
    writer.say_picture(frame)
    assert writer.rows == [("frame", "", "the newest frame: none written", "", "")]
    struct.pack_into("<i", header, run_files.BMP_HEIGHT_OFFSET, -1)
    assert run_files.bitmap_numbers(header + bytes(4)) == (1, 1, 0, 1)


def test_frame_report(tmp_path, monkeypatch):
    """A missing frame can still have counts. Include the percentage only for a picture."""
    link = SimpleNamespace(out=tmp_path, args=SimpleNamespace(run=1, frame=0), run_note="")
    writer = run_report.Report(link, SimpleNamespace(ended={}), tmp_path, (None,) * 3)
    frame = tmp_path / "frame.bmp"
    run_files.companion_file(frame).write_text("counts")
    writer.say_picture(frame)
    assert writer.rows[0] == ("frame", "", "the newest frame: none written", "", "")
    assert (tmp_path / "frame-counts.tsv").read_text() == "counts"
    link.args.frame = 5
    monkeypatch.setattr(run_report, "frame_numbers", lambda path: (3, 2, 1, 2))
    writer.say_picture(frame)
    words = "frame 5: 3 x 2, 1 pixels not black (16.7%), 2 distinct colors"
    assert writer.rows[-2] == ("frame", "", words, "run/frame.bmp", "")
    assert writer.notes[-1] == "the frame file: " + words


def test_poll_thread_state(monkeypatch):
    """After waitid fails, retry a running thread but return immediately when the directory disappears."""
    system = SimpleNamespace(P_PID=1, WSTOPPED=2, WNOWAIT=4, WNOHANG=8,
                             waitid=Mock(side_effect=[None, OSError()]), listdir=Mock(side_effect=[["9"], OSError()]))
    monkeypatch.setattr(run_threads, "os", system)
    monkeypatch.setattr(run_threads, "open", Mock(return_value=io.StringIO("9 (a) b) R")), raising=False)
    sleeps = []
    monkeypatch.setattr(run_threads, "time", SimpleNamespace(monotonic=lambda: sum(sleeps), sleep=sleeps.append))
    run_threads.stand_still(9)
    assert sleeps == [run_threads.WAITID_POLL_SECONDS, run_threads.THREAD_STATE_POLL_SECONDS]


def test_census_readings(monkeypatch):
    """Ignore a failed reading between two masks and skip a thread whose name disappears."""
    first, second, third = [number for number, _ in run_threads.CENSUS_FAULT_SIGNALS[:3]]

    def status(*signals):
        return io.StringIO("SigBlk: %x\n" % sum(1 << (number - 1) for number in signals))

    files = [io.BytesIO(b""), io.StringIO("main\n"), status(first, second), OSError(), OSError(), status(second, third)]
    monkeypatch.setattr(run_threads, "open", Mock(side_effect=files), raising=False)
    monkeypatch.setattr(run_threads, "thread_ids", lambda pid: [10, 11])
    monkeypatch.setattr(run_threads, "CENSUS_MASK_READS", 3)
    monkeypatch.setattr(run_threads, "CENSUS_MASK_GAP", 0)
    census = run_threads.thread_census(10, dict(taken=0, address=4, rows=1))
    assert census["taken"] is None and census["read"] == 0
    assert list(census["threads"]) == [10]
    assert census["threads"][10]["blocked"] == [second]
    words = run_threads.census_thread_words(census, 10)
    assert words.startswith("named main; blocks a bus error (a bad address, an illegal instruction blocked in a read")


def test_thread_descriptions():
    """Only the stopped state differs between the two Linux reports. Windows supplies its own words."""
    stopped, futex, unknown_call = -1, 240, 999     # beside None: the thread runs
    states = [None, stopped, futex, unknown_call]
    threads = [(n, False, call, None, None, b"") for n, call in enumerate(states)]
    report = run_report.Report(SimpleNamespace(args=SimpleNamespace(run=1), run_note=""),
                               SimpleNamespace(ended={}, err="", census=None, threads=threads), None, (None,) * 3)
    report.say_threads()
    expected = ["running", "running (read with the run stopped)", "waiting (a futex)", "in system call 999"]
    assert [row[2] for row in report.rows] == expected
    expected[1] = "running (stopped)"
    assert [sample_report.SampleReport.doing(call) for call in states + ["in the image"]] == expected + ["in the image"]


@pytest.mark.parametrize("suffix, place", [("", ""), ("port link: called from 0x00000015\n", "at 20")])
def test_missing_call_site(suffix, place):
    """Use the same optional call site in the missing row and in the explanation of the stop."""
    run = SimpleNamespace(ended={}, status=run_report.STOP_EXIT, err="port link: missing game: f() [_f]\n" + suffix)
    link = SimpleNamespace(args=SimpleNamespace(run=1, run_through=False), run_note="")
    report = run_report.Report(link, run, None, (None,) * 3)
    report.where = lambda at: "at %d" % at
    report.say_end()
    assert report.rows[0] == ("missing", "game", "f()", "_f", place)
    assert report.ending == "the run stopped at the first missing function: f() (game)" + (
        ", called from " + place if place else "")


def test_repeated_pictures():
    """Count a repeat again only after a different checksum also repeats."""
    pictures = [(i, [], None, (checksum, 1, 1)) for i, checksum in enumerate("aabaabba")]
    report = sample_report.SampleReport(None, SimpleNamespace(code=None, samples=pictures), None, None)
    report.say_pictures()
    assert report.notes == ["the pictures sampled: 8, 2 distinct, a picture seen again 3 times (first at 1.0 s, as at 0.0 s)"]


def test_failed_link_logs(tmp_path, monkeypatch):
    """All three links keep both streams on failure. Only the last lists the assembler first."""
    step = SimpleNamespace(out=tmp_path, early=None, paths=[], microsoft=True, tables={}, unlink={},
                           args=SimpleNamespace(no_host_link=False, run_through=False, stack_words=1), link_names={})
    result = SimpleNamespace(returncode=1, stdout="output\n", stderr="warning: missing\n")
    monkeypatch.setattr(host_link, "run", lambda command: result)
    monkeypatch.setattr(host_link, "gnu_ld", lambda: "ld")
    monkeypatch.setattr(host_link, "host_link_command", lambda *args: ["driver", "object"])
    monkeypatch.setattr(host_link, "program_refused", lambda link: None)
    monkeypatch.setattr(host_link, "missing_functions", lambda link: ({}, []))
    monkeypatch.setattr(host_link, "stand_in_globals", lambda *args: [])
    monkeypatch.setattr(host_link, "assembled", lambda *args: tmp_path / "stand.o")
    monkeypatch.setattr(host_link, "assemble_command", lambda *args: ["as", "stand.s"])
    host_link.link_plain(step)
    host_link.link_with_libraries(step)
    host_link.link_program(step)
    streams = "output\nwarning: missing\n"
    plain = (tmp_path / "link.log").read_text()
    assert plain.startswith("ld -m elf_i386 ") and plain.endswith("objects.rsp\n" + streams)
    assert (tmp_path / "host-link.log").read_text() == "driver object\n" + streams
    assert (tmp_path / "run-link.log").read_text() == "as stand.s\ndriver object\n" + streams
    assert not step.linked and not step.made


def test_unresolved_for_definition_choice(tmp_path, monkeypatch):
    """An object-local definition counts. A weak reference alone leaves a strong request unresolved."""
    tables = {"game": [("local", "U", 0), ("weak", "U", 0), ("helper", "U", 0)],
              "other": [("local", "t", 0), ("weak", "w", 0)]}
    step = SimpleNamespace(out=tmp_path, paths=[], keys=lambda: list(tables), tables=tables, unlink={}, link_names={},
                           built=[{"object": "game"}], port_built=[], replaced=[], microsoft=True,
                           host=SimpleNamespace(runtime={}, helper={"helper": "cc"}))
    choose = Mock(return_value=[])
    monkeypatch.setattr(doubled.whole, "Program", Mock())
    monkeypatch.setattr(doubled.whole, "choose", choose)
    monkeypatch.setattr(doubled, "whole_known", lambda: ({}, {}))
    monkeypatch.setattr(doubled, "set_doubles_aside", Mock())
    doubled.choose_definitions(step)
    assert choose.call_args.args[3] == {"weak"}


def test_nm_readers(tmp_path, monkeypatch):
    """A later data definition wins. Skip short lines and code in the counters, and strip export versions."""
    output = "\n U unknown\n1 B counter\n2 d counter\n3 T counter\n4 D counter extra\n5 T thread@@v1\n"
    monkeypatch.setattr(progress, "PROGRESS_FIELDS", ())
    monkeypatch.setattr(progress, "WORK_COUNTER", "counter")
    monkeypatch.setattr(subprocess, "run", Mock(return_value=SimpleNamespace(stdout=output)))
    assert progress.progress_fields("test", tmp_path) == ([(progress.WORK_LABEL, 2, "<I")], "")
    assert run_threads.image_exports("test", "thread")
    assert not run_threads.image_exports("test", "v1")


def test_library_exports(tmp_path, monkeypatch):
    """Read the library once, retaining only its exported functions in address order."""
    path = str(tmp_path / "library")
    command = Mock(return_value=SimpleNamespace(stdout="1 B counter\n3 T call\n5 i thread@@v1\n"))
    monkeypatch.setattr(subprocess, "run", command)
    monkeypatch.setattr(run_names, "_DYNAMIC_SYMBOLS", {})
    for _ in range(2):
        assert run_names.dynamic_symbols(path) == [(3, "call"), (5, "thread")]
    command.assert_called_once()
    assert command.call_args.args[0][1:] == ["-D", "-n", "--defined-only", path]


def test_script_globals(monkeypatch):
    """Skip rows with the wrong field count and read-only symbols. The scenario alone is optional."""
    symbols = SimpleNamespace(stdout="\n U missing\nxx D unrelated\n00 R g_scenario\n00 D g_scenario extra\n")
    monkeypatch.setattr(subprocess, "run", Mock(return_value=symbols))
    expected = {}
    for i, name in enumerate(scripts.SCRIPT_GLOBALS):
        assert scripts.script_globals("image") == {}
        symbols.stdout += "%x b ?%s@@3HA\n" % (i, name)
        expected[name] = i
    assert scripts.script_globals("image") == expected
    symbols.stdout += "ff D g_scenario\n"
    assert scripts.script_globals("image") == dict(expected, g_scenario=255)


def test_replacement_report(tmp_path, monkeypatch):
    """Keep a withdrawn replacement out of the count and leave room for both image columns without a program."""
    link = SimpleNamespace(out=tmp_path, record={}, tables={}, unlink={}, port_built=[], write_list=Mock(), tell=Mock())
    rows = [["kept", "p.c", "4", "g.cpp", "8", "replaced (the sizes differ)"],
            ["lost", "p.c", "4", "g.cpp", "4", "not replaced: copy failed"],
            ["also_kept", "p.c", "4", "g.cpp", "4", "replaced"]]
    monkeypatch.setattr(replacements, "data_symbols", lambda image: [])
    monkeypatch.setattr(replacements, "image_reader", lambda image: lambda at, size: None)
    for image in (None, tmp_path / "program"):
        link.replaced = [row.copy() for row in rows]
        replacements.list_replaced(link, image)
        table = list(link.write_list.call_args.args[2])
        verdict = "" if image is None else "not checked: the image does not hold its bytes"
        assert [list(row) for row in table] == [rows[0] + ["", verdict], rows[1] + ["", ""], rows[2] + ["", verdict]]
        assert link.record["replaced"] == ["kept", "also_kept"]
        assert "1 marked but not replaced: lost (not replaced: copy failed)" in link.tell.call_args.args[1]
