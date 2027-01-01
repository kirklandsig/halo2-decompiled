"""The clock of the stand-in games: the runner's watch moves it on, and nothing else does.

The first look is at zero. Each later look advances the clock by LOOK_EVERY seconds (runner/watch.py),
however long the PC takes. The watch waits for
the game to finish the work due by then, up to CATCH_UP_LIMIT_SECONDS in real time. This keeps checks that measure
seconds independent of the PC's speed while the game keeps up. In stand_ins.py, CLOCK_C defines
g_watch_clock. It holds the current time and the time the game waits for, both in milliseconds.

    python3 port/menus/tests/watch_clock.py PATH ...    # run.py with these words, on this clock (common.run_on_watch_clock)
"""
import os
import struct
import sys
import threading
# Use aliases so common.replaced leaves these names alone when this module is imported as tests.watch_clock.
import time as pc_time

if __name__ == "__main__":
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from runner.linux_program import symbol_address  # noqa: E402
from runner.processes import end_run as pc_end_run  # noqa: E402

CLOCK = "g_watch_clock"
# The watch waits at most this many real seconds for the game to catch up each time it advances the clock.
CATCH_UP_LIMIT_SECONDS = 120.0
NEVER = 1 << 30


class GameClock:
    """The clock in the memory of the game PID, whose variable is at address AT. It begins now, at 0."""

    def __init__(self, pid, at):
        self.memory = open("/proc/%d/mem" % pid, "r+b", buffering=0)
        self.at, self.began, self.now = at, pc_time.time(), 0
        self.go_on(0.0)

    def waits_for(self):
        """Return the millisecond the game waits for, or NEVER if the four bytes cannot be read.
        This happens when the game ends."""
        try:
            self.memory.seek(self.at + 4)
            got = self.memory.read(4)
        except OSError:
            got = b""
        return struct.unpack("<i", got)[0] if len(got) == 4 else NEVER

    def go_on(self, seconds):
        """Advance the clock by SECONDS and wait for the game to request a later time.
        Fail after CATCH_UP_LIMIT_SECONDS on the PC clock. If the game's clock can no longer
        be read, sleep for SECONDS in real time so its harness has time to finish."""
        self.now += round(seconds * 1000)
        try:
            self.memory.seek(self.at)
            self.memory.write(struct.pack("<i", self.now))
        except OSError:
            pass
        until = pc_time.monotonic() + CATCH_UP_LIMIT_SECONDS
        while (requested := self.waits_for()) <= self.now:
            if pc_time.monotonic() >= until:
                raise TimeoutError("game still waiting for %d ms at %d ms" % (requested, self.now))
            pc_time.sleep(0.0003)
        if requested == NEVER:
            pc_time.sleep(seconds)


class WatchTime:
    """In the place of the module `time` in the runner's parts. Each thread that watches a game has that game's clock; every
    other thread, and one whose game has no such clock, has the PC's."""

    def __init__(self):
        self.watched = threading.local()

    def begins(self, pid):
        """Give this thread the clock of the game PID, or the PC's clock if the game has none of its own.
        Return the time on that clock now, which the watch takes for the start of the run.
        Stands in for runner.processes.process_start."""
        at = symbol_address("/proc/%d/exe" % pid, CLOCK)
        self.watched.game = GameClock(pid, at) if at is not None else None
        return self.time()

    def ends(self, process, *patience):
        """Give this thread the PC's clock again and end the run as runner.processes.end_run does.
        PATIENCE is end_run's WAIT in seconds, if the caller gives one."""
        self.watched.game = None
        return pc_end_run(process, *patience)

    def time(self):
        game = getattr(self.watched, "game", None)
        return pc_time.time() if game is None else game.began + game.now / 1000.0

    def sleep(self, seconds):
        game = getattr(self.watched, "game", None)
        pc_time.sleep(seconds) if game is None else game.go_on(seconds)

    def __getattr__(self, name):
        return getattr(pc_time, name)


def replacements(clock):
    """What common.replaced puts into the runner for a watch on CLOCK, a WatchTime."""
    return {"time": clock, "process_start": clock.begins, "end_run": clock.ends}


if __name__ == "__main__":
    import run
    from runner.windows_program import WindowsProgram
    from tests.common import replaced
    watch_time = WatchTime()
    # WindowsProgram.started does not call process_start, so replacements() alone does not reach it.
    WindowsProgram.started = lambda program, game: watch_time.begins(game)
    with replaced(**replacements(watch_time)):
        status = run.main()
    sys.exit(status)
