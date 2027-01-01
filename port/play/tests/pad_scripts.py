"""Check the gamepad scripts and how the Python and C readers interpret them.
Start with scripts_read for the scripts and scripts_runtime_reader for the comparison of step counts.
The Python reader checks start at reader_refusals."""
from contextlib import contextmanager
import os
import shutil
import subprocess
import tempfile
import textwrap

from harness import outcome, pad_script, script_copy
from tests.common import ROOT, Skip, check, check_rejected, scratch, scripts

MIN_BUNDLED_SCRIPTS = 13  # A partial set can pass every check on the remaining files.


@check
def scripts_read():
    for path in scripts():
        steps, problems = pad_script.read_script(path)
        name = os.path.relpath(path, ROOT)
        assert not problems, "%s: %s" % (name, problems)
        assert steps, "%s has no step" % name
        for clock in ("seconds", "reads"):
            times = [s["time"] for s in steps if s["clock"] == clock and s["time"] is not None]
            assert times == sorted(times), "%s: %s steps out of time order" % (name, clock)
        for s in steps:
            assert s["note"], "%s line %d: no comment naming the screen it is for" % (name, s["line"])
            if s["action"] in ("press", "down", "up", "tap"):
                assert s["words"][0] in pad_script.BUTTONS
        with open(path) as f:
            first = f.readline()
            assert first.startswith("# port/play/scripts/%s:" % os.path.basename(path)), \
                "%s does not start with a comment saying what it is for" % name
            assert all(ord(c) < 128 for c in first + f.read()), "%s is not plain ASCII" % name


def bundled_script(name):
    """Return the path to the bundled script even if find_script would pick a local file of the same name."""
    return os.path.join(pad_script.SCRIPTS, name + ".txt")


def waiting_steps(name):
    """Check a script of untimed waits and return (wait kind, screen number or player count, row, action, words)
    for each step. A missing row is None. Each focus must be followed by a tap on the chosen row."""
    steps, problems = pad_script.read_script(bundled_script(name))
    assert not problems, (name, problems)
    out = []
    for s in steps:
        assert s["wait"] and s["time"] is None and s["action"] in ("tap", "focus", "mark"), (name, s)
        words = s["wait"].split(":")
        out.append((words[0], int(words[1], 0), int(words[2]) if len(words) > 2 else None, s["action"], s["words"]))
    assert not out or out[-1][3] != "focus", "%s: a final focus without a tap" % name
    for a, b in zip(out, out[1:]):
        if a[3] == "focus":
            assert b[:4] == ("screen", a[1], int(a[4][0]), "tap"), \
                    "%s: a focus on a row, and no press there: %s" % (name, a)
        elif b[0] != "players" and a[3] == "tap":
            assert a[1] != b[1], "%s: a press on the screen the press before it leaves: %s" % (name, b)
    return out


# Expected screen numbers come from the scripts independently of the driver.
TITLE, PROFILES, KEYBOARD, ONLINE_OFFER = 0x9, 0xa, 0xa7, 0x14
MAIN_MENU, CAMPAIGN_OPTIONS, LEVEL_LIST, DIFFICULTY = 0x6, 0xda, 0xb, 0xc
SIGN_IN, GAME_LIST, LOBBY = 0x1e, 0xd, 0xe

# Create a profile and decline the online sign-in offer if it appears.
TO_MAIN_MENU = [("screen", TITLE, None, "tap", ["start-button"]), ("screen", PROFILES, None, "focus", ["1"]),
                ("screen", PROFILES, 1, "tap", ["a-button"]), ("screen", KEYBOARD, None, "tap", ["start-button"]),
                ("maybe", ONLINE_OFFER, None, "tap", ["a-button"])]


@check
def scripts_that_wait():
    """Checks that the campaign and system link scripts wait for their screens and take the same route to the
    main menu. The campaign script selects a level and difficulty. The host creates a game and waits for a second
    player. The other copy joins on the second row of the list because the first creates a game."""
    def row(screen, n):
        return [("screen", screen, None, "focus", [str(n)]), ("screen", screen, n, "tap", ["a-button"])]
    select_level = ("screen", LEVEL_LIST, None, "tap", ["a-button"])
    campaign = TO_MAIN_MENU + row(MAIN_MENU, 1) + row(CAMPAIGN_OPTIONS, 1)
    assert waiting_steps("campaign") == campaign + [select_level] + row(DIFFICULTY, 2)
    both = TO_MAIN_MENU + row(MAIN_MENU, 4) + [("screen", SIGN_IN, None, "tap", ["a-button"])]
    wait_for_two = ("players", 2, None, "mark", [])
    assert waiting_steps("system-link-host") == both + row(GAME_LIST, 1) + [wait_for_two] + row(LOBBY, 1)
    assert waiting_steps("system-link-join") == both + row(GAME_LIST, 2)


def check_press_spacing(presses):
    """Allow at least 20 seconds between presses and 12 seconds from release to the next press."""
    for a, b in zip(presses, presses[1:]):
        interval = b["time"] - a["time"]
        assert interval >= 20, "presses at %g and %g s are too close" % (a["time"], b["time"])
        assert interval - float(a["words"][1]) >= 12, "too little time up between lines %d and %d" % (
            a["line"], b["line"])


@check
def scripts_campaign_order():
    """The timed campaign scripts press start on the title screen first, then move only forward: start on the title and
    on the name keyboard, A on every other screen, at least 20 s apart (a software menu frame can take about a second
    and a press during a screen's change can be lost), and nothing that goes back (B or back)."""
    for name in ("campaign-timed", "campaign-slow"):
        campaign_order(bundled_script(name))


def campaign_order(path):
    steps, _ = pad_script.read_script(path)
    presses = [s for s in steps if s["action"] == "press"]
    assert presses[0]["words"][0] == "start-button", "the title screen waits for start"
    buttons = [p["words"][0] for p in presses]
    assert set(buttons) <= {"start-button", "a-button"}, buttons
    assert buttons.count("start-button") == 2, "start on the title and on the name keyboard"
    assert buttons.index("start-button", 1) == 2, "the keyboard's start follows the profile's A"
    # A slow frame can miss a short press.
    for p in presses:
        hold = float(p["words"][1] if len(p["words"]) > 1 else 0.5)
        assert hold >= 6, "line %d: a press held %g s can fall between two reads of a slow frame" % (p["line"], hold)
    check_press_spacing(presses)
    # Check the absolute release time too, since adding a hold to a large time can round up.
    for a, b in zip(presses, presses[1:]):
        assert a["time"] + float(a["words"][1]) < b["time"]
    # The slow script allows extra time for the title screen under the file trace.
    first = 55 if os.path.basename(path) == "campaign-slow.txt" else 28
    assert presses[0]["time"] >= first, "%s: the first press at %g s can come before the title screen" % (
        os.path.basename(path), presses[0]["time"])
    assert buttons.count("a-button") >= 8, (
        "A on the profile, the main menu, campaign options, level and difficulty, plus three spares")


@check
def scripts_resume():
    """The script for a run from a kept save: start on the title screen, one step down the profile
    list (its first entry makes a new profile), then A on the profile, the main menu and the campaign screen's
    first entry, each held and apart as the campaign script's presses are, and one A more, for the online sign-in
    that a build with the network offers after the profile (the driver plays on)."""
    steps, _ = pad_script.read_script(bundled_script("resume"))
    assert [(s["action"], s["words"][0]) for s in steps] == \
        [("press", "start-button"), ("tap", "dpad-down")] + [("press", "a-button")] * 4, steps
    held = [s for s in steps if s["action"] == "press"]
    assert all(float(s["words"][1]) >= 6 for s in held) and steps[0]["time"] >= 28
    check_press_spacing(held)
    assert steps[1]["time"] >= held[0]["time"] + float(held[0]["words"][1]) + 6 and \
        steps[1]["time"] + 5 <= held[1]["time"], "the step down between the start's release and the profile's A"


@check
def scripts_level_list():
    """The script starts a kept profile's level from the beginning. It follows resume.txt to the campaign screen,
    moves down one entry to the level list (the first entry is the saved game), then presses A on the entry,
    on the level the list opens on and on the difficulty. This assumes no online sign-in offer after the profile.
    run.py's --difficulty finds the difficulty line."""
    path = bundled_script("level-list")
    steps, _ = pad_script.read_script(path)
    resume, _ = pad_script.read_script(bundled_script("resume"))
    what = [(s["action"], s["words"][0], s["time"]) for s in steps]
    assert what[:4] == [(s["action"], s["words"][0], s["time"]) for s in resume[:4]], what
    assert [w[:2] for w in what[4:]] == [("tap", "dpad-down")] + [("press", "a-button")] * 3, what
    held = [s for s in steps if s["action"] == "press"]
    check_press_spacing(held)
    assert held[2]["time"] + float(held[2]["words"][1]) + 6 <= steps[4]["time"] <= held[3]["time"] - 5, \
        "the step down between the main menu's A and the campaign screen's"
    with open(path) as f:
        easy = script_copy.with_difficulty(f.read(), "easy")
    tap = [l for l in easy.split("\n") if "tap dpad-up" in l]
    assert len(tap) == 1 and held[-2]["time"] + 12 <= float(tap[0].split()[0]) < held[-1]["time"], tap


@check
def scripts_end_the_film():
    """Checks that with_film adds X taps before a timed title press to end the opening film.
    If Start is delayed, later absolute times in seconds move with it.
    Scripts that wait for the title stay unchanged."""
    data = os.path.join(scratch(), "film-data")
    os.makedirs(os.path.join(data, "maps"), exist_ok=True)
    assert not script_copy.film_files(data) and not script_copy.film_files(None)
    os.makedirs(os.path.join(data, "other"), exist_ok=True)
    with open(os.path.join(data, "other", "made-up.bik"), "w"):
        pass
    assert script_copy.film_files(data)
    os.rename(os.path.join(data, "other", "made-up.bik"), os.path.join(data, "other", "MADE-UP.BIK"))
    assert script_copy.film_files(data), "a name in capitals, as some copies of a disc have them"
    unchanged = ("clock", "pad", "action", "words", "note")
    paths = scripts()
    assert len(paths) >= MIN_BUNDLED_SCRIPTS, [os.path.basename(path) for path in paths]
    for path in paths:
        name = os.path.basename(path)
        with open(path, encoding="ascii") as f:
            kept = f.read()
        # (one that waits for the title itself lets the film play)
        old, _ = pad_script.script_steps(kept.split("\n"))
        if old[0]["wait"]:
            assert script_copy.with_film(kept) == kept, name
            continue
        new, problems = pad_script.script_steps(script_copy.with_film(kept).split("\n"))
        assert not problems and not any(s["words"] == ["x-button"] for s in old[:4]), (name, problems)
        film, rest = new[:3], new[3:]
        assert [(s["action"], s["words"]) for s in film] == [("tap", ["x-button"])] * 3, (name, film)
        title = rest[0]["time"]
        assert "title screen" in rest[0]["note"] and title == max(30.0, old[0]["time"]), (name, rest[0])
        assert [title - s["time"] for s in film] == [20.0, 14.0, 8.0], (name, film)
        assert len(rest) == len(old), name
        for a, b in zip(old, rest):
            moved = 0.0 if a["time"] is None or a["clock"] != "seconds" else title - old[0]["time"]
            assert all(a[k] == b[k] for k in unchanged), (name, a, b)
            assert (b["time"] is None) == (a["time"] is None) and \
                    (a["time"] is None or abs(b["time"] - a["time"] - moved) < 1e-3), (name, a, b)
    other = "# no such screen\n10 press a-button\n+5 tap b-button\n"
    assert script_copy.with_film(other) == other


@check
def scripts_main_menu():
    """The main-menu script presses start on the title, A on the profile choice and start on the name
    keyboard, each held for at least 4 s and 30 s apart or more, and nothing after that.
    The game then waits on the main menu unless it offers online sign-in first."""
    path = bundled_script("main-menu")
    steps, problems = pad_script.read_script(path)
    assert not problems, problems
    presses = [s for s in steps if s["action"] == "press"]
    assert [p["words"][0] for p in presses] == ["start-button", "a-button", "start-button"]
    assert len(steps) == len(presses), "only presses: the gamepad is left with every button up"
    assert presses[0]["time"] >= 15, "the title screen takes start only once it is up"
    for p in presses:
        assert float(p["words"][1]) >= 4, "a press held shorter than a slow menu frame can be missed"
    for a, b in zip(presses, presses[1:]):
        assert b["time"] - a["time"] >= 30, "presses at %g and %g s are too close" % (a["time"], b["time"])
    assert "main menu" in presses[-1]["note"]


@check
def scripts_lobbies():
    """The split-screen and system-link scripts begin with main-menu.txt's three presses at its times, then move the
    focus with d-pad downs held 3 s or more and press A, 30 s apart or more, and end with A on the pregame lobby's first
    tab; the system-link one answers the native build's sign-in offer before its first d-pad step."""
    first, _ = pad_script.read_script(bundled_script("main-menu"))
    for name, downs in (("split-screen", 2), ("system-link", 3)):
        steps, problems = pad_script.read_script(bundled_script(name))
        assert not problems, (name, problems)
        assert all(s["action"] == "press" for s in steps), name
        head = [(s["time"], s["words"]) for s in steps[:3]]
        assert head == [(s["time"], s["words"]) for s in first], (name, head)
        rest = steps[3:]
        buttons = [s["words"][0] for s in rest]
        assert buttons.count("dpad-down") == downs, (name, buttons)
        assert set(buttons) <= {"a-button", "dpad-down"}, (name, buttons)
        for s in rest:
            if s["words"][0] == "dpad-down":
                assert float(s["words"][1]) >= 3, (name, s["time"])
        for a, b in zip(steps, steps[1:]):
            assert b["time"] - a["time"] >= 30, (name, a["time"], b["time"])
        assert buttons[-1] == "a-button" and "pregame lobby" in rest[-1]["note"], name
        if name == "system-link":
            assert buttons[0] == "a-button" and "sign-in" in rest[0]["note"]


@check
def scripts_two_copies_slow():
    """Checks the timing of the system link host and join scripts with slow menu frames. Both copies stay in step
    up to the game list. The joining copy waits for the game, moves down and presses A on a later read before
    a refresh can reset the focus. The host allows time for the other player to join before starting.
    The main menu wraps from the first entry to the last, so two moves up reach system link.
    The joining copy uses the d-pad because a short stick push can fall between two reads of the list."""
    host = pad_script.read_script(bundled_script("system-link-host-slow"))
    join = pad_script.read_script(bundled_script("system-link-join-slow"))
    for steps, problems in (host, join):
        assert not problems, problems
        assert all(s["action"] == "press" for s in steps)
        assert steps[0]["time"] >= 55, "the first press before the title on main's device is lost"
        for a, b in zip(steps, steps[1:]):
            if a["words"][0] == "dpad-down":
                gap = b["time"] - a["time"] - float(a["words"][1])
                assert 0.5 <= gap <= 2, "A on a later read than the move's, before the list changes again"
            else:
                assert b["time"] - a["time"] >= 40, (a["time"], b["time"])
        for s in steps:
            if s["words"][0] in ("start-button", "a-button"):
                assert float(s["words"][1]) >= 6, s
    host, join = host[0], join[0]

    def key(s):
        return (s["time"], s["words"])
    shared = [key(s) for s in host[:8]]
    assert shared == [key(s) for s in join[:8]], "the two copies part before the list of games found"
    assert [w[0] for _, w in shared] == ["start-button", "a-button", "start-button", "a-button",
                                         "dpad-up", "dpad-up", "a-button", "a-button"], shared
    assert "sign-in" in host[3]["note"] and "system link" in host[6]["note"]
    assert [s["note"] for s in host[:8]] == [s["note"] for s in join[:8]]
    for s in host[4:6]:
        assert 2 <= float(s["words"][1]) <= 4, "one move: one or two of the game's reads at 1 to 4 s a frame"
    assert [s["words"][0] for s in host[8:]] == ["a-button", "a-button"]
    assert "new game" in host[8]["note"] and "pregame lobby" in host[9]["note"]
    assert [s["words"][0] for s in join[8:]] == ["dpad-down", "a-button"] and len(join) == 10
    assert 0.5 <= float(join[8]["words"][1]) <= 1.5, "one or two reads of the list's frames"
    assert "join" in join[9]["note"]
    assert join[8]["time"] - host[8]["time"] >= 45, "the host's game needs time to answer the list's search"
    assert host[9]["time"] - join[9]["time"] >= 90, "the host starts once the joining copy is in the lobby"


def runtime_steps(steps):
    """How many steps the runtime makes of a script's lines: a press is two, its release a step of its own;
    every other action is one."""
    return sum(2 if s["action"] == "press" else 1 for s in steps)


def write_script(folder, name, text):
    """Write a gamepad script in the test folder and return its path."""
    path = os.path.join(folder, name)
    with open(path, "w") as f:
        f.write(text)
    return path


def runtime_reader(work):
    """Build the runtime's C reader in the folder work, with a main that prints how many steps it makes of each file.
    Return the program's path. Skip the check if it does not build here."""
    clang = shutil.which("clang")
    src = os.path.join(ROOT, "port", "runtime", "gamepad_script.c")
    if not clang or not os.path.exists(src):
        raise Skip("no clang or no port/runtime/gamepad_script.c")
    cc = [clang, "--target=i686-linux-gnu", "-std=c99", "-O1", "-w", "-D_FILE_OFFSET_BITS=64",
          "-Iport/platform", "-Iport/runtime"]
    obj, main, exe = (os.path.join(work, name) for name in ("gamepad_script.o", "check.c", "check"))
    p = subprocess.run(cc + ["-c", src, "-o", obj], cwd=ROOT, capture_output=True, text=True)
    if p.returncode:
        raise Skip("the runtime's reader does not build here: %s" % p.stderr.strip()[-200:])
    nm = subprocess.run(["nm", "-u", obj], capture_output=True, text=True).stdout.split()
    with open(main, "w") as f:
        f.write("/* the runtime's script reader on each file named; the gamepad calls the\n"
                "   reader never makes are empty */\n#include <stdio.h>\n"
                "int port_gamepad_script_check(const char *path);\n")
        for stub in sorted(n for n in nm if n.startswith("port_")):
            f.write("void %s(void) {}\n" % stub)
        f.write("int main(int argc, char **argv)\n{\n\tint i;\n\tfor (i = 1; i < argc; i++)\n"
                "\t\tprintf(\"%d\\n\", port_gamepad_script_check(argv[i]));\n\treturn 0;\n}\n")
    p = subprocess.run(cc + [main, obj, "-o", exe, "-pthread"], cwd=ROOT, capture_output=True, text=True)
    if p.returncode:
        raise Skip("the reader's check does not link here: %s" % p.stderr.strip()[-200:])
    return exe


BAD_LINES = "1 press a-button\n2 press z-button\nlater press a-button\n3 press a-button 0\n" \
            "4 stick left 2 0\n5 jump\n6 down left-trigger 0.5\n+1 up left-trigger\n"


@check
def scripts_runtime_reader():
    """Compare the step count of the runtime's C reader with the Python reader's for each script.
    Include files that mix valid and invalid lines. A press counts as two runtime steps."""
    with tempfile.TemporaryDirectory(prefix="reader-", dir=scratch()) as work:
        exe = runtime_reader(work)
        bad = write_script(work, "bad.txt", BAD_LINES)
        paths = scripts() + [bad] + [write_script(work, name + ".txt", text) for name, text in (
            ("reads", READ_FORMS_GOOD), ("pads", PAD_FORMS_GOOD), ("waits", WAIT_FORMS_GOOD + WAIT_FORMS_BAD),
            ("offsets", OFFSETS), ("plug", PLUG_WAITS))]
        p = subprocess.run([exe] + paths, capture_output=True, text=True)
        assert p.returncode == 0, "the runtime reader exited with %d: %s" % (p.returncode, p.stderr)
        counts = [int(x) for x in p.stdout.split()]
        assert len(counts) == len(paths), "expected %d step counts, got %d" % (len(paths), len(counts))
        for path, count in zip(paths, counts):
            steps, _ = pad_script.read_script(path)
            assert count == runtime_steps(steps), "%s: the runtime makes %d steps, run.py counts %d" % (
                os.path.relpath(path, ROOT), count, runtime_steps(steps))
        _, problems = pad_script.read_script(bad)
        assert [n for n, _ in problems] == [2, 3, 4, 5, 6], problems


@contextmanager
def temporary_script(text):
    """Write a script and remove it and its directory when the reader is done."""
    with tempfile.TemporaryDirectory(prefix="reader-", dir=scratch()) as work:
        yield write_script(work, "s.txt", text)


@check
def reader_refusals():
    """Check what the Python reader makes of good lines, which lines it refuses, and that a script is found by name."""
    text = textwrap.dedent("""\
        # a comment line
        8 press start-button 6   # title
        +10 press a-button       # ten seconds later
        20 down left-trigger 0.5 # half down
        21 up left-trigger
        22 stick right -1 1
        23 release
        24 unplug
        25 plug
        26 press a-button -1
        27 down a-button 2
        28 stick middle 0 0
        29 release now
        """)
    with temporary_script(text) as path:
        steps, problems = pad_script.read_script(path)
    assert [s["time"] for s in steps] == [8, 18, 20, 21, 22, 23, 24, 25]
    assert steps[0]["note"] == "title" and steps[1]["note"] == "ten seconds later"
    assert runtime_steps(steps) == 10
    assert [n for n, _ in problems] == [10, 11, 12, 13], problems
    # A hold rejects zero and negative values. NaN passes that comparison but fails the pressure range.
    for action, value, valid in (("press", "0", False), ("press", "1t", True), ("press", "nan", True),
                                 ("down", "0", True), ("down", "1", True), ("down", "nan", False)):
        steps, problems = pad_script.script_steps(["0 %s a-button %s" % (action, value)])
        assert bool(steps) == valid and bool(problems) != valid, (action, value, problems)
    assert pad_script.find_script("campaign") == bundled_script("campaign")
    try:
        pad_script.find_script("no-such-script")
        raise AssertionError("an unknown script was found")
    except SystemExit:
        pass


OFFSETS = "now+-1 mark\nnow+0 mark\nnow+0.5 mark\n5 mark\n+-1 mark\n"
PLUG_WAITS = "screen:9 plug\nmaybe:9:2 pad 1 plug\nplayers:2 plug\nscreen:9 pad 2 plug\nplayers:2 pad 3 plug\n"


@check
def reader_time_offsets():
    """An offset must be nonnegative even when its sum with the preceding time is positive or unknown."""
    check_rejected(pad_script.read_when, ["now+-1", "+-1"])
    steps, problems = pad_script.script_steps(OFFSETS.splitlines())
    assert [n for n, _ in problems] == [1, 5] and [s["line"] for s in steps] == [2, 3, 4], (steps, problems)


@check
def reader_plug_after_wait():
    """Screen and player waits count reads of pad 1. Only the other pads can plug in on such a wait."""
    steps, problems = pad_script.script_steps(PLUG_WAITS.splitlines())
    assert [n for n, _ in problems] == [1, 2, 3] and [s["pad"] for s in steps] == [2, 3], (steps, problems)


# Examples with times measured in gamepad reads. Both readers get the valid lines.
# Only the Python reader gets the invalid lines in this group.
READ_FORMS_GOOD = textwrap.dedent("""\
    8 press start-button 6     # seconds
    600r tap start-button      # after the game's 600th read
    +3r tap dpad-down          # 3 reads later
    +2r press a-button 4r      # held 4 reads
    +0.5 stick left 0 1        # seconds after a line in reads: known only in the run
    +1 stick left 0 0          # the same clock as the line before, also known only in the run
    20 release                 # seconds again
    +2r tap x-button           # reads after a line in seconds
    """)
READ_FORMS_BAD = textwrap.dedent("""\
    30r plug
    31 press a-button 0r
    32 press a-button 2.5r
    33 tap a-button 2
    34r press z-button 4r
    """)


@check
def reader_reads():
    """Check times and holds measured in gamepad reads. A relative time that switches between reads and seconds
    is unknown until the run. It and subsequent relative times stay None until an absolute time sets the clock."""
    with temporary_script(READ_FORMS_GOOD + READ_FORMS_BAD) as path:
        steps, problems = pad_script.read_script(path)
    assert [s["line"] for s in steps] == list(range(1, 9)), steps
    assert [s["time"] for s in steps] == [8, 600, 603, 605, None, None, 20, None], [s["time"] for s in steps]
    assert [s["clock"] for s in steps] == ["seconds", "reads", "reads", "reads", "seconds", "seconds",
                                           "seconds", "reads"]
    assert [s["action"] for s in steps] == ["press", "tap", "tap", "press", "stick", "stick", "release", "tap"]
    assert steps[3]["words"] == ["a-button", "4r"]
    assert runtime_steps(steps) == 10, "a press is two steps, a tap one"
    assert [n for n, _ in problems] == [9, 10, 11, 12, 13], problems
    assert "plug takes a time in seconds" in problems[0][1]


# Valid and invalid examples for gamepad numbers, ticks and level starts.
# The C reader comparison uses only PAD_FORMS_GOOD.
PAD_FORMS_GOOD = textwrap.dedent("""\
    300 pad 2 tap a-button     # the second pad
    level mark                 # the next level's start
    +525t tap a-button         # that level's tick 525
    +30t press a-button 90t    # 30 ticks later, held 90 ticks
    level3 mark                # the third level since the script started
    +2r pad 4 plug             # the fourth pad's plug may be in reads
    20 pad 1 release           # pad 1 is the first pad
    """)
PAD_FORMS_BAD = textwrap.dedent("""\
    40 pad 5 tap a-button
    41 pad tap a-button
    level0 mark
    +level mark
    2.5t tap a-button
    42 mark now
    43r pad 1 plug
    44 pad 2
    """)


# lines that wait for a screen or for players, and the ones both readers refuse
WAIT_FORMS_GOOD = textwrap.dedent("""\
    screen:0x9 tap start-button # a screen, by its number
    screen:10 pad 2 focus 3     # in decimal; the row the focus is brought to
    screen:0xa:3 press a-button 2r
    +4r tap b-button            # reads after it: known only in the run
    maybe:0x14:1 tap a-button
    players:2 mark
    """)
WAIT_FORMS_BAD = textwrap.dedent("""\
    screen: mark
    screen:0x mark
    screen:title mark
    screen:9:0 mark
    screen:9: mark
    maybe:9:2:1 mark
    players:0 mark
    players:2:1 mark
    window:9 mark
    1 focus
    1 focus 0
    1 focus 2 3
    """)


@check
def reader_waits():
    """Check the lines that wait for a screen, for a row of its list or for players.
    Their time is not known before the run, and each step keeps the word it waits by. A screen with no number, row 0,
    no players and a focus on no row are refused. The report's pattern must also match the runtime's log line that
    names the screen."""
    with temporary_script(WAIT_FORMS_GOOD + WAIT_FORMS_BAD) as path:
        steps, problems = pad_script.read_script(path)
    assert [(s["clock"], s["time"], s["wait"]) for s in steps] == [
        ("screens", None, "screen:0x9"), ("screens", None, "screen:10"), ("screens", None, "screen:0xa:3"),
        ("reads", None, None),
        ("screens", None, "maybe:0x14:1"), ("players", None, "players:2")], steps
    assert [(s["pad"], s["action"], s["words"]) for s in steps[:3]] == [
        (1, "tap", ["start-button"]), (2, "focus", ["3"]), (1, "press", ["a-button", "2r"])], steps
    assert [n for n, _ in problems] == list(range(7, 19)), problems
    m = outcome.PAD_RE.match("61.20 s (line 7, read 912, screen 0x6): a-button tap (down for one read of the game) (at "
                             "63.4 s of the run)")
    assert m and (m.group("line"), m.group("read"), m.group("run_time")) == ("7", "912", "63.4")


@check
def reader_pads_and_ticks():
    """Check the Python reader's pad numbers, tick counts, level starts and mark actions.
    A tick offset from a level start has no absolute time until the game runs."""
    with temporary_script(PAD_FORMS_GOOD + PAD_FORMS_BAD) as path:
        steps, problems = pad_script.read_script(path)
        assert [s["line"] for s in steps] == list(range(1, 8)), steps
        assert [s["pad"] for s in steps] == [2, 1, 1, 1, 1, 4, 1]
        assert [s["clock"] for s in steps] == ["seconds", "levels", "ticks", "ticks", "levels", "reads", "seconds"]
        assert [s["time"] for s in steps] == [300, None, None, None, 3, None, 20], [s["time"] for s in steps]
        assert [s["action"] for s in steps] == ["tap", "mark", "tap", "press", "mark", "plug", "release"]
        assert steps[3]["words"] == ["a-button", "90t"] and steps[0]["words"] == ["a-button"]
        assert runtime_steps(steps) == 8, "a press is two steps, a mark one"
        assert [n for n, _ in problems] == list(range(8, 16)), problems
        assert problems[0][1] == problems[1][1] == "pad takes a number from 1 to 4"
        assert "plug takes a time in seconds" in problems[6][1]
        assert pad_script.script_steps(["43t pad 1 plug"])[1] == []
        assert pad_script.read_script(bundled_script("campaign"))[0][0]["pad"] == 1
        # 'level' alone as the script's first line: the next level, the first after the start
        with open(path, "w") as f:
            f.write("level mark\n+3t tap a-button\n")
        steps, problems = pad_script.read_script(path)
        assert not problems and [(s["time"], s["clock"]) for s in steps] == [(1, "levels"), (None, "ticks")]
        # now and now+TIME count from the moment the line is read. The time of such a line is not known before the
        # run, and neither is that of a +TIME after it.
        with open(path, "w") as f:
            f.write("5 mark\nnow drop\n+0.4 tap a-button\nnow+30t mark\n+2t mark\nnow+2r tap a-button\n7 mark\n+1 "
                    "mark\nnow+ mark\nnowt mark\nnow+1.5t mark\n")
        steps, problems = pad_script.read_script(path)
        assert [s["time"] for s in steps] == [5, None, None, None, None, None, 7, 8], steps
        assert [s["clock"] for s in steps] == ["seconds"] * 3 + ["ticks"] * 2 + ["reads"] + ["seconds"] * 2
        assert [n for n, _ in problems] == [9, 10, 11], problems


@check
def focus_needs_a_tap():
    """The last step of a script cannot leave a focus without its tap."""
    with temporary_script("screen:10 focus 1\n") as path:
        check_rejected(waiting_steps, [path[:-4]], AssertionError)
