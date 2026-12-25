"""port/online/menu_planner.py: carries out a plan of menu_plans.py on one copy: it
looks at the copy's screens and lists (menu_screens.py) and writes the presses for
its gamepad (menu_pad.c). Guests plays the gamepads beside the first."""
import os
import random
import threading
import time

from menu_plans import (CHANGE_WAIT, EDIT_SCREEN, END_SETTLE, END_WAIT, GAME_SECONDS, GUESTS_MARK, GUEST_WAIT,
                        JOIN_FAILURES, JOIN_TRIES, MENU_MOVE_WAIT, MENU_RESULTS, MENU_SETTLE, MOVE_WAIT, PRESSES,
                        PROFILE_AGAIN, PROFILE_DIALOGS, PROFILE_NAME, PROFILE_TASK, PROFILE_TITLE, SETTLE,
                        SIGN_IN_SCREEN)
from menu_screens import (AccountList, ChoiceDialog, DIALOG_END_GAME, DIALOG_LEAVE, DIALOG_QUIT, DIALOG_SCREEN,
                          LOBBY_SCREEN, PAUSE_END_GAME, PAUSE_QUIT, PAUSE_SCREEN, PROFILE_ACCOUNTS, PROFILE_LIST,
                          PauseList, ProfileList, RESULTS_REVIEW, RESULTS_SCREEN, SESSION_IN_GAME, SESSION_LEADS,
                          SESSION_MARK, SESSION_POST_GAME, SESSION_PRE_GAME, Session)


def session_state(seen):
    """The session's owner state among what a copy shows (HISTORY's marks), or
    None when it was not read."""
    marks = [name for name in seen if name.startswith("=state ")]
    return int(marks[0].split()[1]) if marks else None


class Guests(threading.Thread):
    """The guests' play in a map: while their copy is in the game and
    nobody there is ending it, each guest's gamepad gets a steer line
    (menu_pad.c) about once a second: it runs, turns, and in turn jumps,
    shoots, throws a grenade and strikes, each guest at other times. X stays
    up: a dead player's would ask the game to boot the machine that killed
    it. What the players do is not aimed at anything; it is there so that
    the session carries every player's moves."""

    ACTS = ((), ("right-trigger",), ("a-button",), ("right-trigger",), ("left-trigger",), (), ("b-button",),
            ("a-button", "right-trigger"))

    def __init__(self, copy, playing, seed):
        super().__init__(daemon=True)
        self.copy, self.playing, self.seed = copy, playing, seed
        self.lines = 0

    def run(self):
        chance = random.Random(self.seed)
        turn = 0
        while self.copy.proc.poll() is None:
            if not self.playing():
                time.sleep(0.25)
                continue
            text = ""
            for k in range(self.copy.guests):
                act = self.ACTS[(turn + 3 * k) % len(self.ACTS)]
                text += "pad %d steer 45%s left %.2f %.2f right %.2f 0\n" % (
                    k + 2, "".join(" " + b for b in act), chance.uniform(-0.4, 0.4), chance.choice((1.0, 1.0, 1.0, -0.6)),
                    chance.uniform(-0.5, 0.5))
            with open(self.copy.planner.pad_file, "a") as f:
                f.write(text)
            self.lines += self.copy.guests
            turn += 1
            time.sleep(chance.uniform(0.7, 1.2))


class Planner:
    """Follows one copy's plan, a step at a time, from its screens."""

    # what the command line says, for every copy
    taps = False                   # --taps: every press a tap (a hold can fall between two slow frames)
    profile_want = "any"           # --profile: any, kept (a saved profile) or new (the name screen)
    failures_allowed = JOIN_FAILURES
    game_seconds = GAME_SECONDS

    def __init__(self, copy, plan, pad_file):
        self.copy = copy
        self.steps = list(plan)
        self.pad_file = pad_file
        self.index = 0
        self.since = None          # when the screens last changed
        self.shown = None
        self.pressed = None        # (time, screens, presses) of a press that waits for a change
        self.wait_until = 0
        self.notes = []
        self.focus = 0             # the main menu's item in focus, as far as is known
        self.menu = None           # a "menu" step under way: its phase and the screens at its A
        self.join = None           # a "join" step under way: its phase, the screens and the time at its A
        self.join_tries = 0
        self.join_failures = 0
        self.join_windows = []     # (from, to, how it ended) of each join: its A to its result
        self.join_ended = None     # when the join step ended (joined, or the plan stopped in it)
        self.tries = 0
        self.stopped = None        # the step a plan stopped at before its end (halt), from 1
        self.profile = None        # a "profile" step under way: its phase, the screens and the time at its press, the presses
        self.profile_moved = False  # --profile kept: the step went back to the title and moved down the list once
        self.profile_taken = None  # what the step found: "kept" (a saved profile) or "new" (the name screen), and when
        self.read_list = None      # () -> the list of profiles as the copy's memory holds it (ProfileList.read), or None
        self.profile_name = None   # --profile-name: the saved profile to take, by its name
        self.list_views = []       # (time, ProfileList.describe) each time the step read the list and acted
        self.profile_moves = 0     # dpad taps the step made in the list
        self.moving_from = None    # the focus before the last of them: (its position, the profile of the item there)
        self.moving_button = None  # and its button
        self.profile_item = None   # the item A was pressed on, as the list read then
        self.profile_signed_in = False  # the game signed the profile taken in at once (the online task screen after A)
        self.profile_auto_dialog = None  # when the automatic sign-in's dialog was answered with Cancel
        self.profile_retaken = False    # and the step took the profile again from the title's list
        self.read_accounts = None  # () -> the list of accounts as the copy's memory holds it (AccountList.read)
        self.accounts = None       # an "accounts" step's move under way: [time, taps, focus before, button]
        self.account_moves = 0
        self.account_views = []    # (time, AccountList.describe) each time the step read the list and acted
        self.peers = []            # the other copies whose plans have a join step ("after" with "*")
        self.read_pause = None     # () -> the pause screen's list as the copy's memory holds it (PauseList.read)
        self.read_choice = None    # () -> the choice dialog as the copy's memory holds it (ChoiceDialog.read)
        self.game_since = None     # the "in-game" step: since when the copy has been in the game
        self.ending = None         # an "end-game" step under way: [phase, time, count]
        self.end_dialog = None     # the number of the dialog it last read
        self.end_move = None       # its move under way: [time, taps, focus before, button]
        self.end_moves = 0
        self.end_tries = 0
        self.end_views = []        # (time, what) each time the step read the pause list or the dialog and acted
        self.end_asked = []        # when each game's end was asked (the dialog gone after A on its first choice)
        self.quit_asked = []       # (time, dialog) of a "quit-game" step: the quit's dialog gone after the same
        self.results = None        # a "results" step's B under way: [time, taps]
        self.results_asked = None  # a "results-any" step on a machine that does not lead: [time, taps of B on the dialog]
        self.results_since = None
        self.read_review = None    # () -> whether the results screen shown is the lobby's review (ResultsScreen.read)
        self.look = None           # a "pause-look" step under way: [phase, time, taps]
        self.leaving = None        # a "leave-results" step under way: [phase, time, taps]
        self.leave_move = None     # its move in the dialog under way: [time, taps, focus before, button]
        self.review = None         # a "review" step under way: [phase, time, taps]
        self.starting = None       # a "start-if-leader" step: [time, taps] of the leader's A, False for any other copy
        self.read_house = None     # () -> the session's players and the machine's own, as Session.house reads them
        self.guest = None          # a "guests" or "make-guests" step under way: [the guest, phase, time, presses]
        self.guests_in = []        # (time, guest, how its sign-in ended)

    def halt(self):
        """The plan stops where it is (its note says why): no step after
        this one is made, and the summary names the step."""
        if self.stopped is None:
            self.stopped = self.index + 1
        self.index = len(self.steps)

    def give_up(self, t, why):
        """The same with the note."""
        self.note(t, "%s: the plan stops at step %d" % (why, self.index + 1))
        self.halt()

    def note(self, t, text):
        self.notes.append((t, text))
        with open(os.path.join(self.copy.folder, "plan.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, text))

    def press(self, t, button, hold, why):
        if self.taps:
            hold = None
        with open(self.pad_file, "a") as f:
            f.write("tap %s\n" % button if hold is None else "press %s %g\n" % (button, hold))
        self.note(t, "%s %s (%s)" % ("tap" if hold is None else "press", button, why))

    def step(self, t, screens, history):
        """One look at the copy, about a second after the last: SCREENS is what
        it shows now, HISTORY what each copy has shown, and since when."""
        if screens is None:
            return
        if screens != self.shown:
            self.shown = screens
            self.since = t
            self.note(t, "screens: " + (", ".join(screens) or "none"))
        if self.index >= len(self.steps) or t < self.wait_until:
            return
        settled = t - self.since >= SETTLE
        if self.pressed is not None:
            self.await_change(t, screens, settled)
            return
        kind, words = self.steps[self.index][0], self.steps[self.index][1:]
        steps = {
            "press": lambda screen, button, hold: self.press_step(t, screens, settled, screen, button, hold),
            "move": lambda screen, button, hold: self.press_step(t, screens, settled, screen, button, hold, a_move=True),
            "after": lambda other, screen, seconds: self.after_step(t, history, other, screen, seconds),
            "wait": lambda screen, state: self.wait_step(t, screens, history, screen, state),
            "stay": lambda seconds: self.stay_step(t, seconds),
            "expect": lambda screen, item: self.expect_step(t, screens, settled, screen, item),
            "menu": lambda item: self.menu_step(t, screens, history, item, settled),
            "join": lambda screen: self.join_step(t, screens, history, screen, settled),
            "profile": lambda: self.profile_step(t, screens, settled),
            "accounts": lambda want, button, hold: self.accounts_step(t, screens, settled, want, history),
            "guests": lambda: self.guests_step(t, screens, history, settled, False),
            "make-guests": lambda: self.guests_step(t, screens, history, settled, True),
            "in-game": lambda seconds: self.in_game_step(t, screens, history, self.game_seconds if seconds is None else seconds),
            "fight": lambda: self.fight_step(t, screens, history),
            "end-game": lambda: self.end_game_step(t, screens),
            "quit-game": lambda: self.end_game_step(t, screens, history, quit=True),
            "end-if-leader": lambda: self.end_game_step(t, screens, history, if_leader=True),
            "results": lambda seconds: self.results_step(t, screens, history, seconds),
            "results-any": lambda seconds: self.results_step(t, screens, history, seconds, True),
            "leave-results": lambda seconds: self.leave_results_step(t, screens, history, seconds),
            "review": lambda seconds: self.review_step(t, screens, history, seconds, settled),
            "pause-look": lambda seconds: self.pause_look_step(t, screens, history, seconds),
            "start-if-leader": lambda seconds: self.start_if_leader_step(t, screens, history, seconds, settled),
        }
        steps[kind](*words)

    def await_change(self, t, screens, settled):
        """After a press: the step is done once the screens have changed, and the
        press is made again when they do not."""
        at, before, count = self.pressed
        if screens != before and settled:
            self.pressed = None
            self.index += 1
        elif t - at >= CHANGE_WAIT and screens == before:
            if count >= PRESSES:
                self.give_up(t, "no change after %d presses" % count)
                return
            _, _, button, hold = self.steps[self.index]
            self.press(t, button, hold, "again, step %d" % (self.index + 1))
            self.pressed = (t, screens, count + 1)

    def press_step(self, t, screens, settled, screen, button, hold, a_move=False):
        """("press", ...) and, with A_MOVE, ("move", ...)."""
        if not settled or (screen != "*" and screen not in screens):
            return
        self.press(t, button, hold, "step %d, on %s" % (self.index + 1, ", ".join(screens) or "none"))
        if a_move:
            self.wait_until = t + MOVE_WAIT
            self.index += 1
        else:
            self.pressed = (t, screens, 1)

    def stay_step(self, t, seconds):
        self.wait_until = t + seconds
        self.note(t, "stay %d s" % seconds)
        self.index += 1

    def after_step(self, t, history, other, screen, seconds):
        names = [n for n in self.peers if "=left" not in history.get(n, {})] if other == "*" else [other]
        firsts = [history.get(n, {}).get(screen) for n in names]
        if names and all(f is not None and t - f >= seconds for f in firsts):
            self.note(t, "%s %s shown %s for %d s" % (", ".join(names), "has" if len(names) == 1 else "have", screen, seconds))
            self.index += 1

    def wait_step(self, t, screens, history, screen, state):
        seen = history.get(self.copy.name, {})
        if screen in screens and (state is None or (SESSION_MARK % state) in seen):
            self.note(t, "%s shown since %.1f s%s" % (screen, seen.get(screen, t), "" if state is None else
                      ", the session's owner state %d since %.1f s" % (state, seen[SESSION_MARK % state])))
            self.index += 1

    def expect_step(self, t, screens, settled, screen, item):
        if not settled:
            return
        if screen in screens:
            self.index += 1
        elif "c_main_menu_screen" in screens and not any(
                n in screens for n in ("c_4way_signin_screen", "c_session_lobby_screen")):
            self.note(t, "%s not shown: the main menu's choice again, from item %d" % (screen, item))
            self.focus = item
            self.tries += 1
            if self.tries > 3:
                self.give_up(t, "%s not shown after three choices" % screen)
            else:
                self.index = max(i for i in range(self.index) if self.steps[i][0] == "menu")
        else:
            self.press(t, "b-button", 2, "%s not shown, back" % screen)
            self.wait_until = t + CHANGE_WAIT / 2

    # A focus is moved a tap at a time. A move under way is [when, taps, the focus before, button].

    def still_moving(self, t, move, focus, where):
        """Whether a move has not come about yet, with the focus as it is read
        now. It is tapped again after MOVE_WAIT, PRESSES times at most."""
        at, taps, before, button = move
        if focus != before:
            return False
        if t - at >= MOVE_WAIT:
            if taps >= PRESSES:
                self.give_up(t, "the focus did not move after %d taps" % taps)
            else:
                self.tap(t, button, "step %d, %s: the focus did not move, again" % (self.index + 1, where))
                move[0], move[1] = t, taps + 1
        return True

    def move_towards(self, t, at, target, where, wanted, focus=None):
        """One tap from the item in focus towards another: the move, for
        still_moving. FOCUS: what tells that it has come about, if not the
        position alone."""
        button = "dpad-down" if target > at else "dpad-up"
        self.tap(t, button, "step %d, %s: from item %d towards item %d, %s" % (self.index + 1, where, at + 1, target + 1, wanted))
        return [t, 1, at if focus is None else focus, button]

    def profile_target(self, view):
        """The position of the item the step wants in the list as read, or
        (None, why not)."""
        items, focus = view["items"], view["focus"]
        # the drive's own profiles: not "create new profile", and not the game's cached "Default"
        # (bit 21 of the file index: saved_game_list_by_type's cached locations)
        saved = [i for i, item in enumerate(items) if item["index"] is not None and not (item["index"] >> 21) & 1]
        if self.profile_name is not None:
            named = [i for i, item in enumerate(items) if item["name"] == self.profile_name]
            if named:
                return named[0], None
            if view["data"] > len(items):
                return None, "more"      # not shown yet: the list holds more than its items show
            return None, "no item of the list is named %r" % self.profile_name
        if self.profile_want == "new":
            new = [i for i, item in enumerate(items) if item["index"] is None]
            return (new[0], None) if new else \
                (None, "the list has no \"create new profile\" (profile_list_rebuild leaves it out while a session "
                       "is not ready)")
        if self.profile_want == "kept":
            if focus in saved:
                return focus, None
            return (saved[0], None) if saved else (None, "the list has no saved profile of the drive")
        return focus, None

    def profile_read(self, t, screens):
        """The list as the copy's memory holds it: the step's next press
        (A on the item it wants, or one dpad tap towards it). False when the
        list cannot be read, so the step presses A on the item in focus."""
        view = self.read_list() if self.read_list else None
        if view is None or not view["items"] or view["focus"] is None:
            if self.read_list and not self.list_views:
                self.note(t, "the list of profiles: not read from the copy's memory%s; A on the item in focus" % (
                    "" if view is None else " (%s)" % ProfileList.describe(view)))
            return False
        text = ProfileList.describe(view)
        if not self.list_views or self.list_views[-1][1] != text:
            self.list_views.append((t, text))
            self.note(t, "the list of profiles (the copy's memory): " + text)
        target, why = self.profile_target(view)
        limit = 2 * max(view["data"], len(view["items"])) + 2
        if target is None and why != "more":
            self.give_up(t, "the list of profiles: %s" % why)
            return True
        if target == view["focus"]:
            self.profile_item = dict(view["items"][target])
            self.press(t, "a-button", 2, "step %d, the list of profiles: %s, in focus" % (
                self.index + 1, self.profile_item["name"]))
            self.profile = ["chosen", screens, t, 1]
            return True
        if self.profile_moves >= limit:
            self.note(t, "the list of profiles: %d moves and the focus not on the item wanted: the plan stops at "
                         "step %d" % (self.profile_moves, self.index + 1))
            self.halt()
            return True
        button = "dpad-down" if target is None or target > view["focus"] else "dpad-up"
        with open(self.pad_file, "a") as f:
            f.write("tap %s\n" % button)
        self.note(t, "tap %s (step %d, the list of profiles: from item %d towards %s)" % (
            button, self.index + 1, view["focus"] + 1,
            "item %d" % (target + 1) if target is not None else "an item not shown yet"))
        self.profile_moves += 1
        self.moving_from = (view["focus"], view["items"][view["focus"]]["index"])
        self.moving_button = button
        self.profile = ["moving", screens, t, 1]
        return True

    def profile_step(self, t, screens, settled):
        """("profile",): see the list of steps. What is under way is [the phase, the
        screens at its last press, when, how many presses]."""
        if self.profile is None:
            if settled and PROFILE_LIST in screens and not self.profile_read(t, screens):
                self.take_unread_profile(t, screens)
            return
        phase, before, at, count = self.profile
        if phase == "moving":
            self.await_profile_move(t, screens, before, at, count)
        elif screens == before:
            if t - at < CHANGE_WAIT:
                return
            if count >= PRESSES:
                self.give_up(t, "no change after %d presses" % count)
                return
            self.press(t, PROFILE_AGAIN[phase], 2, "again, step %d" % (self.index + 1))
            self.profile = [phase, screens, t, count + 1]
        elif settled:
            self.profile = [phase, screens, at, count]
            {"chosen": self.after_profile, "named": self.after_profile_name, "cancel": self.after_name_cancel,
             "title": self.after_title, "signin-cancel": self.after_signin_cancel, "retitle": self.after_title}[phase](t, screens)

    def take_unread_profile(self, t, screens):
        """The list cannot be read: A on whatever is in focus."""
        if self.profile_name is not None:
            self.give_up(t, "--profile-name needs the list read from the copy's memory")
            return
        self.press(t, "a-button", 2, "step %d, the list of profiles: the item in focus" % (self.index + 1))
        self.profile = ["chosen", screens, t, 1]

    def await_profile_move(self, t, screens, before, at, count):
        """After a dpad tap in the list: once the focus the copy's memory holds has
        moved the list is read again. Or once the item in focus stands for another
        profile: with more profiles than the list's four items, a move down from the
        last one scrolls the list, and the focus stays there."""
        view = self.read_list() if PROFILE_LIST in screens else None
        if view is not None and view["focus"] is not None and \
                (view["focus"], view["items"][view["focus"]]["index"]) != self.moving_from:
            self.profile = None
            self.profile_step(t, screens, True)
        elif PROFILE_LIST not in screens and screens != before:
            self.give_up(t, "the list of profiles left during a move")
        elif t - at >= MOVE_WAIT:
            if count >= PRESSES:
                self.give_up(t, "the focus did not move after %d taps" % count)
                return
            self.tap(t, self.moving_button, "step %d, the list of profiles: the focus did not move, again" % (self.index + 1))
            self.profile = ["moving", before, t, count + 1]

    def after_profile(self, t, screens):
        """What follows A on an item of the list."""
        dialog = any(n in screens for n in PROFILE_DIALOGS)
        signed_in = any(PROFILE_TASK in shown for when, shown in self.copy.screen_log if when >= self.profile[2])
        if PROFILE_NAME in screens:
            self.answer_profile_name(t, screens)
        elif dialog and signed_in:
            self.after_signin_at_once(t, screens)
        elif dialog:
            # asked before the list's leaving is read as a profile taken: a dialog is neither outcome
            self.give_up(t, "the list of profiles: a dialog follows (a saved profile that does not load, or a "
                         "drive with no room for a new one)")
        elif PROFILE_LIST not in screens:
            self.note(t, "the list of profiles: no name screen, the list gone: a saved profile of the drive, taken as it "
                      "is" + (" and signed in at once with the account it remembers (the online task screen came after A)"
                              if signed_in else ""))
            self.saved_profile_taken(t, signed_in, "--profile new asked for a new profile (a drive seeded without u/ has "
                                     "none saved)")

    def saved_profile_taken(self, t, signed_in, not_new):
        """The step's end, unless it was to take a new profile."""
        self.profile_taken, self.profile_signed_in, self.profile = ("kept", t), signed_in, None
        if self.profile_want == "new":
            self.give_up(t, not_new)
        else:
            self.index += 1

    def answer_profile_name(self, t, screens):
        """The name screen, for a new profile. When a saved one was asked for, the
        focus was on "create new profile", since the preferences name no profile of
        the drive. B goes back to the title, and the first saved profile is the item
        under the first (profile_list_rebuild's order): so B, START, down and A. Once;
        with no saved profile on the drive there is nothing to move to."""
        if self.profile_name is not None:
            self.give_up(t, "the list of profiles: the name screen follows A on the item named %r, no name taken" % self.profile_name)
        elif self.profile_want != "kept":
            self.note(t, "the list of profiles: the name screen follows: a new profile")
            self.press(t, "start-button", 2, "step %d, the name the game offers: done" % (self.index + 1))
            self.profile = ["named", screens, t, 1]
        elif self.profile_moved or not self.copy.saved_profiles:
            self.give_up(t, "the list of profiles: the name screen follows, so the focus was on \"create new profile\" (%s), "
                         "where --profile kept asked for a saved one, no name taken" % (
                             "again, after the move down" if self.profile_moved else "the drive has no saved profile"))
        else:
            self.note(t, "the list of profiles: the name screen follows, so the focus was on \"create new "
                      "profile\" (the preferences name no profile of the drive)")
            self.press(t, "b-button", 2, "step %d, the name screen: back to the title, no name taken" % (self.index + 1))
            self.profile = ["cancel", screens, t, 1]

    def after_signin_at_once(self, t, screens):
        """The online task screen came between A and a dialog: the game took the
        profile and signed it in at once with the account it remembers
        (profile_list_on_selection, the console's automatic sign-in on:
        online_find_automatic_signin_user), and the dialog is that sign-in's end. A
        plan that goes on to the main menu cannot get there so, for no service
        answers here. The game tries its automatic sign-in once a run
        (g_online_auto_signin_attempted, which nothing clears). So: Cancel on the
        dialog, where its focus starts, START on the title, and the same profile
        again. Now the list of accounts follows (online_open_account_picker), and the
        plan's next step answers it."""
        following = self.steps[self.index + 1] if self.index + 1 < len(self.steps) else None
        if self.profile_want != "new" and following is not None and following[0] == "accounts" and not self.profile_retaken:
            self.profile_auto_dialog = t
            self.note(t, "the list of profiles: the list gone, the online task screen, then a dialog: the "
                      "game signed the profile in at once with the account it remembers, and the sign-in "
                      "ended there; the plan goes on to the main menu: Cancel, and the profile again")
            self.press(t, "a-button", 2, "step %d, the sign-in's dialog: Cancel, where its focus starts" % (self.index + 1))
            self.profile = ["signin-cancel", screens, t, 1]
            return
        if self.profile_want != "new":
            self.note(t, "the list of profiles: the list gone, the online task screen, then a dialog: a saved "
                      "profile taken and signed in at once with the account it remembers; the dialog is the "
                      "sign-in's end")
        self.saved_profile_taken(t, True, "the list of profiles: a saved profile signed in at once; --profile new asked for "
                                 "a new profile")

    def after_profile_name(self, t, screens):
        if PROFILE_NAME not in screens:
            self.profile_taken, self.profile = ("new", t), None
            self.index += 1

    def after_name_cancel(self, t, screens):
        """B on the name screen: the title again, or the list."""
        if PROFILE_LIST in screens:
            self.profile_down(t, screens)
        elif PROFILE_NAME not in screens:
            self.press(t, "start-button", 2, "step %d, the title again" % (self.index + 1))
            self.profile = ["title", screens, t, 1]

    def after_title(self, t, screens):
        """START on the title: the list again, for the item under the first, or after
        an automatic sign-in's Cancel for the same profile."""
        if PROFILE_LIST not in screens:
            return
        if self.profile[0] == "title":
            self.profile_down(t, screens)
        else:
            self.note(t, "the list of profiles again; the profile again")
            self.profile_retaken, self.profile = True, None

    def after_signin_cancel(self, t, screens):
        """Cancel on the automatic sign-in's dialog: the title again, or the list."""
        if any(n in screens for n in PROFILE_DIALOGS):
            return
        if PROFILE_LIST in screens:
            self.note(t, "after Cancel: the list of profiles again; the profile again")
            self.profile_retaken, self.profile = True, None
        elif PROFILE_TITLE in screens:
            self.note(t, "after Cancel: the title")
            self.press(t, "start-button", 2, "step %d, the title again" % (self.index + 1))
            self.profile = ["retitle", screens, t, 1]
        else:
            self.give_up(t, "after Cancel on the sign-in's dialog: %s, neither the title nor the list of profiles" % (
                ", ".join(screens) or "no screen"))

    def profile_down(self, t, screens):
        """The list of profiles with the focus on its first item: one move
        down and A as one tap of the two (menu_pad.c: A goes down at the read
        after the move's), onto the first saved profile."""
        with open(self.pad_file, "a") as f:
            f.write("tap dpad-down a-button\n")
        self.note(t, "tap dpad-down a-button (step %d, the list of profiles: the item under the first)"
                  % (self.index + 1))
        self.profile_moved = True
        self.profile = ["chosen", screens, t, 1]

    def accounts_step(self, t, screens, settled, want, history):
        """("accounts", WANT, "a-button", HOLD): the list of
        accounts (c_gamertag_select_screen), read from the copy's memory
        (AccountList); the focus moved onto the item wanted a checked dpad
        tap at a time, then A, and the plan goes on when the screens
        change, as after a press. WANT None is "Don't sign in", a number N
        the machine's Nth account. The list's focus starts on the account
        the profile taken remembers (focus_signed_in_gamertag), so a
        profile that remembers one of the machine's accounts does not start
        on "Don't sign in". When the list cannot be read: A for "Don't
        sign in", a tap of dpad-down and A for the first account. A copy whose link is down (no network, or no ports
        for it) shows the main menu and no list: the plan goes on there."""
        what, where = "\"Don't sign in\"" if want is None else "account %d" % want, "the list of accounts"
        if self.accounts is not None:
            if PROFILE_ACCOUNTS not in screens:
                self.give_up(t, "the list of accounts left during a move")
                return
            view = self.read_accounts() if self.read_accounts else None
            if self.still_moving(t, self.accounts, self.accounts[2] if view is None or view["focus"] is None else view["focus"], where):
                return
            self.accounts = None
        since = history.get(self.copy.name, {}).get("c_main_menu_screen")
        if want is None and since is not None and t - since >= MENU_SETTLE and "c_main_menu_screen" in screens and \
                PROFILE_ACCOUNTS not in screens:
            self.note(t, "no list of accounts: the main menu came at once, as it does without a network")
            self.index += 1
            return
        if not settled and not self.account_moves or PROFILE_ACCOUNTS not in screens:
            return
        view = self.read_accounts() if self.read_accounts else None
        if view is None or not view["items"] or view["focus"] is None:
            self.note(t, "the list of accounts: not read from the copy's memory")
            if want is None:
                self.press(t, "a-button", 2, "step %d, the list of accounts: \"Don't sign in\", the first item"
                           % (self.index + 1))
            else:
                self.tap(t, "dpad-down a-button", "step %d, the list of accounts: the first account" % (self.index + 1))
            self.pressed = (t, screens, 1)
            return
        text = AccountList.describe(view)
        if not self.account_views or self.account_views[-1][1] != text:
            self.account_views.append((t, text))
            self.note(t, "the list of accounts (the copy's memory): " + text)
        if want is None:
            targets = [i for i, item in enumerate(view["items"]) if item["kind"] == "none"]
        else:
            targets = [i for i, item in enumerate(view["items"]) if item["kind"] == "account"][want - 1:want]
        if not targets:
            self.give_up(t, "the list of accounts has no %s" % what)
        elif targets[0] == view["focus"]:
            self.press(t, "a-button", 2, "step %d, the list of accounts: %s, in focus" % (
                self.index + 1, view["items"][targets[0]]["name"]))
            self.pressed = (t, screens, 1)
            self.account_moves = 0
        elif self.account_moves >= 2 * len(view["items"]) + 2:
            self.give_up(t, "the list of accounts: %d moves and the focus not on %s" % (self.account_moves, what))
        else:
            self.accounts = self.move_towards(t, view["focus"], targets[0], where, what)
            self.account_moves += 1

    def tap(self, t, buttons, why, pad=1):
        """A tap (menu_pad.c): each button down for one of the game's reads
        of the gamepad."""
        which = "" if pad == 1 else "pad %d " % pad
        with open(self.pad_file, "a") as f:
            f.write("%stap %s\n" % (which, buttons))
        self.note(t, "%stap %s (%s)" % (which, buttons, why))

    def guests_step(self, t, screens, history, settled, make):
        """("guests",) and ("make-guests",): see the list of steps. One guest after
        another goes through the phases below. A press that nothing follows is made
        again after CHANGE_WAIT, PRESSES times at most; then the plan stops."""
        home = SIGN_IN_SCREEN if make else LOBBY_SCREEN
        if self.guest is None:
            if home not in screens or not settled:
                return
            self.guest = [0, "next", t, 0]
        phase = {"next": self.guest_starts, "asked": self.guest_picks, "taken": self.guest_waits, "named": self.guest_is_named,
                 "closing": self.guest_closes}[self.guest[1]]
        phase(t, screens, history, settled, make, home)

    def guest_tap(self, t, button, words, phase, presses=1):
        """A press on the guest's own gamepad (guest 0 has pad 2), and the phase after it."""
        guest = self.guest[0]
        self.tap(t, button, "step %d, guest %d: %s" % (self.index + 1, guest + 1, words), guest + 2)
        self.guest = [guest, phase, t, presses]

    def guest_done(self, t, how):
        """The guest is in, or stays out; the next one's turn."""
        guest = self.guest[0]
        self.guests_in.append((t, guest + 1, how))
        self.guest = [guest + 1, "next", t, 0]

    def guest_fails(self, t, how, words):
        guest = self.guest[0]
        self.note(t, "guest %d: %s: the plan stops at step %d" % (guest + 1, words, self.index + 1))
        self.guests_in.append((t, guest + 1, how))
        self.halt()

    def guest_starts(self, t, screens, history, settled, make, home):
        """A guest picks up a gamepad and asks for the list of profiles."""
        guest, count = self.guest[0], self.copy.made_guests if make else self.copy.guests
        if guest >= count:
            if not make:
                history.setdefault(self.copy.name, {})[GUESTS_MARK] = t
                self.note(t, "the guests: %d of %d are in" % (sum(1 for _, _, how in self.guests_in if how == "in"), count))
            self.guest = None
            self.index += 1
        elif home in screens and PROFILE_LIST not in screens and settled:
            with open(self.pad_file, "a") as f:
                f.write("pad %d plug\n" % (guest + 2))
            self.tap(t, "a-button" if make else "start-button", "step %d, %s: guest %d" % (self.index + 1, home, guest + 1), guest + 2)
            self.guest = [guest, "asked", t, 1]

    def guest_picks(self, t, screens, history, settled, make, home):
        """The list is there: a saved profile, or with MAKE a new one."""
        guest, _, at, presses = self.guest
        if PROFILE_LIST not in screens:
            if t - at < CHANGE_WAIT:
                return
            if presses >= PRESSES:
                self.guest_fails(t, "no list of profiles", "no list of profiles after %d presses" % presses)
            else:
                self.guest_tap(t, "a-button" if make else "start-button", "again", "asked", presses + 1)
            return
        if t - self.since < END_SETTLE:
            return
        view = self.read_list() if self.read_list else None
        if view is None:
            if t - at >= GUEST_WAIT:
                self.give_up(t, "guest %d: the list of profiles was not read" % (guest + 1))
            return
        items, focus = view["items"], view["focus"]
        words = ProfileList.describe(view) if items else "no profile to take"
        self.list_views.append((t, "guest %d: %s" % (guest + 1, words)))
        self.note(t, "guest %d, the list of profiles (the copy's memory): %s" % (guest + 1, words))
        wanted = [i for i, item in enumerate(items) if item["index"] is None] if make else []
        if not items:
            self.guest_tap(t, "b-button", "no profile is left for it (the game offers only saved ones that nobody has): it stays out",
                           "closing")
        elif wanted and focus not in (None, wanted[0]):
            self.tap(t, "dpad-up", "step %d, guest %d: towards \"create new profile\"" % (self.index + 1, guest + 1), guest + 2)
            self.since = t
        else:
            self.guest_tap(t, "a-button", "the item in focus" if focus is None else items[focus]["name"], "taken")

    def guest_waits(self, t, screens, history, settled, make, home):
        """Its profile is taken: it comes into the session, or a new one asks for its name."""
        guest, _, at, _ = self.guest
        house = self.read_house() if self.read_house else None
        if make and PROFILE_NAME in screens:
            if t - self.since >= END_SETTLE:
                self.guest_tap(t, "start-button", "the name the game offers", "named")
        elif not make and house is not None and house["local"][guest + 1] and PROFILE_LIST not in screens:
            self.note(t, "guest %d is in: %d machine(s) and %d player(s) in the session, %.0f s after its A" % (
                guest + 1, house["members"] or 0, house["players"] or 0, t - at))
            self.guest_done(t, "in")
        elif any(d in screens for d in PROFILE_DIALOGS):
            self.guest_fails(t, "a dialog", "a dialog follows its A")
        elif t - at >= GUEST_WAIT:
            self.guest_fails(t, "not in after its profile", "not in %d s after its A (%s)" % (GUEST_WAIT, ", ".join(screens)))

    def guest_is_named(self, t, screens, history, settled, make, home):
        """The new profile's edit menu comes up, and is closed."""
        guest, _, at, presses = self.guest
        if EDIT_SCREEN in screens:
            if t - self.since >= END_SETTLE:
                self.guest_tap(t, "b-button", "its new profile's edit menu, closed", "closing")
        elif t - at >= CHANGE_WAIT:
            if presses >= PRESSES:
                self.give_up(t, "guest %d: no edit menu after its name" % (guest + 1))
            else:
                self.guest_tap(t, "start-button", "the name, again", "named", presses + 1)

    def guest_closes(self, t, screens, history, settled, make, home):
        """Back on the screen it came from."""
        _, _, at, presses = self.guest
        if home in screens and PROFILE_LIST not in screens and EDIT_SCREEN not in screens and settled:
            self.guest_done(t, "made" if make else "no profile left")
        elif t - at >= CHANGE_WAIT and presses < PRESSES:
            self.guest_tap(t, "b-button", "B again", "closing", presses + 1)

    def in_game_step(self, t, screens, history, seconds):
        """("in-game", SECONDS): the copy has been in the game
        for SECONDS: its session's owner state is 3 (the in-game state,
        which Session reads) and it shows no screen (the lobby stays up
        while the map loads). When the results come up first (the game
        ended by its own rules), the step ends there and a host's end-game
        step after it is left out."""
        seen = history.get(self.copy.name, {})
        if self.game_since is not None and RESULTS_SCREEN in screens and (SESSION_MARK % SESSION_POST_GAME) in seen:
            # the game's own end (its score or its time limit) came before SECONDS were over: the
            # host's end-game step, when it is the next one, has nothing left to do
            self.note(t, "the results are shown after %.0f s in the game: the game has ended by itself"
                      % (seen[SESSION_MARK % SESSION_POST_GAME] - self.game_since))
            self.game_since = None
            self.index += 2 if self.steps[self.index + 1:self.index + 2] == [("end-game",)] else 1
            return
        began = seen.get(SESSION_MARK % SESSION_IN_GAME)
        if began is None or screens:
            return
        began = max(began, self.since)
        if self.game_since != began:
            self.game_since = began
            self.note(t, "in the game since %.1f s (the session's owner state %d, no screen shown)"
                      % (began, SESSION_IN_GAME))
        if t - began >= seconds:
            if seconds:
                self.note(t, "in the game for %d s" % seconds)
            self.game_since = None
            self.index += 1

    def fight_step(self, t, screens, history):
        """("fight",): the copy's player walks to the others and
        fights them (menu_fight.py's Fighter, which the runner's own thread
        for the copy moves on each frame) until the game ends by its rules:
        the score to win, or the time limit. The fighter presses nothing
        once the game's own state says the round is over. The step ends
        with the results shown and the session's owner state 4; nobody
        opens a pause screen."""
        seen = history.get(self.copy.name, {})
        fighter = self.copy.fighter
        if RESULTS_SCREEN in screens and (SESSION_MARK % SESSION_POST_GAME) in seen and self.game_since is not None:
            fighter.stop(t)
            game = fighter.games[-1]
            self.note(t, "the results are shown after %.0f s in the game: %s" % (
                seen[SESSION_MARK % SESSION_POST_GAME] - self.game_since, game["ended"] or "its end was not read"))
            self.game_since = None
            self.index += 1
            return
        if (SESSION_MARK % SESSION_IN_GAME) not in seen or screens:
            return
        if self.game_since is None:
            self.game_since = max(seen[SESSION_MARK % SESSION_IN_GAME], self.since)
            self.note(t, "in the game since %.1f s (the session's owner state %d, no screen shown): the fight"
                      % (self.game_since, SESSION_IN_GAME))
            fighter.begin(t)

    def start_if_leader_step(self, t, screens, history, seconds, settled):
        """("start-if-leader", SECONDS): in the lobby a game came
        back to, on a copy that may or may not lead the session (one that
        stayed when the host quit). The copy whose memory says it leads
        (Session: network_session_manager_is_leader's test) taps A on the lobby's first item
        SECONDS after the lobby came back, which starts the next game, as
        the first host's plan does; any other copy waits. The step ends on
        every copy with the session in the game."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        if (SESSION_MARK % SESSION_IN_GAME) in seen:
            self.note(t, "the next game (the session's owner state %d since %.1f s), %s" % (
                SESSION_IN_GAME, seen[SESSION_MARK % SESSION_IN_GAME],
                "started by this copy" if self.starting else "started by the session's leader"))
            self.starting = None
            self.index += 1
            return
        if LOBBY_SCREEN not in screens or RESULTS_SCREEN in screens or DIALOG_SCREEN in screens or not settled or \
                (SESSION_MARK % SESSION_PRE_GAME) not in seen or \
                t - max(seen[SESSION_MARK % SESSION_PRE_GAME], seen.get(LOBBY_SCREEN, t)) < seconds:
            return
        if SESSION_LEADS not in seen:
            if self.starting is None:
                self.note(t, "this copy does not lead the session (its memory): it waits for the leader's start")
                self.starting = False
            return
        if not self.starting:
            self.starting = [t, 1]
            self.note(t, "this copy leads the session since %.1f s (its memory)" % seen[SESSION_LEADS])
            self.tap(t, "a-button", "step %d, on %s: the lobby's first item, start the game" % (n, ", ".join(screens)))
        elif t - self.starting[0] >= CHANGE_WAIT * 2:
            if self.starting[1] >= 3:
                self.give_up(t, "no game after %d taps of A on the lobby's first item" % self.starting[1])
                return
            self.tap(t, "a-button", "step %d: the lobby's first item again" % n)
            self.starting = [t, self.starting[1] + 1]

    def end_game_step(self, t, screens, history=None, quit=False, if_leader=False):
        """("end-game",): the session's leader ends the game for
        everyone, as a player does: START opens the multiplayer pause
        screen (window_manager_handle_multiplayer_event), whose list has
        the end game item for the leader (c_mp_pause_game_list's
        constructor: network_session_manager_is_leader, and the game may end); A on it asks
        with choice dialog 0xaf (mp_pause_game_list_choose_end_game), whose
        first choice calls session_party_request_game_end. The list and the dialog are
        read from the copy's memory (PauseList, ChoiceDialog) and the focus
        is moved a checked tap at a time; A goes only with the focus on the
        item wanted, and only on that dialog. What cannot be read stops
        the plan: the pause list's first item quits the game.

        ("quit-game",), with QUIT: the same way with the list's first
        item, quit (mp_pause_game_list_choose_quit), on any copy. Its
        dialog is one of DIALOG_QUIT, whose first choice is
        mp_pause_game_quit_confirmed. The step then waits until the copy's
        session is no longer in the game and notes what the copy shows.

        ("end-if-leader",), with IF_LEADER: the first way on a copy that
        may or may not lead the session. A pause list with no end game
        item says it does not: B closes the pause screen, and the step
        ends. So does it when the game has ended meanwhile."""
        item = (PAUSE_QUIT, "quit") if quit else (PAUSE_END_GAME, "end game")
        if if_leader and history is not None and (self.ending is None or self.ending[0] == "start") and \
                self.game_is_over(t, screens, history):
            return
        if self.ending is None:
            self.ending = ["start", t, 0]
        phase = self.ending[0]
        if phase == "start":
            self.open_pause_screen(t, screens)
        elif phase in ("list", "dialog"):
            self.choose_the_end(t, screens, item, quit, if_leader)
        elif phase == "chosen":
            self.await_end_dialog(t, screens, item[1])
        elif phase == "confirmed":
            self.await_end_confirmed(t, screens, quit)
        elif phase == "closing":
            self.close_pause_screen(t, screens)
        elif phase == "gone":
            self.await_quit(t, screens, history)

    def end_goes_on(self, t, phase, count=0):
        """The step's next phase, with no move of a focus under way."""
        self.ending, self.end_move = [phase, t, count], None

    def end_is_done(self):
        self.ending = self.end_move = None
        self.index += 1

    def game_is_over(self, t, screens, history):
        """("end-if-leader",): the game has ended meanwhile, so there is nothing
        to end and the step is done."""
        seen = history.get(self.copy.name, {})
        if (SESSION_MARK % SESSION_IN_GAME) in seen or PAUSE_SCREEN in screens or DIALOG_SCREEN in screens:
            return False
        state = session_state(seen)
        self.note(t, "the game has ended (the session's owner state: %s): nothing to end" % (
            "not read" if state is None else Session.describe(state)))
        self.end_is_done()
        return True

    def open_pause_screen(self, t, screens):
        _, at, count = self.ending
        if DIALOG_SCREEN in screens:
            self.end_goes_on(t, "dialog")
        elif PAUSE_SCREEN in screens:
            self.note(t, "the pause screen is shown (%s)" % PAUSE_SCREEN)
            self.end_goes_on(t, "list")
        elif RESULTS_SCREEN in screens:
            self.note(t, "the results are shown: the game has ended by itself")
            self.end_is_done()
        elif not screens and (count == 0 or t - at >= END_WAIT):
            if count >= PRESSES:
                self.give_up(t, "no pause screen after %d taps of START" % count)
                return
            self.tap(t, "start-button", "step %d: the pause screen%s" % (self.index + 1, ", again" if count else ""))
            self.end_goes_on(t, "start", count + 1)

    def choose_the_end(self, t, screens, item, quit, if_leader):
        """The pause list's item, then the dialog's first choice: the focus moved
        onto it, and A."""
        phase, at, _ = self.ending
        in_list = phase == "list"
        what = "the pause list" if in_list else "the dialog"
        if in_list and DIALOG_SCREEN in screens:
            self.end_goes_on(t, "dialog")
            return
        if (PAUSE_SCREEN if in_list else DIALOG_SCREEN) not in screens:
            if t - at < END_SETTLE:
                return
            self.end_tries += 1
            if self.end_tries > 3:
                self.give_up(t, "%s left before its choice, %d times" % (what, self.end_tries))
                return
            self.note(t, "%s left before its choice: from START again" % what)
            self.end_goes_on(t, "start")
            return
        if self.end_move is None and t - self.since < END_SETTLE:
            return
        read = self.read_pause if in_list else self.read_choice
        view = self.end_view(t, read, PauseList if in_list else ChoiceDialog, what, at)
        if view is None:
            return
        # (another place, or, of a list that scrolled, another item there)
        focus = (view["focus"], view["items"][view["focus"]].get("item"))
        if self.end_move is not None:
            if self.still_moving(t, self.end_move, focus, what):
                return
            self.end_move = None
        target, wanted = self.pause_target(t, view, item, quit, if_leader) if in_list else self.dialog_target(t, view, quit)
        if target is None:
            return
        if target == view["focus"]:
            self.tap(t, "a-button", "step %d, %s: %s, in focus" % (self.index + 1, what, wanted))
            self.end_goes_on(t, "chosen" if in_list else "confirmed", 1)
            self.end_moves = 0
        elif self.end_moves >= 2 * len(view["items"]) + 6:
            self.give_up(t, "%s: %d moves and the focus not on %s" % (what, self.end_moves, wanted))
        else:
            self.end_move = self.move_towards(t, view["focus"], target, what, wanted, focus)
            self.end_moves += 1

    def end_view(self, t, read, reader, what, at):
        """The pause list or a dialog as the copy's memory holds it, noted when it
        changed; None, and after CHANGE_WAIT from AT the plan's end, when it
        cannot be read."""
        view = read() if read else None
        if view is None or not view["items"] or view["focus"] is None:
            if t - at >= CHANGE_WAIT:
                self.give_up(t, "%s was not read from the copy's memory in %d s (no press is made in a game on a list not read)"
                             % (what, CHANGE_WAIT))
            return None
        text = reader.describe(view)
        if not self.end_views or self.end_views[-1][1] != text:
            self.end_views.append((t, text))
            self.note(t, "%s (the copy's memory): %s" % (what, text))
        return view

    def pause_target(self, t, view, item, quit, if_leader):
        """(the position of the item in the pause list, its name), or (None, None)
        when it has none: what follows is done here."""
        number, name = item
        targets = [i for i, one in enumerate(view["items"]) if one["item"] == number]
        if targets:
            return targets[0], name
        if view["data"] > len(view["items"]):
            return len(view["items"]), name         # more items than the list shows: down, to scroll
        if if_leader:
            self.note(t, "the pause list has no end game item: this copy does not lead the session")
            self.tap(t, "b-button", "step %d, the pause list: B closes it, nothing chosen" % (self.index + 1))
            self.end_goes_on(t, "closing", 1)
        else:
            self.give_up(t, "the pause list has no %s item%s" % (
                name, "" if quit else " (the copy does not lead the session, or the game may not end)"))
        return None, None

    def dialog_target(self, t, view, quit):
        """The same for the first choice of the dialog, which has to be the one
        that was asked for."""
        if view["number"] not in (DIALOG_QUIT if quit else (DIALOG_END_GAME,)):
            self.give_up(t, "the dialog is 0x%x, not %s" % (
                view["number"], "one of the quit's questions" if quit else "the end of the game's (0x%x)" % DIALOG_END_GAME))
            return None, None
        self.end_dialog = view["number"]
        targets = [i for i, one in enumerate(view["items"]) if one["choice"] == 0]
        if not targets:
            self.give_up(t, "the dialog has no first choice")
            return None, None
        return targets[0], "the first choice (%s)" % ("quit the game" if quit else "end the game")

    def await_end_dialog(self, t, screens, name):
        if DIALOG_SCREEN in screens:
            self.end_goes_on(t, "dialog")
        elif t - self.ending[1] >= CHANGE_WAIT / 2:
            self.end_tries += 1
            if self.end_tries > 3:
                self.give_up(t, "no dialog after A on the %s item, %d times" % (name, self.end_tries))
                return
            self.note(t, "no dialog after A on the %s item: again" % name)
            self.end_goes_on(t, "list" if PAUSE_SCREEN in screens else "start")

    def await_end_confirmed(self, t, screens, quit):
        if DIALOG_SCREEN not in screens:
            self.end_tries = 0
            if quit:
                self.quit_asked.append((t, self.end_dialog))
                self.note(t, "the dialog is gone: the quit is confirmed (mp_pause_game_quit_confirmed)")
                self.end_goes_on(t, "gone")
            else:
                self.end_asked.append(t)
                self.note(t, "the dialog is gone: the game's end is asked (session_party_request_game_end)")
                self.end_is_done()
        elif t - self.ending[1] >= CHANGE_WAIT / 2:
            self.end_tries += 1
            if self.end_tries > 3:
                self.give_up(t, "the dialog stays after A on its first choice, %d times" % self.end_tries)
                return
            self.end_goes_on(t, "dialog")

    def close_pause_screen(self, t, screens):
        _, at, count = self.ending
        if PAUSE_SCREEN not in screens:
            self.end_is_done()
        elif t - at >= CHANGE_WAIT / 2:
            if count >= 3:
                self.give_up(t, "the pause screen stays after %d taps of B" % count)
                return
            self.tap(t, "b-button", "step %d, the pause list: B again" % (self.index + 1))
            self.end_goes_on(t, "closing", count + 1)

    def await_quit(self, t, screens, history):
        """After the quit: the copy's session out of the in-game state, and a
        screen shown."""
        seen = history.get(self.copy.name, {}) if history is not None else {}
        state = session_state(seen)
        if state not in (None, SESSION_IN_GAME) and screens and PAUSE_SCREEN not in screens or \
                t - self.ending[1] >= CHANGE_WAIT * 2:
            self.note(t, "%s: the session's owner state is %s; screens: %s" % (
                "after the quit" if state != SESSION_IN_GAME else "still in the game %d s after the quit" % (CHANGE_WAIT * 2),
                "not read" if state is None else Session.describe(state), ", ".join(screens) or "none"))
            seen["=left"] = t
            self.end_is_done()

    def results_step(self, t, screens, history, seconds, any_machine=False):
        """("results", SECONDS): the post-game statistics screen
        (c_postgame_statistics_screen) shown for SECONDS, then a tap of B.
        For the session's leader B there is the way back to the lobby
        (handle_back: network_session_manager_is_leader, then session_party_return_to_lobby); for any other
        machine it asks whether to leave the game, so only a host's plan
        has this step. The step ends with the lobby shown again and the
        session's owner state 1.

        ("results-any", SECONDS), with ANY_MACHINE: the same on a machine
        that may or may not lead the session (a copy that stays when the
        host quits a running game). When the dialog that asks whether to
        leave follows the B, the machine does not lead: the dialog is read
        from the copy's memory, which must be dialog 0x98, and answered
        with B, its second choice; the step then waits for the leader's
        way back to the lobby and taps nothing more."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        lobby = RESULTS_SCREEN not in screens and LOBBY_SCREEN in screens and (SESSION_MARK % SESSION_PRE_GAME) in seen
        if self.results is None:
            if any_machine and lobby:
                self.note(t, "the lobby again before this copy's B (%s, the session's owner state %d since %.1f s): "
                          "the session's leader went back" % (LOBBY_SCREEN, SESSION_PRE_GAME,
                                                              seen[SESSION_MARK % SESSION_PRE_GAME]))
                self.results_since = None
                self.index += 1
                return
            first = seen.get(RESULTS_SCREEN)
            if first is None:
                return
            if self.results_since != first:
                self.results_since = first
                self.note(t, "the results screen (%s) since %.1f s" % (RESULTS_SCREEN, first))
            if t - first >= seconds and (SESSION_MARK % SESSION_POST_GAME) in seen and DIALOG_SCREEN not in screens:
                self.tap(t, "b-button", "step %d, the results: %s" % (
                    n, "B (the lobby for the session's leader; any other machine is asked whether to leave)"
                    if any_machine else "back to the lobby (the session's leader)"))
                self.results = [t, 1]
            return
        at, count = self.results
        if lobby:
            self.note(t, "the lobby again (%s, the session's owner state %d since %.1f s)"
                      % (LOBBY_SCREEN, SESSION_PRE_GAME, seen[SESSION_MARK % SESSION_PRE_GAME]))
            self.results = None
            self.results_asked = None
            self.results_since = None
            self.index += 1
        elif any_machine and DIALOG_SCREEN in screens:
            # this machine does not lead the session: the dialog asks whether to leave. B is its second choice
            if self.results_asked is None:
                view = self.read_choice() if self.read_choice else None
                if view is None or not view["items"] or view["focus"] is None:
                    if t - at >= CHANGE_WAIT:
                        self.give_up(t, "the dialog was not read from the copy's memory in %d s" % CHANGE_WAIT)
                    return
                text = ChoiceDialog.describe(view)
                self.end_views.append((t, text))
                self.note(t, "the dialog (the copy's memory): " + text)
                if view["number"] != DIALOG_LEAVE:
                    self.give_up(t, "the dialog is 0x%x, not the results' question (0x%x)" % (view["number"], DIALOG_LEAVE))
                    return
                self.tap(t, "b-button", "step %d, the dialog: B, its second choice (this copy does not lead the "
                         "session, and stays)" % n)
                self.results_asked = [t, 1]
            elif t - self.results_asked[0] >= CHANGE_WAIT / 2:
                if self.results_asked[1] >= 3:
                    self.give_up(t, "the dialog stays after %d taps of B" % self.results_asked[1])
                    return
                self.tap(t, "b-button", "step %d, the dialog: B again" % n)
                self.results_asked = [t, self.results_asked[1] + 1]
        elif self.results_asked is not None:
            if self.results_asked[1]:
                self.note(t, "the dialog is gone: this copy waits for the leader's way back to the lobby")
                self.results_asked = [t, 0]
        elif RESULTS_SCREEN in screens and (SESSION_MARK % SESSION_POST_GAME) in seen and t - at >= CHANGE_WAIT:
            if count >= 3:
                self.give_up(t, "the results stay after %d taps of B" % count)
                return
            self.tap(t, "b-button", "step %d, the results: B again" % n)
            self.results = [t, count + 1]

    def pause_look_step(self, t, screens, history, seconds):
        """("pause-look", SECONDS): what the copy's pause list
        holds. In the game (owner state 3, no screen) for SECONDS more: a
        tap of START, the pause list read from the copy's memory and
        noted, then a tap of B, which closes the pause screen and chooses
        nothing (c_mp_pause_game_list_item::handle_event). The step ends with no
        screen shown again; when the game ends meanwhile, it ends there."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        if (SESSION_MARK % SESSION_IN_GAME) not in seen:
            if self.look is not None or (SESSION_MARK % SESSION_POST_GAME) in seen:
                self.note(t, "the game is over: the pause list's look ends (step %d)" % n)
                self.look = None
                self.index += 1
            return
        if self.look is None:
            if screens:
                return
            self.look = ["wait", max(seen[SESSION_MARK % SESSION_IN_GAME], self.since), 0]
        phase, at, count = self.look
        if phase == "wait":
            if not screens and t - at >= seconds:
                self.tap(t, "start-button", "step %d: the pause screen, for a look" % n)
                self.look = ["opening", t, 1]
        elif phase == "opening":
            if PAUSE_SCREEN in screens:
                self.look = ["shown", t, 0]
            elif t - at >= END_WAIT:
                if count >= 3:
                    self.note(t, "no pause screen after %d taps of START: the look is left out (step %d)" % (count, n))
                    self.look = None
                    self.index += 1
                    return
                self.tap(t, "start-button", "step %d: the pause screen, again" % n)
                self.look = ["opening", t, count + 1]
        elif phase == "shown":
            if PAUSE_SCREEN not in screens:
                self.note(t, "the pause screen closed by itself (step %d)" % n)
                self.look = None
                self.index += 1
                return
            if t - self.since < END_SETTLE:
                return
            view = self.read_pause() if self.read_pause else None
            if view is None or not view["items"]:
                if t - at < CHANGE_WAIT / 2:
                    return
                self.note(t, "the pause list was not read from the copy's memory")
            else:
                text = PauseList.describe(view)
                self.end_views.append((t, text))
                self.note(t, "the pause list (the copy's memory): %s%s" % (
                    text, "" if any(i["item"] == PAUSE_END_GAME for i in view["items"])
                    else "; no end game item"))
            self.tap(t, "b-button", "step %d, the pause screen: close, nothing chosen" % n)
            self.look = ["closing", t, 1]
        elif phase == "closing":
            if PAUSE_SCREEN not in screens:
                self.note(t, "the pause screen is closed")
                self.look = None
                self.index += 1
            elif t - at >= END_WAIT:
                if count >= 3:
                    self.give_up(t, "the pause screen stays after %d taps of B" % count)
                    return
                self.tap(t, "b-button", "step %d, the pause screen: close, again" % n)
                self.look = ["closing", t, count + 1]

    def leave_results_step(self, t, screens, history, seconds):
        """("leave-results", SECONDS): a machine that does not
        lead the session leaves from the results. B on the post-game
        statistics screen asks such a machine whether to leave (handle_back:
        choice dialog 0x98, whose first choice is postgame_on_leave_confirmed:
        session_lobby_leave_both). The dialog is read from the copy's memory
        (ChoiceDialog) and must be that one; the focus is moved onto its
        first choice a checked tap at a time, then A. The step ends when
        the session's owner state is no longer the post-game state and
        the results are gone."""
        seen = history.get(self.copy.name, {})
        post_game = (SESSION_MARK % SESSION_POST_GAME) in seen
        if self.leaving is None:
            first = seen.get(RESULTS_SCREEN)
            if first is not None and post_game and t - first >= seconds and DIALOG_SCREEN not in screens:
                self.tap(t, "b-button", "step %d, the results: leave (a machine that does not lead is asked first)" % (self.index + 1))
                self.leaving = ["asked", t, 1]
            return
        phase, at, count = self.leaving
        if phase == "asked" and DIALOG_SCREEN not in screens:
            if t - at < CHANGE_WAIT / 2:
                return
            if count >= 3 or RESULTS_SCREEN not in screens or not post_game:
                self.give_up(t, "no dialog after B on the results")
                return
            self.tap(t, "b-button", "step %d, the results: leave, again" % (self.index + 1))
            self.leaving = ["asked", t, count + 1]
        elif phase == "asked":
            self.answer_leaving(t, at)
        elif not post_game and RESULTS_SCREEN not in screens and DIALOG_SCREEN not in screens:
            state = session_state(seen)
            self.note(t, "left: the session's owner state is %s; screens: %s" % (
                "not read" if state is None else Session.describe(state), ", ".join(screens) or "none"))
            seen["=left"] = t
            self.leaving = None
            self.index += 1
        elif t - at >= CHANGE_WAIT * 2:
            self.give_up(t, "the copy is still in the post-game state %d s after the first choice" % (CHANGE_WAIT * 2))

    def answer_leaving(self, t, at):
        """The first choice of the question whether to leave, asked for AT."""
        if self.leave_move is None and t - self.since < END_SETTLE:
            return
        view = self.end_view(t, self.read_choice, ChoiceDialog, "the dialog", at)
        if view is None:
            return
        if view["number"] != DIALOG_LEAVE:
            self.give_up(t, "the dialog is 0x%x, not the results' question (0x%x)" % (view["number"], DIALOG_LEAVE))
            return
        if self.leave_move is not None:
            if self.still_moving(t, self.leave_move, view["focus"], "the dialog"):
                return
            self.leave_move = None
        targets = [i for i, item in enumerate(view["items"]) if item["choice"] == 0]
        if not targets:
            self.give_up(t, "the dialog has no first choice")
        elif targets[0] == view["focus"]:
            self.tap(t, "a-button", "step %d, the dialog: the first choice (leave), in focus" % (self.index + 1))
            self.leaving = ["confirmed", t, 1]
        else:
            self.leave_move = self.move_towards(t, view["focus"], targets[0], "the dialog", "the first choice (leave)")

    def review_step(self, t, screens, history, seconds, settled):
        """("review", SECONDS): the lobby's review of the last
        game's results. In the lobby a signed-in player's white button
        opens the post-game statistics again as screen 0xb9
        (c_session_lobby_screen::handle_event, button 5: postgame_lobby_show_last_game_results, when the
        results have players), and B there closes it and nothing else
        (handle_back, the flag at RESULTS_REVIEW). B is tapped only on a
        results screen read to be that review: on the game's own results
        B takes a leader's session to the lobby and asks any other
        machine whether to leave."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        in_lobby = LOBBY_SCREEN in screens and (SESSION_MARK % SESSION_PRE_GAME) in seen
        if self.review is None:
            if not in_lobby or RESULTS_SCREEN in screens or not settled:
                return
            self.tap(t, "white-button", "step %d, the lobby: the last game's results again" % n)
            self.review = ["opening", t, 1]
            return
        phase, at, count = self.review
        if phase == "opening":
            if RESULTS_SCREEN in screens:
                kind = self.read_review() if self.read_review else None
                if kind is not True:
                    self.note(t, "the results screen after the white button is not read as the lobby's review "
                              "(%s): the plan stops at step %d, B not pressed" % (kind, n))
                    self.halt()
                    return
                self.note(t, "the results screen again, as the lobby's review (its flag at +0x%x set)" % RESULTS_REVIEW)
                self.review = ["shown", t, 0]
            elif t - at >= CHANGE_WAIT / 2:
                if count >= 3:
                    self.give_up(t, "no results screen after %d taps of the white button" % count)
                    return
                self.tap(t, "white-button", "step %d, the lobby: again" % n)
                self.review = ["opening", t, count + 1]
            return
        if phase == "shown":
            if t - at < seconds:
                return
            if RESULTS_SCREEN not in screens or (self.read_review() if self.read_review else None) is not True:
                self.note(t, "the review left by itself: the plan stops at step %d, B not pressed" % n)
                self.halt()
                return
            self.tap(t, "b-button", "step %d, the review: close" % n)
            self.review = ["closing", t, 1]
            return
        if phase == "closing":
            if RESULTS_SCREEN not in screens and in_lobby:
                self.note(t, "the review closed: the lobby again (the session's owner state %d since %.1f s)"
                          % (SESSION_PRE_GAME, seen[SESSION_MARK % SESSION_PRE_GAME]))
                self.review = None
                self.index += 1
            elif t - at >= CHANGE_WAIT:
                if count >= 3 or (self.read_review() if self.read_review else None) is not True:
                    self.give_up(t, "the review stays after B")
                    return
                self.tap(t, "b-button", "step %d, the review: close, again" % n)
                self.review = ["closing", t, count + 1]

    def menu_step(self, t, screens, history, target, settled):
        main = "c_main_menu_screen"
        others = [name for name, _ in MENU_RESULTS]
        if self.menu is None:
            self.menu = ["wait", None, 0]
        phase, before, at = self.menu
        if phase == "wait":
            since = history.get(self.copy.name, {}).get(main)
            if since is None or t - since < MENU_SETTLE or not settled or any(o in screens for o in others):
                return
            if self.focus != target:
                down = self.focus < target
                self.press(t, "dpad-down" if down else "dpad-up", None,
                           "main menu, from item %d to %d" % (self.focus, target))
                self.focus += 1 if down else -1
                self.wait_until = t + MENU_MOVE_WAIT
            else:
                self.press(t, "a-button", 2, "main menu, item %d" % target)
                self.menu = ["chosen", screens, t]
        elif phase == "chosen":
            if screens == before:
                if t - at >= CHANGE_WAIT:
                    self.press(t, "a-button", 2, "main menu again, item %d" % target)
                    self.menu = ["chosen", screens, t]
                return
            if not settled:
                return
            if "c_dialog_ok_screen" in screens and "c_dialog_ok_screen" not in before:
                # "we could not detect a network connection": taken, and the item again, which stays in focus
                self.press(t, "a-button", 2, "main menu, item %d: a message came, taken; and the item again" % target)
                self.menu = ["back", screens, t]
                return
            chosen = None
            for name, item in MENU_RESULTS:
                if name in screens and name not in before:
                    chosen = item if item is not None else (target if target in (2, 3) else 2)
            if chosen == target:
                self.note(t, "main menu: item %d chosen" % target)
                self.menu = None
                self.index += 1
                return
            self.tries += 1
            if self.tries > 3:
                self.note(t, "main menu: item %s chosen in place of %d three times: the plan stops" % (chosen, target))
                self.halt()
                return
            self.focus = chosen if chosen is not None else 0
            self.press(t, "b-button", 2, "main menu: item %s chosen in place of %d, back" % (chosen, target))
            self.menu = ["back", screens, t]
        elif phase == "back":
            if screens == before and t - at >= CHANGE_WAIT:
                self.press(t, "a-button" if "c_dialog_ok_screen" in screens else "b-button", 2, "back again")
                self.menu = ["back", screens, t]
            elif screens != before and settled and not any(o in screens for o in others):
                self.menu = ["wait", None, 0]

    def join_step(self, t, screens, history, browser, settled):
        lobby = "c_session_lobby_screen"
        if self.join is None:
            if not settled or browser not in screens or lobby in screens:
                return
            # one tap of the two (menu_pad.c): A goes down at the read after the move's, so the
            # browser's list has no time to change in between (with two taps, three
            # reads apart, the focus was often back on the first item when A came)
            with open(self.pad_file, "a") as f:
                f.write("tap dpad-down a-button\n")
            self.join_tries += 1
            self.note(t, "tap dpad-down a-button (join %d: the game under the first item)" % self.join_tries)
            self.join = ["sent", screens, t]
            return
        phase, before, at = self.join
        if phase == "sent":
            if screens == before or not settled:
                if t - at >= CHANGE_WAIT * 2:
                    self.join_windows.append((at, t, "no change"))
                    self.join = None          # nothing came of it: again
                return
            if lobby not in screens:
                if "c_dialog_ok_screen" in screens and "c_main_menu_screen" in screens:
                    # the join failed: the game went back to the main menu with a message
                    self.join_failures += 1
                    self.join_windows.append((at, t, "failed"))
                    if self.join_failures >= self.failures_allowed:
                        self.note(t, "join %d failed (a message on the main menu), failure %d: the plan stops"
                                  % (self.join_tries, self.join_failures))
                        self.join_ended = t
                        self.halt()
                        return
                    self.note(t, "join %d failed: a message on the main menu" % self.join_tries)
                    self.press(t, "a-button", 2, "the message: OK")
                    self.join = ["failed", screens, t]
                return
            created = [lt for lt, line in list(self.copy.lines)
                       if lt >= at - 1 and "port online: call XNetCreateKey " in line]
            if not created:
                self.join_windows.append((at, t, "joined"))
                self.note(t, "join %d: in a lobby, with no key made: joined" % self.join_tries)
                history.setdefault(self.copy.name, {}).setdefault("=joined", t)
                self.join_ended = t
                self.join = None
                self.index += 1
                return
            self.join_windows.append((at, t, "a game of its own"))
            if self.join_tries >= JOIN_TRIES:
                self.note(t, "join %d: a game of its own (a key made at %.1f s) %d times: the plan stops"
                          % (self.join_tries, created[0], self.join_tries))
                self.join_ended = t
                self.halt()
                return
            self.note(t, "join %d: a game of its own (a key made at %.1f s): the game found had left the list"
                      % (self.join_tries, created[0]))
            self.press(t, "b-button", 2, "out of the lobby, back to the browser")
            self.join = ["back", screens, t]
        elif phase == "back":
            if browser in screens and lobby not in screens and settled:
                self.join = None
            elif t - at >= CHANGE_WAIT:
                self.press(t, "b-button", 2, "back again (%s)" % (", ".join(screens) or "none"))
                self.join = ["back", screens, t]
        elif phase == "failed":
            if "c_dialog_ok_screen" in screens:
                if t - at >= CHANGE_WAIT:
                    self.press(t, "a-button", 2, "the message: OK again")
                    self.join = ["failed", screens, t]
            elif "c_main_menu_screen" in screens and settled:
                # the main menu's choice again (its focus stays on the item chosen last), then the
                # plan's steps from there to the browser, and this join again
                self.join = None
                self.focus = 3
                self.index = max(i for i in range(self.index) if self.steps[i][0] == "menu")
                self.note(t, "the main menu again: system link, then join %d" % (self.join_tries + 1))

    def done(self):
        return self.index >= len(self.steps)
