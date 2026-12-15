#!/usr/bin/env python3
"""port/menus/test.py: checks port/menus's gamepad scripts and runner
without the game's data.

    python3 port/menus/test.py            # every check
    python3 port/menus/test.py -k table   # the checks whose name has 'table'

The checks: every script reads with lane 3's reader (port/play/run.py,
the runtime's format) with no problem, starts with lane 3's presses to the
main menu, names a screen id on every step and never chooses the campaign;
a script's own settings line; the game source's screen names the runner
finds; the window offsets the runner watches, under the console's layout
(clang, skipped when it is missing); the runner's commands (dry run); and a
whole runner pass against a stand-in for port/play/run.py that writes what
a run writes: the press table with its screens and frame numbers, the
screens in order, the stop, the summary, and the frame folder deleted.
Nothing here reads the game's data: every HALO2_PORT_DRIVE_* setting is
cleared first. Python 3, standard library only; scratch files go to a
temporary folder under build/menus.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import textwrap

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True  # no __pycache__ left in port/menus
import run as menus  # noqa: E402  (port/menus/run.py)

for _name in list(os.environ):
    if _name.startswith("HALO2_PORT_DRIVE_"):
        del os.environ[_name]

PLAY = menus.load_play_run()
CHECKS = []


def check(fn):
    CHECKS.append(fn)
    return fn


class Skip(Exception):
    pass


def scripts():
    paths = menus.script_paths([])
    assert paths, "port/menus/scripts has no script"
    return paths


def presses(steps):
    return [s for s in steps if s["action"] == "press"]


@check
def scripts_read():
    for path in scripts():
        steps, problems = menus.check_script(PLAY, path)
        assert not problems, "%s: %s" % (os.path.basename(path), problems)
        assert steps, "%s has no step" % os.path.basename(path)


@check
def scripts_start_with_lane_3s_presses():
    """Each script opens with the presses of one of lane 3's scripts to the
    main menu: campaign.txt's, or campaign-slow.txt's for a busy machine."""
    prefixes = []
    for lane3 in ("campaign.txt", "campaign-slow.txt"):
        steps, problems = PLAY.read_script(os.path.join(ROOT, "port", "play", "scripts", lane3))
        assert not problems
        prefixes.append([(s["time"], s["words"][0]) for s in presses(steps)][:3])
    for path in scripts():
        own = [(s["time"], s["words"][0]) for s in presses(PLAY.read_script(path)[0])][:3]
        assert own in prefixes, "%s does not start with lane 3's presses to the main menu: %s" % (
            os.path.basename(path), own)


@check
def scripts_never_choose_the_campaign():
    """On the main menu (screen 6) the campaign is the first entry and has
    the focus when the menu opens: an A or start there before any d-pad move
    would choose it (lane 3 owns that path)."""
    for path in scripts():
        moved = False
        for s in presses(PLAY.read_script(path)[0]):
            if menus.expected_screen(s["note"]) != 6:
                continue
            button = s["words"][0]
            if button in ("dpad-up", "dpad-down"):
                moved = True
            if button in ("a-button", "start-button"):
                assert moved, "%s line %d chooses the campaign" % (os.path.basename(path), s["line"])


@check
def scripts_hold_dpad_briefly():
    """A d-pad press is held 2 s at most (a longer hold may repeat the move),
    and the next press comes at least 12 s later (a press while the focus
    still moves is lost)."""
    for path in scripts():
        ps = presses(PLAY.read_script(path)[0])
        for a, b in zip(ps, ps[1:]):
            if a["words"][0].startswith("dpad-"):
                hold = float(a["words"][1]) if len(a["words"]) > 1 else 0.5
                assert hold <= 2, "%s line %d holds the d-pad %g s" % (os.path.basename(path), a["line"], hold)
                assert b["time"] - a["time"] >= 12, "%s line %d" % (os.path.basename(path), b["line"])


@check
def scripts_hold_buttons_past_a_slow_frame():
    """A, B and start act only on the first frame a button is down, so a
    long hold never repeats; it is held 6 s at least (a busy machine draws a
    menu frame every 3 to 5 s and a shorter press can fall between two) and
    let go 4 s at least before the next press."""
    for path in scripts():
        ps = presses(PLAY.read_script(path)[0])
        for a, b in zip(ps, ps[1:] + [None]):
            if a["words"][0] in ("a-button", "b-button", "start-button"):
                hold = float(a["words"][1]) if len(a["words"]) > 1 else 0.5
                assert hold >= 6, "%s line %d holds %s %g s" % (
                    os.path.basename(path), a["line"], a["words"][0], hold)
                if b is not None:
                    assert b["time"] - a["time"] >= hold + 4, "%s line %d" % (os.path.basename(path), b["line"])


@check
def script_settings_line():
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        p = os.path.join(d, "s.txt")
        with open(p, "w") as f:
            f.write("# a test script\n# menus: --seconds 90 --env A=1 --link-arg=--online-native --tag t\n"
                    "8 press start-button 3   # title screen [0x9]: start\n")
        own, problems = menus.script_settings(p)
        assert not problems, problems
        assert own == {"--seconds": ["90"], "--env": ["A=1"], "--link-arg": ["--online-native"],
                       "--tag": ["t"]}, own
        with open(p, "w") as f:
            f.write("# a test script\n# menus: --define x=1 --seconds\n"
                    "8 press start-button 3   # title screen: start\n")
        own, problems = menus.script_settings(p)
        assert len(problems) == 2, problems
        steps, problems = menus.check_script(PLAY, p)
        assert any("screen id" in why for _, why in problems), problems


@check
def native_network_stays_on_loopback():
    """A script that turns the native network on keeps it on the loopback
    address, with a port base of its own."""
    for path in scripts():
        own, _ = menus.script_settings(path)
        if any("online-native" in v for v in own.get("--link-arg", [])):
            env = dict(v.partition("=")[::2] for v in own.get("--env", []))
            assert env.get("PORT_ONLINE_ADDRESS", "").startswith("127."), os.path.basename(path)
            assert env.get("PORT_ONLINE_PORT_BASE"), os.path.basename(path)
            assert own.get("--tag", [""])[-1] != menus.DEFAULTS["tag"], "a native build needs a tag of its own"


@check
def screen_names_from_source():
    names = menus.screen_names()
    want = {6: "c_main_menu_screen", 9: "c_press_start_screen", 0x13: "c_settings_screen",
            0x1e: "c_4way_signin_screen", 7: "c_dialog_choice_screen", 8: "c_dialog_ok_screen",
            0xa7: "c_virtual_keyboard_screen"}
    for sid, name in want.items():
        assert name in names.get(sid, "").split("/"), "0x%x: %s" % (sid, names.get(sid))
    for path in scripts():
        for s in PLAY.read_script(path)[0]:
            e = menus.expected_screen(s["note"])
            if e not in (None, "any"):
                assert e in names, "%s line %d names screen 0x%x, which no source file builds" % (
                    os.path.basename(path), s["line"], e)


MEMBERS = {"0": "window_0", "1.4": "windows_1[4]", "1.0": "windows_1[0]", "2": "window_2",
           "3.4": "windows_3[4]", "3.0": "windows_3[0]", "4": "window_4", "5.4": "windows_5[4]",
           "5.0": "windows_5[0]", "other": "default_window"}


@check
def window_offsets_in_the_consoles_layout():
    clang = shutil.which("clang++")
    if not clang:
        raise Skip("no clang++")
    lines = ['#include "unknown_234c64.h"', '#include "unknown_19b510.h"']
    for i, (window, off) in enumerate(menus.WINDOWS):
        lines.append("typedef char w%d[(offsetof(c_window_manager, %s) + offsetof(c_window_channel, current) == "
                     "0x%x) ? 1 : -1];" % (i, MEMBERS[window], off))
    lines.append("typedef char s0[(offsetof(c_class_1473c9, screen_id) == 0x%x) ? 1 : -1];" % menus.SCREEN_ID)
    lines.append("typedef char d0[(offsetof(c_dialog_screen, dialog_id) == 0x%x) ? 1 : -1];" % menus.DIALOG_ID)
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        src = os.path.join(d, "offsets.cpp")
        with open(src, "w") as f:
            f.write("\n".join(lines) + "\n")
        cmd = [clang, "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2",
               "-std=gnu++98", "-fsyntax-only", "-fms-extensions", "-fms-compatibility", "-fasm-blocks",
               "-Xclang", "-fno-wchar", "-fno-exceptions", "-fno-rtti", "-fmax-type-align=4", "-w",
               "-include", "port/compat/msvc.h", "-Iport/compat", "-Iport/platform", "-Iinclude", src]
        p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stderr[-2000:]


@check
def dry_run_commands():
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run"], cwd=ROOT,
                         capture_output=True, text=True)
    assert out.returncode == 0, out.stdout + out.stderr
    lines = out.stdout.splitlines()
    assert len(lines) == len(scripts()), lines
    for line in lines:
        assert "port/play/run.py" in line and "--no-trace" in line and "--sample" in line, line
        assert line.count("--watch") == len(menus.WINDOWS) + len(menus.DIALOG_WINDOWS), line
        assert "--data" not in line and "--png" not in line, line
    native = [line for line in lines if "online-native" in line]
    assert native and all("--tag menus-online" in line for line in native), native


@check
def dpad_hold_copy_changes_only_the_holds():
    """--dpad-hold plays a copy of each script whose d-pad holds are the
    one given and whose every other character and line number is the
    script's own."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--dpad-hold", "3.5",
                              "--menus-out", d, "system-link"], cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 0, out.stdout + out.stderr
        copy = os.path.join(d, "scripts", "system-link.txt")
        assert "--script " + copy in out.stdout, out.stdout
        with open(os.path.join(HERE, "scripts", "system-link.txt")) as f:
            own = f.read().splitlines()
        with open(copy) as f:
            held = f.read().splitlines()
        assert len(own) == len(held)
        changed = 0
        for a, b in zip(own, held):
            if a != b:
                changed += 1
                assert " press dpad-" in a and a.replace(" 1.5 ", " 3.5 ", 1) == b, (a, b)
        own_steps = presses(PLAY.read_script(os.path.join(HERE, "scripts", "system-link.txt"))[0])
        assert changed == sum(1 for s in own_steps if s["words"][0].startswith("dpad-")) > 0
        steps = presses(PLAY.read_script(copy)[0])
        assert [s["line"] for s in steps] == [s["line"] for s in own_steps]
        assert all(float(s["words"][1]) == 3.5 for s in steps if s["words"][0].startswith("dpad-"))
        bad = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--dpad-hold", "9",
                              "--menus-out", d, "system-link"], cwd=ROOT, capture_output=True, text=True)
        assert bad.returncode == 1 and "--dpad-hold" in bad.stdout, bad.stdout


def scratch_root():
    d = os.path.join(ROOT, "build", "menus")
    os.makedirs(d, exist_ok=True)
    return d


# a stand-in for port/play/run.py: writes the report, watch table and
# frame folder a run writes, for one script, under --out
STAND_IN = textwrap.dedent('''\
    import argparse, json, os, sys
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--sample"); ap.add_argument("--every"); ap.add_argument("--watch", action="append")
    ap.add_argument("--png", action="store_true"); ap.add_argument("--out"); ap.add_argument("--clean",
        action="store_true")
    ap.add_argument("--env", action="append"); ap.add_argument("--link-arg", action="append")
    a = ap.parse_args()
    if a.clean:
        print("clean"); sys.exit(0)
    d = os.path.join(a.out, a.name)
    os.makedirs(os.path.join(d, "frames"), exist_ok=True)
    open(os.path.join(d, "frames", "frame-000150.bmp"), "w").close()
    head = ["seconds", "game time"] + a.watch
    def row(s, top, five, dialog=""):
        vals = [""] * len(a.watch)
        vals[a.watch.index("g_54d598+0x19c->0x70")] = five
        vals[a.watch.index("g_54d598+0x3d4->0x70")] = top
        vals[a.watch.index("g_54d598+0x3d4->0x610")] = dialog
        return "\\t".join(["%.2f" % s, ""] + vals)
    rows = [row(5, "", "0x9"), row(20, "", "0x6"), row(40, "", "0x13"), row(52, "0x8", "0x13", "0x3b")]
    with open(os.path.join(d, "watch.tsv"), "w") as f:
        f.write("\\t".join(head) + "\\n" + "\\n".join(rows) + "\\n")
    pad = [{"line": 3, "script second": 8, "run second": 10.0, "what": "start-button down", "note": ""},
           {"line": 3, "script second": 11, "run second": 13.0, "what": "start-button up", "note": ""},
           {"line": 4, "script second": 30, "run second": 32.0, "what": "a-button down", "note": ""},
           {"line": 5, "script second": 48, "run second": 50.0, "what": "a-button down", "note": ""}]
    frames = [{"number": 150, "second": 30.5, "lit": 900, "pixels": 1000, "colours": 12, "crc": "0badf00d",
               "size": "40 x 25"},
              {"number": 170, "second": 55.0, "lit": 800, "pixels": 1000, "colours": 9, "crc": "12345678",
               "size": "40 x 25"}]
    rep = {"settings": {}, "frames": frames, "summary": {"gamepad": pad, "reached": {"frames": 200,
           "frames_last_changed": 59.0, "seconds": 60.0}, "stop": {"signal": 11, "at": {"text":
           "function_252a67+0x10 (src/unknown_2523e3.cpp)"}, "what": "a fault", "chain": [{"text": "x+0x1"}]}}}
    with open(os.path.join(d, "report.json"), "w") as f:
        json.dump(rep, f)
''')

SCRIPT = textwrap.dedent('''\
    # a test path
    # menus: --seconds 60
    8     press start-button 3    # title screen [0x9]: start
    30    press a-button 3        # main menu [0x6]: A
    48    press a-button 3        # settings, profiles [0xc1]: A
''')


@check
def runner_table_from_a_stand_in_run():
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        fake = os.path.join(d, "fake_play.py")
        with open(fake, "w") as f:
            f.write(STAND_IN)
        sdir = os.path.join(d, "scripts")
        os.makedirs(sdir)
        script = os.path.join(sdir, "path.txt")
        with open(script, "w") as f:
            f.write(SCRIPT)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out", out,
                            "--menus-out", mout], cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stdout + p.stderr
        with open(os.path.join(mout, "path.json")) as f:
            data = json.load(f)
        rows = data["presses"]
        assert [r["line"] for r in rows] == [3, 4, 5], rows
        assert [r["as expected"] for r in rows] == ["yes", "yes", "no"], rows
        assert rows[0]["top after"] == 6 and rows[1]["top after"] == 0x13 and rows[2]["top after"] == 8, rows
        assert "c_settings_screen (0x13)" in rows[2]["screen before"], rows[2]
        assert "dialog 0x3b" in rows[2]["screen after"], rows[2]
        assert rows[1]["frame"]["number"] == 150 and rows[1]["frame"]["crc"] == "0badf00d", rows[1]
        assert rows[2]["frame"]["number"] == 170, rows[2]
        assert [o["top"] for o in data["screens"]] == [9, 6, 0x13, 8], data["screens"]
        assert data["stop"].startswith("signal 11 at function_252a67+0x10"), data["stop"]
        assert data["settings"]["seconds"] == 60.0, data["settings"]
        with open(os.path.join(mout, "summary.txt")) as f:
            summary = f.read()
        assert "path: 2 of 3 presses on the screen named" in summary, summary
        assert "0x9 > 0x6 > 0x13 > 0x8" in summary, summary
        assert not os.path.exists(os.path.join(out, "menus-path", "frames")), "the frames were kept"
        with open(os.path.join(mout, "path.tsv")) as f:
            tsv = f.read().splitlines()
        assert len(tsv) == 4 and tsv[3].split("\t")[5] == "no", tsv


# a stand-in game for the guard: the window manager's shared window of
# channel 5 shows screen 6 (the main menu), then the campaign options (0xda)
GAME_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's guard check */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    char g_54d598[0x1268];
    int main(void)
    {
        shown.id = 6;
        *(struct screen **)(g_54d598 + 0x19c) = &shown;
        sleep(2);
        shown.id = 0xda;
        sleep(60);
        return 0;
    }
''')

# a stand-in for port/play/run.py that starts the stand-in game and, as
# port/play/run.py does, stops its run on SIGTERM
GUARD_PLAY = textwrap.dedent('''\
    import argparse, os, signal, subprocess, sys
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--sample"); ap.add_argument("--every"); ap.add_argument("--watch", action="append")
    ap.add_argument("--png", action="store_true"); ap.add_argument("--out")
    a, _ = ap.parse_known_args()
    game = subprocess.Popen([os.environ["MENUS_TEST_GAME"]])
    def stop(signum, frame):
        os.kill(game.pid, signal.SIGKILL)
        open(os.environ["MENUS_TEST_GAME"] + ".stopped", "w").close()
        os._exit(1)
    signal.signal(signal.SIGTERM, stop)
    game.wait()
''')


# the guard check's path: one press while the stand-in shows the main menu
GUARD_SCRIPT = textwrap.dedent('''\
    # a test path for the guard
    1     press start-button 8    # main menu [0x6]: start
''')


@check
def guard_stops_a_campaign_screen():
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(GAME_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            raise Skip("clang cannot build a 32-bit program here: %s" % p.stderr.strip()[-200:])
        fake = os.path.join(d, "guard_play.py")
        with open(fake, "w") as f:
            f.write(GUARD_PLAY)
        script = os.path.join(d, "path.txt")
        with open(script, "w") as f:
            f.write(GUARD_SCRIPT)
        env = dict(os.environ, MENUS_TEST_GAME=image)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out", out,
                            "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 0, p.stdout + p.stderr
        assert os.path.exists(image + ".stopped"), "the run was not stopped: " + p.stdout
        with open(os.path.join(mout, "path.json")) as f:
            data = json.load(f)
        assert data["guard"]["screen"] == 0xda, data["guard"]
        assert "guard stopped the run" in data["stop"], data["stop"]
        assert [o["top"] for o in data["screens"]][:2] == [6, 0xda], data["screens"]
        assert data["seen"], "the guard's readings are not kept"
        # no run report: the presses come from the script's own times
        assert [(r["step"], r["as expected"]) for r in data["presses"]] == [
            ("start-button down (script time)", "yes")], data["presses"]
        # the stopped run's table again, from the readings the table keeps
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--table-only", "--play", fake,
                            "--out", out, "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 0, p.stdout + p.stderr
        with open(os.path.join(mout, "path.json")) as f:
            again = json.load(f)
        for key in ("guard", "screens", "presses", "stop"):
            assert again[key] == data[key], (key, again[key], data[key])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="run only the checks whose name has this")
    args = ap.parse_args()
    failed = skipped = passed = 0
    for fn in CHECKS:
        if args.k not in fn.__name__:
            continue
        try:
            fn()
            passed += 1
            print("ok      %s" % fn.__name__)
        except Skip as e:
            skipped += 1
            print("skipped %s: %s" % (fn.__name__, e))
        except AssertionError as e:
            failed += 1
            print("FAILED  %s: %s" % (fn.__name__, e))
    print("%d passed, %d failed, %d skipped" % (passed, failed, skipped))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
