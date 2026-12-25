"""Through the menus to a level: each press once its screen is up. Films in front of the screens are ended
where the game lets one."""
import struct

from driver import levels, watches
from driver.levels import later

MENU_LEVELS = ("easy", "normal", "heroic", "legendary")
# What the menus option asks for: a new profile's first level; the saved game of a kept profile; the level its level
# list opens on; the campaign for new players on one copy, as many as the players option says; and the same for kept
# profiles
MENU_WAYS = ("new", "saved", "levels", "shared", "shared-kept")
# What each screen on the way of one player gets, by its number: its name, a button, and the row its list's
# focus is moved to first, for each of the first three ways ("difficulty": the row of the one asked for;
# None: the row it opens on)
MENUS = {0x9: ("title screen", "start-button", None), 0xa: ("choose profile", "a-button", (0, 1, 1)),
         0xa7: ("profile name keyboard", "start-button", None), 0x6: ("main menu", "a-button", (0, 0, 0)),
         0xda: ("campaign options", "a-button", (0, 0, 1)), 0xb: ("select level", "a-button", None),
         0xc: ("choose difficulty", "a-button", "difficulty"), 0xd1: ("the campaign's wait", "a-button", None),
         0x7: ("a dialog", "a-button", None), 0x8: ("a dialog", "a-button", None), 0xf0: ("a dialog", "a-button", None),
         # (where the program has its network ports: its first row is not to sign in)
         0x14: ("the question whether to sign in", "a-button", None)}
TITLE, PROFILES, KEYBOARD, MAIN_MENU, SIGN_IN, NEW_PROFILE, LOBBY, SETTINGS, LEVEL_LIST, DIFFICULTIES, WAIT = \
    0x9, 0xa, 0xa7, 0x6, 0x1e, 0x26, 0xe, 0x17, 0xb, 0xc, 0xd1
SHARED_NAMES = {SIGN_IN: "sign-in", NEW_PROFILE: "the new profile", LOBBY: "lobby", SETTINGS: "lobby's settings"}
# The way of several players, by the main menu's split screen entry and its lobby, which is switched to the campaign:
# (screen, gamepad, button, the row its list's focus is moved to first), in their order. "difficulty" is the row of the
# one asked for, which with none asked for leaves its screens out; "level" the row of the one that the resume option
# names, the same way. The lobby's two entries stand side by side and are no list: a d-pad press there is answered by
# the focus going to another widget
SHARED_TITLE = ((TITLE, 1, "start-button", None), (PROFILES, 1, "a-button", 0), (KEYBOARD, 1, "start-button", None),
                (MAIN_MENU, 1, "a-button", 2))
SHARED_LOBBY = ((SIGN_IN, 1, "a-button", None), (LOBBY, 1, "dpad-right", None), (LOBBY, 1, "a-button", None),
                (SETTINGS, 1, "a-button", 3), (LOBBY, 1, "a-button", "level"), (SETTINGS, 1, "a-button", "level 0"),
                (LEVEL_LIST, 1, "a-button", "level"), (LOBBY, 1, "a-button", "difficulty"),
                (SETTINGS, 1, "a-button", "difficulty 1"), (DIFFICULTIES, 1, "a-button", "difficulty"),
                (LOBBY, 1, "dpad-left", None), (LOBBY, 1, "a-button", None))
# seconds a screen is up before its press, and to the same press again when it changed nothing
MENU_SHOWN, MENU_AGAIN = 1.5, 15.0
MENU_TITLE = 215                            # the title takes no start before this tick
# seconds for the lobby's countdown and the level's loading before its start is pressed again
MENU_COUNT = 45.0
# On a busy machine the profile list can be filled anew between the look at its focus and the press, which then makes a
# new profile. On the way of a kept one its keyboard gets B, back to the title, and the list behind that is left up for
# so many seconds before the press
MENU_LATE = 8.0
MENU_PASS = 25                              # ticks after which a press that the game has read shows at any frame rate
MENU_LOST = 60.0                            # seconds after which one that the runtime never reports is given up
MOVES_MOST = 12                             # presses of the direction pad to bring a list's focus to its row
FILM_AGAIN = 2.0                            # seconds from one press that is to end a film to the next


def shared_steps(players):
    """The steps of that way for so many: between the title's and the lobby's the other gamepads sign in, one after the
    other."""
    sign_in = tuple((screen, pad, button, row) for pad in range(2, players + 1) for screen, button, row in (
        (SIGN_IN, "a-button", None), (PROFILES, "a-button", 0), (KEYBOARD, "start-button", None),
        (NEW_PROFILE, "b-button", None)))
    return SHARED_TITLE + sign_in + SHARED_LOBBY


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
    """The way from the title to the play. What it keeps is in s["menu"], times in seconds of the run."""

    def press_menus(self, seconds, tick, reads):
        """One look at the menus: the press of the screen in front once it is up, its list's focus brought to its row
        first, a step at a time."""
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
        shown = 20.0 if screen == WAIT else MENU_LATE if screen == PROFILES and m.get("late") else MENU_SHOWN
        if name is None or reads.get(watches.GAME_STATE) != watches.MENU_STATE or seconds - m["since"] < shown or \
                screen == TITLE and (tick or 0) < MENU_TITLE or seconds - m["at"] < MENU_AGAIN or \
                seconds - m["row_at"] < 1.0:
            return
        want = (MENU_LEVELS.index(difficulty) if difficulty else None) if rows == "difficulty" else rows and \
                rows[MENU_WAYS.index(way)]
        row = self.menu_row(focus) if want is not None else None
        if want is not None and row != want and m["moves"] < MOVES_MOST:
            if row is None and seconds - m["since"] < 8.0:
                return
            m["moves"], m["row_at"] = m["moves"] + 1 if row is not None else MOVES_MOST, seconds
            # (no row read: the profile list's one step down all the same)
            if row is not None or want and screen == PROFILES:
                m["line"] = self.send(["+0 tap %s" % ("dpad-down" if row is None or row < want else "dpad-up")])
            return
        m.update(at=seconds, tries=m["tries"] + 1, presses=m["presses"] + 1)
        self.log("%.1f s: %s (screen 0x%x, row %s): %s%s%s" % (
            seconds, name, screen, row, button, "" if m["tries"] == 1 else ", again (%d)" % m["tries"],
            ", back: the press made a new profile" if back else ""))
        m["line"] = self.send(["+0 tap %s" % button])       # (a tap: one press, however slow a frame is)

    def press_shared(self, m, seconds, tick, reads, difficulty, kept):
        """The way of several players: shared_steps in their order. A step is made when its screen is in front,
        and is over when another screen is there, or the focus on another widget; one whose screen has gone
        already is left out."""
        order, shared = shared_row(self.o["resume"]), shared_steps(self.o["players"])
        steps = [k for k in shared if (difficulty or not str(k[3]).startswith("difficulty")) and
                 (order is not None or not str(k[3]).startswith("level"))]
        if kept:        # (each takes the list's second row: it leaves out a profile that is signed in already)
            steps = [k[:3] + (1,) if k[0] == PROFILES else k for k in steps if k[0] not in (KEYBOARD, NEW_PROFILE)]
        screen, focus = in_front(reads)
        if screen != m["screen"]:
            m.update(screen=screen, since=seconds, row_at=-1e9, moves=0)
        if not self.menu_taken(m, seconds, tick):
            return
        if m["made_on"] is not None and m["step"] < len(steps):
            was, button = m["made_on"], steps[m["step"]][2]
            if was[0] != screen or button.startswith("dpad") and was[1] != focus:
                m.update(step=m["step"] + 1, made_on=None, at=-1e9)
        up, in_menus = seconds - m["since"] >= MENU_SHOWN, reads.get(watches.GAME_STATE) == watches.MENU_STATE
        if in_menus and screen in MENUS and all(screen != step[0] for step in shared):
            if up and seconds - m["row_at"] >= MENU_AGAIN:          # (a dialog, or the question whether to sign in)
                name, button, _ = MENUS[screen]
                m["row_at"] = seconds
                self.log("%.1f s: %s (screen 0x%x): %s" % (seconds, name, screen, button))
                m["line"] = self.send(["+0 tap %s" % button])
            return
        k = m["step"]
        if m["made_on"] is None and k < len(steps) and steps[k][0] != screen and up:
            # (a screen that is a step further on: what should have led to it did, unseen)
            k = next((i for i in range(k, len(steps)) if steps[i][0] == screen), k)
        if screen is None or not in_menus or k >= len(steps) or steps[k][0] != screen or not up or \
                screen == TITLE and (tick or 0) < MENU_TITLE or seconds - m["row_at"] < 1.0 or \
                seconds - m["at"] < (MENU_COUNT if k == len(steps) - 1 else MENU_AGAIN):
            return
        m["step"] = k
        _, pad, button, want = steps[k]
        want = {"difficulty 1": 1, "difficulty": MENU_LEVELS.index(difficulty) if difficulty and screen == DIFFICULTIES
                else None, "level 0": 0, "level": order if screen == LEVEL_LIST else None}.get(want, want)
        word, row = "pad %d " % pad if pad > 1 else "", self.menu_row(focus) if want is not None else None
        if want is not None and row != want and m["moves"] < MOVES_MOST:
            if row is not None:
                m["moves"], m["row_at"] = m["moves"] + 1, seconds
                m["line"] = self.send(["+0 %stap %s" % (word, "dpad-down" if row < want else "dpad-up")])
                return
            if seconds - m["since"] < 8.0:
                return
        again = m["made_on"] is not None
        m.update(at=seconds, presses=m["presses"] + 1, made_on=(screen, focus))
        self.log("%.1f s: %s (screen 0x%x, row %s): gamepad %d, %s%s" % (
            seconds, SHARED_NAMES.get(screen) or MENUS[screen][0], screen, row, pad, button, ", again"
            if again else ""))
        m["line"] = self.send(["+0 %stap %s" % (word, button)])

    def menu_taken(self, m, seconds, tick):
        """Whether the last press has been read by the game and its answer can be seen: the runtime has made its line,
        and the game's tick was then seen to change twice (one whole pass of the main loop) or went on by MENU_PASS.
        At a slow frame rate a press sent before that would fall on the next screen. One waited for longer than
        MENU_LOST counts as taken."""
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
            return tick is None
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
        """The row of a list the focus is on: the focused widget, or the first one over it that is a list's item (type 2
        at +4, its parent at +0x10, its row in the low half of +0x70)."""
        for _ in range(8):
            raw = self.memory(widget, 0x74) if isinstance(widget, int) and widget else None
            if raw is None:
                return None
            sort, over, datum = (struct.unpack_from("<I", raw, o)[0] for o in (0x4, 0x10, 0x70))
            if sort == 2:
                return None if datum == 0xffffffff else datum & 0xffff
            widget = over
        return None

    def pass_film(self, seconds, reads):
        """True while a film plays in front of the screens: no menu press is made then, and on the way through the menus
        a button of the driver's own ends it where the game takes one, a press at a time, for what the game has not read
        yet would land on the screens behind the film. A screen under it counts as up from the film's end."""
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
