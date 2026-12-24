"""The films that play in front of the game's screens, for any runner of the
game: whether one plays, whether a button ends it, and the one tap that does.

The game opens a film as it starts, before its title screen, and may open one
while a level is copied. While a film plays the game's screens take no press,
so a runner that presses by the clock loses its first ones. A runner that
reads the game's memory from outside calls

    films = Films(tap)              # tap(): one short press of BUTTON on the first gamepad
    ...
    if films.look(read_film(mem, address), now):
        continue                    # a film plays: make no press, and count this time for no wait

as often as it looks at the game, or leaves the films in front of the title to
pass_films, which comes back once its caller's own reading says that the title
is there. MEM is the running program's memory (/proc/PID/mem, opened without a
buffer) and ADDRESS the place of FILM in it, by the program's own symbols.
"""

import struct
import time

FILM = "g_movie_player_state"                   # the film's record (s_bink_globals)
FILM_READY, FILM_FLAGS, FILM_PLAYS = 0x3, 0x8, 0xc
TAKES_A_BUTTON, HIDES_A_LOADING = 0x2, 0x100
BUTTON = "x-button"                 # one that no screen behind a film has a use for
AGAIN = 2.0                         # seconds until a film that still plays is tapped once more


def read(mem, at, size):
    """SIZE bytes of MEM at AT as a number, or None where there is nothing to read."""
    try:
        mem.seek(at)
        data = mem.read(size)
    except (OSError, ValueError, OverflowError):
        return None
    return struct.unpack({1: "<B", 4: "<I"}[size], data)[0] if data is not None and len(data) == size else None


def read_film(mem, address):
    """None, or whether a film that plays in front of the screens "may end" by
    a button or "goes on": bink_playback_poll_frame_and_skip takes one only when the film was
    opened for it (TAKES_A_BUTTON), and for one that hides a loading only
    when that was over as the film began (FILM_READY)."""
    if address is None or not read(mem, address, 1) or not read(mem, address + FILM_PLAYS, 4):
        return None
    flags = read(mem, address + FILM_FLAGS, 4) or 0
    if flags & TAKES_A_BUTTON and (not flags & HIDES_A_LOADING or read(mem, address + FILM_READY, 1)):
        return "may end"
    return "goes on"


class Films:
    """The films of one run. TAP makes one short press of BUTTON."""

    def __init__(self, tap):
        self.tap = tap
        self.played = []            # [from, to] of each film, in its caller's seconds; to is None while it plays
        self.tapped = None

    def plays(self):
        return bool(self.played) and self.played[-1][1] is None

    def look(self, film, now):
        """Take what read_film gave at second NOW, tap when the film may end
        (again every AGAIN seconds), and say whether one plays."""
        if not film:
            if self.plays():
                self.played[-1][1], self.tapped = now, None
            return False
        if not self.plays():
            self.played.append([now, None])
        if film == "may end" and (self.tapped is None or now - self.tapped >= AGAIN):
            self.tap()
            self.tapped = now
        return True


def pass_films(mem, address, tap, there, most=300.0, every=0.1, clock=time.monotonic, sleep=time.sleep):
    """End the films in front of the title: look until THERE() says that the
    title is up and no film plays, or for MOST seconds. Gives (the seconds it
    took, or None when the title did not come; [from, to] of each film)."""
    films, began = Films(tap), clock()
    while True:
        now = clock() - began
        if not films.look(read_film(mem, address), now) and there():
            return now, films.played
        if now >= most:
            return None, films.played
        sleep(every)
