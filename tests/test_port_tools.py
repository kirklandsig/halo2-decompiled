"""Test the port's Python tools without starting a game, a compiler or an Android tool.

Start at test_play_checks_with_the_same_name for port/play/test.py and
test_probe_includes for the compiler probe. The shared test helpers start at
test_fresh_overrides and cover settings, Wine folders, made-up discs and timing.
Start at test_apk_alignment for Android packaging, test selection and output.
"""

import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace

import pytest


@pytest.fixture(autouse=True)
def tool_imports(monkeypatch):
    """Put the repository's root on the import path, so that "from port import probe" works.
    This holds for both launchers, pytest and python -m pytest. The tools change sys.path and
    sys.dont_write_bytecode as they load. Monkeypatch restores both after each test."""
    monkeypatch.syspath_prepend(str(Path(__file__).resolve().parents[1]))
    monkeypatch.setattr(sys, "dont_write_bytecode", True)


@pytest.mark.skipif(sys.platform != "linux", reason="the play checks use Linux fork")
def test_play_checks_with_the_same_name():
    """Each selected check runs once, even if two modules give their checks the same name."""
    play = Path(__file__).resolve().parents[1] / "port" / "play"
    program = """
import os
import test

test.common.CHECKS.clear()

@test.common.check
def shared_name():
    pass

@test.common.check
def shared_name():
    raise test.common.Skip("second check")

@test.common.check
def shared_name():
    raise ValueError("third check")

@test.common.check
def shared_name_early_exit():
    os._exit(7)

raise SystemExit(test.main())
"""
    result = subprocess.run([sys.executable, "-B", "-c", program, "-k", "shared_name", "-j", "1"],
                            cwd=play, capture_output=True, text=True, timeout=30)
    assert result.returncode == 1, result.stderr
    assert result.stdout.splitlines() == [
        "pass  shared_name", "skip  shared_name: second check", "FAIL  shared_name: ValueError: third check",
        "FAIL  shared_name_early_exit: its process ended with 7",
        "port/play test: 1 passed, 2 failed, 1 skipped"]


def test_probe_includes():
    from port import probe

    tail = [*("-I" + folder for folder in probe.source_tree.include_folders()), "-Ibuild/port/shim"]
    assert probe.includes(probe.settings()) == [
        "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", *tail]
    args = probe.settings(compat="compiler", platform="headers")
    assert probe.includes(args) == ["-include", "compiler/msvc.h", "-Icompiler", "-Iheaders", *tail]
    del args.platform
    assert probe.includes(args)[3] == "-Iport/platform"


@pytest.mark.parametrize("options, expected", [
    ([], "gcc cdecl"),
    (["--strip-asm", "--game-build"], "gcc cdecl --strip-asm GAME_BUILD=1"),
    (["--compiler", "clang", "--no-game-build"], "clang msvc gnu++11 fastcall"),
    (["--compiler", "clang", "--objects", "--opt", "0", "--platform", "custom"],
     "clang msvc gnu++11 fastcall GAME_BUILD=1 -O0 platform custom"),
])
def test_probe_mode(monkeypatch, options, expected):
    from port import probe

    monkeypatch.setattr(sys, "argv", ["probe.py", *options])
    assert probe.mode_name(probe.options()) == expected


def test_arm_float_options(monkeypatch):
    from port import probe

    monkeypatch.delenv("HALO2_PORT_TYPE_CHECKS", raising=False)
    # as_written keeps command() from writing changed sources, so its output folder can be None.
    args = probe.settings(target="arm64-32", as_written=True, cc="cdecl")
    assert "-DPORT_PLAIN_FLOATS" not in probe.command(args, "file.cpp", None)
    args.plain_floats = True
    assert probe.command(args, "file.cpp", None).count("-DPORT_PLAIN_FLOATS") == 1
    # LLVM writes 2**31 as 0x41E0000000000000. From there on a PC's cast gives 0x80000000, and ARM's the nearest integer.
    cast = probe.pc_casts("%i = fptosi float %f to i32")
    assert "fcmp olt float %f, 0x41E0000000000000" in cast


def test_probe_shift_names():
    """Each variable shift gets its own masked count. A constant shift needs none."""
    from port import probe

    code = "%a = shl i32 %x, %n\n%b = ashr i32 %a, 1\n%c = lshr i32 %b, %m"
    assert probe.pc_shifts(code).splitlines() == [
        "%port.count.0 = and i32 %n, 31", "%a = shl i32 %x, %port.count.0",
        "%b = ashr i32 %a, 1",
        "%port.count.1 = and i32 %m, 31", "%c = lshr i32 %b, %port.count.1"]


def test_probe_output_names(tmp_path, monkeypatch):
    """Game files use the basename. Other sources keep their folder in both output names."""
    import os
    from port import probe

    args = probe.settings(objects=True, opt="1", plain_floats=True)
    (tmp_path / "obj").mkdir()

    def compile_object(command, env):
        assert env["LC_ALL"] == env["LANG"] == "C"
        Path(command[command.index("-o") + 1]).touch()
        return SimpleNamespace(returncode=0, stderr="")

    monkeypatch.setattr(probe, "run_compiler", compile_object)
    for source, stem in [("src/saves/example.cpp", "example"), (os.path.join("other", "example.cpp"), "other__example")]:
        probe.compile_file(args, source, tmp_path)
        assert (tmp_path / (stem + ".log")).is_file()
        assert (tmp_path / "obj" / (stem + ".o")).is_file()


def test_probe_object_names(monkeypatch):
    """Read paths with colons and keep the survey and Windows rules for definitions separate."""
    from port import probe

    first, second = Path("a: b: c/one.o"), Path("two.o")
    calls = []

    def run(command, **kwargs):
        assert command[:2] == ["nm", "-A"]
        calls.append(command[2:])
        lines = ["unknown: 0000 T ignored", "no symbols"]
        if str(first) in command:
            lines += [f"{first}: 0000 T code", f"{first}: 0004 t local", f"{first}:    U outside"]
        if str(second) in command:
            # GNU nm can put the address directly after the colon.
            lines += [f"{second}:0000 D data", f"{second}:    U outside", f"{second}:    w weak"]
        return SimpleNamespace(stdout="\n".join(lines))

    monkeypatch.setattr(probe.subprocess, "run", run)
    assert probe.object_names("nm", [first, second]) == ({"code", "local", "data"}, {"outside": {"one", "two"}})
    assert probe.coff_names({"nm": "nm"}, [first, second], run, step=1) == {
        first: ({"code": "T"}, {"outside"}), second: ({"data": "D"}, {"outside"})}
    assert probe.object_names("nm", []) == (set(), {})
    assert calls == [[str(first), str(second)], [str(first)], [str(second)]]


def test_fresh_overrides(monkeypatch):
    from port import test_settings

    monkeypatch.setenv("HALO2_PORT_ROOT", "test")
    monkeypatch.setenv("HALO2_PORT_WINDOW", "1")
    assert "HALO2_PORT_WINDOW" not in test_settings.fresh()
    assert test_settings.fresh(windows=True)["HALO2_PORT_ROOT"] == "Z:test"
    env = test_settings.fresh(windows=True, HALO2_PORT_ROOT="", HALO2_PORT_WINDOW="0")
    assert env["HALO2_PORT_ROOT"] == "" and env["HALO2_PORT_WINDOW"] == "0"


def test_program_headers(tmp_path, monkeypatch):
    from port import test_settings

    monkeypatch.setattr(test_settings, "BUILD", tmp_path)
    file = tmp_path / "candidate"
    file.write_bytes(b"MZ")
    assert test_settings.program([file]) == file
    # The header can end before the type byte if the build stopped while writing it.
    file.write_bytes(b"\x7fELF")
    assert test_settings.program([file]) is None
    # kind is the ELF file type, at offset 16. Programs have 2 (executable) or 3 (shared object, or an executable that
    # can load at any address). 1 is an object file and 4 a core dump.
    for kind in (1, 2, 3, 4):
        file.write_bytes(b"\x7fELF" + bytes(12) + bytes([kind, 0]))
        assert test_settings.program([file]) == (file if kind in (2, 3) else None)


@pytest.mark.skipif(sys.platform == "win32", reason="Wine uses Unix symlinks with drive letters")
def test_prefix_replaces_only_destination(tmp_path):
    from port import test_wine_folder

    source, destination = tmp_path / "original", tmp_path / "copy"
    (source / "drive_c").mkdir(parents=True)
    destination.mkdir()
    (destination / "old").touch()
    names = ("system.reg", "user.reg", "userdef.reg", ".update-timestamp")
    for name in names:
        (source / name).write_text(name)
    assert test_wine_folder.own_prefix(source, destination) == destination
    assert not (destination / "old").exists()
    assert (destination / "dosdevices/c:").resolve() == source / "drive_c"
    for name in names:
        assert (destination / name).read_text() == (source / name).read_text() == name


def test_disc_offsets(tmp_path, monkeypatch):
    """Check both markers and follow a directory entry to the file, including the partition offset."""
    import struct
    from port import test_discs as discs

    # A shorter mark exposes any fixed padding at the end of the sector.
    monkeypatch.setattr(discs, "MARK", b"test mark")
    path = tmp_path / "test.iso"
    base = 17 * discs.SECTOR
    tables = {}
    entries = {}

    def remember(folder, table, offsets):
        entries[folder] = offsets
        return table

    files = {"maps/a": b"one", "maps/b": b"two"}
    offsets = discs.make_image(path, files, base, remember, tables, last=True, far=3)
    data = path.read_bytes()
    assert discs.ROOT_INFO_SECTOR == 32
    start = base + discs.ROOT_INFO_SECTOR * discs.SECTOR
    header = data[start:start + discs.SECTOR]
    assert header.startswith(discs.MARK) and header.endswith(discs.MARK)
    sector, size = struct.unpack_from("<II", header, len(discs.MARK))
    assert tables[""] == (base + sector * discs.SECTOR, size)
    for name in ("a", "b"):
        entry = tables["maps"][0] + entries["maps"][name]
        _, _, sector, size, _, _ = discs.ENTRY_HEADER.unpack_from(data, entry)
        offset = offsets["maps/" + name]
        assert offset == base + sector * discs.SECTOR
        assert data[offset:offset + size] == files["maps/" + name]


def test_witness_times_probe(monkeypatch):
    """The fiftieth sleep includes the time spent in the probe, even when it returns false."""
    from port import test_witness

    now = 0.0
    naps = 0

    def sleep(seconds):
        nonlocal now, naps
        now += seconds
        naps += 1
        assert naps <= 50

    def probe():
        nonlocal now
        assert naps == 50
        now += 0.1
        witness.over.set()
        return False

    monkeypatch.setattr(test_witness, "time", SimpleNamespace(monotonic=lambda: now, sleep=sleep))
    witness = test_witness.Witness(probe)
    witness.run()
    assert witness.longest == pytest.approx(0.1)
    assert witness.saw_a_hold_up()


def test_apk_alignment(monkeypatch, tmp_path):
    from port.android import link

    # build_app.py says "import link" and means port/android/link.py. Its folder is not on the import path here.
    monkeypatch.setitem(sys.modules, "link", link)
    from port.android import build_app

    commands = []

    def run(tool, *args):
        if tool.name == "zipalign":
            commands.append(args)

    tools = SimpleNamespace(bin=tmp_path)
    args = SimpleNamespace(key=tmp_path / "key", password=None)
    base, apk = tmp_path / "base.apk", tmp_path / "game.apk"
    build_app.align_and_sign(run, tools, args, base, apk)
    build_app.verify_apk(run, tools, apk)
    # Native libraries are aligned to 16 KiB, other files to 4 bytes. With -c zipalign only checks.
    assert commands == [("-P", "16", "4", base, tmp_path / "aligned.apk"), ("-c", "-P", "16", "4", apk)]


def test_android_test_selection(monkeypatch, tmp_path):
    from port.android import test as android

    monkeypatch.chdir(tmp_path)
    monkeypatch.setattr(android, "ROOT", tmp_path)
    monkeypatch.setattr(android, "load", lambda name, path: None)
    device_steps = ["run_device_tests", "run_surface_test", "run_direct_test"]
    all_steps = ["require_current_links"] + device_steps + ["check_exports", "play_on_loan", "compare_bionic_pictures"]
    steps = []
    for step in all_steps:
        monkeypatch.setattr(android, step, lambda *args, step=step: steps.append(step))
    monkeypatch.setattr(sys, "argv", ["test.py", "ndk", "--devices"])
    android.main()
    assert steps == device_steps
    steps.clear()
    sys.argv.pop()
    android.main()
    assert steps == all_steps


def test_android_hashes_the_picture_it_compared(monkeypatch, tmp_path, capsys):
    from hashlib import sha256
    from port.android import test as android

    # Stand in for the compiler and the two runs of the static Bionic test program.
    monkeypatch.setattr(android.subprocess, "run", lambda *args, **kwargs: None)
    answers = SimpleNamespace(one_processor=lambda: [])

    # compare_bionic_pictures() exits unless the log has the page size and the message about the missing map.
    def run_test(out, name, command):
        size = name.removeprefix("bionic-")
        return f"Bionic page size {size}\nthere is no mainmenu.map "

    monkeypatch.setattr(android, "run_test", run_test)
    pictures = {"bionic-4096.bmp": b"first", "link-start.bmp": b"first",
                "bionic-16384.bmp": b"second", "link-moved.bmp": b"second"}
    films = []
    monkeypatch.setattr(android.film_in_app, "make_drive", films.append)
    monkeypatch.setattr(android.film_in_app, "heard", lambda wave: None)
    # Each file can be read only once. The hash must come from the bytes that were compared, not from a second read.
    kept = dict(pictures)
    monkeypatch.setattr(Path, "read_bytes", lambda path: pictures.pop(path.name))
    linux = tmp_path / "linux"
    android.compare_bionic_pictures(tmp_path, tmp_path, tmp_path, linux, answers)
    assert not pictures and len(films) == 2
    tones = "PASS the film's own tones arrive on both sides"
    assert capsys.readouterr().out.splitlines() == [
        "PASS same BMP sha256 " + sha256(b"first").hexdigest(), tones,
        "PASS same BMP sha256 " + sha256(b"second").hexdigest(), tones]

    # A film whose sound does not arrive ends the test and says what was heard.
    pictures.update(kept)
    monkeypatch.setattr(android.film_in_app, "heard", lambda wave: "the left side has 0.00 s of sound in a row")
    with pytest.raises(SystemExit, match="the film's sound does not arrive: the left side has 0.00 s"):
        android.compare_bionic_pictures(tmp_path, tmp_path, tmp_path, linux, answers)
