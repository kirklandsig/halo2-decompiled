#!/usr/bin/env python3
"""port/menus/test.py: checks port/menus's gamepad scripts and runner
without the game's data.

    python3 port/menus/test.py            # every check
    python3 port/menus/test.py -k table   # the checks whose name has 'table'

The checks: every script reads with lane 3's reader (port/play/run.py,
the runtime's format) with no problem, starts with lane 3's presses to the
main menu, names a screen id on every step, never chooses the campaign and
never presses a lobby's start; a script's own settings line; the game
source's screen names the runner finds; the window, input and session
offsets the runner reads, under the console's layout (clang, skipped when
it is missing); the session rule of the guard; the runner's commands (dry
run), its d-pad hold copies and the hold it scales from a measured frame
time; the every-frame reader against a stand-in frame file; a whole
runner pass against a stand-in for port/play/run.py that writes what a
run writes: the press table with its screens and frame
numbers, the screens in order, the stop, the summary, and the frame folder
deleted; and the guard and the gate against stand-in games (32-bit
programs built with clang): the guard stops a run when a campaign screen
opens or a lobby's session sets its countdown flag, and the gate makes a
long d-pad hold move the focus once where the same hold ungated moves it
on every frame.
Nothing here reads the game's data: every HALO2_PORT_DRIVE_* setting is
cleared first. Python 3, standard library only; scratch files go to a
temporary folder under build/menus.
"""

import argparse
import json
import os
import re
import shutil
import signal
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
    main menu: campaign.txt's, or campaign-slow.txt's for a busy machine,
    the same buttons at the same times, except that the first may come
    later: a first press before the title screen is up is lost (round 239
    saw the title at 6 to 12 s), and it must leave a screen change's 25 s
    before the second."""
    prefixes = []
    for lane3 in ("campaign.txt", "campaign-slow.txt"):
        steps, problems = PLAY.read_script(os.path.join(ROOT, "port", "play", "scripts", lane3))
        assert not problems
        prefixes.append([(s["time"], s["words"][0]) for s in presses(steps)][:3])
    for path in scripts():
        own = [(s["time"], s["words"][0]) for s in presses(PLAY.read_script(path)[0])][:3]
        ok = any(len(own) == 3 and own[1:] == p[1:] and own[0][1] == p[0][1] and p[0][0] <= own[0][0]
                 <= own[1][0] - 25 for p in prefixes)
        assert ok, "%s does not start with lane 3's presses to the main menu: %s" % (os.path.basename(path), own)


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


def lobby_problems(steps):
    """The presses of a script that could start a game from a lobby, as
    (line, why). A lobby (screen 0xe) opens with its first entry, the
    game's start, focused. Its two entries are buttons side by side
    (c_session_lobby_screen::handle_lobby_choice: entry 0 starts the
    countdown, entry 1 opens the squad settings; c_class_19b8b1::v10 moves
    the focus with up and down only when the definition allows it, and
    round 242's run on the data showed a down that did not move), so A or
    start there comes only right after one d-pad right on the freshly
    opened lobby with no other d-pad move there, or right after a map picked
    closed the squad settings back onto it (round 242's run: the lobby kept
    its second entry focused and A there opened the squad settings again)
    or a game type's variant picked closed them (round 243's run: the same),
    and never after B closed them (focus not read). X on the lobby is
    refused wherever its focus is: for the host it starts the countdown
    (c_session_lobby_screen::v10, function_19a7e9:
    network_session_interface_start_countdown). The squad settings (0x17) list a custom
    game's map, game type, game options and then the switch to a campaign
    (c_squad_setting_list: items 0, 1, 4, 6), so A there comes after fewer
    than three downs since the lobby opened them (or since B on the game
    options, 0xde, opened them afresh), and never after another d-pad move
    (lists may wrap round)."""
    problems = []
    lobby = squad_downs = None
    for s in presses(steps):
        screen, button = menus.expected_screen(s["note"]), s["words"][0]
        if screen == 0xe:
            if button == "x-button":
                problems.append((s["line"], "X on the lobby (the host's countdown)"))
            elif button == "dpad-right" and lobby is None:
                lobby = "second entry"
            elif button.startswith("dpad-"):
                lobby = "not known"
            elif button in ("a-button", "start-button"):
                if lobby != "second entry":
                    problems.append((s["line"], "A or start on the lobby's start entry"))
                squad_downs = 0
            elif button == "b-button":
                lobby = None
        elif screen == 0x17:
            if squad_downs is None:
                problems.append((s["line"], "squad settings not opened from a lobby"))
                squad_downs = 99
            if button == "dpad-down":
                squad_downs += 1
            elif button.startswith("dpad-"):
                squad_downs = 99
            elif button in ("a-button", "start-button"):
                if squad_downs >= 3:
                    problems.append((s["line"], "A on the switch to a campaign"))
            elif button == "b-button":
                # back on the lobby, its focus is not known: no A there
                squad_downs = None
                lobby = "not known"
        elif screen == 0xde and button == "b-button" and squad_downs is not None:
            # B on the lobby's game options opens the squad settings afresh
            # (c_screen_45d140::v10: function_2bbacb), focus on the first
            squad_downs = 0
        elif screen == 0xce and button == "a-button" and squad_downs is not None:
            # a map picked closes the maps and the squad settings back to
            # the lobby, whose focus stays on its second entry (round 242)
            squad_downs = None
            lobby = "second entry"
        elif screen == 0x19 and button == "a-button":
            # the squad privacy's A closes its window, the squad settings'
            # own (3.4), back onto the lobby, whose focus was not read
            # (round 244): no A there
            squad_downs = None
            lobby = "not known"
        elif screen == 0xd0 and button == "a-button" and squad_downs is not None:
            # a lobby's game type variant picked closes the screens back to
            # the lobby too (round 242), whose focus stays on its second
            # entry (round 243: A there opened the squad settings again)
            squad_downs = None
            lobby = "second entry"
    return problems


@check
def scripts_never_start_a_lobby_game():
    """lobby_problems finds nothing in any script, and refuses a down on
    the lobby, two rights, A with no move, A after B from the squad
    settings, A after a move on the lobby once a game type's variant was
    picked, A on the squad settings' fourth entry, and X on the lobby
    (its focus does not matter: the host's countdown). The runner's
    guard stops a run whose start goes through all the same."""
    for path in scripts():
        problems = lobby_problems(PLAY.read_script(path)[0])
        assert not problems, "%s: %s" % (os.path.basename(path), problems)
    lobby = ["press dpad-right 8 # lobby [0xe]: right", "press a-button 8 # lobby [0xe]: A"]
    bad = [["press dpad-down 8 # lobby [0xe]: down", "press a-button 8 # lobby [0xe]: A"],
           ["press dpad-right 8 # lobby [0xe]: right", "press dpad-right 8 # lobby [0xe]: again",
            "press a-button 8 # lobby [0xe]: A"],
           ["press a-button 8 # lobby [0xe]: A"],
           lobby + ["press b-button 8 # squad settings [0x17]: B", "press dpad-right 8 # lobby [0xe]: right",
                    "press a-button 8 # lobby [0xe]: A"],
           lobby + ["press dpad-down 8 # squad settings [0x17]: down"] * 3 +
           ["press a-button 8 # squad settings [0x17]: A"],
           lobby + ["press dpad-up 8 # squad settings [0x17]: up", "press a-button 8 # squad settings [0x17]: A"]]
    good = [lobby + ["press dpad-down 8 # squad settings [0x17]: down",
                     "press a-button 8 # squad settings [0x17]: A"],
            lobby + ["press a-button 8 # squad settings [0x17]: A on the map",
                     "press a-button 8 # maps [0xce]: A picks one", "press a-button 8 # lobby [0xe]: A"]]
    bad.append(lobby + ["press a-button 8 # squad settings [0x17]: A on the map",
                        "press a-button 8 # maps [0xce]: A picks one", "press dpad-left 8 # lobby [0xe]: left",
                        "press a-button 8 # lobby [0xe]: A"])
    picked = lobby + ["press dpad-down 8 # squad settings [0x17]: down",
                      "press a-button 8 # squad settings [0x17]: A on the game type",
                      "press a-button 8 # game types [0xcf]: A", "press a-button 8 # variants [0xd0]: A"]
    good.append(picked + ["press a-button 8 # lobby [0xe]: A"])
    bad.append(picked + ["press dpad-right 8 # lobby [0xe]: right", "press a-button 8 # lobby [0xe]: A"])
    bad.append(["press x-button 8 # lobby [0xe]: X"])
    bad.append(lobby + ["press b-button 8 # squad settings [0x17]: B", "press x-button 8 # lobby [0xe]: X"])
    # X on the squad settings opens the squad privacy (0x19), whose A
    # closes it: no lobby start
    good.append(lobby + ["press x-button 8 # squad settings [0x17]: X", "press a-button 8 # privacy [0x19]: A",
                         "press b-button 8 # lobby [0xe]: B"])
    # ... back on the lobby (round 244), whose focus was not read: no A
    bad.append(lobby + ["press x-button 8 # squad settings [0x17]: X", "press a-button 8 # privacy [0x19]: A",
                        "press a-button 8 # lobby [0xe]: A"])
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        for i, lines in enumerate(good + bad):
            p = os.path.join(d, "lobby%d.txt" % i)
            with open(p, "w") as f:
                f.write("# a lobby rule check\n" + "".join("%d %s\n" % (300 + 25 * j, line)
                                                           for j, line in enumerate(lines)))
            steps, problems = PLAY.read_script(p)
            assert not problems and steps, problems
            found = lobby_problems(steps)
            assert bool(found) == (i >= len(good)), (i, lines, found)


@check
def scripts_hold_dpad_past_a_slow_frame():
    """A d-pad press is held long enough for the game to read it at least
    once at the slowest menu frame measured (menus.GATED_DPAD_HOLD; the
    runner's gate stops the repeat), and let go 4 s at least before the
    next press (a press while the focus still moves is lost), and 17 s at
    least before the same button comes down again."""
    for path in scripts():
        ps = presses(PLAY.read_script(path)[0])
        for a, b in zip(ps, ps[1:]):
            if a["words"][0].startswith("dpad-"):
                hold = float(a["words"][1]) if len(a["words"]) > 1 else 0.5
                assert hold >= menus.GATED_DPAD_HOLD, "%s line %d holds the d-pad %g s" % (
                    os.path.basename(path), a["line"], hold)
                assert b["time"] - a["time"] >= hold + 4, "%s line %d" % (os.path.basename(path), b["line"])
        # the same d-pad button again: the gate's stop ends up to a frame
        # after the release is due, and the game must then read the button up
        # once before it comes down again, or the two presses are one long
        # hold (round 240's profiles run: 5 reads, 4 moves)
        for i, a in enumerate(ps):
            if not a["words"][0].startswith("dpad-"):
                continue
            hold = float(a["words"][1]) if len(a["words"]) > 1 else 0.5
            b = next((q for q in ps[i + 1:] if q["words"][0] == a["words"][0]), None)
            if b is not None:
                assert b["time"] - a["time"] >= hold + 17, "%s line %d: %s again %g s after line %d" % (
                    os.path.basename(path), b["line"], a["words"][0], b["time"] - a["time"], a["line"])


@check
def scripts_hold_buttons_past_a_slow_frame():
    """A, B, X, Y and start act only on the first frame a button is down,
    so a long hold never repeats; it is held 6 s at least (a busy machine
    draws a menu frame every 3 to 5 s and a shorter press can fall between
    two) and let go 4 s at least before the next press."""
    for path in scripts():
        ps = presses(PLAY.read_script(path)[0])
        for a, b in zip(ps, ps[1:] + [None]):
            if a["words"][0] in ("a-button", "b-button", "x-button", "y-button", "start-button"):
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
    address, with a port base of its own: through port/play's
    --online-loopback (which puts the game on 127.0.0.1 and refuses a base
    whose ports another process holds), on a base that none of lane 3's
    files uses (round 391's two-copy runs take 47300 to 47600), and never
    the raw --online-native link option."""
    with open(os.path.join(ROOT, "port", "play", "README.md")) as f:
        lane3 = f.read()
    with open(menus.PLAY_RUN) as f:
        lane3 += f.read()
    taken = set(int(x) for x in re.findall(r"\b(4[5-9]\d\d\d)\b", lane3))
    native = 0
    for path in scripts():
        own, _ = menus.script_settings(path)
        assert not any("online-native" in v for v in own.get("--link-arg", [])), os.path.basename(path)
        env = dict(v.partition("=")[::2] for v in own.get("--env", []))
        assert "PORT_ONLINE_PORT_BASE" not in env and "PORT_ONLINE_ADDRESS" not in env, os.path.basename(path)
        if "--online-loopback" in own:
            native += 1
            bases = PLAY.online_loopback(own["--online-loopback"][-1])
            assert bases[0] not in taken, "%s: base %d is lane 3's" % (os.path.basename(path), bases[0])
            assert own.get("--tag", [""])[-1] != menus.DEFAULTS["tag"], "a native build needs a tag of its own"
    assert native >= 2, native


@check
def screen_names_from_source():
    names = menus.screen_names()
    want = {6: "c_main_menu_screen", 9: "c_press_start_screen", 0x13: "c_settings_screen",
            0x1e: "c_4way_signin_screen", 7: "c_dialog_choice_screen", 8: "c_dialog_ok_screen",
            0xa7: "c_virtual_keyboard_screen"}
    # the profile settings screens on c_screen_45d2b8 (a base that passes
    # the id on), the emblem screens' ids from emblem_screen_id(mode), and
    # the controller settings' pages
    want.update({0x32: "c_screen_45d398", 0x34: "c_screen_45d408", 0x31: "c_screen_45d328",
                 0xe9: "c_screen_45d328", 0x29: "c_thumbstick_settings_screen", 0x28: "c_button_settings_screen",
                 0x2a: "c_look_sensitivity_settings_screen", 0x2b: "c_invert_look_settings_screen",
                 0x2c: "c_auto_level_settings_screen", 0xb7: "c_vibration_settings_screen",
                 0x19: "c_squad_privacy_screen", 0xce: "c_custom_game_maps_screen",
                 0xcf: "c_variant_game_engine_type_screen"})
    for sid, name in want.items():
        assert name in names.get(sid, "").split("/"), "0x%x: %s" % (sid, names.get(sid))
    # a mode passed where the screen id is not (the playlist and emblem
    # screens' constructors take a mode fourth) names no screen
    for sid in (0, 1, 2):
        assert sid not in names, "0x%x: %s" % (sid, names[sid])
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
    lines = ['#include "unknown_234c64.h"', '#include "unknown_19b510.h"', '#include "unknown_1248b0.h"']
    for i, (window, off) in enumerate(menus.WINDOWS):
        lines.append("typedef char w%d[(offsetof(c_window_manager, %s) + offsetof(c_window_channel, current) == "
                     "0x%x) ? 1 : -1];" % (i, MEMBERS[window], off))
    lines.append("typedef char s0[(offsetof(c_class_1473c9, screen_id) == 0x%x) ? 1 : -1];" % menus.SCREEN_ID)
    lines.append("typedef char d0[(offsetof(c_dialog_screen, dialog_id) == 0x%x) ? 1 : -1];" % menus.DIALOG_ID)
    lines.append("typedef char i0[(offsetof(s_input_globals, gamepad_states) == 0x%x) ? 1 : -1];" % menus.INPUT_STATES)
    lines.append("typedef char i1[(sizeof(s_type_ff3a2a) == 0x%x) ? 1 : -1];" % menus.INPUT_STATE_SIZE)
    lines.append("typedef char i2[(offsetof(s_type_ff3a2a, analog_button_frames_down) == 0x%x) ? 1 : -1];"
                 % menus.ANALOG_FRAMES)
    lines.append("typedef char i3[(offsetof(s_type_ff3a2a, button_frames_down) == 0x%x) ? 1 : -1];"
                 % menus.BUTTON_FRAMES)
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
def read_buttons_follow_the_games_order():
    """The counts the runner reads are the ones function_124c00 keeps for
    the buttons the scripts press: analog button j from the pad's analog
    byte g_440c38[j], digital button j from the mask g_440c40[j]; the
    runtime's names put A, B, X, Y first among the analog buttons and the
    d-pad up, down, left, right, start and back at bits 0x01 to 0x20."""
    with open(os.path.join(ROOT, "src", "unknown_1248b0.cpp")) as f:
        text = f.read()
    import re
    analog = [int(x, 0) for x in re.search(r"g_440c38\[[^]]*\]\s*=\s*\{([^}]*)\}", text).group(1).split(",")]
    masks = [int(x, 0) for x in re.search(r"g_440c40\[[^]]*\]\s*=\s*\{([^}]*)\}", text).group(1).split(",")]
    runtime = {"a-button": ("analog", 0), "b-button": ("analog", 1), "x-button": ("analog", 2),
               "y-button": ("analog", 3), "dpad-up": ("bits", 0x01), "dpad-down": ("bits", 0x02),
               "dpad-left": ("bits", 0x04), "dpad-right": ("bits", 0x08), "start-button": ("bits", 0x10),
               "back-button": ("bits", 0x20)}
    for button, off in menus.READ_BUTTONS.items():
        kind, value = runtime[button]
        if kind == "analog":
            assert menus.ANALOG_FRAMES <= off < menus.BUTTON_FRAMES, button
            assert analog[off - menus.ANALOG_FRAMES] == value, button
        else:
            assert menus.BUTTON_FRAMES <= off < menus.BUTTON_FRAMES + 8, button
            assert masks[off - menus.BUTTON_FRAMES] == value, button
    assert [menus.dpad_moves(n) for n in range(6)] == [0, 1, 1, 2, 3, 4]


@check
def dry_run_commands():
    """Gated runs (the default) leave link.py's sampler off, since it stops
    and resumes the game itself; ungated runs read the screens with it."""
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run"], cwd=ROOT,
                         capture_output=True, text=True)
    assert out.returncode == 0, out.stdout + out.stderr
    lines = out.stdout.splitlines()
    assert len(lines) == len(scripts()), lines
    for line in lines:
        assert "port/play/run.py" in line and "--no-trace" in line, line
        assert "--sample" not in line and "--watch" not in line, line
        assert "--data" not in line and "--png" not in line, line
    native = [line for line in lines if "--online-loopback" in line]
    assert native and all("--tag menus-online" in line for line in native), native
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--no-gate"], cwd=ROOT,
                         capture_output=True, text=True)
    assert out.returncode == 1 and "--dpad-hold" in out.stdout, out.stdout
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--no-gate",
                              "--dpad-hold", "1.5", "--menus-out", d], cwd=ROOT, capture_output=True, text=True)
    assert out.returncode == 0, out.stdout + out.stderr
    lines = out.stdout.splitlines()
    assert len(lines) == len(scripts()), lines
    for line in lines:
        assert "--sample" in line, line
        assert line.count("--watch") == len(menus.WINDOWS) + len(menus.DIALOG_WINDOWS), line
    # --spread: the scripts with no tag of their own take the listed tags in
    # turn; the native-network scripts keep theirs
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--parallel", "--spread",
                          "menus,menus-b"], cwd=ROOT, capture_output=True, text=True)
    assert out.returncode == 0, out.stdout + out.stderr
    tags = [re.search(r"--tag (\S+)", line).group(1) for line in out.stdout.splitlines()]
    own = [t for t in tags if t not in ("menus", "menus-b")]
    plain = [t for t in tags if t in ("menus", "menus-b")]
    assert own and set(own) == {"menus-online"}, tags
    assert plain == ["menus", "menus-b"] * (len(plain) // 2) + ["menus"] * (len(plain) % 2), tags
    out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--spread", "menus,menus-b"],
                         cwd=ROOT, capture_output=True, text=True)
    assert out.returncode == 1 and "--parallel" in out.stdout, out.stdout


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
                own_hold = a.split(" press dpad-")[1].split()[1]
                assert " press dpad-" in a and a.replace(" %s " % own_hold, " 3.5 ", 1) == b, (a, b)
        own_steps = presses(PLAY.read_script(os.path.join(HERE, "scripts", "system-link.txt"))[0])
        assert changed == sum(1 for s in own_steps if s["words"][0].startswith("dpad-")) > 0
        steps = presses(PLAY.read_script(copy)[0])
        assert [s["line"] for s in steps] == [s["line"] for s in own_steps]
        assert all(float(s["words"][1]) == 3.5 for s in steps if s["words"][0].startswith("dpad-"))
        bad = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--dpad-hold", "9",
                              "--menus-out", d, "system-link"], cwd=ROOT, capture_output=True, text=True)
        assert bad.returncode == 1 and "--dpad-hold" in bad.stdout, bad.stdout


@check
def dpad_hold_scaled_from_a_measured_frame_time():
    """--dpad-hold auto reads the newest menu runs' progress tables: with
    the gate, a second longer than the slowest frame (at least
    GATED_DPAD_HOLD); without it, one and a half median frames. The time
    the gate held the game stopped does not count as frame time."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        run_dir = os.path.join(d, "play", "menus-x")
        os.makedirs(run_dir)
        with open(os.path.join(run_dir, "progress.tsv"), "w") as f:
            f.write("seconds\tframes presented\tclears\n")
            n = 0
            for i in range(0, 3000):
                s = i / 10.0
                if s >= 90 and i % 12 == 0:
                    n += 1
                f.write("%.2f\t%d\t0\n" % (s, n))
        rows = menus.frames_presented(os.path.join(run_dir, "progress.tsv"))
        m = menus.measured_frame_time([os.path.join(run_dir, "progress.tsv")])
        assert m and abs(m["median"] - 1.2) < 0.01 and abs(m["slowest"] - 1.2) < 0.01, m
        assert menus.frame_at(rows, 95.0) == 5, menus.frame_at(rows, 95.0)
        assert menus.auto_dpad_hold(m, True) == menus.GATED_DPAD_HOLD
        assert menus.auto_dpad_hold(m, False) == 1.8
        assert menus.auto_dpad_hold(None, True) == 8.0
        gaps = menus.frame_intervals([(100.0, 1), (101.0, 2), (110.0, 3), (111.0, 4)], 0.0, [(102.0, 109.0)])
        assert [round(g, 2) for g in gaps] == [2.0, 1.0], gaps
        stops = menus.gate_stops([{"button": "dpad-up", "second": 100.0, "paused": 5.0},
                                  {"button": "a-button", "second": 120.0},
                                  {"button": "dpad-down", "second": 130.0, "paused": 4.0, "stops": [[131.0, 135.0]]}],
                                 {"dpad-up": 8.0})
        assert [tuple(round(x, 2) for x in st) for st in stops] == [(103.1, 108.1), (131.0, 135.0)], stops
        out = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "--dry-run", "--dpad-hold", "auto",
                              "--no-gate", "--out", os.path.join(d, "play"), "--menus-out", os.path.join(d, "m"),
                              "settings"], cwd=ROOT, capture_output=True, text=True)
        assert out.returncode == 0, out.stdout + out.stderr
        assert "--dpad-hold auto: 1.8 s" in out.stdout, out.stdout
        steps = presses(PLAY.read_script(os.path.join(d, "m", "scripts", "settings.txt"))[0])
        assert all(float(s["words"][1]) == 1.8 for s in steps if s["words"][0].startswith("dpad-")), steps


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
                            "--menus-out", mout, "--no-gate"], cwd=ROOT, capture_output=True, text=True)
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


@check
def parallel_runs_each_tag_in_a_thread():
    """--parallel plays the scripts of each link tag side by side and writes
    every table and one summary."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        fake = os.path.join(d, "fake_play.py")
        with open(fake, "w") as f:
            f.write(STAND_IN)
        sdir = os.path.join(d, "scripts")
        os.makedirs(sdir)
        paths = []
        for name, tag in (("one", ""), ("two", " --tag menus-other")):
            paths.append(os.path.join(sdir, name + ".txt"))
            with open(paths[-1], "w") as f:
                f.write(SCRIPT.replace("# menus: --seconds 60\n", "# menus: --seconds 60%s\n" % tag))
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py")] + paths + [
            "--play", fake, "--out", out, "--menus-out", mout, "--no-gate", "--parallel"], cwd=ROOT,
            capture_output=True, text=True)
        assert p.returncode == 0, p.stdout + p.stderr
        for name in ("one", "two"):
            with open(os.path.join(mout, name + ".json")) as f:
                data = json.load(f)
            assert [r["as expected"] for r in data["presses"]] == ["yes", "yes", "no"], data["presses"]
        with open(os.path.join(mout, "two.json")) as f:
            assert json.load(f)["settings"]["tag"] == "menus-other"
        with open(os.path.join(mout, "summary.txt")) as f:
            summary = f.read()
        assert "one: 2 of 3" in summary and "two: 2 of 3" in summary, summary


# a stand-in game for the guard: the window manager's shared window of
# channel 5 shows screen 6 (the main menu), then the campaign options (0xda)
GAME_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's guard check; it ends after
       60 s or as soon as its parent (the stand-in harness) is gone */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    char g_54d598[0x1268];
    static void wait_while_parent(pid_t parent, int tenths)
    {
        while (tenths-- > 0 && getppid() == parent)
            usleep(100000);
    }
    int main(void)
    {
        pid_t parent = getppid();
        shown.id = 6;
        *(struct screen **)(g_54d598 + 0x19c) = &shown;
        wait_while_parent(parent, 20);
        shown.id = 0xda;
        wait_while_parent(parent, 600);
        return 0;
    }
''')

# a stand-in for port/play/run.py that starts the stand-in game and, as
# port/play/run.py does, stops its run on SIGTERM; with MENUS_TEST_SAVES
# it also makes a save folder on its scratch root's drive u at 0.5 s (as
# the runtime does for a new profile) and deletes it at 3 s. It ends with
# its game, and ends its game and itself when its own parent (the runner)
# is gone or 90 s have passed, so a test that fails or is stopped leaves
# no stand-in behind (round 242 left four asleep beside their dead games);
# it never waits on the game without a time limit
GUARD_PLAY = textwrap.dedent('''\
    import argparse, os, shutil, signal, subprocess, sys, threading, time
    ap = argparse.ArgumentParser()
    ap.add_argument("--script"); ap.add_argument("--name"); ap.add_argument("--tag")
    ap.add_argument("--seconds"); ap.add_argument("--no-trace", action="store_true")
    ap.add_argument("--sample"); ap.add_argument("--every"); ap.add_argument("--watch", action="append")
    ap.add_argument("--png", action="store_true"); ap.add_argument("--out")
    a, _ = ap.parse_known_args()
    parent = os.getppid()
    game = subprocess.Popen([os.environ["MENUS_TEST_GAME"]])
    def end(code, marker=False):
        try:
            os.kill(game.pid, signal.SIGKILL)  # a stopped game ends too
        except OSError:
            pass
        try:
            game.wait(5)
        except Exception:
            pass
        if marker:
            try:
                open(os.environ["MENUS_TEST_GAME"] + ".stopped", "w").close()
            except OSError:
                pass
        os._exit(code)
    def saves():
        try:
            folder = os.path.join(a.out, a.name, "root", "u", "00000001")
            time.sleep(0.5)
            os.makedirs(folder)
            open(os.path.join(folder, "savename.port"), "w").close()
            open(os.path.join(a.out, a.name, "root", "u", "not-a-save"), "w").close()
            time.sleep(2.5)
            shutil.rmtree(folder)
        except OSError:
            pass
    if os.environ.get("MENUS_TEST_SAVES"):
        threading.Thread(target=saves, daemon=True).start()
    signal.signal(signal.SIGTERM, lambda signum, frame: end(1, True))
    deadline = time.time() + float(os.environ.get("MENUS_TEST_LIMIT", "90"))
    while game.poll() is None:
        if os.getppid() != parent or time.time() > deadline:
            end(2)
        time.sleep(0.05)
    os._exit(0)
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


def processes_running(image, fake):
    """The processes still alive (not defunct) whose program is IMAGE or
    whose command line names FAKE: [(pid, state, command)]."""
    real, found = os.path.realpath(image), []
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/stat" % entry) as f:
                state = f.read().rsplit(")", 1)[1].split()[0]
            with open("/proc/%s/cmdline" % entry, "rb") as f:
                command = f.read().replace(b"\0", b" ").decode("utf-8", "replace")
            try:
                exe = os.path.realpath("/proc/%s/exe" % entry)
            except OSError:
                exe = ""
        except (OSError, IndexError):
            continue
        if state != "Z" and (exe == real or fake in command):
            found.append((int(entry), state, command.strip()))
    return found


@check
def stand_in_ends_with_its_runner():
    """The guard check's stand-in harness and its game leave nothing behind:
    with the runner killed outright while the game is stopped (as the
    gate stops it), the harness ends its game and itself; with the runner
    sent SIGTERM, it stops its run the guard's way (port/play's SIGTERM)
    and ends; and the harness ends as soon as its game does."""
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
        runner = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), script, "--no-guard", "--play",
                                   fake, "--out", os.path.join(d, "play"), "--menus-out", os.path.join(d, "menus"),
                                   "--port-out", os.path.join(d, "port")], cwd=ROOT, env=env,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            game = None
            for _ in range(100):
                game = [pid for pid, _, command in processes_running(image, fake) if fake not in command]
                if game:
                    break
                menus.time.sleep(0.05)
            assert game, "the stand-in game never started"
            os.kill(game[0], signal.SIGSTOP)
            runner.kill()
            runner.wait(10)
            left = processes_running(image, fake)
            for _ in range(60):
                if not left:
                    break
                menus.time.sleep(0.1)
                left = processes_running(image, fake)
            assert not left, "left behind 6 s after the runner was killed: %s" % left
        finally:
            for pid, _, _ in processes_running(image, fake):
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass
            if runner.poll() is None:
                runner.kill()
                runner.wait()
        # SIGTERM to the runner: it stops the run as the guard does and ends
        runner = subprocess.Popen([sys.executable, os.path.join(HERE, "run.py"), script, "--no-guard", "--play",
                                   fake, "--out", os.path.join(d, "play"), "--menus-out", os.path.join(d, "menus"),
                                   "--port-out", os.path.join(d, "port")], cwd=ROOT, env=env,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            game = None
            for _ in range(100):
                game = [pid for pid, _, command in processes_running(image, fake) if fake not in command]
                if game:
                    break
                menus.time.sleep(0.05)
            assert game, "the stand-in game never started"
            menus.time.sleep(0.5)
            runner.send_signal(signal.SIGTERM)
            assert runner.wait(20) == 0, "the runner did not end on SIGTERM"
            assert os.path.exists(image + ".stopped"), "the runner did not stop its run on SIGTERM"
            left = processes_running(image, fake)
            assert not left, "left behind after the runner's SIGTERM: %s" % left
        finally:
            for pid, _, _ in processes_running(image, fake):
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass
            if runner.poll() is None:
                runner.kill()
                runner.wait()
        # the harness alone: it ends with its game (killed here)
        harness = subprocess.Popen([sys.executable, fake, "--name", "x", "--out", d], env=env,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            game = None
            for _ in range(100):
                game = [pid for pid, _, command in processes_running(image, fake) if fake not in command]
                if game:
                    break
                menus.time.sleep(0.05)
            assert game, "the stand-in game never started"
            os.kill(game[0], signal.SIGKILL)
            assert harness.wait(10) == 0, "the harness did not end with its game"
        finally:
            if harness.poll() is None:
                harness.kill()
                harness.wait()
            for pid, _, _ in processes_running(image, fake):
                try:
                    os.kill(pid, signal.SIGKILL)
                except OSError:
                    pass


# a stand-in game for the lobby's start: the window manager's shared window
# of channel 5 shows the lobby (0xe); the session manager (g_527330) holds
# its pre-game state and a live session, whose countdown flag is set after
# 2 s, as the lobby's start entry sets it on the host
LOBBY_GAME_C = textwrap.dedent('''\
    /* a stand-in game for port/menus/test.py's lobby start check; it ends
       after 60 s or as soon as its parent (the stand-in harness) is gone */
    #include <unistd.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    static unsigned char session[0x7420];
    char g_54d598[0x1268];
    unsigned char g_527330[0x40];
    static void wait_while_parent(pid_t parent, int tenths)
    {
        while (tenths-- > 0 && getppid() == parent)
            usleep(100000);
    }
    int main(void)
    {
        pid_t parent = getppid();
        shown.id = 0xe;
        *(struct screen **)(g_54d598 + 0x19c) = &shown;
        *(long *)(session + 0x741c) = 3;
        g_527330[0] = 1;
        *(long *)(g_527330 + 4) = 1;
        *(unsigned char **)(g_527330 + 0x34) = session;
        wait_while_parent(parent, 20);
        session[0x49a8] = 1;
        wait_while_parent(parent, 600);
        return 0;
    }
''')


@check
def session_start_words():
    """The guard's session rule: a start is the countdown flag of a live
    session, or the manager past its pre-game state; a lobby at rest is
    not."""
    assert menus.session_start(None) is None
    assert menus.session_start((None, None, None)) is None
    assert menus.session_start((1, 3, 0)) is None
    assert menus.session_start((1, None, None)) is None
    assert menus.session_start((1, 9, 1)) is None
    assert "countdown" in menus.session_start((1, 3, 1))
    for state in (2, 3, 7, 8):
        assert menus.session_start((state, 3, 0)), state
    for state in (0, 1, 4, 5, 6, 9):
        assert menus.session_start((state, 3, 0)) is None, state
    old = {"second": 1.0, "screen": 0xda, "what": "campaign options"}
    assert menus.guard_words(old) == "campaign options (0xda) opened"


@check
def session_offsets_in_the_consoles_layout():
    clang = shutil.which("clang++")
    if not clang:
        raise Skip("no clang++")
    lines = ['#include "unknown_058ee0.h"', '#include "unknown_059ad0.h"',
             "typedef char m0[(offsetof(s_session_states, initialized) == 0x%x) ? 1 : -1];" % menus.MANAGER_INITIALIZED,
             "typedef char m1[(offsetof(s_session_states, state) == 0x%x) ? 1 : -1];" % menus.MANAGER_STATE,
             "typedef char m2[(offsetof(s_session_states, session_a) == 0x%x) ? 1 : -1];" % menus.MANAGER_SESSION,
             "typedef char s0[(offsetof(c_class_58d20, state) == 0x%x) ? 1 : -1];" % menus.SESSION_STATE,
             "typedef char s1[(offsetof(c_class_58d20, flag49a8) == 0x%x) ? 1 : -1];" % menus.SESSION_COUNTDOWN]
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
def guard_stops_a_lobby_start():
    """The guard stops a run the moment the lobby's session shows a game
    start asked for, and the table keeps the session manager's readings."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(LOBBY_GAME_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            raise Skip("clang cannot build a 32-bit program here: %s" % p.stderr.strip()[-200:])
        fake = os.path.join(d, "guard_play.py")
        with open(fake, "w") as f:
            f.write(GUARD_PLAY)
        script = os.path.join(d, "lobby.txt")
        with open(script, "w") as f:
            f.write("# a test path for the lobby's start\n"
                    "1     press start-button 8    # split screen lobby [0xe]: start (the stand-in reads no pad)\n")
        env = dict(os.environ, MENUS_TEST_GAME=image)
        out, mout = os.path.join(d, "play"), os.path.join(d, "menus")
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out", out,
                            "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 0, p.stdout + p.stderr
        assert os.path.exists(image + ".stopped"), "the run was not stopped: " + p.stdout
        with open(os.path.join(mout, "lobby.json")) as f:
            data = json.load(f)
        assert data["guard"]["screen"] == 0xe and "countdown" in data["guard"]["text"], data["guard"]
        assert 1.5 < data["guard"]["second"] < 5, data["guard"]
        assert "guard stopped the run" in data["stop"] and "countdown" in data["stop"], data["stop"]
        assert [row[1:] for row in data["sessions"]] == [[1, 3, 0], [1, 3, 1]], data["sessions"]
        with open(os.path.join(mout, "lobby.txt")) as f:
            text = f.read()
        assert "session manager (second: manager state / session state / countdown flag" in text, text
        with open(os.path.join(mout, "summary.txt")) as f:
            summary = f.read()
        assert "the guard stopped it: the lobby's start" in summary, summary
        # the stopped run's table again, from the readings the table keeps
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--table-only", "--play", fake,
                            "--out", out, "--menus-out", mout, "--port-out", os.path.join(d, "port")], cwd=ROOT,
                           capture_output=True, text=True, env=env, timeout=50)
        assert p.returncode == 0, p.stdout + p.stderr
        with open(os.path.join(mout, "lobby.json")) as f:
            again = json.load(f)
        for key in ("guard", "screens", "presses", "stop", "sessions"):
            assert again[key] == data[key], (key, again[key], data[key])


# a stand-in game for the gate: its window manager shows the main menu, and
# its input globals count a d-pad up press down one a frame (a frame every
# 0.3 s) while its own clock says the press is down (from 1 s, for the
# hold given), as function_124c00 does; it writes the most frames counted
# and the moves the menu would make (function_1907bf at slow frames)
GATE_GAME_C = textwrap.dedent("""\
    /* a stand-in game for port/menus/test.py's gate check */
    #include <stdio.h>
    #include <stdlib.h>
    #include <time.h>
    struct screen { char before[0x70]; long id; };
    static struct screen shown;
    char g_54d598[0x1268];
    unsigned char g_4e61b8[0x1b0];
    static struct timespec start;
    static double now(void)
    {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return (t.tv_sec - start.tv_sec) + (t.tv_nsec - start.tv_nsec) / 1e9;
    }
    int main(void)
    {
        struct timespec frame = {0, 300000000};
        double hold = atof(getenv("MENUS_TEST_HOLD"));
        unsigned char *count = (unsigned char *)g_4e61b8 + 0x24 + 0x18;
        int most = 0, moves = 0;
        FILE *f;
        shown.id = 6;
        *(struct screen **)(g_54d598 + 0x19c) = &shown;
        clock_gettime(CLOCK_MONOTONIC, &start);
        while (now() < 1.0 + hold + 2.0)
        {
            double t = now();
            *(volatile unsigned char *)count = (t >= 1.0 && t < 1.0 + hold) ? *count + 1 : 0;
            if (*count > most)
                most = *count;
            if (*count == 1 || *count >= 3)
                moves++;
            nanosleep(&frame, NULL);
        }
        f = fopen(getenv("MENUS_TEST_OUT"), "w");
        fprintf(f, "%d %d\\n", most, moves);
        fclose(f);
        return 0;
    }
""")

GATE_SCRIPT = textwrap.dedent("""\
    # a test path for the gate
    0.2   press start-button 0.1  # main menu [0x6]: start (the stand-in counts only the d-pad)
    1     press dpad-up 3         # main menu [0x6]: focus up
""")


# a stand-in for the graphics device's frame file (--every-frame): frame k's
# picture (64 x 48, 32 bits a pixel, k * 100 pixels lit) is renamed into
# place and then its note, as port/graphics does, every 0.04 s
FRAME_WRITER = textwrap.dedent('''\
    import os, struct, sys, time
    path, count = sys.argv[1], int(sys.argv[2])
    w, h = 64, 48
    def put(name, data):
        with open(name + ".tmp", "wb") as f:
            f.write(data)
        os.rename(name + ".tmp", name)
    for k in range(1, count + 1):
        px = bytearray(w * h * 4)
        for i in range(k * 100):
            px[i * 4 + (k % 3)] = 7
        px[(w * h - 1) * 4 + 3] = 255  # the fourth byte alone: still black
        head = b"BM" + struct.pack("<IHHI", 54 + len(px), 0, 0, 54) + \\
            struct.pack("<iiiHHIIiiII", 40, w, h, 1, 32, 0, len(px), 0, 0, 0, 0)
        put(path, head + bytes(px))
        put(path + ".txt", b"backend\\tstand-in\\nframe\\t%d\\n" % k)
        time.sleep(0.04)
''')


@check
def every_frame_reads_each_frame_once():
    """--every-frame: the runner reads each frame the device writes, only
    while its note names it (a picture newer than the note is the next
    frame's), counts its pixels not black (the fourth byte ignored), and
    the table gives the frames read, the numbers missed and the frames
    without the backdrop by parity; the run asks the device for every frame
    on its presenting thread."""
    assert menus.frame_counts(b"not a picture") is None
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        writer = os.path.join(d, "writer.py")
        with open(writer, "w") as f:
            f.write(FRAME_WRITER)
        frame = os.path.join(d, "frame.bmp")
        reader = menus.FrameReader(frame, menus.time.time() - 1)
        p = subprocess.Popen([sys.executable, writer, frame, "30"])
        started = menus.time.time()
        while p.poll() is None:
            reader.poll(menus.time.time() - started)
            menus.time.sleep(0.005)
        reader.poll(menus.time.time() - started)
        got = reader.frames
        assert len(got) >= 20, got
        assert all(f[2] == f[1] * 100 and f[3] == 64 * 48 for f in got), [f[:4] for f in got]
        numbers = [f[1] for f in got]
        assert numbers == sorted(set(numbers)) and numbers[-1] == 30, numbers
        # the summary and the table: seconds from 12 on count, by parity
        frames = [[13.0 + i, 100 + i, lit, 307200, "%08x" % i]
                  for i, lit in enumerate([300000, 300000, 5000, 300000, 300000, 10])]
        frames.insert(0, [3.0, 98, 0, 307200, "0"])
        every = menus.every_frame_summary(frames)
        assert every["read"] == 7 and every["missed"] == 1 and every["first"] == 98, every
        assert every["parity"] == {"even": [2, 1, 0], "odd": [2, 0, 1]}, every["parity"]
        assert [f[1] for f in every["without"]] == [102, 105], every["without"]
        out = os.path.join(d, "menus")
        data, text = menus.write_table("path", os.path.join(d, "play"), out, [], {"every frame": True}, {},
                                       watched={"frames": frames})
        assert data["every frame"]["parity"] == every["parity"], data["every frame"]
        assert "7 frames read, numbers 98 to 105, 1 numbers between them not read" in text, text
        assert "even 2 / 1 / 0, odd 2 / 0 / 1" in text and "102 at 15.0 s: 5000, 105 at 18.0 s: 10" in text, text
        assert "every frame: 7 read" in menus.summary_text([data]), menus.summary_text([data])
        again = menus.guard_from_table(os.path.join(out, "path.json"))
        assert again[5] == frames, again[5]
    for extra, want in (([], False), (["--every-frame"], True)):
        p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), "settings", "--dry-run"] + extra,
                           cwd=ROOT, capture_output=True, text=True)
        assert p.returncode == 0, p.stdout + p.stderr
        for v in menus.EVERY_FRAME_ENV:
            assert ("--env=" + v in p.stdout) == want, (extra, p.stdout)


@check
def gate_moves_a_long_dpad_hold_once():
    """A d-pad hold of 3 s read every 0.3 s moves the focus on every read
    from the third when ungated; with the gate the runner stops the game
    once the game has counted it twice and lets it go on after the release,
    so it moves once, and the table says so."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        tag_dir = os.path.join(d, "port", "menus")
        os.makedirs(tag_dir)
        src, image = os.path.join(d, "game.c"), os.path.join(tag_dir, "image-run.elf")
        with open(src, "w") as f:
            f.write(GATE_GAME_C)
        p = subprocess.run([clang, "-m32", "-no-pie", "-O0", "-o", image, src], capture_output=True, text=True)
        if p.returncode:
            raise Skip("clang cannot build a 32-bit program here: %s" % p.stderr.strip()[-200:])
        fake = os.path.join(d, "guard_play.py")
        with open(fake, "w") as f:
            f.write(GUARD_PLAY)
        script = os.path.join(d, "path.txt")
        with open(script, "w") as f:
            f.write(GATE_SCRIPT)
        got = {}
        for mode, extra in (("gated", []), ("ungated", ["--no-gate", "--dpad-hold", "3"])):
            result = os.path.join(d, mode + ".txt")
            env = dict(os.environ, MENUS_TEST_GAME=image, MENUS_TEST_HOLD="3", MENUS_TEST_OUT=result,
                       MENUS_TEST_SAVES="1")
            mout = os.path.join(d, "menus-" + mode)
            p = subprocess.run([sys.executable, os.path.join(HERE, "run.py"), script, "--play", fake, "--out",
                                os.path.join(d, "play"), "--menus-out", mout, "--port-out", os.path.join(d, "port")]
                               + extra, cwd=ROOT, capture_output=True, text=True, env=env, timeout=60)
            assert p.returncode == 0, p.stdout + p.stderr
            with open(result) as f:
                most, moves = [int(x) for x in f.read().split()]
            with open(os.path.join(mout, "path.json")) as f:
                data = json.load(f)
            reads = [r for r in data["reads"] if r["button"] == "dpad-up"]
            assert len(reads) == 1, data["reads"]
            got[mode] = (most, moves, reads[0], data)
        most, moves, read, data = got["gated"]
        assert (most, moves) == (2, 1), "gated: the stand-in counted %d frames and moved %d times" % (most, moves)
        assert read["most"] == 2 and read["paused"] > 1.5 and read["gamepad"] == 0, read
        assert 0.9 < read["second"] < 1.8 and read["top"] == 6, read
        assert data["paused"] == round(read["paused"], 1), data["paused"]
        # the save folders the stand-in made and deleted: counted as they came
        counts = [n for _, n in data["saves"]]
        assert counts in ([0, 1, 0], [1, 0]), data["saves"]
        assert data["presses"][-1]["saves after"] == 0, (data["saves"], data["presses"][-1])
        with open(os.path.join(d, "menus-gated", "summary.txt")) as f:
            summary = f.read()
        assert "save folders over the run: " + " > ".join(str(n) for n in counts) in summary, summary
        most, moves, read, _ = got["ungated"]
        assert most >= 8 and moves >= 7, "ungated: %d frames, %d moves" % (most, moves)
        assert read["most"] >= 8 and not read.get("paused"), read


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
