"""Test the port's Python tools without starting a game, a compiler or an Android tool.

The tools are probe.py (compiler options), test_settings.py (a test's environment), test_wine_folder.py (a test's
Wine folder), android/build_app.py (APK alignment) and android/test.py (which steps run, and the picture and film checks).
"""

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
    device_steps = ["run_device_tests", "run_surface_test"]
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

    # Stand in for the compiler and the two runs of the Android library.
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
