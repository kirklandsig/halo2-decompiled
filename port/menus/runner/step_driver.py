"""With --ready, run each script step when its screen and row are ready or its wait expires.
Start with StepDriver.poll. It uses the screen, row and tick recorded by see and the picture
recorded by shown to decide whether to wait or run the next step."""
from films import BUTTON, Films
from measures.layout import WALK_MOST
from runner.ready import READY_END, READY_END_MOST
from runner.screens import GAMES_LIST, MAIN_MENU, POSTGAME_RESULTS, SESSION_LOBBY, SIGN_IN, TITLE_SCREEN

# A press waits until its screen is on top for READY_SCREEN seconds and its row in focus for READY_ROW seconds.
# The runner must also see the tick count change READY_OPEN times since that screen came and READY_TURNS times since the
# last step: a dialog takes no press while it opens. Until the first tick reading, skip the tick checks.
# After that, READY_BLIND seconds suffice even if too few tick changes have come.
# On the campaign's pause screen (its id is CAMPAIGN_PAUSE), which stops the ticks, READY_PAUSED seconds do.
READY_SCREEN, READY_ROW = 0.7, 0.15
READY_END_SCREEN = READY_END / 4    # minimum seconds on the expected final screen
READY_OPEN, READY_TURNS = 20, 10
READY_BLIND, READY_PAUSED, CAMPAIGN_PAUSE = 30.0, 3.0, 0x12
# The first step in a level waits for so many of its frames, since its first pictures are black, and for so many seconds
# after them, or after the newest picture stopped being black (a player who changed teams comes back over a black one):
# the harness keeps a picture every 3 s by default, and the path is judged by those.
READY_FRAMES, READY_SHOWN = 60, 5.0
READY_LEVEL = 300.0                 # the longest wait for a level mark, in seconds
# A start in the game names no screen to wait for. The level mark holds a first game's; in a second one the game's own
# countdown and the load come before it, so it waits until a level has begun since one of these screens was on top: the
# main menu, the title, the games list, a lobby, the statistics and the sign-in. The last of them may still be there for
# READY_GOES changes of the new level's tick count seen by the runner. And it waits until no screen is left:
# a system link game opens behind the joining
# screen (0xe7: 1 to 23 s of it), and a pause screen or a dialog that the step before closed takes the press for itself
# for a moment.
READY_MENUS = (MAIN_MENU, TITLE_SCREEN, GAMES_LIST, SESSION_LOBBY, POSTGAME_RESULTS, SIGN_IN)
READY_GOES = 30
# With --pictures a press also waits for a picture that starts at least READY_STILL seconds after both the screen
# appears and the previous step runs. Screens and lists slide and fade in. Several pictures can be on their way to
# the file at once, so use the frame number. With N frames presented when the wait ends, N + 1 is already being
# drawn. The first frame that starts after the wait is N + 2.
READY_STILL = 1.2
# The games list puts its focus back on its first entry, a new game, when a game goes off it, as one does whose answers
# come two seconds apart (port/online/docs/system_link_game.md). The runner moves it down again, as a person
# would, so many times at the most.
FINDS_MOST = 20


class StepDriver:
    """Run one copy's steps from ready_steps at their TIMES on the group's shared CLOCK.
    Each call to poll checks the game once and runs at most one script step. ADD appends a line to the script
    the game follows. That script starts with LINES lines. The driver maps each new line to its original script
    line, or to None for a tap the driver adds on its own or a command a measurement adds.

    MOST is how long a press waits for its screen and row before the driver sends it without them.
    A step that names a probe gets WALK_MOST extra seconds unless it is a level mark.
    ENDS is the final screen that path_faults checks. With KEPT, the run uses an earlier run's preferences.
    The main menu may then open on a different row from the one the script expects."""

    def __init__(self, who, steps, times, clock, lines, add, most, ends=None, pictures=False, kept=False):
        self.who, self.steps, self.times, self.clock = who, steps, times, clock
        self.count, self.add, self.most, self.ends = lines, add, most, ends
        self.next, self.lines, self.made, self.failed = 0, {}, [], []
        # the newest top screen, row in focus and tick count, and when the first two last changed
        self.top = self.row = self.tick = None
        self.top_at = self.row_at = 0.0
        # the levels begun and the tick changes seen: until now, until the last step (_then), until the top screen
        # came (_top)
        self.levels = self.levels_then = 0
        self.turns = self.turns_top = self.turns_then = 0
        # when the last step or tap of the driver's was made, and since when the next step waits
        self.made_at = self.hold_from = None
        # the level whose first frames are counted, the frame to count from, when READY_FRAMES of them had come, and
        # when a black picture was last seen
        self.levels_shown, self.frame_from, self.frames_at, self.dark_at = 0, 0, None, None
        # whether the script has its level mark's line, and whether the campaign's pause screen stops the ticks
        self.marked = self.stands = False
        # the tick changes seen when the newest level began, and when a menu was last on top
        self.turns_level = self.turns_menus = None
        # (the newest picture's frame, and the first one whose picture may be kept for the next press)
        self.pictures, self.number, self.kept_from = pictures, None, None
        self.kept, self.moves, self.finds = kept, [], []
        self.prober = None      # a measures.probe.Probe: measures before a step that names a measurement
        # (what films.read_film gave last; how long a step had waited as a film began)
        self.film = self.stood = None
        self.films = Films(self.end_film)
        self.stopped = False    # (the step {program stops} was made)

    def see(self, now, top, row, tick):
        """Record when the top screen and focused row change and count observed tick changes.
        The first tick and each drop in the tick count start a level. Remember the last menu observation
        and whether the campaign pause screen stops the ticks. Resume normal waits when the ticks advance."""
        if top != self.top:
            self.top, self.top_at, self.turns_top = top, now, self.turns
        if row != self.row:
            self.row, self.row_at = row, now
        if tick is not None:
            if self.tick is None or tick < self.tick:
                self.levels += 1        # the tick count gone back: a level began
                self.turns_level = self.turns
            self.turns += tick != self.tick
            self.stands = top == CAMPAIGN_PAUSE or self.stands and tick == self.tick
            self.tick = tick
        if top in READY_MENUS:
            self.turns_menus = self.turns

    def playing(self):
        """Return True if the runner can treat the current level as a game for an in-game Start press.
        Assume it can until the runner sees both a tick and a menu. Allow the last menu up to READY_GOES
        observed tick changes after the level begins. A copy that returns from a game runs the menus' own level."""
        return self.tick is None or self.turns_menus is None or \
            self.turns_menus - self.turns_level <= READY_GOES

    def ran(self, now, since, turns, most):
        """Return True after MOST observed tick changes beyond TURNS or when the wait since SINCE expires.
        The wait lasts READY_BLIND seconds. A campaign pause stops the ticks, so the shorter READY_PAUSED
        wait applies until they resume. Return True immediately if the runner has no tick count."""
        return self.tick is None or self.turns - turns >= most or now - since >= (
            READY_PAUSED if self.stands else READY_BLIND)

    def ready(self, step, now):
        """Return True when the game is ready for STEP, before poll applies the wait limit."""
        if step["level"]:
            return self.levels != self.levels_then
        if self.made_at is not None and not self.ran(now, self.made_at, self.turns_then, READY_TURNS):
            return False
        if step["button"] == "start-button" and step["screen"] is None and (
                self.top is not None or now - self.top_at < READY_SCREEN or not self.playing()):
            return False
        if self.pictures and step["press"] and (self.kept_from is None or (self.number or 0) < self.kept_from):
            return False
        if step["screen"] is not None:
            if self.top != step["screen"] or now - self.top_at < READY_SCREEN or \
                    not self.ran(now, self.top_at, self.turns_top, READY_OPEN):
                return False
            if step["row"] is not None and (self.row is None or now - self.row_at < READY_ROW or any(
                    w is not None and w != g for w, g in zip(step["row"], self.row))):
                return False
        frames_ready = self.frames_at is not None and now - self.frames_at >= READY_SHOWN
        past_black = self.dark_at is None or now - self.dark_at >= READY_SHOWN
        if not frames_ready or not past_black:
            return False
        return not step.get("probe") or step.get("stops") or self.prober is None or \
            self.prober.done(step["probe"], step["pad"])

    def tap_for_focus(self, button, now):
        """Send a tap with no script line and restart the wait for the game to read it."""
        self.put({"text": "+0 tap " + button, "line": None})
        self.made_at, self.turns_then = now, self.turns

    def move(self, step, now, second):
        """Return True if the runner tapped the first pad to move towards STEP's main menu row.
        Scripts assume a first start, but kept preferences can reopen the menu on the last choice.
        The tap belongs to the runner, so its script line is None."""
        want = step["row"] or (None, None)
        if not self.kept or step["screen"] != MAIN_MENU or None in want or not self.row or None in self.row:
            return False
        row, rows = self.row
        if rows != want[1] or row == want[0] or len(self.moves) >= rows or now - self.row_at < READY_ROW or \
                not self.ready(dict(step, row=None), now):
            return False
        button = "dpad-up" if (row - want[0]) % rows <= (want[0] - row) % rows else "dpad-down"
        self.moves.append([round(second, 2), button, row, want[0], rows, step["line"]])
        self.tap_for_focus(button, now)
        return True

    def find_again(self, step, now, second):
        """Return True if the runner tapped down once to bring the focus of the games list back to STEP's row.
        It does so when the focus is on a row above that one. The tap is no step of the script's, so its line is
        None."""
        want = (step["row"] or (None,))[0]
        if step["screen"] != GAMES_LIST or want is None or not self.row or None in self.row:
            return False
        row, rows = self.row
        if row >= want or rows < want or len(self.finds) >= FINDS_MOST or now - self.row_at < READY_ROW or \
                not self.ready(dict(step, row=None, probe=None), now):
            return False
        self.finds.append([round(second, 2), step["line"]])
        self.tap_for_focus("dpad-down", now)
        return True

    def pass_film(self, now, second):
        """Return True while a film plays so poll leaves the current step pending.
        Pause the script clock and skip the film when allowed unless a measurement watches it.
        Resume the step's wait where it left off. The game plays a film after a spell without a press.
        Restarting the wait each time could keep a step waiting forever for a screen that never appears."""
        played = self.films.plays()
        if not self.films.look(self.film, second):
            if played:
                self.hold_from = None if self.stood is None else now - self.stood
                if self.hold_from is None:
                    self.clock.let_go(self.who, now)
            return False
        if not played:
            self.stood = None if self.hold_from is None else now - self.hold_from
        if self.hold_from is None:
            self.clock.hold(self.who, now)
        self.hold_from = now
        return True

    def end_film(self):
        """The tap that ends a film, but for one that a measurement watches."""
        if self.prober is None or not (self.prober.active and self.prober.name.startswith("film ")):
            self.put({"text": "+0 tap " + BUTTON, "line": None})

    def put(self, step):
        self.add(step["text"] + "\n")
        self.count += 1
        self.lines[self.count] = step["line"]

    def shown(self, now, picture, presented=None):
        """Update the waits for the level's first pictures and for a picture of the settled screen.
        PICTURE is (frame number, whether the picture is black), or None for a run without one.
        Without a picture, skip the initial frame wait. A black picture restarts the wait for a clear picture.
        When pictures are kept, PRESENTED counts the frames the program has presented. Use it to set
        the first frame the runner may keep for the next press."""
        number, black = picture or (None, False)
        if self.levels != self.levels_shown:
            self.levels_shown, self.frame_from, self.frames_at = self.levels, number or 0, None
        if self.frames_at is None and (number is None or number - self.frame_from >= READY_FRAMES):
            self.frames_at = now if number is not None else now - READY_SHOWN
        if black:
            self.dark_at = now
        self.number = number
        if now - max(self.top_at, self.made_at or 0.0) < READY_STILL:
            self.kept_from = None
        elif self.kept_from is None and presented is not None:
            self.kept_from = presented + 2

    def poll(self, now, second, picture=None, presented=None):
        """Make the next step if its time has come and it is ready or its wait has run out. Return the step, or None.
        NOW is the time on the clock that the copies share their looks by, SECOND the same moment in seconds of the run.
        PICTURE and PRESENTED are as for shown."""
        self.shown(now, picture, presented)
        if self.pass_film(now, second):
            return None
        at = self.clock.time(now)
        if self.next >= len(self.steps) or at is None or at < self.times[self.steps[self.next]["line"]]:
            return None
        step = self.steps[self.next]
        if not self.ready(step, now):
            if self.hold_from is None:
                self.hold_from = now
                self.clock.hold(self.who, now)
            if self.move(step, now, second) or self.find_again(step, now, second) or now - self.hold_from < (
                    READY_LEVEL if step["level"] else self.most + (WALK_MOST if step.get("probe") else 0)):
                return None
            self.failed.append(step["line"])
            if step["level"]:
                self.clock.fail("no level began within %g s of the step before the level mark" % READY_LEVEL)
                return None
            self.clock.gave_up()
        waited = 0.0
        if self.hold_from is not None:
            waited, self.hold_from = now - self.hold_from, None
            self.clock.let_go(self.who, now)
        self.made.append([step["line"], round(second, 2), round(waited, 2)])
        if step.get("probe") and self.prober is not None:
            self.prober.leave(step["probe"])
        if step.get("stops"):
            self.stopped = True         # (the runner ends the program in the middle of what it does)
        elif not step["level"]:
            self.put(step)
        if step["screen"] == MAIN_MENU:
            self.kept = False       # from here on the menu's rows are the script's own
        self.next += 1
        self.made_at, self.turns_then, self.levels_then = now, self.turns, self.levels
        if self.next == len(self.steps):
            self.clock.finish(self.who, now)
        elif self.steps[self.next]["level"] and not self.marked:
            # the runtime counts the levels that begin after the line before its mark, so it gets the mark with that
            # line
            self.marked = True
            self.put(self.steps[self.next])
        return step

    def over(self, now):
        """Why the run may end now, or None: its script stopped it, its group failed, or every copy has made its last
        step and this one reached its end or waited long enough."""
        if self.stopped:
            return "the program was stopped, as its script asks"
        if self.clock.failed:
            return self.clock.failed
        if len(self.clock.done) < self.clock.copies:
            return None
        since = now - self.clock.last
        there = self.ends == "any" or (self.top == self.ends and now - self.top_at >= READY_END_SCREEN)
        if since >= READY_END_MOST or since >= READY_END and there:
            return "%.0f s after the last step" % since
        return None
