"""The films: the one the game opens with, the one over an idle title, and the runner's way past them."""
import contextlib
import io
import os
import re
import struct
import subprocess
import sys
import tempfile

import opening
from films import AGAIN, FILM, FILM_FLAGS, FILM_PLAYS, pass_films
from measures.idle import IDLE_WAIT, LAST_FILM, LAST_PRESS, MENU_TIME, MUSIC
from measures.probe import Probe
from runner import MENUS, ROOT
from runner.facts import GAME_OPTIONS
from runner.ready import ReadyClock
from runner.screens import MANAGER
from runner.source_numbers import source_in_numbers
from runner.step_driver import StepDriver
from tests.common import check, read_file, written
from tests.made_up import FakeMemory


@check
def another_runner_can_leave_the_films_to_films_py():
    """films.py's pass_films, which any runner of the game may call: it taps a film that may end, again while the game
    has not taken the tap, waits for one that goes on and for the title, and gives up in the end. And films.py takes in
    nothing of this folder but the reader of a game's memory."""
    base = 0x40
    for plan, taps, took in (
            # (seconds from, to when nobody taps, the flags, how many taps the game lets go by)
            ([(1.0, 60.0, 0x1c6, 0)], 1, 2.0), ([(1.0, 60.0, 0x1c6, 1)], 2, 4.0), ([(1.0, 9.0, 0x1c4, 0)], 0, 10.0),
            ([(0.5, 60.0, 0x1c6, 0), (3.0, 60.0, 0x1c6, 0)], 2, 4.0), ([], 0, 0.0),
            ([(1.0, 999.0, 0x1c4, 0)], 0, None)):
        mem, now, made, ended = FakeMemory(0x100), [100.0], [], {}

        def film():
            for n, (start, end, flags, deaf) in enumerate(plan):
                if start <= now[0] - 100.0 < ended.get(n, end):
                    return n, flags, deaf
            return None

        def wait(seconds):
            now[0] += seconds
            playing = film()
            mem.data[base:base + 0x10] = struct.pack("<BBBBIII", 1, 0, 0, 1, 0, playing[1] if playing else 0,
                                                     0x5000 if playing else 0)

        def tap():
            made.append(now[0])
            n, _, deaf = film()
            if len([at for at in made if at - 100.0 >= plan[n][0]]) > deaf:
                ended[n] = now[0] - 100.0 + 0.05

        def there():
            return film() is None and all(now[0] - 100.0 >= start for start, _, _, _ in plan)

        found, films = pass_films(mem, base, tap, there, most=30.0, clock=lambda: now[0], sleep=wait)
        assert len(made) == taps, (plan, made)
        assert (found is None) == (took is None) and (took is None or found <= took), (plan, found, took)
        assert len(films) == len(plan) and all(b is not None for _, b in films) == (took is not None), (plan, films)
        assert all(b - a >= AGAIN - 0.01 or n for n, (a, b) in enumerate(zip(made, made[1:]))), made
    needs = re.findall(r"^(?:import|from) ([\w.]+)", read_file(os.path.join(MENUS, "films.py")), re.M)
    assert needs == ["time", "runner.memory"], needs
    assert not re.search(r"^(?:import|from) ", read_file(os.path.join(MENUS, "runner", "memory.py")), re.M)


def a_start(film, menu, title=None, music=None, end=30.0, black=0.0):
    """opening.py's samples of a made-up start: the film's seconds, and when the menu's map, its title and its music
    began (BLACK is how long the map had run by then)."""
    title, music = menu if title is None else title, menu if music is None else music
    return [(t, {"film": bool(film) and film[0] <= t < film[1], "menu": t >= menu, "title": t >= title,
                 "music": t >= music, "since": int((t - menu + black) * 1000) if t >= menu else 0})
            for t in (n / 10.0 for n in range(int(end * 10)))]


@check
def the_opening_film_has_nothing_under_it():
    """opening.py's judgement: the console's order is good, watched and skipped; a menu, a title or a music under the
    film is named, and so are a menu that is not black after it, one that never comes, a fade cut off and a start with
    no film."""
    for good in (a_start((0.1, 18.6), 18.7), a_start((0.1, 6.0), 6.2)):
        assert opening.judge(good) == [], opening.judge(good)
    later = opening.judge(a_start((0.1, 18.6), 0.0, title=0.1, music=0.1))
    assert (len(later) == 4
            and [w for w in ("map ran", "title's screen", "music", "not black") if w in "; ".join(later)] ==
            ["map ran", "title's screen", "music", "not black"]), later
    for samples, words in (
            (a_start((0.1, 6.0), 6.2, music=3.0), "music had been asked for while the film was shown, from 3.00 s"),
            (a_start((0.1, 6.0), 6.2, title=5.0), "title's screen was open while"),
            (a_start((0.1, 6.0), 6.2, black=3.5), "had begun 3.5 s before"),
            (a_start((0.1, 6.0), 99.0), "the menu did not come after the film"),
            (a_start((0.1, 6.0), 6.2, music=99.0), "the menu's music did not come"),
            (a_start((0.1, 6.0), 6.2, end=8.0), "fade was not over"), (a_start(None, 0.5), "no film was shown")):
        faults = opening.judge(samples)
        assert len(faults) == 1 and words in faults[0], (words, faults)
    assert "film 0.10 to 5.90 s; menu's map runs 6.20 s" in opening.story(a_start((0.1, 6.0), 6.2))


@check
def a_start_that_cannot_be_judged_says_why():
    """opening.py's verdict: a start with no film says that the decoder or the data's films are missing, and is no fault
    of the order; without such a line it is one; a program that was never read is neither; and a program without its map
    file is named before it is started."""
    good, none = a_start((0.1, 6.0), 6.2), a_start(None, 0.5)
    file = "film: d:\\bink\\a.bik: "
    assert opening.verdict(good, []) == (0, "as on the console")
    ended = file + "the game closed it at picture 9 of 90, 0.3 s after it opened it; buttons down: none"
    assert opening.verdict(good, [ended])[0] == 0
    assert opening.verdict(none, ["port online: ready"]) == (1, "no film was shown")
    for line, words in (("film: the game's films are skipped: the two files are not beside the program",
                         "decoder is missing: the two files"),
                        (file + "the file is not there", "the data has no films"),
                        (file + "the file is damaged: its header does not fit it",
                         "cannot be shown: the file is damaged: its header does not fit it")):
        result, said = opening.verdict(none, ["port online: ready", line])
        assert result == 2 and said.startswith("cannot be judged, no film was shown: ") and words in said, said
        assert opening.verdict(a_start((0.1, 6.0), 6.2, title=5.0), [line])[0] == 1, line
    assert opening.verdict([], [])[0] == 2 and "before the game read its gamepads" in opening.verdict([], [])[1]
    for path, words in ((("port", "library", "movie.c"), ("the game's films are skipped", '"film: %s: %s\\n"')),
                        (("port", "library", "film_file.h"), ('"%s"' % opening.NO_FILE,)),
                        (("port", "runtime", "places_windows.c"), (opening.AGAIN,))):
        source = read_file(os.path.join(ROOT, *path))
        assert all(w in source for w in words), (path, words)
    with tempfile.TemporaryDirectory() as folder:
        image = os.path.join(folder, "image-msvcrt.exe")
        for map_file, words in ((None, "map file, image-msvcrt.map, is not beside it"),
                                ("nothing", "is not this program's map file")):
            if map_file:
                written(image[:-4] + ".map", map_file)
            with contextlib.redirect_stderr(io.StringIO()) as said:
                assert opening.main(["--image", image, "--windows", "--root", folder]) == 2
            assert words in said.getvalue(), said.getvalue()


@check
def the_opening_follows_a_program_that_starts_itself_again():
    """opening.py's search: a process whose parent has gone, in a session of its own, as Wine leaves the one that a
    Windows program starts, is found and its memory can be read; and a program that puts another in its own place, as on
    Linux, is opened again."""
    code = """if 1:
        import ctypes, os, subprocess, sys
        sys.path.insert(0, %r)
        import opening
        ctypes.CDLL(None).prctl(opening.PARENT_OF_ORPHANS, 1, 0, 0, 0)
        first = subprocess.Popen(["sh", "-c", "(setsid sleep 60 & echo $! >&3) ; exec sleep 60"], pass_fds=(3,))
        orphan = int(os.read(4, 20))
        found = opening.descendants(os.getpid())
        assert first.pid in found and orphan in found, (first.pid, orphan, found)
        program = "/proc/%%d/exe" %% orphan
        while "sleep" not in os.readlink(program) and "coreutils" not in os.readlink(program):
            pass
        with open("/proc/%%d/maps" %% orphan) as f:
            at = int(f.readline().split("-")[0], 16)
        with open("/proc/%%d/mem" %% orphan, "rb", buffering=0) as mem:
            mem.seek(at)
            assert mem.read(4) == b"\\x7fELF"
        os.kill(orphan, 9), first.kill(), first.wait()
    """ % MENUS
    out, into = os.pipe()
    try:
        done = subprocess.run([sys.executable, "-c",
                               "import os; os.dup2(%d, 3); os.dup2(%d, 4)\n" % (into, out) + code],
                              pass_fds=(out, into), capture_output=True, text=True, timeout=60)
    finally:
        os.close(out), os.close(into)
    assert done.returncode == 0, done.stderr

    class Program:
        """A stand-in for opening.Linux: the first memory it gives stops giving anything, as that of a program that has
        put itself in its own place does; the second shows the console's order."""
        command, opened = ["sleep", "60"], 0

        def settings(self, env, paths, most):
            self.network = [(name, value) for name, value in env.items() if name.startswith("PORT_ONLINE_")]
            return env

        def open(self, process):
            self.opened += 1
            return process.pid, FakeMemory(4), {"gone": self.opened == 1}
    shown = a_start((0.1, 0.6), 0.7, end=6.0)
    program, script, before = Program(), iter(shown), (opening.look, opening.EVERY)
    opening.look, opening.EVERY = lambda mem, at: None if at["gone"] else next(script, shown[-1])[1], 0.001
    try:
        with tempfile.TemporaryDirectory() as folder:
            samples, lines = opening.start(program, folder, os.path.join(folder, "root"), None, None, 30)
    finally:
        opening.look, opening.EVERY = before
    assert program.opened == 2 and lines == [] and opening.judge(samples) == [], (
            program.opened, len(samples), opening.judge(samples))
    assert program.network == [("PORT_ONLINE_ADDRESS", "off")], program.network      # (such a start sends nothing)


@check
def the_opening_is_read_from_the_games_memory():
    """opening.py's reading, out of a stand-in's memory: the film, the menu's map and not a level's, the title, the
    music, and the time since the map was opened, over the clock's end too."""
    mem, at = FakeMemory(0x3000), {FILM: 0x100, MANAGER: 0x200, GAME_OPTIONS: 0x140}

    def put(where, value, size=4):
        mem.data[where:where + size] = value.to_bytes(size, "little")
    assert opening.look(mem, at) == {"film": False, "menu": False, "title": False, "music": False, "since": 0}
    put(0x100, 1, 1), put(0x100 + FILM_PLAYS, 0x5000)
    assert opening.look(mem, at)["film"] is True
    options = 0x1600
    put(0x140, options)
    put(options + opening.STATE, opening.MENU)
    put(options + opening.RUNNING, 1, 1)
    put(0x200 + opening.TITLE, 0x5000), put(0x200 + MUSIC, 1)
    put(0x200 + opening.OPENED, 0xfffffe0c), put(0x200 + opening.TIME, 1500)
    assert opening.look(mem, at) == {"film": True, "menu": True, "title": True, "music": True, "since": 2000}
    put(options + opening.STATE, 1)         # a level
    assert opening.look(mem, at) == {"film": True, "menu": False, "title": False, "music": False, "since": 0}
    source = source_in_numbers("src/window_manager.cpp")
    assert "elapsed <= %d)" % opening.BLACK in source and "elapsed <= %d)" % opening.FADED in source


@check
def a_film_comes_when_nobody_presses():
    """The film over an idle title: {film comes} is good when it opens after the game's own wait with the music over,
    runs to its last picture and gives the screen and the music back; one that is early, plays under the music, is cut
    off or leaves another screen is named, and so is none. {film ends BUTTON} makes one press and wants the screen left
    alone; {film stays away} wants none. And while one is watched the runner's own tap stays away."""
    assert "idle_time >= g_attract_mode_delay && idle_screen" in read_file(os.path.join(
            ROOT, "src", "user_interface_attract_mode.cpp"))
    at = {FILM: 0x100, MANAGER: 0x200, LAST_FILM: 0x140, IDLE_WAIT: 0x144}
    good = {"opens": 75.1, "quiet": 70.0, "length": 40, "pictures": 40, "music": 6.0, "after": (0x9, [1, 1])}

    def watch(name, **other):
        does, mem, lines = dict(good, **other), FakeMemory(0x3000), []

        def put(where, value, size=4):
            mem.data[where:where + size] = value.to_bytes(size, "little")
        front = [(0x9, [1, 1])]
        probe = Probe(lines.append, at.get, None, front=lambda: front[0])
        put(at[IDLE_WAIT], 75000), put(at[LAST_FILM], 20000), put(at[MANAGER] + LAST_PRESS, 12000)
        closed, second = None, 0.0
        while not probe.done(name) and second < 400:
            second += 0.05
            pressed = [line for line in lines if "tap" in line]
            opened = does["opens"] is not None and second >= does["opens"]
            if (opened and closed is None
                    and (second >= does["opens"] + does["length"] or pressed and does.get("ends", True))):
                closed = second
                put(at[LAST_FILM], 20000 + int(second * 1000))
                front[0] = does["after"]
            shown = opened and closed is None
            put(at[MANAGER] + MENU_TIME, 20000 + int(second * 1000))
            put(at[MANAGER] + MUSIC,
                int(second < does["quiet"] or closed is not None and second > closed + does["music"]))
            put(0x100, 1, 1)
            put(0x100 + FILM_PLAYS, 0x2000 if shown else 0)
            put(0x100 + FILM_FLAGS, 0xe)
            put(0x2008, 40)
            put(0x200c, min(int(second - (does["opens"] or 0)) + 1, does["pictures"]) if shown else 0)
            probe.look(mem, None, second)
        assert len([line for line in lines if "tap" in line]) <= 1
        return [v[0] for v in probe.results[-1]["said"] if not v[3]], lines
    assert watch("film comes") == ([], []), watch("film comes")
    for wrong, named in (({"opens": 60.0, "quiet": 50.0}, "the film"), ({"opens": None}, "the film"),
                         ({"quiet": 999.0}, "the music"), ({"pictures": 20}, "the film"),
                         ({"music": 90.0}, "the music"), ({"after": (0xa, [1, 1])}, "the screen")):
        assert named in watch("film comes", **wrong)[0], (wrong, watch("film comes", **wrong))
    assert watch("film ends a-button") == ([], ["+0 tap a-button\n"]), watch("film ends a-button")
    assert watch("film ends a-button", after=(0x13, [1, 2]))[0] == ["the screen"]
    assert "the press" in watch("film ends a-button", ends=False)[0]
    assert watch("film stays away", opens=None, quiet=0.0)[0] == [] and watch("film stays away")[0] == ["the film"]
    lines = []
    driver = StepDriver("x", [], {}, ReadyClock(1), 0, lines.append, 60.0, "any")
    driver.prober = Probe(None, None, None)
    driver.end_film()
    assert len(lines) == 1
    driver.prober.done("film comes")
    driver.end_film()
    assert len(lines) == 1
