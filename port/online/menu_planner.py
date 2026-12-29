"""Run a plan from menu_plans.py on one copy of the game.

Start with Planner.step. It uses the screens and lists from menu_screens.py
to decide when to send commands to menu_pad.c. It calls a step here or in
ProfileSteps, GuestSteps or EndSteps. The Guests thread controls the extra
gamepads during play."""
import os
import random
import threading
import time

from menu_end_steps import EndSteps
from menu_guest_steps import GuestSteps
from menu_plans import (CHANGE_WAIT, GAME_SECONDS, JOIN_FAILURES, JOIN_TRIES, MENU_CHOICE_RETRIES, MENU_MOVE_WAIT,
                        MENU_RESULTS, MENU_SETTLE, MOVE_WAIT, OK_DIALOG, PRESSES, PRESS_HOLD_SECONDS,
                        SCREEN_OF_THE_MAIN_MENU, SETTLE, SIGN_IN_SCREEN, SPLIT_SCREEN, SYSTEM_LINK)
from menu_profile_steps import ProfileSteps
from menu_screens import (DIALOG_SCREEN, LOBBY_SCREEN, RESULTS_SCREEN, SESSION_IN_GAME, SESSION_LEADS,
                          SESSION_MARK, SESSION_POST_GAME, SESSION_PRE_GAME)


GUEST_STEER_READS = 45
LOBBY_START_TAPS = 3


class Guests(threading.Thread):
    """The guests' play in a map. Each guest's gamepad gets a steer line
    (menu_pad.c) about once a second while the copy is in the game with
    no screen up. The thread sends no new commands during end-game,
    end-if-leader, quit-game or pause-look. During a fight it sends them
    only while the fight is under way. The last command can still be active.
    Each guest runs, turns, and in turn jumps,
    shoots, throws a grenade and strikes, each guest at other times. X stays
    up: at a betrayal prompt it would ask the game to boot the betrayer's
    machine. What the players do is not aimed at anything; it is there so that
    the session carries every player's moves."""

    ACTS = ((), ("right-trigger",), ("a-button",), ("right-trigger",), ("left-trigger",), (), ("b-button",),
            ("a-button", "right-trigger"))

    def __init__(self, copy, playing, seed):
        super().__init__(daemon=True)
        self.copy, self.playing, self.seed = copy, playing, seed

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
                text += "pad %d steer %d%s left %.2f %.2f right %.2f 0\n" % (
                    k + 2, GUEST_STEER_READS, "".join(" " + b for b in act),
                    chance.uniform(-0.4, 0.4), chance.choice((1.0, 1.0, 1.0, -0.6)),
                    chance.uniform(-0.5, 0.5))
            with open(self.copy.planner.pad_file, "a") as f:
                f.write(text)
            turn += 1
            time.sleep(chance.uniform(0.7, 1.2))


class Planner(ProfileSteps, GuestSteps, EndSteps):
    """Follows one copy's plan, a step at a time, from its screens. The steps in the
    menus and in a game are here; the others are in the three classes it is made of."""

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
        self.since = None          # when the screens last changed or a guest moved up the profile list
        self.shown = None
        self.pressed = None        # (time, screens, presses) of a press that waits for a change
        self.wait_until = 0
        self.notes = []
        self.focus = 0             # the main menu's item in focus, as far as is known
        self.menu = None           # a "menu" step under way: its phase and the screens at its A
        self.join = None           # a "join" step under way: its phase, the screens and the time at its last press
        self.join_tries = 0        # every attempt, including a failure or no change in the browser
        self.join_failures = 0
        self.join_windows = []     # (from, to, how it ended) of each join: its A to its result
        self.join_ended = None     # when the join step ended (joined, or the plan stopped in it)
        self.menu_choice_failures = 0
        self.stopped = None        # the step a plan stopped at before its end (halt), from 1
        self.profile = None        # a "profile" step under way: its phase, the screens and the time at its press, the presses
        self.profile_moved = False  # --profile kept: the step left the name screen and moved down the list once
        self.profile_taken = None  # what the step found: "kept" (a saved profile) or "new" (the name screen), and when
        self.read_list = None      # () -> the list of profiles as the copy's memory holds it (ProfileList.read), or None
        self.profile_name = None   # --profile-name: the saved profile to take, by its name
        self.list_views = []       # (time, description) when the profile list changed and when a guest read it
        self.profile_moves = 0     # moves asked for from the list read in memory, without retries
        self.profile_move = None   # [time, taps, (position, file index) before the move, button]
        self.profile_item = None   # the item A was pressed on, as the list read then
        self.profile_sign_in_tried = False  # the game went to sign the profile in at once (the online task screen)
        self.profile_auto_dialog = None  # when the automatic sign-in's dialog was answered with Cancel
        self.profile_retaken = False    # and the step reached the list again to take the profile
        self.read_accounts = None  # () -> the list of accounts as the copy's memory holds it (AccountList.read)
        self.accounts = None       # an "accounts" step's move under way: [time, taps, focus before, button]
        self.account_moves = 0
        self.account_views = []    # (time, AccountList.describe) when the list's description changed
        self.peers = []            # the other copies whose plans have a join step ("after" with "*")
        self.read_pause = None     # () -> the pause screen's list as the copy's memory holds it (PauseList.read)
        self.read_choice = None    # () -> the choice dialog as the copy's memory holds it (ChoiceDialog.read)
        self.game_since = None     # an "in-game" or "fight" step: since when the copy has been in the game
        self.ending = None         # an "end-game" step under way: [phase, time, count]
        self.end_dialog = None     # the number of the dialog it last read
        self.end_move = None       # its move under way: [time, taps, focus before, button]
        self.end_moves = 0
        self.end_tries = 0
        self.end_views = []        # (time, what) the pause lists and dialogs the steps noted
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
        self.read_session_details = None  # () -> the session and local players from Session.read_session_details
        self.guest = None          # a "guests" or "make-guests" step under way: [the guest, phase, time, presses]
        self.guest_outcomes = []   # (time, guest, how its sign-in ended)

    def halt(self):
        """The plan stops where it is (its note says why): no step after
        this one is made, and the summary names the step."""
        if self.stopped is None:
            self.stopped = self.index + 1
        self.index = len(self.steps)

    def give_up(self, t, why):
        """Record why the plan stops and halt it at the current step."""
        self.note(t, "%s: the plan stops at step %d" % (why, self.index + 1))
        self.halt()

    def note(self, t, text):
        self.notes.append((t, text))
        with open(os.path.join(self.copy.folder, "plan.txt"), "a") as f:
            f.write("%8.1f %s\n" % (t, text))

    def tap(self, t, buttons, why, pad=1):
        """A tap (menu_pad.c) normally holds each button down for one gamepad
        read, two for an analog button. If reads cannot be counted or none
        starts the tap within 30 seconds, each button goes down for 0.1 seconds."""
        which = "" if pad == 1 else "pad %d " % pad
        with open(self.pad_file, "a") as f:
            f.write("%stap %s\n" % (which, buttons))
        self.note(t, "%stap %s (%s)" % (which, buttons, why))

    def press(self, t, button, hold, why):
        if self.taps or hold is None:
            self.tap(t, button, why)
            return
        with open(self.pad_file, "a") as f:
            f.write("press %s %g\n" % (button, hold))
        self.note(t, "press %s (%s)" % (button, why))

    def step(self, t, screens, history):
        """Advance the current step if it is ready, or leave it for the next call.
        Calls come about a second apart. SCREENS gives the last screens read
        successfully from this copy, or None before the first successful read.
        HISTORY is {copy's name: {name: since when}}. A name is a
        screen's class, there only while the screen is shown, or a mark that
        begins with "=", such as "=joined", "=left" or "=state 3" (the
        session's owner state, see menu_screens.py)."""
        if screens is None:
            return
        if screens != self.shown:
            self.shown = screens
            self.since = t
            self.note(t, "screens: " + (", ".join(screens) or "none"))
        if self.no_steps_left() or t < self.wait_until:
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
        """After a press, the step ends once the screens change and settle.
        If the original screens remain, retry after CHANGE_WAIT seconds.
        Stop the plan after PRESSES unsuccessful presses."""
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
        """Press a button once the requested screen has settled.
        A "press" waits for a screen change and retries if needed.
        With A_MOVE, a "move" advances immediately and delays the next
        step by MOVE_WAIT seconds."""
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

    def next_step(self):
        """Return the step after the current one, or None at the end of the plan."""
        return self.steps[self.index + 1] if self.index + 1 < len(self.steps) else None

    def previous_menu_step(self):
        """Return the index of the last main menu choice before this step."""
        return max(i for i in range(self.index) if self.steps[i][0] == "menu")

    def retry_menu_choice(self, t, failure):
        """Count a choice that went wrong, as FAILURE says, and return True if the plan may make it again.
        The menu and its expected screen share one retry limit across the plan, which stops past it."""
        self.menu_choice_failures += 1
        if self.menu_choice_failures <= MENU_CHOICE_RETRIES:
            return True
        self.give_up(t, "%s, the menu's failure number %d" % (failure, self.menu_choice_failures))
        return False

    def expect_step(self, t, screens, settled, screen, item):
        if not settled:
            return
        if screen in screens:
            self.index += 1
        elif SCREEN_OF_THE_MAIN_MENU in screens and not any(
                n in screens for n in (SIGN_IN_SCREEN, LOBBY_SCREEN)):
            if self.retry_menu_choice(t, "%s not shown" % screen):
                self.note(t, "%s not shown: the main menu's choice again, from item %d" % (screen, item))
                self.focus = item
                self.index = self.previous_menu_step()
        else:
            self.press(t, "b-button", PRESS_HOLD_SECONDS, "%s not shown, back" % screen)
            self.wait_until = t + CHANGE_WAIT / 2

    # A focus is moved a tap at a time. A move under way is [when, taps, the focus before, button].

    def still_moving(self, t, move, focus, where):
        """Whether a move has not come about yet, with the focus as it is read
        now. It is tapped again after MOVE_WAIT. After PRESSES unsuccessful
        taps the plan stops and this still returns True."""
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

    def move_towards(self, t, position, target, where, wanted=None, focus=None):
        """Tap toward TARGET and return the move for still_moving.
        WANTED names the target in the log when supplied. FOCUS identifies
        the starting item when its position alone can stay fixed as the list scrolls."""
        button = "dpad-down" if target > position else "dpad-up"
        why = "step %d, %s: from item %d towards item %d" % (self.index + 1, where, position + 1, target + 1)
        self.tap(t, button, why if wanted is None else why + ", " + wanted)
        return [t, 1, position if focus is None else focus, button]

    def play_start_time(self, screens, seen):
        """Return the later of game start and the last screen closing, or None until both happen."""
        began = seen.get(SESSION_MARK % SESSION_IN_GAME)
        if began is None or screens:
            return None
        return max(began, self.since)

    def results_time(self, screens, seen):
        """Return the post-game time only when play has begun and the results are visible."""
        if self.game_since is not None and RESULTS_SCREEN in screens:
            return seen.get(SESSION_MARK % SESSION_POST_GAME)
        return None

    def in_game_step(self, t, screens, history, seconds):
        """("in-game", SECONDS): the copy has been in the game
        for SECONDS: its session's owner state is 3 (the in-game state,
        which Session reads) and it shows no screen (the lobby stays up
        while the map loads). When the results come up first (the game
        ended by its own rules), the step ends there and a host's end-game
        step after it is left out."""
        seen = history.get(self.copy.name, {})
        ended = self.results_time(screens, seen)
        if ended is not None:
            # the game's own end (its score or its time limit) came before SECONDS were over: the
            # host's end-game step, when it is the next one, has nothing left to do
            self.note(t, "the results are shown after %.0f s in the game: the game has ended by itself"
                      % (ended - self.game_since))
            self.game_since = None
            next_step = self.next_step()
            self.index += 2 if next_step == ("end-game",) else 1
            return
        began = self.play_start_time(screens, seen)
        if began is None:
            return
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
        """("fight",): the copy's player walks to the others and fights
        them until the game ends by its rules. With --fight-copy, only
        the named copies' Fighters fire and strike. Guests can still do
        both on any copy. The runner gives each Fighter
        (menu_fight.py) a thread that checks for new gamepad reads.
        Once the fighter detects the end of the round, it sends no more
        steering commands. The last command can still be active. The step ends
        with the results shown and the session's owner state 4; nobody
        opens a pause screen."""
        seen = history.get(self.copy.name, {})
        fighter = self.copy.fighter
        ended = self.results_time(screens, seen)
        if ended is not None:
            fighter.stop()
            game = fighter.games[-1]
            self.note(t, "the results are shown after %.0f s in the game: %s" % (
                ended - self.game_since, game["ended"] or "its end was not read"))
            self.game_since = None
            self.index += 1
            return
        if self.game_since is None:
            began = self.play_start_time(screens, seen)
            if began is None:
                return
            self.game_since = began
            self.note(t, "in the game since %.1f s (the session's owner state %d, no screen shown): the fight"
                      % (self.game_since, SESSION_IN_GAME))
            fighter.begin()

    def start_if_leader_step(self, t, screens, history, seconds, settled):
        """Start the next game on the session leader and wait on the other copies.
        After the host quits, each remaining copy checks whether it leads
        the session. Session reads the game's network_session_manager_is_leader
        test from memory. Once the lobby is back and the session is in the
        pre-game state, the leader waits SECONDS and taps A on the first
        lobby item, as the original host does. The step ends on each copy
        when its session enters the game."""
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
            if self.starting[1] >= LOBBY_START_TAPS:
                self.give_up(t, "no game after %d taps of A on the lobby's first item" % self.starting[1])
                return
            self.tap(t, "a-button", "step %d: the lobby's first item again" % n)
            self.starting = [t, self.starting[1] + 1]

    def menu_step(self, t, screens, history, target, settled):
        """("menu", ITEM): choose the main menu's item TARGET.
        The phase "wait" lasts until the menu has settled. It then taps the
        dpad once towards the item, or presses A when the item is in focus.
        "chosen" waits for the screen that follows A and finds in
        MENU_RESULTS which item it belongs to. After a wrong item or a
        message, "back" waits for the screens to change and settle with
        none of the screens in MENU_RESULTS showing. Then "wait" checks
        for the main menu again."""
        others = [name for name, _ in MENU_RESULTS]
        if self.menu is None:
            self.menu = ["wait", None, 0]
        phase, before, at = self.menu
        if phase == "wait":
            since = history.get(self.copy.name, {}).get(SCREEN_OF_THE_MAIN_MENU)
            if since is None or t - since < MENU_SETTLE or not settled or any(o in screens for o in others):
                return
            if self.focus != target:
                down = self.focus < target
                self.press(t, "dpad-down" if down else "dpad-up", None,
                           "main menu, from item %d to %d" % (self.focus, target))
                self.focus += 1 if down else -1
                self.wait_until = t + MENU_MOVE_WAIT
            else:
                self.press(t, "a-button", PRESS_HOLD_SECONDS, "main menu, item %d" % target)
                self.menu = ["chosen", screens, t]
        elif phase == "chosen":
            if screens == before:
                if t - at >= CHANGE_WAIT:
                    self.press(t, "a-button", PRESS_HOLD_SECONDS, "main menu again, item %d" % target)
                    self.menu = ["chosen", screens, t]
                return
            if not settled:
                return
            if OK_DIALOG in screens and OK_DIALOG not in before:
                # Dismiss any new OK dialog and try the item again. It stays in focus.
                self.press(t, "a-button", PRESS_HOLD_SECONDS,
                           "main menu, item %d: a message came, taken; and the item again" % target)
                self.menu = ["back", screens, t]
                return
            chosen = None
            for name, item in MENU_RESULTS:
                if name in screens and name not in before:
                    chosen = item
                    if item is None:
                        chosen = SYSTEM_LINK if target == SYSTEM_LINK else SPLIT_SCREEN
            if chosen == target:
                self.note(t, "main menu: item %d chosen" % target)
                self.menu = None
                self.index += 1
                return
            failure = "main menu: item %s chosen in place of %d" % (chosen, target)
            if not self.retry_menu_choice(t, failure):
                return
            self.focus = chosen if chosen is not None else 0
            self.press(t, "b-button", PRESS_HOLD_SECONDS, failure + ", back")
            self.menu = ["back", screens, t]
        elif phase == "back":
            if screens == before and t - at >= CHANGE_WAIT:
                self.press(t, "a-button" if OK_DIALOG in screens else "b-button", PRESS_HOLD_SECONDS, "back again")
                self.menu = ["back", screens, t]
            elif screens != before and settled and not any(o in screens for o in others):
                self.menu = ["wait", None, 0]

    def join_step(self, t, screens, history, browser, settled):
        """("join", SCREEN): join the game under the first item of the system
        link browser. The phase "sent" waits for the screens to change after
        the tap, and join_answered decides what came of it. "back" returns to
        the browser after the copy made a game of its own. "failed" closes the
        message on the main menu and goes back to the plan's last main menu
        choice."""
        if self.join is None:
            if settled and browser in screens and LOBBY_SCREEN not in screens:
                self.join_asked(t, screens)
            return
        phase, before, at = self.join
        if phase == "sent":
            if screens != before and settled:
                self.join_answered(t, screens, history, at)
            elif t - at >= CHANGE_WAIT * 2:
                self.join_windows.append((at, t, "no change"))
                self.join = None          # nothing came of it: again
        elif phase == "back":
            if browser in screens and LOBBY_SCREEN not in screens and settled:
                self.join = None
            elif t - at >= CHANGE_WAIT:
                self.press(t, "b-button", PRESS_HOLD_SECONDS, "back again (%s)" % (", ".join(screens) or "none"))
                self.join = ["back", screens, t]
        elif phase == "failed":
            if OK_DIALOG in screens:
                if t - at >= CHANGE_WAIT:
                    self.press(t, "a-button", PRESS_HOLD_SECONDS, "the message: OK again")
                    self.join = ["failed", screens, t]
            elif SCREEN_OF_THE_MAIN_MENU in screens and settled:
                # the main menu's choice again (its focus stays on the item chosen last), then the
                # plan's steps from there to the browser, and this join again
                self.join = None
                self.focus = SYSTEM_LINK
                self.index = self.previous_menu_step()
                self.note(t, "the main menu again: system link, then join %d" % (self.join_tries + 1))

    def join_asked(self, t, screens):
        """The step's A on the game under the first item. One tap of the two
        (menu_pad.c): A goes down at the read after the move's, giving the browser's
        list less time to change in between (with two taps, three reads apart,
        the focus was often back on the first item when A came)."""
        self.tap(t, "dpad-down a-button", "join %d: the game under the first item" % (self.join_tries + 1))
        self.join_tries += 1
        self.join = ["sent", screens, t]

    def join_answered(self, t, screens, history, at):
        """Decide whether the A press at time at joined the other game.
        In a lobby, look for XNetCreateKey in the log starting one second
        before the press. Without that call, count the join as successful.
        With it, this copy created its own game. Back out and retry unless
        the attempt limit is reached. A message on the main menu counts
        against the separate failure limit."""
        if LOBBY_SCREEN not in screens:
            if OK_DIALOG in screens and SCREEN_OF_THE_MAIN_MENU in screens:
                self.join_failures += 1
                self.join_windows.append((at, t, "failed"))
                if self.join_failures >= self.failures_allowed:
                    self.note(t, "join %d failed (a message on the main menu), failure %d: the plan stops"
                              % (self.join_tries, self.join_failures))
                    self.join_ended = t
                    self.halt()
                    return
                self.note(t, "join %d failed: a message on the main menu" % self.join_tries)
                self.press(t, "a-button", PRESS_HOLD_SECONDS, "the message: OK")
                self.join = ["failed", screens, t]
            return
        first_key_time = next((when for when, line in list(self.copy.lines)
                               if when >= at - 1 and "port online: call XNetCreateKey " in line), None)
        if first_key_time is None:
            self.join_windows.append((at, t, "joined"))
            self.note(t, "join %d: in a lobby, with no key made: joined" % self.join_tries)
            history.setdefault(self.copy.name, {}).setdefault("=joined", t)
            self.join_ended = t
            self.join = None
            self.index += 1
            return
        self.join_windows.append((at, t, "a game of its own"))
        own = "a game of its own (a key made at %.1f s)" % first_key_time
        if self.join_tries >= JOIN_TRIES:
            self.note(t, "%d join attempts, the last made %s: the plan stops" % (self.join_tries, own))
            self.join_ended = t
            self.halt()
            return
        self.note(t, "join %d: %s: the game found had left the list" % (self.join_tries, own))
        self.press(t, "b-button", PRESS_HOLD_SECONDS, "out of the lobby, back to the browser")
        self.join = ["back", screens, t]

    def no_steps_left(self):
        """Return True after the last step or a halt, even if a final wait is still running."""
        return self.index >= len(self.steps)
