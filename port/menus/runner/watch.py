"""Start one run, read the game's memory from outside and stop the run when the guard requires it.

Start with Watch.run. Once it finds the game, it calls look repeatedly. With --ready, the watch also
gives the script driver the latest readings so it can send the next step and decide when to end the run.

Read screens and focus regularly, on button downs and briefly at every look after a d-pad press.
Check button counts at each look unless the guard stops the run. The guard can stop a run when a
campaign screen opens or a game starts unasked. The harness is port/play or port/winplay."""
import os
import struct
import subprocess
import sys
import time

from films import FILM, read_film
from measures.probe import Probe
from runner import ROOT
from runner.facts import (
    FONT_TABLE, GAME_OPTIONS, SAVED_CACHE, TAGS, TIME_GLOBALS, facts_key, read_builtins, read_facts, read_fonts, read_level)
from runner.gamepads import DPAD, INPUT, read_counts
from runner.memory import read_block, read_word, write_memory
from runner.pictures_drawn import BLACK_PART, NO_SCREEN, FrameReader
from runner.press_times import JOBS, FrameWatcher
from runner.processes import STOPPING, TAKES_INTERRUPT, alive, end_run
from runner.saves_folders import count_saves
from runner.screens import (
    GUARD_SCREENS, NO_SCREEN_IN_FRONT, MANAGER, WINDOWS, focus_on_screen, read_focus, read_page, read_screens, top_screen)
from runner.session import (
    MANAGER_SESSION, PLAYER_SLOTS, SESSION_MANAGER, read_members, read_session, read_slots, session_start)

GLOBALS = (MANAGER, INPUT, SESSION_MANAGER, PLAYER_SLOTS, TIME_GLOBALS, GAME_OPTIONS, TAGS, SAVED_CACHE, FILM,
           FONT_TABLE)
# what the guard ends a run for: nothing, a screen of the campaign's, or that and any game's start
GUARD_NOTHING, GUARD_CAMPAIGN, GUARD_STARTS = range(3)
# seconds between two looks, and between two readings of the screens, the saves and the built-in variants
LOOK_EVERY, SCREENS_EVERY, SAVES_EVERY, BUILTINS_EVERY = 0.01, 0.1, 1.0, 5.0
# a list that is being built again cannot be read for a moment, which leaves the last reading standing; one that cannot
# be read for so many seconds has no row
ROW_LOST_AFTER = 1.0
# for so many seconds after a d-pad press the row is read at every look: a press can come a frame or two after the move,
# and would else be held to the row from before it
CLOSER_LOOKS = 1.0
# With the guard on, stop a live game after more than this many seconds without readable screens.
BLIND_AFTER = 20.0


class Changes:
    """Readings [second, ...] kept on the first look and key changes."""

    def __init__(self):
        self.rows, self.last = [], None

    def see(self, second, values, key=None):
        """VALUES were read at SECOND; KEY is what they are compared by, where that is not all of them."""
        key = values if key is None else key
        if not self.rows or key != self.last:
            self.rows.append([second] + list(values))
            self.last = key


class Watch:
    """The watch over the game of one run. PROGRAM finds it: a LinuxProgram or a WindowsProgram.

    GUARD: what the run is stopped for. SAVES_ROOT: the folder whose saves are counted. DRIVER: the StepDriver that
    makes the steps (--ready), which goes by the newest picture in the file PICTURE. KEPT: the beginning of the names
    of the files into which each press's screen goes (--pictures). TIMES: the game is sampled for frame timings
    (--times). OFFSETS: a folder for the small build files by which the device's count of frames is found, which both
    need."""

    def __init__(self, program, guard=GUARD_STARTS, saves_root=None, driver=None, picture=None, kept=None, times=False,
                 offsets=None):
        self.program, self.guard, self.saves_root, self.driver, self.times = program, guard, saves_root, driver, times
        self.offsets, self.count_at = offsets, None         # (the count's address and its struct format)
        self.pictures = FrameReader(picture, time.time()) if driver is not None and picture else None
        self.kept, self.kept_count = kept, 0
        self.game = self.mem = self.watcher = self.start = None
        self.at = {}                        # the game's variables' addresses, by name
        self.stop = self.ended = None       # the guard's stop; the driver's end
        self.lines_from = None              # when the watch first attaches with a driver
        self.seen, self.focus, self.sessions, self.slots, self.saves, self.facts, self.builtins, self.fonts = (
            Changes() for _ in range(8))
        self.reads, self.down = [], {}      # presses the watch sees and those still down, by gamepad and button
        self.counts_known, self.counts_at = False, 0.0
        self.screens, self.last_screens_at, self.row_at = None, 0.0, 0.0
        self.closer_until = self.screens_read = self.saves_read = self.builtins_read = 0.0

    def run(self, command):
        """Runs COMMAND until it ends or the watch ends it, and returns what was read (see readings)."""
        process = subprocess.Popen(command if self.driver is None
                                   else [sys.executable, "-c", TAKES_INTERRUPT] + command,
                                   cwd=ROOT, stdout=subprocess.DEVNULL)
        try:
            while process.poll() is None and not self.stop and not STOPPING.is_set():
                time.sleep(LOOK_EVERY)
                if self.attached(process.pid):
                    self.look()
        finally:
            # (every way out, an error of the runner's own too: no game may go on with nothing to guard it)
            if self.mem is not None:
                self.mem.close()
            if self.watcher is not None:
                self.watcher.stop()
            if self.driver is not None:
                self.driver.clock.leave(self.driver.who, time.time())
            end_run(process)
            self.program.close()
        return self.readings(process.returncode)

    def second(self):
        """The seconds since process start on Linux or the first sight of the call to main on Windows."""
        return round(time.time() - self.start, 2)

    # finding the game

    def attached(self, pid):
        """Whether the watch has memory open and a PID still in /proc."""
        if self.game is not None and os.path.exists("/proc/%d" % self.game):
            return True
        self.game = self.program.find(pid)
        if self.game is None:
            return False
        if self.mem is not None:
            self.mem.close()
            self.mem = None
        try:
            self.mem = open("/proc/%d/mem" % self.game, "rb", buffering=0)
        except OSError:
            self.game = None
            return False
        self.at = {name: self.program.address(name) for name in GLOBALS}
        self.start = self.program.started(self.game) or time.time()
        if self.kept and self.count_at is None:
            self.count_at = self.program.counter(self.offsets)
        if self.times and self.watcher is None:
            self.watcher = FrameWatcher(self.game, self.counters, WINDOWS, self.start)
            self.watcher.start()
        if self.driver is not None and self.lines_from is None:
            self.driver.prober = self.probe()
            self.lines_from = self.second()
            self.driver.clock.begin(self.driver.who, self.start)
        return True

    def counters(self):
        """What the FrameWatcher reads, by address."""
        jobs = self.program.address("async_globals")
        return {"manager": self.at[MANAGER], "frames": self.program.counter(self.offsets), "jobs": jobs and jobs + JOBS}

    def probe(self):
        """Creates the probe that measures the script's steps on this game.
        The steps {variant puts ...} and {campaign opens N} write to the game's memory."""
        driver, at = self.driver, self.at
        return Probe(
            lambda text: driver.put({"text": text.rstrip("\n"), "line": None}), self.program.address,
            lambda mem: at[SESSION_MANAGER] and read_word(mem, at[SESSION_MANAGER] + MANAGER_SESSION),
            put=lambda place, data: write_memory(self.game, place, data),
            page=lambda: read_page(self.mem, at[MANAGER]), members=lambda: read_members(self.mem, at[SESSION_MANAGER]),
            shared=driver.clock.shared, front=lambda: (driver.top, driver.row) if driver.top is not None else None,
            clock=(lambda: (self.level() or (None, None))[1]) if at[TIME_GLOBALS] is not None else None)

    # reading it

    def refresh_screens(self):
        """Read the screens again between two regular checks. If that fails the last reading stays: only a regular check
        shows the guard that the screens cannot be read."""
        self.screens = self.look_at_screens() or self.screens

    def look(self):
        """Read saves and game state when each is due and check whether the guard must stop the run.
        Read screens more often after a d-pad press. If the run can continue, give the driver a chance
        to send a step, then check which buttons the game reads."""
        now, menus = time.time(), self.at[MANAGER] is not None
        if self.saves_root and now - self.saves_read >= SAVES_EVERY:
            self.saves_read = now
            count = count_saves(self.saves_root)
            if count is not None:
                self.saves.see(self.second(), [count])
        if menus and now - self.screens_read >= SCREENS_EVERY:
            self.screens_read = now
            self.look_at_state(now)
        elif menus and now < self.closer_until:
            self.refresh_screens()
        if self.screens is not None:
            self.last_screens_at = now
        elif self.guard and now - max(self.last_screens_at, self.start) > BLIND_AFTER and alive(self.game):
            self.stop = {"second": self.second(), "screen": None, "what": "blind",
                         "text": "it could not read the game's screens for %g s" % BLIND_AFTER}
        if not self.stop:
            self.make_steps()
            self.look_at_buttons()

    def look_at_screens(self):
        """The windows' screens and the row in focus now, each kept when it changed; the screens, or None."""
        got = read_screens(self.mem, self.at[MANAGER]) if self.at[MANAGER] is not None else None
        if got is not None:
            self.seen.see(self.second(), got)
        row = read_focus(self.mem, self.at[MANAGER]) if got is not None else None
        if row is not None:
            self.row_at = self.second()
        elif self.second() - self.row_at > ROW_LOST_AFTER:
            row = NO_SCREEN_IN_FRONT
        if row is not None:
            self.focus.see(self.second(), row)
        return got

    def look_at_state(self, now):
        """Read the screens, the session, the player slots and what the game holds about its teams, and keep each reading
        whose comparison key changed. Read the built-in variants too when they are due. If the screens can be
        read and the guard is on, let it judge the screens and session."""
        self.screens = self.look_at_screens()
        session = read_session(self.mem, self.at[SESSION_MANAGER]) if self.at[SESSION_MANAGER] is not None else None
        if session is not None:
            self.sessions.see(self.second(), session)
        slots = read_slots(self.mem, self.at[PLAYER_SLOTS]) if self.at[PLAYER_SLOTS] is not None else None
        if slots is not None:
            self.slots.see(self.second(), slots)
        if self.driver is not None and self.driver.prober is not None:
            self.driver.prober.seen.look(self.mem, self.running_tick())
        facts = read_facts(self.mem, self.at)
        self.facts.see(self.second(), [facts], facts_key(facts))
        if now - self.builtins_read >= BUILTINS_EVERY:      # (at each regular state reading until there are some)
            builtins = read_builtins(self.mem, self.at)
            if builtins:
                self.builtins_read = now
                self.builtins.see(self.second(), [builtins])
        fonts = read_fonts(self.mem, self.at) if self.screens is not None else None
        if fonts is not None:
            self.fonts.see(self.second(), [fonts])
        if self.screens is not None and self.guard:
            self.look_for_a_stop(session)

    def look_for_a_stop(self, session):
        """The guard: a screen of the campaign's, or a game's start that the script did not ask for."""
        campaign = sorted(s for s in self.screens[0].values() if s in GUARD_SCREENS)
        start = session_start(session) if self.guard == GUARD_STARTS else None
        if campaign:
            self.stop = {"second": self.second(), "screen": campaign[0], "what": GUARD_SCREENS[campaign[0]]}
        elif start:
            self.stop = {"second": self.second(), "screen": top_screen(self.screens[0]), "what": "a game start",
                         "text": start}

    def level(self):
        """(whether a level runs, its tick), or None."""
        return read_level(self.mem, self.at[TIME_GLOBALS]) if self.at[TIME_GLOBALS] is not None else None

    def running_tick(self):
        """The tick of the level that runs, or None."""
        level = self.level()
        return level[1] if level and level[0] else None

    def make_steps(self):
        """Hands the driver what the game shows, and ends the run when the driver is through."""
        driver = self.driver
        if driver is None:
            return
        if driver.prober is not None and driver.prober.active:
            driver.prober.look(self.mem, self.running_tick(), time.time() - self.start)
        if self.screens is None or self.ended is not None:
            return
        now, top = time.time(), top_screen(self.screens[0])
        row = self.focus.rows[-1] if self.focus.rows else None
        driver.see(now, top, focus_on_screen(row, top), self.running_tick())
        if self.pictures is not None:
            self.pictures.poll(self.second())
        newest = self.pictures.frames[-1] if self.pictures is not None and self.pictures.frames else None
        driver.film = read_film(self.mem, self.at[FILM])
        step = driver.poll(now, now - self.start, newest and (newest[1], newest[2] * BLACK_PART < newest[3]),
                           self.frames_presented())
        if self.kept and step is not None and step["press"] and newest:
            self.keep_picture(step["line"], NO_SCREEN if top is None else top)
        why = driver.over(now)
        if why:
            self.ended = {"second": self.second(), "why": why, "whole": driver.stopped or not driver.clock.failed,
                          "stopped": driver.stopped}
            (self.program.stop if driver.stopped else self.program.end)(self.game)

    def frames_presented(self):
        """The device's own count of the frames, where pictures are kept, or None."""
        address, kind = self.count_at or (0, "<I")
        raw = read_block(self.mem, address, struct.calcsize(kind)) if address else None
        return struct.unpack(kind, raw)[0] if raw else None

    def keep_picture(self, line, screen):
        """Save the newest available picture when the driver sends the press on LINE.
        SCREEN is the screen on top at that time, or NO_SCREEN if the watch finds none.
        The driver may have timed out waiting for the expected screen."""
        os.makedirs(os.path.dirname(self.kept), exist_ok=True)
        with open("%s-%03d-0x%x.bmp" % (self.kept, line, screen), "wb") as f:
            f.write(self.pictures.newest)
        self.kept_count += 1

    def look_at_buttons(self):
        """Record button presses the watch sees in self.reads, from the game's counts of the reads each button is down.
        A press begins at the first nonzero count and ends at the first zero count. Its "most" is the highest
        count seen. Its "before" is the second of the previous successful count reading, or 0 if there is none."""
        counts = read_counts(self.mem, self.at[INPUT]) if self.at[INPUT] is not None else None
        if counts is None:
            return
        self.counts_known = True
        before, self.counts_at = self.counts_at, self.second()
        for key, count in sorted(counts.items()):
            read = self.down.get(key)
            if count and read is None:
                self.refresh_screens()
                gamepad, button = key
                self.down[key] = {"button": button, "gamepad": gamepad, "second": self.second(), "most": count,
                                  "top": top_screen(self.screens[0]) if self.screens else None, "before": before}
                self.reads.append(self.down[key])
                if button in DPAD:
                    self.closer_until = time.time() + CLOSER_LOOKS
            elif count:
                read["most"] = max(read["most"], count)
            elif read is not None:
                read["up"] = self.second()
                del self.down[key]

    def readings(self, status):
        """Return the watch's readings and the run's exit status, STATUS.
        The "settings" entry holds the probe results. The table stores them under "settings in the level"
        and uses "settings" for the run options."""
        driver = self.driver
        return {"status": status, "guard": self.stop, "seen": self.seen.rows, "focus": self.focus.rows,
                "reads": self.reads, "reads known": self.counts_known, "saves": self.saves.rows,
                "sessions": self.sessions.rows, "slots": self.slots.rows, "facts": self.facts.rows,
                "builtins": self.builtins.rows, "fonts": self.fonts.rows, "ended": self.ended,
                "pictures": [f[:2] for f in self.pictures.frames] if self.pictures is not None else None,
                "pictures kept": self.kept_count,
                "samples": self.watcher.samples if self.watcher is not None else None,
                "taps": None if self.lines_from is None else {"second": self.lines_from, "lines": driver.lines},
                "settings": None if driver is None or driver.prober is None else driver.prober.results,
                "ready": None if driver is None
                         else {"made": driver.made, "failed": driver.failed, "most": driver.most, "moves": driver.moves,
                               "finds": driver.finds, "films": driver.films.played}}
