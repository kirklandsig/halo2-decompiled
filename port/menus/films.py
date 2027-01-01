"""Detect films, skip them when allowed and record how long they play.

A film can cover the title screen or play while a level loads. A runner
that reads the game's memory can check for a film before each step and
wait to send menu presses until playback ends.

    films = Films(tap)              # tap(): one short press of BUTTON on the first gamepad
    ...
    if films.look(read_film(mem, address), now):
        continue                    # Pause menu input and exclude this time from the step's timeout.

For startup alone, pass_films waits for the title and handles any films on the way.
MEM is the process memory file (runner/memory.py). ADDRESS is the address of
the FILM symbol in that process.
"""

import time

from runner.memory import read_word

FILM = "g_movie_player_state"                   # the film's record (s_bink_globals)
# Byte offsets in that record: the loader's permission to skip, the flags, and the open movie (0 when there is none).
# The line after them has two bits of the flags (include/rendering/movie_player.h).
FILM_CAN_SKIP, FILM_FLAGS, FILM_PLAYS = 0x3, 0x8, 0xc
SKIPPABLE, ALLOW_DURING_MAP_COPY = 0x2, 0x100
BUTTON = "x-button"                 # one of the buttons checked by bink_skip_button_is_down
# how the program's line begins when it can show none of the films; the reason follows (port/library/movie.c)
NO_FILMS = "film: the game's films are skipped: "
AGAIN = 2.0                         # seconds until a film that still plays is tapped once more


def read_film(mem, address):
    """Return None if no playing film is detected, "may end" if a button can skip it, or "goes on".
    For a film allowed during a map copy, the loader can enable skipping while the film plays
    by setting loader_allows_skip (src/maps/loading.cpp)."""
    if address is None or not read_word(mem, address, 1) or not read_word(mem, address + FILM_PLAYS, 4):
        return None
    flags = read_word(mem, address + FILM_FLAGS, 4) or 0
    if flags & SKIPPABLE and (not flags & ALLOW_DURING_MAP_COPY or read_word(mem, address + FILM_CAN_SKIP, 1)):
        return "may end"
    return "goes on"


class Films:
    """The films of one run. TAP requests one short press of BUTTON.
    The menu runner skips the press while a measurement watches the film."""

    def __init__(self, tap):
        self.tap = tap
        self.played = []            # [from, to] of each film, in its caller's seconds; to is None while it plays
        self.tapped = None

    def plays(self):
        return bool(self.played) and self.played[-1][1] is None

    def look(self, film, now):
        """Records playback at time NOW, taps to skip the film when allowed and returns whether a film is playing.
        Waits at least AGAIN seconds between taps during the same film."""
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
    """Tries to skip films when allowed until no film plays and THERE() reports the title, or MOST seconds pass.
    Polls every EVERY seconds and returns elapsed seconds and the list of [start, end] intervals.
    On timeout the elapsed time is None, and a film still playing has no end time."""
    films, began = Films(tap), clock()
    while True:
        now = clock() - began
        if not films.look(read_film(mem, address), now) and there():
            return now, films.played
        if now >= most:
            return None, films.played
        sleep(every)
