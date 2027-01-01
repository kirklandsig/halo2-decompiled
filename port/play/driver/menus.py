"""Press the buttons that take the players through the menus into a campaign level.
Start with press_menus. It chooses press_alone for one player or press_shared for split-screen play.
Each press waits for its screen. The caller checks pass_film first to skip films when the game allows it."""
import collections
import struct

from driver import levels, watches
from driver.levels import later

MENU_DIFFICULTIES = ("easy", "normal", "heroic", "legendary")
# What the menus option asks for: a new profile's first level; the saved game of a kept profile; the level its level
# list opens on; the campaign for new players on one copy, as many as the players option says; and the same for kept
# profiles
MENU_WAYS = ("new", "saved", "levels", "shared", "shared-kept")
TITLE, PROFILES, KEYBOARD, MAIN_MENU, SIGN_IN, NEW_PROFILE, LOBBY, SETTINGS, LEVEL_LIST, DIFFICULTIES, WAIT = \
    0x9, 0xa, 0xa7, 0x6, 0x1e, 0x26, 0xe, 0x17, 0xb, 0xc, 0xd1
# Single-player screens by number. Each entry gives the screen name, button and target rows.
# A tuple gives the rows for "new", "saved" and "levels", in that order. "difficulty" selects the requested
# difficulty. None leaves the focus where the screen opens.
MENUS = {TITLE: ("title screen", "start-button", None), PROFILES: ("choose profile", "a-button", (0, 1, 1)),
         KEYBOARD: ("profile name keyboard", "start-button", None), MAIN_MENU: ("main menu", "a-button", (0, 0, 0)),
         0xda: ("campaign options", "a-button", (0, 0, 1)), LEVEL_LIST: ("select level", "a-button", None),
         DIFFICULTIES: ("choose difficulty", "a-button", "difficulty"),
         WAIT: ("the campaign's wait", "a-button", None),
         0x7: ("a dialog", "a-button", None), 0x8: ("a dialog", "a-button", None), 0xf0: ("a dialog", "a-button", None),
         # (where the program has its network ports: the first row offers offline play if nobody is online)
         0x14: ("the question whether to sign in", "a-button", None)}
SHARED_NAMES = {SIGN_IN: "sign-in", NEW_PROFILE: "the new profile", LOBBY: "lobby", SETTINGS: "lobby's settings"}
# Split-screen campaign steps in order, each (screen, gamepad, button, target row).
# Skip the "difficulty" steps unless a difficulty is requested. Skip the "level" steps unless resume names a goal.
# As a target row, "difficulty" and "level" mean the requested entry on the screen that lists them, and no row in the
# lobby. "difficulty 1" and "level 0" mean rows 1 and 0 of the lobby's settings.
# In the lobby the two entries sit side by side. A d-pad press moves focus to another widget.
SharedStep = collections.namedtuple("SharedStep", "screen pad button row")
SHARED_TITLE = tuple(SharedStep(*step) for step in (
    (TITLE, 1, "start-button", None), (PROFILES, 1, "a-button", 0), (KEYBOARD, 1, "start-button", None),
    (MAIN_MENU, 1, "a-button", 2)))
SHARED_LOBBY = tuple(SharedStep(*step) for step in (
    (SIGN_IN, 1, "a-button", None), (LOBBY, 1, "dpad-right", None), (LOBBY, 1, "a-button", None),
    (SETTINGS, 1, "a-button", 3), (LOBBY, 1, "a-button", "level"), (SETTINGS, 1, "a-button", "level 0"),
    (LEVEL_LIST, 1, "a-button", "level"), (LOBBY, 1, "a-button", "difficulty"),
    (SETTINGS, 1, "a-button", "difficulty 1"), (DIFFICULTIES, 1, "a-button", "difficulty"),
    (LOBBY, 1, "dpad-left", None), (LOBBY, 1, "a-button", None)))
# seconds a screen is up before its press, and to the same press again when it changed nothing
MENU_SHOWN, MENU_AGAIN = 1.5, 15.0
MENU_TITLE = 215                            # first tick the driver may try Start at the title
# seconds for the lobby's countdown and the level's loading before its start is pressed again
MENU_COUNT = 45.0
# The profile list can refresh between reading the focus and pressing A, opening the new-profile keyboard.
# In solo play with a kept profile, press B to return to the title and wait this long on later profile lists.
MENU_LATE = 8.0
MENU_WAIT = 20.0                            # seconds before pressing A on the campaign wait screen
MENU_PASS = 25                              # tick limit on waiting for two tick changes after a press is reported
MENU_LOST = 60.0                            # seconds after which one that the runtime never reports is given up
ROW_WAIT = 8.0             # seconds from the screen's appearance to give up on an unreadable row
MOVES_MOST = 12                             # presses of the direction pad to bring a list's focus to its row
FILM_AGAIN = 2.0                            # seconds from one press that is to end a film to the next


def shared_steps(players):
    """Return the shared menu steps, inserting sign-ins for pads 2 through players before the lobby."""
    sign_in = tuple(SharedStep(screen, pad, button, row) for pad in range(2, players + 1) for screen, button, row in (
        (SIGN_IN, "a-button", None), (PROFILES, "a-button", 0), (KEYBOARD, "start-button", None),
        (NEW_PROFILE, "b-button", None)))
    return SHARED_TITLE + sign_in + SHARED_LOBBY


def difficulty_row(difficulty):
    """Return the row to select, or None to leave the difficulty unchanged."""
    return MENU_DIFFICULTIES.index(difficulty) if difficulty else None


def shared_row(goal):
    """The row of the level a goal belongs to in the list that the lobby of a shared campaign offers (its first is the
    third level), or None for no goal."""
    lists = [level.GOALS for level in levels.WITH_WAYS] + [level["goals"] for level in later.LEVELS.values()]
    return next((i for i, goals in enumerate(lists) if goal in goals), None)


def in_front(reads):
    """(the number of the screen in front, the widget that has its focus), None for what is not there."""
    for window in range(len(watches.MENU_WINDOWS)):
        number, focus = watches.MENU_READS[2 * window:2 * window + 2]
        if isinstance(reads.get(number), int):
            return reads[number] & 0xffffffff, reads.get(focus)
    return None, None


class Menus:
    """The way from the title to the play. What it keeps is in s["menu"], times in seconds of the run.

    "screen" is the number of the screen in front and "since" when its time began to count. "at" starts the wait
    before another menu step. A report restarts an active wait. "row_at" starts the wait
    after a row adjustment, a shared dialog answer or a solo row timeout. "presses" counts menu step presses,
    including retries but excluding row adjustments and shared dialog answers. "tries" counts solo step presses
    on this screen. "moves" counts row adjustments on this screen. Solo play sets it to MOVES_MOST when the row
    stays unreadable past the wait. "late" is
    True once the keyboard for a new profile came up where a kept one was to be chosen.
    For shared play "step" is the index of the present step, and "made_on" the (screen, focus) at its press, None
    before it.
    "line" is the script line being checked. "waits" is since when its report is awaited, "made" the ticks of
    the first and the last look after the report, and "seen" how many of those looks showed a new tick."""

    def press_menus(self, seconds, tick, reads):
        """One look at the menus. Try to bring the focus to the target row before pressing the screen's button.
        An unreadable row or the move limit can end the attempt early."""
        s, (way, _, difficulty) = self.s, self.o["menus"].partition(":")
        m = s.setdefault("menu", {"screen": None, "since": seconds, "at": -1e9, "row_at": -1e9, "presses": 0,
                                  "tries": 0, "moves": 0, "step": 0, "made_on": None})
        if reads.get(watches.GAME_STATE) == watches.CAMPAIGN_STATE and m["presses"]:
            s["menus_done"] = True
            self.log("%.1f s: the campaign%s is on after %d presses by their screens" % (
                seconds, " for %d" % self.o["players"] if way.startswith("shared") else "", m["presses"]))
        elif way.startswith("shared"):
            self.press_shared(m, seconds, tick, reads, difficulty, way == "shared-kept")
        else:
            self.press_alone(m, seconds, tick, reads, way, difficulty)

    def move_menu_row(self, m, seconds, focus, want, prefix=""):
        """Tap the d-pad once if the focus is not on the row want.
        Return (the row read, whether to wait before selecting). Wait after a tap and, for an unreadable row,
        until ROW_WAIT seconds from screen entry. If want is None, skip the read and return (None, False).
        Make at most MOVES_MOST taps on one screen. prefix names the gamepad in the script line."""
        if want is None:
            return None, False
        row = self.menu_row(focus)
        if row == want or m["moves"] >= MOVES_MOST:
            return row, False
        if row is None:
            return None, seconds - m["since"] < ROW_WAIT
        m["moves"] += 1
        m["row_at"] = seconds
        m["line"] = self.send(["+0 %stap %s" % (prefix, "dpad-down" if row < want else "dpad-up")])
        return row, True

    def press_alone(self, m, seconds, tick, reads, way, difficulty):
        """The way of one player: whatever screen is in front, by MENUS."""
        screen, focus = in_front(reads)
        if screen != m["screen"]:
            m.update(screen=screen, since=seconds, at=-1e9, row_at=-1e9, tries=0, moves=0)
        name, button, rows = MENUS.get(screen, (None, None, None))
        back = way != "new" and screen == KEYBOARD
        if back:
            button, m["late"] = "b-button", True
        if not self.menu_taken(m, seconds, tick):
            return
        shown = MENU_SHOWN
        if screen == WAIT:
            shown = MENU_WAIT
        elif screen == PROFILES and m.get("late"):
            shown = MENU_LATE
        if name is None or reads.get(watches.GAME_STATE) != watches.MENU_STATE or seconds - m["since"] < shown or \
                screen == TITLE and (tick or 0) < MENU_TITLE or seconds - m["at"] < MENU_AGAIN or \
                seconds - m["row_at"] < 1.0:
            return
        want = difficulty_row(difficulty) if rows == "difficulty" else rows and rows[MENU_WAYS.index(way)]
        row, waiting = self.move_menu_row(m, seconds, focus, want)
        if waiting:
            return
        if want is not None and row is None and m["moves"] < MOVES_MOST:
            # Only solo play tries one blind step down for a saved profile. Shared play selects immediately.
            m["moves"], m["row_at"] = MOVES_MOST, seconds
            if want and screen == PROFILES:
                m["line"] = self.send(["+0 tap dpad-down"])
            return
        m.update(at=seconds, tries=m["tries"] + 1, presses=m["presses"] + 1)
        self.log("%.1f s: %s (screen 0x%x, row %s): %s%s%s" % (
            seconds, name, screen, row, button, "" if m["tries"] == 1 else ", again (%d)" % m["tries"],
            ", back: the press made a new profile" if back else ""))
        m["line"] = self.send(["+0 tap %s" % button])       # (a tap: one press, however slow a frame is)

    def press_shared(self, m, seconds, tick, reads, difficulty, kept):
        """Follow the shared menu steps, skipping screens already passed. A press completes when the screen
        changes. For a d-pad press, a change of focus also counts."""
        order, shared = shared_row(self.o["resume"]), shared_steps(self.o["players"])
        steps = self.steps_to_take(shared, order, difficulty, kept)
        screen, focus = in_front(reads)
        if screen != m["screen"]:
            m.update(screen=screen, since=seconds, row_at=-1e9, moves=0)
        if not self.menu_taken(m, seconds, tick):
            return
        if m["made_on"] is not None and m["step"] < len(steps):
            (was_screen, was_focus), button = m["made_on"], steps[m["step"]].button
            if was_screen != screen or button.startswith("dpad") and was_focus != focus:
                m.update(step=m["step"] + 1, made_on=None, at=-1e9)
        up, in_menus = seconds - m["since"] >= MENU_SHOWN, reads.get(watches.GAME_STATE) == watches.MENU_STATE
        if in_menus and screen in MENUS and all(screen != step.screen for step in shared):
            if up and seconds - m["row_at"] >= MENU_AGAIN:
                self.answer_dialog(m, seconds, screen)
            return
        k = m["step"]
        if m["made_on"] is None and k < len(steps) and steps[k].screen != screen and up:
            # Look ahead for the current screen in case an intervening step went unseen.
            k = next((i for i in range(k, len(steps)) if steps[i].screen == screen), k)
        if screen is None or not in_menus or k >= len(steps) or steps[k].screen != screen or not up or \
                screen == TITLE and (tick or 0) < MENU_TITLE or seconds - m["row_at"] < 1.0 or \
                seconds - m["at"] < (MENU_COUNT if k == len(steps) - 1 else MENU_AGAIN):
            return
        m["step"] = k
        _, pad, button, want = steps[k]
        want = {"difficulty 1": 1, "difficulty": difficulty_row(difficulty) if screen == DIFFICULTIES else None,
                "level 0": 0, "level": order if screen == LEVEL_LIST else None}.get(want, want)
        word = "pad %d " % pad if pad > 1 else ""
        row, waiting = self.move_menu_row(m, seconds, focus, want, word)
        if waiting:
            return
        again = m["made_on"] is not None
        m.update(at=seconds, presses=m["presses"] + 1, made_on=(screen, focus))
        self.log("%.1f s: %s (screen 0x%x, row %s): gamepad %d, %s%s" % (
            seconds, SHARED_NAMES.get(screen) or MENUS[screen][0], screen, row, pad, button, ", again"
            if again else ""))
        m["line"] = self.send(["+0 %stap %s" % (word, button)])

    @staticmethod
    def steps_to_take(shared, order, difficulty, kept):
        """The steps of the shared menus that this run needs: without those for the difficulty or the level if it gives
        none, and with kept profiles without the screens that make one."""
        steps = [step for step in shared if (difficulty or not str(step.row).startswith("difficulty")) and
                 (order is not None or not str(step.row).startswith("level"))]
        if not kept:
            return steps
        # (each takes the list's second row: it leaves out a profile that is signed in already)
        return [step._replace(row=1) if step.screen == PROFILES else step for step in steps
                if step.screen not in (KEYBOARD, NEW_PROFILE)]

    def answer_dialog(self, m, seconds, screen):
        """Press the known button on an extra screen, such as a dialog or the campaign wait."""
        name, button, _ = MENUS[screen]
        m["row_at"] = seconds
        self.log("%.1f s: %s (screen 0x%x): %s" % (seconds, name, screen, button))
        m["line"] = self.send(["+0 tap %s" % button])

    def menu_taken(self, m, seconds, tick):
        """Return True when the next press can safely follow the last one.
        Once the runtime reports the last press, wait for two observed tick changes or MENU_PASS ticks.
        End the wait early if the tick is unreadable or falls below the first tick after the report.
        This keeps presses from spilling onto the next screen at low frame rates. Give up waiting for
        an unreported press after MENU_LOST seconds."""
        if m.get("line") is None or self.made_line is None:
            return True
        if self.made_line < m["line"]:
            m.setdefault("waits", seconds)
            if seconds - m["waits"] < MENU_LOST:
                return False
        elif "made" not in m:
            m["made"], m["seen"] = (tick, tick), 0
            if m["at"] > -1e9:
                m["at"] = seconds       # (the time to the same press again counts from here)
            if tick is not None:
                return False
        elif tick is not None and m["made"][0] is not None:
            first, last = m["made"]
            m["seen"] += tick != last
            m["made"] = (first, tick)
            if m["seen"] < 2 and 0 <= tick - first < MENU_PASS:
                return False
        for k in ("line", "made", "seen", "waits"):
            m.pop(k, None)
        return True

    def menu_row(self, widget):
        """Return the focused list row, or None. Check the widget and up to seven parents for a list item.
        The type is at +4, the parent at +0x10 and the row in the low 16 bits at +0x70."""
        for _ in range(8):
            raw = self.memory(widget, 0x74) if isinstance(widget, int) and widget else None
            if raw is None:
                return None
            widget_type, parent, datum = (struct.unpack_from("<I", raw, o)[0] for o in (0x4, 0x10, 0x70))
            if widget_type == 2:
                return None if datum == 0xffffffff else datum & 0xffff
            widget = parent
        return None

    def pass_film(self, seconds, reads):
        """Return True while a film blocks menu input. Retry a permitted skip after FILM_AGAIN seconds,
        waiting up to MENU_LOST for a report if tracked. Start timing the menu when the film ends."""
        s, film = self.s, watches.read_film(reads)
        was = s.get("film")
        if film is None:
            if was:
                self.log("%.1f s: the film is over after %.1f s%s" % (
                    seconds, seconds - was["since"], ", %d presses to end it" % was["presses"]
                    if was["presses"] else ""))
                s["film"] = None
                s.get("menu", {}).update(since=seconds, at=-1e9, row_at=-1e9)
            return False
        if not was or was["how"] != film:
            was = s["film"] = {"since": was["since"] if was else seconds, "how": film, "at": -1e9,
                               "presses": was["presses"] if was else 0}
            self.log("%.1f s: a film plays and %s" % (seconds, "a button may end it" if film == "may end"
                                                      else "no button ends it"))
        read = self.made_line is None or was.get("line") is None or self.made_line >= was["line"] or \
                seconds - was["at"] >= MENU_LOST
        if film == "may end" and self.o["menus"] and not s.get("menus_done") and \
                seconds - was["at"] >= FILM_AGAIN and read:
            was["at"], was["presses"] = seconds, was["presses"] + 1
            was["line"] = self.send(["+0 tap x-button"])
        return True
