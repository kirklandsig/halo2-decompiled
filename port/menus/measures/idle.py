"""Check session membership and host selection with wait_for_session.
Test when a film plays over an idle menu, how it ends and what returns afterward with watch_idle_film."""
import math

from films import FILM, FILM_PLAYS, read_film
from runner.memory import read_word
from runner.screens import MANAGER

# in the window manager: the menus' own time, the time of the last press, the last music request applied
MENU_TIME, LAST_PRESS, MUSIC = 0x20, 0x24, 0x1248
# Last reset of the idle timer and delay before the title or main menu opens a film, both in milliseconds.
LAST_FILM, IDLE_WAIT = "g_attract_mode_idle_start_time", "g_attract_mode_delay"
PICTURE_COUNT, CURRENT_PICTURE = 0x8, 0xc  # offsets in the movie record pointed to by FILM_PLAYS
SILENCE_ESTIMATE_MS = 100  # from the last music request seen to the estimated start of silence
PICTURE_SLACK = 5          # Pictures the runner may miss between the last reading and the film closing.
FILM_SLACK, FILM_LONGEST = 500, 900.0                    # milliseconds off its time at most, seconds of play at most


def wait_for_session(probe, asked):
    """Wait up to 120 seconds for N machines in the session and, if specified, this copy's host or guest role.
    Allow time for the game to drop a silent machine after about 22 seconds and settle who hosts."""
    count, _, part = asked.partition(" ")
    began = probe.now

    def right():
        got = probe.members()
        return got is not None and got["members"] == int(count) and (not part or got["hosts"] == (part == "host"))
    yield probe.until_seconds(right, 120)
    got = probe.members() or {"members": 0, "players": 0, "hosts": False, "leads": False}
    probe.said([("the session",
                 "%s machine%s%s" % (count, "" if count == "1" else "s", ", this copy a %s" % part if part else ""),
                 "%d machine%s with %d player%s, this copy %s and %s, after %.1f s" %
                 (got["members"], "" if got["members"] == 1 else "s", got["players"],
                  "" if got["players"] == 1 else "s", "hosts" if got["hosts"] else "is a guest",
                  "leads" if got["leads"] else "does not lead", probe.now - began),
                 right())])


class IdleFilm:
    """The film that the game opens over its title and its main menu once nobody has pressed for a while
    (attract_movie_due), and what was there before it."""

    def __init__(self, probe):
        self.probe = probe
        self.wait = self.read_global(IDLE_WAIT) or 0             # how long the game waits for it, in milliseconds
        # Idle time at the last check and estimated start of silence, both in idle milliseconds.
        self.idle_before, self.quiet_from = 0, 0
        # whether the last music request applied was on, and the screen in front with its row
        self.music_before = self.front_before = None

    def read_global(self, name, offset=0):
        """Read the word at OFFSET bytes from the global NAME, or return None if unavailable."""
        base = self.probe.at(name)
        return read_word(self.probe.mem, base + offset) if base else None

    def shown(self):
        return read_film(self.probe.mem, self.probe.at(FILM)) is not None

    def idle(self):
        """Menu milliseconds since the later of the last press and the last idle timer reset."""
        now = self.read_global(MANAGER, MENU_TIME)
        return now - max(self.read_global(MANAGER, LAST_PRESS), self.read_global(LAST_FILM))

    def music(self):
        return self.read_global(MANAGER, MUSIC) == 1

    def picture(self):
        """(the picture the film is at, how many it has)."""
        movie = self.read_global(FILM, FILM_PLAYS)
        if not movie:
            return 0, 0
        return read_word(self.probe.mem, movie + CURRENT_PICTURE), read_word(self.probe.mem, movie + PICTURE_COUNT)

    def look_before(self):
        """Record the idle time, last applied music request, screen and selected row before the film starts.
        While the request is for music, update the estimate of when silence begins."""
        self.idle_before, self.music_before = self.idle(), self.music()
        self.front_before = self.probe.front and self.probe.front()
        if self.music_before:
            self.quiet_from = self.idle_before + SILENCE_ESTIMATE_MS

    def await_opening(self, longest=math.inf):
        """Wait for a film or LONGEST idle milliseconds. Map copying can delay the film.
        Stop after 2.5 times the game's delay in real time, even if the menu clock runs slowly."""
        late = self.probe.now + self.wait / 1000.0 * 2.5

        def over():
            if self.shown():
                return True
            self.look_before()
            return self.probe.now > late or self.idle_before >= longest
        yield over

    def end_by(self, button):
        """One press of BUTTON, some seconds into the film, ends it: the verdicts."""
        probe, began = self.probe, self.probe.now
        yield lambda: probe.now > began + 5 or not self.shown()
        out = [("the film", "goes on until a press",
                "at picture %d of %d" % self.picture() if self.shown() else "it was over by itself", self.shown())]
        probe.pad_line("tap " + button)
        pressed = probe.now
        yield probe.until_seconds(lambda: not self.shown(), 10)
        return (out +
                [("the press", "ends the film",
                  "after %.1f s" % (probe.now - pressed) if not self.shown() else "it goes on", not self.shown())])

    def run_out(self):
        """Leave the film to its end and return the verdict.
        The last picture seen may be up to five before the film's last one."""
        probe, began, last = self.probe, self.probe.now, (0, 0)

        def over():
            nonlocal last
            if self.shown():
                last = self.picture()
            return not self.shown()
        yield probe.until_seconds(over, FILM_LONGEST)
        at, count = last
        return [("the film", "to its last picture, and over by itself", "%d of %d pictures in %.1f s%s" % (
            at, count, probe.now - began, ", and it still plays" if self.shown() else ""),
                 bool(not self.shown() and count and at >= count - PICTURE_SLACK))]

    def look_after(self):
        """Check that the game applies a request for music again and the same screen and row regain focus."""
        probe, closed = self.probe, self.probe.now
        yield probe.until_seconds(self.music, 20)
        out = [("the music", "again after the film",
                "%.1f s after it" % (probe.now - closed) if self.music() else "silent", self.music())]
        yield lambda: probe.now > closed + 5
        now, before = probe.front and probe.front(), self.front_before
        return (out + [("the screen", "the one the film came over, with the same row", "%s, and %s before" % tuple(
            "none" if x is None else "screen 0x%x, row %s" % (x[0], x[1]) for x in (now, before)),
                        before is not None and now == before)])


def watch_idle_film(probe, asked):
    """{film comes}, {film ends BUTTON}, {film stays away}: the film over an idle title or main menu, left to its end or
    ended by one press of the step's gamepad; and another screen of the menus, over which none comes."""
    film, away = IdleFilm(probe), asked.startswith("stays")
    yield from film.await_opening(film.wait + 10000 if away else math.inf)
    idle, wait = film.idle_before / 1000.0, film.wait / 1000.0
    if away:
        probe.said([("the film", "none over this screen",
                     "one came" if film.shown() else "none, %.1f s after the last press" % idle,
                     not film.shown() and film.idle_before >= film.wait)])
        return
    if not film.shown():
        probe.said([("the film", "after %.1f s with no press" % wait, "none in %.1f s" % idle, False)])
        return
    out = [("the film", "after %.1f s with no press" % wait, "after %.1f s" % idle,
            abs(film.idle_before - film.wait) <= FILM_SLACK),
           ("the music", "over before the film", "it plays" if film.music_before else "silent for the last %.1f s" % (
               (film.idle_before - film.quiet_from) / 1000.0),
            not film.music_before and film.quiet_from > 0)]
    out += yield from (film.run_out() if asked == "comes" else film.end_by(asked.split()[1]))
    out += yield from film.look_after()
    probe.said(out)
