"""--ready: when a step is made, on a clock of the check's own."""
import json
import os
import re
import struct
import tempfile
import textwrap

from films import read_film
from measures.probe import Probe
from measures.words import measurement_faults
from runner import MENUS
from runner.path_faults import path_faults
from runner.presses import press_rows
from runner.ready import READY_END, ReadyClock, ready_steps, ready_times, ready_words
from runner.scripts import CAMPAIGN, level_offsets, read_steps, script_settings
from runner.step_driver import (
    READY_BLIND, READY_FRAMES, READY_KEPT, READY_LEVEL, READY_PAUSED, READY_ROW, READY_SCREEN, READY_SHOWN,
    READY_STILL, StepDriver)
from runner.tables import keep_pictures
from tests.common import PLAY, check, read_file, scratch_root, script_header, scripts, steps_of, written
from tests.made_up import FakeMemory


def ready_drive(drivers, show, until, step=0.02):
    """Plays StepDrivers on a clock of its own, no game: SHOW(name, second, lines added so far by all as [(second,
    name, text)]) gives (screen on top, [row, rows] or None, tick, the newest picture (frame, black) or None). Replaces
    each driver's add and returns the lines added."""
    added = []
    for i in range(int(until / step) + 1):
        now = i * step
        for d in drivers:
            top, row, tick, picture = show(d.who, now, added)
            before = d.count
            d.add = lambda text, d=d: added.append((round(now, 2), d.who, text.strip()))
            d.see(now, top, row, tick)
            d.poll(now, now, picture)
            assert d.count - before in (0, 1, 2), "%d lines in one look" % (d.count - before)
        if all(d.over(now) for d in drivers):
            break
    return added


def ready_pair(texts, most=20.0, ends=6):
    """StepDrivers of the scripts TEXTS (a list of (name, text) pairs), one game's copies."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        paths = []
        for name, text in texts:
            paths.append(os.path.join(d, name + ".txt"))
            written(paths[-1], "# a copy\n# menus: --seconds 60\n" + textwrap.dedent(text))
        clock = ReadyClock(len(paths))
        out = []
        for path, times in zip(paths, ready_times(PLAY, paths)):
            steps, problems = ready_steps(PLAY, path)
            assert not problems, problems
            name = os.path.basename(path)[:-4]
            out.append(StepDriver(name, steps, times, clock, 0, None, most, ends))
            clock.begin(name, 0.0)
        return out


@check
def ready_presses_wait_for_their_screen_and_row():
    """--ready: a press is made once the screen and the row its comment names are up, not at its time alone, and as a
    tap; the other copy's later steps wait with it, and its earlier ones do not. A game that stands still after a press
    gets the next one when it runs again or the wait runs out. A press whose screen never comes is made after the
    longest wait, is
    named, and the second one ends the run."""
    texts = [("one", """\
        1     press start-button 2    # title screen [0x9]: start
        2     tap dpad-up             # main menu [0x6 1/5]: up
        3     press a-button 2        # main menu [0x6 5/5]: A
        4     press b-button 2        # [any]: B
    """), ("two", """\
        1.5   pad 2 plug              # [any]: the second gamepad
        2.5   pad 2 tap b-button      # [any]: B
    """)]

    def slow(name, now, added):
        """The menu opens at 8 s, its focus moves at 12 s; the game's ticks stand still from the A to 20 s."""
        a = [t for t, who, text in added if who == "one" and text == "+0 tap a-button"]
        still = min(now, a[0]) if a and now < 20 else now
        return (6 if now >= 8 else 9), ([5, 5] if now >= 12 else [1, 5]) if now >= 8 else None, int(still * 30), None

    one, two = ready_pair(texts)
    added = ready_drive([one, two], slow, 60)
    at = dict(((who, text), t) for t, who, text in added)
    assert [text for t, who, text in added if who == "one"] == [
        "+0 tap start-button", "+0 tap dpad-up", "+0 tap a-button", "+0 tap b-button"], added
    assert abs(at["one", "+0 tap start-button"] - 1.0) < 0.11 and abs(at["two", "+0 pad 2 plug"] - 1.5) < 0.11, added
    up, a, b = (at["one", "+0 tap " + w] for w in ("dpad-up", "a-button", "b-button"))
    assert 8 + READY_SCREEN - 0.01 <= up <= 8 + READY_SCREEN + 0.11, added
    assert 12 + READY_ROW - 0.01 <= a <= 12 + READY_ROW + 0.11, added
    assert 20 <= b <= 20.8, "B came %.2f s into a game that stood still until 20 s" % b
    # the second copy's B at 2.5 s waits as long as the first copy's step at 2 s did
    assert abs(at["two", "+0 pad 2 tap b-button"] - (up + 0.5)) < 0.11, added
    assert one.failed == two.failed == [] and one.lines == {1: 3, 2: 4, 3: 5, 4: 6}, (one.failed, one.lines)
    assert "of which 3 waited" in ready_words({"made": one.made, "failed": [], "most": 20.0}), one.made
    # a menu that opens at 8 s in a game that stands still from there to 15 s: the up waits until the menu has had its
    # time to open
    one, two = ready_pair(texts)
    added = ready_drive([one, two], lambda name, now, added: (
        6 if now >= 8 else 9, [1, 5] if now >= 8 else None, int((8 if 8 <= now < 15 else now) * 30), None), 30)
    up = [t for t, who, text in added if text == "+0 tap dpad-up"][0]
    assert 15.5 <= up <= 15.9, "up came at %.2f s into a menu that stood still until 15 s" % up
    # a screen that never comes
    one, two = ready_pair(texts, most=5.0)
    added = ready_drive([one, two], lambda name, now, added: (9, None, int(now * 30), None), 60)
    at = dict(((who, text), t) for t, who, text in added)
    assert one.failed == [4, 5] and abs(at["one", "+0 tap dpad-up"] - 7.0) < 0.2, (one.failed, added)
    assert ("one", "+0 tap b-button") not in at or at["one", "+0 tap b-button"] > at["one", "+0 tap a-button"], added
    assert "made without the screen or row" in one.over(60.0) and one.over(60.0) == two.over(60.0), one.over(60.0)
    # a copy whose run is over before its last step ends the others
    one, two = ready_pair(texts)
    two.clock.leave("two", 1.0)
    assert one.over(1.0) == "two ended before its last step", one.over(1.0)


@check
def ready_steps_count_from_the_levels_own_start():
    """--ready: the level mark goes to the runtime with the step before it, and the steps after it count from the moment
    the last copy's tick count goes back (a level begins), the first press in each copy only once its level has
    presented some frames; with every step made, the run ends on the screen its path ends on. A level that never begins
    ends the run."""
    texts = [("host", """\
        1     press start-button 2    # title screen [0x9]: start
        3     press a-button 2        # system link lobby [0xe 1/4]: A on the start entry
        level mark                    # [any]: this copy's level begins
        +10   tap start-button        # in the game [any]: start
        +5    tap b-button            # pause screen [0xc3]: B
    """), ("guest", """\
        1     press start-button 2    # title screen [0x9]: start
        2     press a-button 2        # system link games [0xd 2/?]: A joins it
        level mark                    # [any]: this copy's level begins
        +12   tap start-button        # in the game [any]: start
        +8    tap b-button            # pause screen [0xc3]: B
    """)]

    def show(name, now, added, begins={"host": 40.0, "guest": 43.0}, slow=30.0, dark=None):
        mine = [(t, text) for t, who, text in added if who == name]
        level = now >= begins[name]
        starts = [t for t, text in mine if text == "+0 tap start-button"]
        if level and len(starts) == 2:
            top = 0xc3 if not any("b-button" in text for _, text in mine) else 6
        else:
            top = None if level else 9 if not starts else 0xe if name == "host" else 0xd
        return top, [1, 4] if top == 0xe else [2, 2] if top == 0xd else None, \
            int((now - begins[name] if level else now + 100) * 30), \
            (int((begins[name] + 100) * 30 + (now - begins[name]) * slow) if level else int((now + 100) * 30),
             bool(dark and dark[0] <= now < dark[1]))

    host, guest = ready_pair(texts)
    added = ready_drive([host, guest], show, 200)
    for d, start, b in ((host, 10.0, 15.0), (guest, 12.0, 20.0)):
        mine = [(t, text) for t, who, text in added if who == d.who]
        assert [text for _, text in mine] == ["+0 tap start-button", "+0 tap a-button", "level mark",
                                              "+0 tap start-button", "+0 tap b-button"], mine
        assert mine[2][0] == mine[1][0], "the mark came %.2f s after its step" % (mine[2][0] - mine[1][0])
        # (from 43 s, when the last copy's level began)
        assert abs(mine[3][0] - (43 + start)) < 0.2 and abs(mine[4][0] - (43 + b)) < 0.9, (d.who, mine)
        assert d.failed == [], d.failed
    end = [d.over(63 + READY_END + 1) for d in (host, guest)]
    assert all(w and w.endswith("after the last step") for w in end), end
    # a level that presents two frames a second: the first press waits for its frames, and until one of them can have
    # been kept
    host, guest = ready_pair(texts, most=60.0)
    added = ready_drive([host, guest], lambda *a: show(*a, slow=2.0), 300)
    first = [t for t, who, text in added if who == "host" and text == "+0 tap start-button"][1]
    shown = 40 + READY_FRAMES / 2.0 + READY_SHOWN
    assert shown - 0.1 <= first <= shown + 1, first
    # a black picture (from 44 to 60 s here, in both copies' levels) keeps the next step back until a lit one can have
    # been kept
    host, guest = ready_pair(texts, most=60.0)
    added = ready_drive([host, guest], lambda *a: show(*a, dark=(44.0, 60.0)), 300)
    first = [t for t, who, text in added if who == "host" and text == "+0 tap start-button"][1]
    assert 60 + READY_SHOWN - 0.1 <= first <= 61 + READY_SHOWN, first
    # no level at all
    host, guest = ready_pair(texts)
    ready_drive([host, guest], lambda *a: show(*a, begins={"host": 1e9, "guest": 1e9}), READY_LEVEL + 60)
    assert "no level began" in (host.over(1e4) or ""), host.over(1e4)


@check
def ready_holds_a_second_games_start_until_its_level():
    """--ready: a start in a second game of one lobby names no screen to wait for, and the game's countdown is 10 s
    whatever the pace. In the copy that starts it and in the one that only waits, the start comes once a level has begun
    since the menus were on top, though the lobby is still there for a moment of it, and not in the level behind the
    lobby; and not while the joining screen is up."""
    texts = [("host", """\
        1     press start-button 2    # title screen [0x9]: start
        3     press a-button 2        # system link lobby [0xe 1/2]: A on the start entry
        level mark                    # [any]: this copy's level begins
        +2    tap b-button            # pause screen [0xc3]: B
        +8    tap a-button            # system link lobby [0xe 1/2]: A on the start entry again
        +5    tap start-button        # in the game [any]: start (the second game)
    """), ("guest", """\
        1     press start-button 2    # title screen [0x9]: start
        level mark                    # [any]: this copy's level begins
        +2    tap b-button            # pause screen [0xc3]: B
        +12   tap start-button        # in the game [any]: start (the second game)
    """)]
    second = {"host": 71.0, "guest": 72.0}      # (the first game from 20 s, the menus' level from 50 s)

    def show(name, now, added):
        began = second[name] if now >= second[name] else 50.0 if now >= 50 else 20.0 if now >= 20 else -9.0
        starts = [t for t, who, text in added if who == name and "start-button" in text]
        if now >= 50:
            top = 0xe if now < second[name] + 0.4 else 0xe7 if now < second[name] + joining else None
        else:
            top = 0xc3 if now >= 20 else 0xe if starts else 9
        return top, [1, 2], int((now - began) * 30), (int((now + 9) * 30), False)

    for joining in (1.0, 20.0):     # (the joining screen: a moment, and long after the level's first frames)
        pair = ready_pair(texts, most=60.0)
        added = ready_drive(pair, show, 140)
        for name, level in second.items():
            at = [t for t, who, text in added if who == name and "start-button" in text]
            early = max(READY_FRAMES / 30.0, joining + READY_SCREEN)
            assert len(at) == 2 and level + early - 0.05 <= at[1] <= level + early + 10, (name, joining, at)
        assert not any(d.failed for d in pair), [d.failed for d in pair]


@check
def ready_holds_a_start_until_the_screen_before_it_is_gone():
    """--ready: the second player's start in the game waits until the dialog that the first player's B closes has gone,
    up to the longest wait: the dialog would take the press for itself."""
    text = """\
        1     press start-button 2      # title screen [0x9]: start
        level mark                      # [any]: the game's level begins (its tick 0)
        +8    tap start-button          # in the game [any]: start opens the pause screen
        +2    tap b-button              # dialog, quit [0x7 2/2]: B closes it (no screen is left)
        +0.8  pad 2 tap start-button    # in the game [any]: the second player's start opens its pause screen
    """
    for closing in (0.1, 1.5, 12.0):

        def show(name, now, added):
            when = [t for t, who, line in added if "start-button" in line or "b-button" in line]
            top = 9 if now < 10 else None
            if len(when) >= 2 and (len(when) == 2 or now < when[2] + closing):
                top = 7
            return top, [2, 2], int((now - (10 if now >= 10 else 0)) * 30), (int(now * 30), False)

        alone = ready_pair([("one", text)], most=60.0)
        added = ready_drive(alone, show, 90)
        when = [t for t, who, line in added if "b-button" in line or "pad 2" in line]
        assert len(when) == 2 and closing + READY_SCREEN - 0.05 <= when[1] - when[0] <= closing + 2.0, (closing, when)
        assert not alone[0].failed, alone[0].failed


@check
def ready_plays_every_script_in_its_groups_order():
    """--ready reads every script here: each step of the file once, its presses as taps, one level mark at most, the
    times on the group's clock never going back within a copy. On that clock no copy's level begins before the A on a
    start entry that starts it, or no step would ever come after the wait for it."""
    paths = dict((os.path.basename(p)[:-4], p) for p in scripts())
    groups, seen = [], set()
    for name in sorted(paths):
        m = re.search(r"\((?:round \d+[;,] )?run with ([\w-]+)\.txt(?:(?:,| and) ([\w-]+)\.txt)?",
                      script_header(paths[name]))
        group = tuple(sorted(set([name] + [g for g in (m.groups() if m else ()) if g in paths])))
        if group not in groups:
            groups.append(group)
    steps_seen = starts_seen = 0
    for group in groups:
        group = [paths[n] for n in group]
        times = ready_times(PLAY, group)
        starts, levels = [], []
        for path, at in zip(group, times):
            steps, problems = ready_steps(PLAY, path)
            assert not problems, (path, problems)
            notes = dict((s["line"], s) for s in steps_of(path))
            assert [s["line"] for s in steps] == sorted(notes) == sorted(at), path
            order = [at[s["line"]] for s in steps]
            assert order == sorted(order), (path, order)
            assert sum(s["level"] for s in steps) == (1 if level_offsets(path)[1] else 0), path
            for s in steps:
                assert s["level"] or s["text"].startswith("+0 "), s
                assert not s["press"] or " tap " in s["text"], s
                if s["press"] and s["button"] == "a-button" and s["screen"] == 0xe and \
                        "on the start entry" in notes[s["line"]]["note"]:
                    starts.append(at[s["line"]])
                if s["level"]:
                    levels.append((at[s["line"]], path))
            steps_seen += len(steps) if path not in seen else 0
            seen.add(path)
        for level, path in levels:
            if starts and CAMPAIGN not in script_settings(path)[0]:     # (a campaign's own entry starts one too)
                assert min(starts) < level, "%s waits for its level at %g s, the first A on start comes at %g s" % (
                    path, level, min(starts))
                starts_seen += 1
    assert steps_seen > 2000 and starts_seen >= 40, (steps_seen, starts_seen)


@check
def a_press_waits_for_its_screens_picture():
    """With --pictures a press waits until a picture drawn READY_STILL after its screen came is there and the harness
    has had time to keep it, and without it the press comes as before; the picture kept is the newest before its read,
    at least a second after the previous read, under the path's name, the line and the screen it was read on; none is
    kept for a press with no such picture."""
    made = {}
    for wants in (False, True):
        lines = []
        steps = [{"line": n, "level": False, "press": True, "pad": 0, "button": "a-button", "screen": 6, "row": None,
                  "text": "+0 tap a-button"} for n in (1, 2)]
        clock = ReadyClock(1)
        clock.begin("x", 0.0)
        driver = StepDriver("x", steps, {1: 0.0, 2: 0.0}, clock, 0, lines.append, 60.0, "any", wants)
        for i in range(1, 2001):                # the screen is up from 1 s on; a picture is drawn each second
            now = i / 100.0
            driver.see(now, 6 if now >= 1 else 9, None, i)
            driver.poll(now, now, (int(now) * 60, False))
        made[wants] = [round(at, 1) for _, at, _ in driver.made]
    # (the first picture seen 1.2 s after the screen came is the one at 3 s; the next was drawn later for certain)
    first = 4 + READY_KEPT
    assert made[False][0] < 7.5 and len(made[True]) == 2, made
    assert made[True][0] >= first and made[True][1] - made[True][0] >= READY_STILL + READY_KEPT, made
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        os.makedirs(os.path.join(d, "run", "frames"))
        frames = [{"number": n, "second": s} for n, s in ((10, 1.0), (20, 4.0), (30, 5.5), (40, 6.2), (50, 9.0))]
        for f in frames:
            written(os.path.join(d, "run", "frames", "frame-%06d.bmp" % f["number"]), str(f["number"]))
        with open(os.path.join(d, "run", "report.json"), "w") as f:
            json.dump({"frames": frames}, f)
        data = {"name": "p", "presses": [
            {"line": 7, "read": {"second": 5.0, "on": 9}}, {"line": 8, "read": {"second": 7.0, "on": 6}},
            {"line": 9, "read": {"second": 7.5, "on": 7}}, {"line": 10, "read": None}]}
        kept = os.path.join(d, "kept")
        assert keep_pictures(data, os.path.join(d, "run"), kept) == 2
        got = {}
        for name in os.listdir(kept):
            got[name] = read_file(os.path.join(kept, name))
        assert got == {"p-007-0x9.bmp": "20", "p-008-0x6.bmp": "40"}, got


@check
def a_campaigns_pause_takes_presses_by_the_seconds():
    """On the campaign's pause screen and what it opens the game's ticks stand still: a press there waits some seconds
    after the one before, not as long as on a screen whose ticks should go on."""
    for screen, most in ((0x12, READY_PAUSED + 1), (0x6, READY_BLIND + 1)):
        steps = [{"line": n, "level": False, "press": True, "pad": 0, "button": "dpad-down", "screen": at, "row": None,
                  "text": "+0 tap dpad-down"} for n, at in ((1, screen), (2, screen), (3, 0x7), (4, 0x7))]
        clock = ReadyClock(1)
        clock.begin("x", 0.0)
        driver = StepDriver("x", steps, dict((n, 0.0) for n in (1, 2, 3, 4)), clock, 0, [].append, 60.0, "any")
        for i in range(1, 16000):
            now = i / 100.0
            driver.see(now, screen if len(driver.made) < 2 else 0x7, None, min(i, 5))
            driver.poll(now, now, None)
        made = [at for _, at, _ in driver.made]
        assert len(made) == 4 and not driver.failed, (screen, made, driver.failed)
        waits = [b - a for a, b in zip(made, made[1:])]
        assert all(most - 1.5 <= wait <= most + 1 for wait in waits), (screen, made)


@check
def a_film_holds_the_path_and_is_ended_where_the_game_lets_it():
    """No step is made while a film plays in front of the screens, its time counts for no wait, and the runner taps a
    button only for one the game ends by a button."""
    mem, base = FakeMemory(0x100), 0x40
    for begun, movie, flags, can_skip, wanted in ((0, 0x5000, 0x1c6, 1, None), (1, 0, 0x1c6, 1, None),
                                              (1, 0x5000, 0x1c6, 1, "may end"), (1, 0x5000, 0x1c6, 0, "goes on"),
                                              (1, 0x5000, 0xc6, 0, "may end"), (1, 0x5000, 0xc4, 1, "goes on")):
        mem.data[base:base + 0x10] = struct.pack("<BBBBIII", begun, 0, 0, can_skip, 0, flags, movie)
        found = read_film(mem, base)
        assert found == wanted, (begun, movie, flags, can_skip, found)
    assert read_film(mem, None) is None
    for kind, length in (("may end", 60.0), ("goes on", 200.0)):
        steps = [{"line": n, "level": False, "press": True, "pad": 0, "button": "a-button", "screen": at, "row": None,
                  "text": "+0 tap a-button"} for n, at in ((1, 0x9), (2, 0x6))]
        clock, lines = ReadyClock(1), []
        clock.begin("x", 0.0)
        driver = StepDriver("x", steps, {1: 0.0, 2: 10.0}, clock, 0, lines.append, 60.0, "any")
        ends = None
        for i in range(1, 30000):
            now = i / 100.0
            begun = driver.made and now >= driver.made[0][1] + 1.0
            if begun and ends is None:
                ends = now + length
            if kind == "may end" and "+0 tap x-button\n" in lines:
                ends = min(ends, now)
            driver.film = kind if begun and now < ends else None
            driver.see(now, 0x6 if ends is not None and now >= ends else 0x9, None, i)
            driver.poll(now, now, None)
        taps = lines.count("+0 tap x-button\n")
        assert len(driver.made) == 2 and not driver.failed, (kind, driver.made, driver.failed)
        played = driver.films.played
        assert taps == (1 if kind == "may end" else 0) and len(played) == 1, (kind, taps, played)
        begin, end = played[0]
        assert abs(end - begin - (length if kind == "goes on" else 0.0)) < 0.1, played
        assert ends < driver.made[1][1] <= ends + 12.0, (kind, ends, driver.made)
        words = ready_words({"made": driver.made, "failed": [], "most": 60.0, "films": played})
        assert "from %.1f s to %.1f s" % (begin, end) in words, words


@check
def a_step_is_given_up_though_films_come_in_between():
    """A step whose screen never comes is made without it after its time, also where the game plays a film whenever
    nobody has pressed for a while."""
    steps = [{"line": 1, "level": False, "press": True, "pad": 0, "button": "a-button", "screen": 0x6, "row": None,
              "text": "+0 tap a-button"}]
    clock, lines = ReadyClock(1), []
    clock.begin("x", 0.0)
    driver = StepDriver("x", steps, {1: 0.0}, clock, 0, lines.append, 90.0, "any")
    for i in range(1, 60000):
        now = i / 100.0
        driver.film = "may end" if now % 30 > 25 else None
        driver.see(now, 0x9, None, i)
        driver.poll(now, now, None)
        if driver.made:
            break
    assert driver.failed == [1] and 104 < now < 107 and len(driver.films.played) == 3, (
            driver.failed, now, driver.films.played)


@check
def a_measurement_asked_for_twice_is_made_twice():
    """Steps that ask for the same measurement get a reading each, made while their own screen is up, and one that never
    ends is given up with its step and holds no later one."""
    page, lines = [1], []
    names = ["page 1", "page 2", "page 1", "page 1"]
    steps = [{"line": n + 1, "level": False, "press": True, "pad": 0, "button": "dpad-right", "screen": 6, "row": None,
              "text": "+0 tap dpad-right", "probe": name} for n, name in enumerate(names)]
    clock = ReadyClock(1)
    clock.begin("x", 0.0)
    driver = StepDriver("x", steps, {n + 1: 0.0 for n in range(len(names))}, clock, 0, lines.append, 60.0, "any")
    driver.prober = Probe(None, None, None, page=lambda: page[0])
    for i in range(1, 4001):
        now = i / 100.0
        page[0] = 2 if len(driver.made) == 1 else 1
        driver.see(now, 6, None, i)
        driver.poll(now, now, None)
        driver.prober.look(None, None, now)
    results = driver.prober.results
    assert len(driver.made) == len(names) and not driver.failed, (driver.made, driver.failed)
    assert [r["name"] for r in results] == names and not measurement_faults(results), results
    prober = Probe(None, None, None, page=lambda: 1)
    prober.done("variant kept 0-0")
    prober.steps = prober.wait = None
    prober.name, prober.steps, prober.wait = "game ends time", iter(()), lambda: False
    prober.look(None, None, 1.0)
    assert prober.active and not prober.done("game ends time"), prober.steps
    prober.leave("game ends time")
    assert not prober.active and not prober.done("page 1") and prober.active, prober.name


@check
def a_menu_on_its_last_choice_is_brought_to_the_scripts_row():
    """The main menu opens on the choice made last, which the game keeps in its preferences: in a run on a kept cache's
    preferences the runner brings the focus to the row the script's first step there names, the shorter way, with moves
    of its own that are no steps of the script's and that the table names. A run on fresh preferences gets none, and
    neither does the menu when it shows again: a wrong row there is the script's to find."""
    text = """\
        1     press start-button 2    # title screen [0x9 1/1]: start
        2     tap dpad-up             # main menu [0x6 1/5]: up
        3     press a-button 2        # main menu [0x6 5/5]: A
        4     tap b-button            # settings [0x13]: B
        5     tap dpad-up             # main menu [0x6 5/5]: up
    """

    def play(first, again, kept, most=20.0):
        """The menu opens on row FIRST, and on AGAIN after the settings."""
        driver, = ready_pair([("one", text)], most)
        driver.kept = kept
        watch, focus, reads, state = [], [], [], {"seen": 0, "row": first, "top": 9}

        def show(name, now, added):
            for at, _, line in added[state["seen"]:]:
                button = line.split()[-1]
                reads.append({"button": button, "gamepad": 0, "second": at + 0.02, "before": at + 0.01, "most": 1,
                              "top": state["top"], "up": at + 0.04})
                if button == "start-button":
                    state["top"] = 6
                elif button == "a-button":
                    state["top"] = 0x13
                elif button == "b-button":
                    state.update(top=6, row=again)
                elif state["top"] == 6:
                    state["row"] = (state["row"] - 1 + (1 if button == "dpad-down" else -1)) % 5 + 1
            state["seen"] = len(added)
            row = [state["row"], 5] if state["top"] == 6 else [1, 1]
            if not focus or focus[-1][2:] != [state["top"]] + row:
                watch.append((round(now + 0.015, 3), {"5.4": state["top"]}, {}))
                focus.append([round(now + 0.015, 3), "5.4", state["top"]] + row)
            return state["top"], row, int(now * 30), None
        added = ready_drive([driver], show, 90)
        gamepad = [{"line": n + 1, "run second": at, "note": "", "what": line.split()[-1] + " tap (down for one read "
                    "of the game)"} for n, (at, _, line) in enumerate(added)]
        with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
            path = written(os.path.join(d, "one.txt"), "# a copy\n# menus: --seconds 60\n" + textwrap.dedent(text))
            steps, _ = read_steps(PLAY, path)
        rows = press_rows({"summary": {"reached": {"seconds": 95.0}, "gamepad": gamepad}}, watch, {}, steps,
                                reads, line_map=driver.lines, known=True, focus=focus)
        words = ready_words({"made": driver.made, "failed": driver.failed, "most": most, "moves": driver.moves})
        return [line.split()[-1] for _, _, line in added], [(r["line"], r["row as expected"]) for r in rows], words

    script = ["start-button", "dpad-up", "a-button", "b-button", "dpad-up"]
    good = [(3, "yes"), (4, "yes"), (5, "yes"), (6, "-"), (7, "yes")]
    for first, moves in ((1, []), (3, ["dpad-up"] * 2), (4, ["dpad-down"] * 2), (5, ["dpad-down"])):
        made, rows, words = play(first, 5, True)
        assert made == script[:1] + moves + script[1:] and rows == good, (first, made, rows)
        said = "opened on row %d of 5" % first in words and "%d move" % len(moves) in words and "for line 4" in words
        assert said if moves else "opened on row" not in words, words
    # fresh preferences: the first step there is made after its longest wait, on the wrong row
    made, rows, words = play(3, 5, False)
    assert made[:2] == script[:2] and rows[1] == (4, "no") and "opened on row" not in words, (made, rows, words)
    # the menu shows again on another row than the script says
    made, rows, words = play(3, 2, True)
    assert made == script[:1] + ["dpad-up"] * 2 + script[1:] and rows[-1] == (7, "no"), (made, rows)


@check
def a_game_that_went_off_the_list_is_found_again():
    """A game that drops off the games list for a moment comes back with the focus on the first entry, a new game: the
    runner moves down again, by a tap of its own that the table names, and joins it. With no such drop it makes no move,
    and while the list has no second entry it makes none either."""
    text = """\
        1     tap dpad-down           # system link games [0xd 1/?]: down to the other copy's game
        2     tap a-button            # system link games [0xd 2/?]: A joins it
    """

    def play(gone, back, most=20.0):
        """The game goes off the list GONE seconds after the first move, and is there again BACK seconds after it."""
        driver, = ready_pair([("one", text)], most)
        state = {"seen": 0, "row": 1, "moved": None, "on": None}

        def show(name, now, added):
            for at, _, line in added[state["seen"]:]:
                button = line.split()[-1]
                off = gone is not None and state["moved"] is not None and gone <= at - state["moved"] < back
                if button == "dpad-down":
                    state["row"] = state["row"] if off else 2
                    state["moved"] = state["moved"] or at
                else:
                    state["on"] = state["row"]
            state["seen"] = len(added)
            off = gone is not None and state["moved"] is not None and gone <= now - state["moved"] < back
            if off:
                state["row"] = 1
            return 0xd, [state["row"], 1 if off else 2], int(now * 30), None
        added = ready_drive([driver], show, 60)
        words = ready_words({"made": driver.made, "failed": driver.failed, "most": most, "moves": [],
                             "finds": driver.finds})
        return [line.split()[-1] for _, _, line in added], state["on"], driver.failed, words
    assert play(None, None)[:3] == (["dpad-down", "a-button"], 2, []) and "lost its focus" not in play(None, None)[3]
    made, on, failed, words = play(0.2, 1.5)
    assert (made, on, failed) == (["dpad-down", "dpad-down", "a-button"], 2, []), (made, on, failed)
    assert "1 move of the runner's own brought it back for line 4" in words, words
    made, on, failed, _ = play(0.2, 999.0)
    assert made == ["dpad-down", "a-button"] and on == 1 and failed, (made, on, failed)


@check
def a_program_that_stops_ends_its_path():
    """The step {program stops} puts no press in the script: the runner ends that copy's program there, its path is good
    wherever it was, and the other copy of the group goes on."""
    steps = [{"line": n, "level": False, "press": True, "pad": 0, "button": "a-button", "screen": 0x9, "row": None,
              "text": "+0 tap a-button", "stops": n == 2} for n in (1, 2)]
    clock, lines = ReadyClock(2), []
    clock.begin("x", 0.0)
    clock.begin("y", 0.0)
    driver = StepDriver("x", steps, {1: 0.0, 2: 10.0}, clock, 0, lines.append, 60.0, 0x9)
    for i in range(1, 6000):
        now = i / 100.0
        driver.see(now, 0x9, None, i)
        driver.poll(now, now, None)
        if driver.over(now):
            break
    assert driver.stopped and "script asks" in driver.over(now) and now < 30, now
    assert len(driver.made) == 2 and lines == ["+0 tap a-button\n"], (driver.made, lines)
    assert clock.done == {"x"} and not clock.failed
    ran = {"presses": [], "screens": [], "settings": {}, "reads known": True,
           "stop": "the run ended by signal 9 (run.log)", "ended": {"stopped": True},
           "measurements": ["the lobby: it ends here {program stops}"]}
    assert not path_faults(ran) and "1 of 1 measurements" in path_faults(
        dict(ran, measurements=ran["measurements"] + ["the results: right {page 3}"]))[0]
    ways = [name for name in os.listdir(os.path.join(MENUS, "scripts")) if name.startswith("end-link-") and any(
        s.get("stops") for s in ready_steps(PLAY, os.path.join(MENUS, "scripts", name))[0])]
    assert len(ways) == 9, ways
