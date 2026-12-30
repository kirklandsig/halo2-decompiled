"""These checks cover the opening film, the film at an idle title, how the runner skips films and where it puts the
Windows program's film decoder.
Start at another_runner_can_leave_the_films_to_films_py for skipping and the_opening_film_has_nothing_under_it
for startup timing. The restart checks begin at the_opening_follows_a_program_that_starts_itself_again.
See a_film_comes_when_nobody_presses for idle playback, and the_films_decoder_is_laid_beside_the_windows_program for
the decoder's files and the option that names their folder."""
import contextlib
import io
import os
import re
import subprocess
import sys
import tempfile

import opening
import suite
from films import AGAIN, ALLOW_DURING_MAP_COPY, FILM, SKIPPABLE, pass_films
from measures.idle import CURRENT_PICTURE, IDLE_WAIT, LAST_FILM, LAST_PRESS, MENU_TIME, MUSIC, PICTURE_COUNT
from measures.probe import Probe
from runner import MENUS, ROOT
from runner.arguments import parse, problem
from runner.facts import GAME_OPTIONS
from runner.ready import ReadyClock
from runner.screens import MANAGER, TITLE_SCREEN
from runner.source_numbers import source_in_numbers
from runner.step_driver import StepDriver
from runner.windows_program import WINDOWS_TAG, lay_film_decoder
from tests.common import check, read_file, read_source, scratch_root, written
from tests.made_up import BASE_FILM_FLAGS, FakeMemory

ATTRACT_FILM_FLAGS = 0x0e  # k_attract_movie_flags in movie_player.h, for the film after an idle menu.
MENU_START_MS = 20000


@check
def another_runner_can_leave_the_films_to_films_py():
    """Check that pass_films retries ignored taps, waits through unskippable films and times out if the title
    never appears. Other runners can use films.py with just the memory reader from this folder."""
    began = 100.0  # The clock starts here, and the film schedule counts seconds from here.
    base = 0x40
    unskippable = BASE_FILM_FLAGS | ALLOW_DURING_MAP_COPY
    skippable = unskippable | SKIPPABLE
    for plan, taps, took in (
            # Each film gives (start second, end second without a tap, flags, taps ignored).
            # Each case gives the film list, expected tap count and time limit in seconds (None for a timeout).
            ([(1.0, 60.0, skippable, 0)], 1, 2.0), ([(1.0, 60.0, skippable, 1)], 2, 4.0),
            ([(1.0, 9.0, unskippable, 0)], 0, 10.0),
            ([(0.5, 60.0, skippable, 0), (3.0, 60.0, skippable, 0)], 2, 4.0), ([], 0, 0.0),
            ([(1.0, 999.0, unskippable, 0)], 0, None)):
        mem, now, made, ended = FakeMemory(0x100), [began], [], {}

        def film():
            for n, (start, end, flags, deaf) in enumerate(plan):
                if start <= now[0] - began < ended.get(n, end):
                    return n, flags, deaf
            return None

        def wait(seconds):
            now[0] += seconds
            playing = film()
            mem.put_film(base, started=True, loader_allows_skip=True, flags=playing[1] if playing else 0,
                         movie=0x5000 if playing else 0)

        def tap():
            made.append(now[0])
            n, _, deaf = film()
            if sum(at - began >= plan[n][0] for at in made) > deaf:
                ended[n] = now[0] - began + 0.05

        def there():
            return film() is None and all(now[0] - began >= start for start, _, _, _ in plan)

        found, films = pass_films(mem, base, tap, there, most=30.0, clock=lambda: now[0], sleep=wait)
        assert len(made) == taps, (plan, made)
        assert (found is None) == (took is None) and (took is None or found <= took), (plan, found, took)
        assert len(films) == len(plan) and all(b is not None for _, b in films) == (took is not None), (plan, films)
        assert len(made) < 2 or made[1] - made[0] >= AGAIN - 0.01, made
    needs = re.findall(r"^(?:import|from) ([\w.]+)", read_file(os.path.join(MENUS, "films.py")), re.M)
    assert needs == ["time", "runner.memory"], needs
    assert not re.search(r"^(?:import|from) ", read_file(os.path.join(MENUS, "runner", "memory.py")), re.M)


def a_start(film, menu, title=None, music=None, end=30.0, black=0.0):
    """Sample a simulated startup every tenth of a second until END.
    FILM is (start, end) or None. MENU, TITLE and MUSIC give their start times in seconds.
    BLACK is the time already on the map's clock at MENU, in seconds."""
    title, music = menu if title is None else title, menu if music is None else music
    return [(t, {"film": bool(film) and film[0] <= t < film[1], "menu": t >= menu, "title": t >= title,
                 "music": t >= music, "since": int((t - menu + black) * 1000) if t >= menu else 0})
            for t in (n / 10.0 for n in range(int(end * 10)))]


@check
def the_opening_film_has_nothing_under_it():
    """Checks that opening.judge accepts the opening sequence whether the film plays through or is skipped.
    When the menu map needs copying, the map, title and music must wait for the film. The check also covers
    a missing film, menu or music, an early start to the black screen and an incomplete fade."""
    for good in (a_start((0.1, 18.6), 18.7), a_start((0.1, 6.0), 6.2)):
        faults = opening.judge(good)
        assert faults == [], faults
    later = opening.judge(a_start((0.1, 18.6), 0.0, title=0.1, music=0.1))
    report = "; ".join(later)
    assert len(later) == 4 and all(w in report for w in ("map ran", "title's screen", "music", "not black")), later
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
    """Checks that opening.verdict distinguishes a correct opening from a faulty one and explains when it cannot judge.
    An unexplained missing film is a fault. Missing samples, a missing decoder or an unavailable film can prevent judgment.
    A missing or mismatched Windows map file also prevents judgment before launch."""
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
    for path, words in ((("port", "library", "movie.c"), ("the game's films are skipped",)),
                        (("port", "library", "film_report.h"), ('"film: %s: %s\\n"',)),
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
    """Check both ways the game restarts. Under Wine the runner must find and read an orphan in a new session.
    On Linux it must reopen the process's memory when the game replaces its own executable."""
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
    # The program above has the pipe's writing end as file 3, where the shell writes the orphan's number, and its reading
    # end as file 4.
    out, into = os.pipe()
    try:
        done = subprocess.run([sys.executable, "-c",
                               "import os; os.dup2(%d, 3); os.dup2(%d, 4)\n" % (into, out) + code],
                              pass_fds=(out, into), capture_output=True, text=True, timeout=60)
    finally:
        os.close(out), os.close(into)
    assert done.returncode == 0, done.stderr

    class Program:
        """Simulate a Linux restart. The first memory read fails. Reopening gives a normal startup."""
        command, opened = ["sleep", "60"], 0

        def settings(self, env, paths, most):
            self.network = [(name, value) for name, value in env.items() if name.startswith("PORT_ONLINE_")]
            return env

        def open(self, process):
            self.opened += 1
            return opening.Opened(process.pid, FakeMemory(4), {"gone": self.opened == 1})
    shown = a_start((0.1, 0.6), 0.7, end=6.0)
    program, script, before = Program(), iter(shown), (opening.look, opening.EVERY)
    opening.look, opening.EVERY = lambda mem, at: None if at["gone"] else next(script, shown[-1])[1], 0.001
    try:
        with tempfile.TemporaryDirectory() as folder:
            samples, lines = opening.start(program, folder, os.path.join(folder, "root"), None, None, 30)
    finally:
        opening.look, opening.EVERY = before
    faults = opening.judge(samples)
    assert program.opened == 2 and lines == [] and faults == [], (program.opened, len(samples), faults)
    assert program.network == [("PORT_ONLINE_ADDRESS", "off")], program.network      # (such a start sends nothing)


@check
def the_opening_is_read_from_the_games_memory():
    """The opening read out of a stand-in's memory: the film, the menu's map and not a level's, the title, the
    music, and the time since the map was opened, over the clock's end too."""
    mem, at = FakeMemory(0x3000), {FILM: 0x100, MANAGER: 0x200, GAME_OPTIONS: 0x140}
    assert opening.look(mem, at) == {"film": False, "menu": False, "title": False, "music": False, "since": 0}
    mem.put_film(at[FILM], started=True, loader_allows_skip=False, flags=0, movie=0x5000)
    assert opening.look(mem, at)["film"] is True
    options = 0x1600
    mem.put(at[GAME_OPTIONS], options)
    mem.put(options + opening.STATE, opening.MENU)
    mem.put(options + opening.RUNNING, 1, 1)
    mem.put(at[MANAGER] + opening.TITLE, 0x5000)
    mem.put(at[MANAGER] + MUSIC, 1)
    mem.put(at[MANAGER] + opening.OPENED, 0xfffffe0c)
    mem.put(at[MANAGER] + opening.TIME, 1500)
    assert opening.look(mem, at) == {"film": True, "menu": True, "title": True, "music": True, "since": 2000}
    mem.put(options + opening.STATE, 1)         # a level
    assert opening.look(mem, at) == {"film": True, "menu": False, "title": False, "music": False, "since": 0}
    source = source_in_numbers("window_manager.cpp")
    assert "elapsed <= %d)" % opening.BLACK in source and "elapsed <= %d)" % opening.FADED in source


@check
def a_film_comes_when_nobody_presses():
    """Check the three idle-film steps. {film comes} expects the idle delay, silence before playback,
    a film that ends on its own and a return to the same screen with music. The last reading can fall
    up to five pictures short of the end. {film ends BUTTON} sends one press and checks that the screen
    stays put. {film stays away} expects no film.
    The runner suppresses its usual skip tap during these measurements."""
    assert "idle_time >= g_attract_mode_delay && idle_screen" in read_source("user_interface_attract_mode.cpp")
    at = {FILM: 0x100, MANAGER: 0x200, LAST_FILM: 0x140, IDLE_WAIT: 0x144}
    movie = 0x2000
    # What the simulated game does: "opens" is the second the film opens, "quiet" the second the music stops, "length" the
    # film's seconds, "pictures" the last of its 40 pictures that it comes to, "music" the seconds after the film until
    # the music is back, "after" the screen in front then and its row. "ends", true unless given: a tap ends the film.
    good = {"opens": 75.1, "quiet": 70.0, "length": 40, "pictures": 40, "music": 6.0, "after": (TITLE_SCREEN, [1, 1])}

    def watch(name, **other):
        """Play the step NAME in a game that does what GOOD says, but for OTHER.
        Return (the names of what the step finds wrong, the lines it added to the gamepad's script)."""
        does, mem, lines = dict(good, **other), FakeMemory(0x3000), []
        front = [(TITLE_SCREEN, [1, 1])]
        probe = Probe(lines.append, at.get, None, front=lambda: front[0])
        # (milliseconds: the menus' clock shows 20000 at second 0, and the idle time counts from there)
        mem.put(at[IDLE_WAIT], 75000)
        mem.put(at[LAST_FILM], MENU_START_MS)
        mem.put(at[MANAGER] + LAST_PRESS, 12000)
        closed, second = None, 0.0
        while not probe.done(name) and second < 400:
            second += 0.05
            menu_time = MENU_START_MS + int(second * 1000)
            pressed = any("tap" in line for line in lines)
            opened = does["opens"] is not None and second >= does["opens"]
            if (opened and closed is None
                    and (second >= does["opens"] + does["length"] or pressed and does.get("ends", True))):
                closed = second
                mem.put(at[LAST_FILM], menu_time)
                front[0] = does["after"]
            shown = opened and closed is None
            mem.put(at[MANAGER] + MENU_TIME, menu_time)
            mem.put(at[MANAGER] + MUSIC,
                    int(second < does["quiet"] or closed is not None and second > closed + does["music"]))
            mem.put_film(at[FILM], started=True, loader_allows_skip=False, flags=ATTRACT_FILM_FLAGS,
                         movie=movie if shown else 0)
            mem.put(movie + PICTURE_COUNT, 40)
            picture = min(int(second - does["opens"]) + 1, does["pictures"]) if shown else 0
            mem.put(movie + CURRENT_PICTURE, picture)
            probe.look(mem, None, second)
        assert sum("tap" in line for line in lines) <= 1
        # Require a final verdict even when no fault is expected. An unfinished step has no "said" entry.
        return [v[0] for v in probe.results[-1]["said"] if not v[3]], lines
    result = watch("film comes")
    assert result == ([], []), result
    assert watch("film comes", pictures=35) == ([], [])
    assert watch("film comes", pictures=34) == (["the film"], [])
    for wrong, named in (({"opens": 60.0, "quiet": 50.0}, "the film"), ({"opens": None}, "the film"),
                         ({"quiet": 999.0}, "the music"), ({"pictures": 20}, "the film"),
                         ({"music": 90.0}, "the music"), ({"after": (0xa, [1, 1])}, "the screen")):
        result = watch("film comes", **wrong)
        assert named in result[0], (wrong, result)
    result = watch("film ends a-button")
    assert result == ([], ["+0 tap a-button\n"]), result
    assert watch("film ends a-button", after=(0x13, [1, 2]))[0] == ["the screen"]
    assert "the press" in watch("film ends a-button", ends=False)[0]
    assert watch("film stays away", opens=None, quiet=0.0)[0] == [] and watch("film stays away")[0] == ["the film"]
    lines = []
    driver = StepDriver("x", [], {}, ReadyClock(1), 0, lines.append, 60.0, "any")
    driver.prober = Probe(None, None, None)
    driver.end_film()
    assert len(lines) == 1
    # The first call to done() starts the measurement, so the next end_film() must send no tap.
    driver.prober.done("film comes")
    driver.end_film()
    assert len(lines) == 1


@check
def the_films_decoder_is_laid_beside_the_windows_program():
    """--film-decoder puts the two libraries where the program looks for them, again after a link has emptied that
    place, and leaves those that are there; a folder without them, or with two of one, is refused in words. The set
    hands the option on to its Windows runs, and neither command takes it for the Linux program."""
    libraries = ("avcodec-62.dll", "avutil-60.dll")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        decoder, beside = os.path.join(d, "decoder"), os.path.join(d, WINDOWS_TAG, "windows")
        os.makedirs(decoder), os.makedirs(beside)
        assert lay_film_decoder(decoder, d) == "--film-decoder: no file named avcodec-*.dll in " + decoder
        for name in libraries + ("film-decoder.txt",):
            written(os.path.join(decoder, name), name)
        for _ in range(2):
            assert lay_film_decoder(decoder, d) is None and sorted(os.listdir(beside)) == sorted(libraries)
            assert [read_file(os.path.join(beside, name)) for name in libraries] == list(libraries)
            os.remove(os.path.join(beside, libraries[0]))
        written(os.path.join(beside, libraries[0]), "there already")
        assert lay_film_decoder(decoder, d) is None
        assert read_file(os.path.join(beside, libraries[0])) == "there already"
        written(os.path.join(decoder, "avutil-61.dll"), "")
        assert "more than one file named avutil-*.dll" in lay_film_decoder(decoder, d)
    asked = ["settings", "--ready", "90", "--film-decoder", "F"]
    assert problem(parse("", asked + ["--windows"])) is None and "--windows" in problem(parse("", asked))
    group = {"names": ["settings"], "game": False}
    args = suite.arguments(["--film-decoder", "F", "--windows"])
    assert "--windows --film-decoder F" in " ".join(suite.run_command(group, [0], args))
    try:
        suite.check_playable(suite.arguments(["--film-decoder", "F"]), [group])
    except suite.Refused as why:
        assert "--windows" in str(why), why
    else:
        raise AssertionError("the Linux set took a decoder")
