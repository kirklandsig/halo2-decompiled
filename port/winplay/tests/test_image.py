"""port/winplay/tests/test_image.py checks how the harness builds the Windows program and reports build failures.
It checks which files and definitions are missing and when the report links a missing definition to a crash."""

import json
import os
import re
import struct
import sys
from types import SimpleNamespace

from winplay import faults, image, session
from winplay.paths import ROOT, load_script
from winplay.tests.support import capture, check, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.test_faults import PE_POINTER_AT


@check
def link_reader_import():
    """An incomplete or broken reader leaves bytecode settings alone and returns None."""
    with scratch_folder() as folder:
        path = os.path.join(folder, "reader.py")
        before = sys.dont_write_bytecode
        for body in ("", "raise ValueError()"):
            with open(path, "w") as f:
                f.write(body)
            assert image.load_link(path) is None
            assert sys.dont_write_bytecode == before and not os.path.exists(os.path.join(folder, "__pycache__"))


@check
def image_header_boundaries():
    """Check where the two readers of an image's header differ.
    image_header(), used to find the process, needs MZ and all 60 header bytes in the first 4096.
    ImageCode, which gives the file's bytes by address, needs neither."""
    with scratch_folder() as folder:
        path = os.path.join(folder, "test.exe")
        head = bytearray(4096)
        head[:2] = b"MZ"
        at = len(head) - 60
        struct.pack_into("<I", head, PE_POINTER_AT, at)
        head[at:at + 4] = b"PE\0\0"
        for data, found, readable in ((head, True, True), (head[:-1], False, True),
                                      (b"xx" + head[2:], False, True), (head[:63], False, False),
                                      (head[:at] + bytes(60), False, False)):
            with open(path, "wb") as f:
                f.write(data)
            assert image.image_header(path)[0] == (at if found else None)
            assert bool(faults.ImageCode(path).data) == readable


@check
def missing_name_limit():
    """A link failure counts every missing name but lists only the first twelve for this image."""
    with scratch_folder() as folder:
        log = os.path.join(folder, "link.out")
        with open(log, "w") as f:
            for k in range(13):
                f.write("missing from image-msvcrt.exe: name_%02d (platform)\n" % k)
        run = session.Run.__new__(session.Run)
        run.library = "msvcrt"
        text = run.no_image_text(4, log)
        assert "this image lacks 13 names" in text and "name_11 (platform)" in text and "name_12" not in text
        with open(log, "w") as f:
            f.write("missing from image-msvcrt.exe: only (platform)\n")
        assert run.no_image_text(4, log).endswith("this image lacks 1 name: only (platform)")


@check
def link_patterns():
    """The crash and missing-function patterns are port/link.py's own, and the options the harness passes are ones the link
    has."""
    folder, text = os.path.join(ROOT, "port", "linker"), ""     # (port/link.py's modules)
    for name in sorted(n for n in os.listdir(folder) if n.endswith(".py")):
        with open(os.path.join(folder, name)) as f:
            text += f.read()

    def literal(name):
        m = re.search(r"^%s = re\.compile\(((?:\s*r\"(?:[^\"\\]|\\.)*\"\s*)+)\)" % name, text, re.M)
        assert m, "port/link.py has no %s" % name
        return "".join(re.findall(r'r"((?:[^"\\]|\\.)*)"', m.group(1)))
    assert literal("WINDOWS_CRASH_RE") == faults.CRASH_RE.pattern, "the link reads another crash line"
    assert literal("WINDOWS_MISSING_RE") == faults.MISSING_RE.pattern, "the link reads another missing line"
    for name, value in (("WINDOWS_TIME_STATUS", faults.TIME_STATUS), ("WINDOWS_BASE", image.IMAGE_BASE)):
        m = re.search(r"^%s = (\w+)" % name, text, re.M)
        assert m and int(m.group(1), 0) == value, "port/link.py's %s is not %s" % (name, value)
    for option in ("--windows", "--define", "--port-opt", "--reuse", "--tag", "--jobs", "--compiler"):
        assert '"%s"' % option in text, "port/link.py has no %s" % option
    player_folder = load_script("winplay_player_folder", os.path.join(ROOT, "port", "link", "player_folder.py"))
    assert set(image.AS_PLAYERS_GET_IT) <= set(player_folder.LINK), (
        "a player's program is built otherwise: %s" % (player_folder.LINK,))
    probe = load_script("winplay_probe", os.path.join(ROOT, "port", "probe.py"))
    assert image.LIBRARIES == probe.WINDOWS_C_LIBRARIES, "the link makes a program for each of %s" % (probe.WINDOWS_C_LIBRARIES,)
    return "2 patterns, 2 numbers and 7 options"


def run_image(stage, env, name, *arguments):
    """Run the harness without game data and return both reports after a successful run."""
    status, out, err = capture(stage.argv("--no-data", *arguments, "--name", name), env)
    assert status == 0, err + out
    return stage.report(name), stage.text(name)


@check
def left_out_images():
    """Check how the harness handles a port file that fails to compile for Windows.
    Without --allow-left-out, the harness stops before Wine runs and shows the linker's error and the flag.
    With the flag, it requests the image and records the flag in the build note. The report calls this a
    scratch image and names the failed file. It omits files excluded by rule. Dropping the flag forces a rebuild."""
    with Stage() as stage:
        env = dict(stage.env(), FAKE_LEFT_OUT="port/library/example.c")
        status, o, err = capture(stage.argv("--no-data", "--name", "refused"), env)
        assert status != 0 and "the link made no msvcrt image (exit 3" in err and \
            "windows link: failed, not linked: 1 port file" in err and "with --allow-left-out the harness" in err, err
        assert not os.path.exists(stage.seen), "Wine ran without an image"
        report, text = run_image(stage, env, "allowed", "--allow-left-out")
        calls = stage.link_calls()
        assert "--allow-left-out" not in calls[0].split() and "--allow-left-out" in calls[1].split(), calls
        assert report["settings"]["left_out"] == [{"file": "port/library/example.c", "why": "left out: does not "
                                                   "compile: use of undeclared identifier 'X'"}], report["settings"]
        assert "a scratch image: port files left out of it or built from a scratch form: port/library/example.c" \
            in text and "gamepad_evdev" not in text, text
        note = os.path.join(stage.port_out, "winplay", "windows", "winplay-build.json")
        with open(note) as f:
            assert json.load(f).get("allow_left_out") is True
        report, text = run_image(stage, stage.env(), "plain")
        assert len(stage.link_calls()) == 3, "an image built with --allow-left-out was used without it"
        assert report["settings"]["left_out"] == [] and "a scratch image" not in text, text
    return "refused, allowed, and built anew without the flag"


@check
def required_file_refusal():
    """Keep the linker's reason for stopping when even a scratch image needs the file."""
    with scratch_folder() as folder:
        log = os.path.join(folder, "link.out")
        refusal = ("windows link: failed, not linked: 1 port file does not compile for Windows, "
                   "and the image cannot do without it: port/runtime/files.c")
        with open(log, "w") as f:
            f.write(refusal + "\n")
        run = session.Run.__new__(session.Run)
        run.library = "msvcrt"
        for allowed in (False, True):
            run.args = SimpleNamespace(allow_left_out=allowed)
            text = run.no_image_text(3, log)
            assert refusal in text and "--allow-left-out" not in text, text


@check
def left_out_list():
    """Read which port files were left out of an image from the list beside it.
    A file built from another source in its place (--windows-source) counts as left out too.
    An image with no list gives an empty result."""
    with scratch_folder() as d:
        with open(os.path.join(d, image.PORT_FILES_NAME), "w") as f:
            f.write("file\tWindows build\tnote\nport/library/a.c\tbuilt\tfrom x.c in its place "
                    "(--windows-source); C\nport/library/b.c\tnone\tneeds <x.h>\n")
        got = image.image_left_out(os.path.join(d, "image-msvcrt.exe"))
        assert got == [("port/library/a.c", "built from a scratch form: from x.c in its place (--windows-source)"),
                       ("port/library/b.c", "left out: needs <x.h>")], got
        assert image.image_left_out(os.path.join(d, "nowhere", "image-msvcrt.exe")) == []
    return "2 of 2 files"


@check
def names_missing_images():
    """Check that the harness refuses to run when the image lacks names.
    Its message lists the missing names and the flag --allow-missing. With that flag the run goes on."""
    with Stage() as stage:
        env = dict(stage.env(), FAKE_NAMES_REFUSED="example_gone")
        status, o, err = capture(stage.argv("--no-data", "--tag", "gone", "--name", "gone"), env)
        assert status != 0 and "the link made no msvcrt image (exit 4" in err and \
            "windows link: failed, names missing: 1 name" in err and "with --allow-missing the harness" in err and \
            "this image lacks 1 name: example_gone (platform)" in err, err
        run_image(stage, env, "gone2", "--tag", "gone", "--allow-missing")
        assert "--allow-missing" in stage.link_calls()[-1].split()
    return "refused, and allowed"


@check
def link_refusals():
    """Check which option the harness suggests for each linker failure message.
    For an unrelated failure the harness returns no option and reports the linker's own message."""
    with scratch_folder() as d:
        log = os.path.join(d, "link.log")
        for words, option in (
                ("windows link: failed, not linked: 1 port file\n", "--allow-left-out"),
                ("  msvcrt.dll: x\n    missing from image-msvcrt.exe: a_name (library), referred to by y\n"
                 "windows link: failed, names missing: 1 name\n", "--allow-missing"),
                ("failed: no Windows program: image-msvcrt.exe: a_name is defined by a.obj and by b.obj; link.py exits with 7\n",
                 None)):
            with open(log, "w") as f:
                f.write(words)
            assert image.refusal_flag(image.link_refusal(log)) == option, words
            if option == "--allow-missing":
                assert image.link_missing_lines(log) == [("image-msvcrt.exe", "a_name", "library")]
    return "3 refusals"


@check
def names_missing():
    """Check how the report lists names with no definition and identifies a possible cause of a crash.
    The list beside the image supplies the names and the files that refer to them. The report counts only
    names missing with the run's C library. It links them to a crash if the fault or a caller on the stack
    is in a file that refers to one. It makes no such link for other crashes or a time limit.
    Without the list, the report says nothing about missing names."""
    with Stage() as stage:
        mine = stage.source_path
        env = dict(stage.env("crash"), FAKE_NAMES_MISSING=mine)
        report, text = run_image(stage, env, "holes", "--tag", "holes")
        assert report["settings"]["names_missing"] == [
            {"name": "example_slot", "by": [mine]},
            {"name": "example_table", "by": [mine, "port/runtime/files.c"]}], report["settings"]
        assert "the link left 2 names with no definition in this image" in text and \
            "example_slot (referred to by %s)" % mine in text and "example_other" not in text, text
        assert "a likely cause: the faulting place is in %s, which refers to 2 of the 2 names" % mine in text, text
        # the other C library's image has one more row, of another file
        _, text = run_image(stage, env, "holes-u", "--tag", "holes", "--library", "ucrtbase")
        assert "the link left 3 names with no definition" in text and "which refers to 2 of the 3 names" in text, text
        # names that another file refers to: said, and not tied to the crash
        env = dict(stage.env("crash"), FAKE_NAMES_MISSING="port/runtime/files.c")
        _, text = run_image(stage, env, "others", "--tag", "others")
        assert "the link left 2 names with no definition" in text and "a likely cause" not in text, text
        # a run that ends at its time limit: said, no cause
        env = dict(stage.env(), FAKE_NAMES_MISSING=mine)
        _, text = run_image(stage, env, "limit", "--tag", "limit")
        assert "the link left 2 names with no definition" in text and "a likely cause" not in text, text
        # no list beside the image: nothing said
        report, text = run_image(stage, stage.env("crash"), "whole", "--tag", "whole")
        assert report["settings"]["names_missing"] == [] and "with no definition" not in text
        # the tie by a caller on the stack, and by an object named for a port file
        rows = [{"name": "example_slot", "by": ["port/example/pixel.c"]}]
        stop = {"kind": "crash", "at": {"text": "x", "source": "src/other.cpp"},
                "stack": [{"source": "port__example__raster.obj"}, {"source": "port__example__pixel.obj"}]}
        got = image.names_missing_text(stop, rows)
        assert len(got) == 1 and "caller 2 on the stack is in port__example__pixel.obj" in got[0], got
        assert image.names_missing_text(dict(stop, kind="time limit"), rows) == []
        assert image.names_missing_text(dict(stop, stack=[]), rows) == []
        assert image.image_names_missing(os.path.join(stage.dir, "nowhere", "image-msvcrt.exe"), "msvcrt") == []
    return "5 runs: 2 crashes tied to the names, 1 crash and 1 time limit not, 1 image with no list"
