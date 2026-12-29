"""port/online/menu_end_steps.py runs the menu steps for ending or quitting
a game, handling its results and reviewing them later in the lobby.

Start with end_game_step for the pause menu or pause_look_step to inspect
it without choosing anything. results_step returns to the lobby.
leave_results_step leaves the session. review_step opens the last game's
results from the lobby.

menu_plans.py defines the plans. Planner in menu_planner.py runs these
steps and keeps their state."""
from menu_plans import CHANGE_WAIT, END_RETRIES, END_SETTLE, END_WAIT, PRESSES
from menu_screens import (ChoiceDialog, DIALOG_END_GAME, DIALOG_LEAVE, DIALOG_QUIT, DIALOG_SCREEN, LOBBY_SCREEN,
                          PAUSE_END_GAME, PAUSE_QUIT, PAUSE_SCREEN, PauseList, RESULTS_REVIEW, RESULTS_SCREEN,
                          SESSION_IN_GAME, SESSION_MARK, SESSION_POST_GAME, SESSION_PRE_GAME, Session,
                          has_focused_item, session_state)

END_STEP_TAPS = 3


def focus_move_limit(view):
    """Allow two moves per visible item and six extra moves to reach the target."""
    moves_per_item, extra_moves = 2, 6
    return moves_per_item * len(view["items"]) + extra_moves


def read_focused_view(read, reader):
    """Return the view and its description once both items and focus are readable."""
    view = read() if read else None
    if not has_focused_item(view):
        return None, None
    return view, reader.describe(view)


def describe_owner_state(state):
    """Describe the session's owner state for a step note, including an unread state."""
    return "not read" if state is None else Session.describe(state)


class EndSteps:
    """How a copy ends a game, or sees it end.

    Planner.step calls the step under way again and again, about once a
    second, and each call does what is due then. T is the run's second.
    SCREENS gives the last screens read successfully from the copy.
    HISTORY gives each copy's last known screens and marks and how long
    each has been present, as a start time. Between calls a step keeps its place in a
    list: [phase, time, count] in ending, look, leaving and review, and
    [time, taps] in results. It is None until the step begins. A step that
    is done adds 1 to index. One that cannot go on stops the plan."""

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
        mp_pause_game_quit_confirmed. The step then waits up to twice CHANGE_WAIT for
        the copy to leave the game and notes what the copy shows.

        ("end-if-leader",), with IF_LEADER: the first way on a copy that
        may or may not lead the session. A pause list with no end game
        item says it does not: B closes the pause screen, and the step
        ends. The step also ends if it finds the game over before
        it starts or while it tries to open the pause screen.

        Only quit-game and end-if-leader need the copy's history."""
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
        """Return True and finish the ("end-if-leader",) step if the game has
        ended. It is taken to be over without an in-game mark, pause screen
        or dialog."""
        seen = history.get(self.copy.name, {})
        if (SESSION_MARK % SESSION_IN_GAME) in seen or PAUSE_SCREEN in screens or DIALOG_SCREEN in screens:
            return False
        state = session_state(seen)
        self.note(t, "the game has ended (the session's owner state: %s): nothing to end" % describe_owner_state(state))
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
            if self.end_tries > END_RETRIES:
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
        elif self.end_moves >= focus_move_limit(view):
            self.give_up(t, "%s: %d moves and the focus not on %s" % (what, self.end_moves, wanted))
        else:
            self.end_move = self.move_towards(t, view["focus"], target, what, wanted, focus)
            self.end_moves += 1

    def end_view_timeout(self, t, at, what, warning=""):
        """Stop the plan if the view is unreadable and CHANGE_WAIT seconds
        have passed since the time given by at. A successful read does not
        restart the clock."""
        if t - at >= CHANGE_WAIT:
            self.give_up(t, "%s was not read from the copy's memory in %d s%s" % (what, CHANGE_WAIT, warning))

    def record_end_view(self, t, what, text):
        """Save the description for the report and log it with the step."""
        self.end_views.append((t, text))
        self.note(t, "%s (the copy's memory): %s" % (what, text))

    def end_view(self, t, read, reader, what, at):
        """Return the list or dialog as READ gives it now, or None if it cannot
        be read. Stop the plan if it is still unreadable CHANGE_WAIT seconds
        after AT. Record its description only when it has changed."""
        view, text = read_focused_view(read, reader)
        if view is None:
            self.end_view_timeout(t, at, what, " (no press is made in a game on a list not read)")
            return None
        if not self.end_views or self.end_views[-1][1] != text:
            self.record_end_view(t, what, text)
        return view

    def pause_target(self, t, view, item, quit, if_leader):
        """Return the pause item's position and name. To scroll down, return
        the position just past the visible list and the item's name.

        If the full list lacks the item, return (None, None). For
        end-if-leader, press B and wait for the pause screen to close.
        Otherwise stop the plan."""
        number, name = item
        for position, entry in enumerate(view["items"]):
            if entry["item"] == number:
                return position, name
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

    def first_choice(self, t, view):
        """Return the position of choice zero, or stop the plan if the dialog lacks it."""
        for position, item in enumerate(view["items"]):
            if item["choice"] == 0:
                return position
        self.give_up(t, "the dialog has no first choice")
        return None

    def dialog_target(self, t, view, quit):
        """Return the first choice's position and label, stopping if this is the wrong dialog."""
        if view["number"] not in (DIALOG_QUIT if quit else (DIALOG_END_GAME,)):
            self.give_up(t, "the dialog is 0x%x, not %s" % (
                view["number"], "one of the quit's questions" if quit else "the end of the game's (0x%x)" % DIALOG_END_GAME))
            return None, None
        self.end_dialog = view["number"]
        target = self.first_choice(t, view)
        if target is None:
            return None, None
        return target, "the first choice (%s)" % ("quit the game" if quit else "end the game")

    def await_end_dialog(self, t, screens, name):
        if DIALOG_SCREEN in screens:
            self.end_goes_on(t, "dialog")
        elif t - self.ending[1] >= CHANGE_WAIT / 2:
            self.end_tries += 1
            if self.end_tries > END_RETRIES:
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
            if self.end_tries > END_RETRIES:
                self.give_up(t, "the dialog stays after A on its first choice, %d times" % self.end_tries)
                return
            self.end_goes_on(t, "dialog")

    def pause_has_closed(self, t, screens, closing, wait, why):
        """Return True when the pause screen is gone. Until then, tap B again
        every WAIT seconds, and stop the plan after END_STEP_TAPS taps.
        CLOSING is the step's [phase, time, taps], which each tap changes in
        place. WHY is the text for the tap's note."""
        if PAUSE_SCREEN not in screens:
            return True
        _, at, count = closing
        if t - at >= wait:
            if count >= END_STEP_TAPS:
                self.give_up(t, "the pause screen stays after %d taps of B" % count)
            else:
                self.tap(t, "b-button", "step %d, %s" % (self.index + 1, why))
                closing[1:] = [t, count + 1]
        return False

    def close_pause_screen(self, t, screens):
        if self.pause_has_closed(t, screens, self.ending, CHANGE_WAIT / 2, "the pause list: B again"):
            self.end_is_done()

    def await_quit(self, t, screens, history):
        """After the quit, mark the copy "=left" when the owner state shows
        it is out of the game and it shows a screen without the pause menu,
        or after twice CHANGE_WAIT regardless."""
        seen = history.get(self.copy.name, {}) if history is not None else {}
        state = session_state(seen)
        if state not in (None, SESSION_IN_GAME) and screens and PAUSE_SCREEN not in screens or \
                t - self.ending[1] >= CHANGE_WAIT * 2:
            self.note(t, "%s: the session's owner state is %s; screens: %s" % (
                "after the quit" if state != SESSION_IN_GAME else "still in the game %d s after the quit" % (CHANGE_WAIT * 2),
                describe_owner_state(state), ", ".join(screens) or "none"))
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
        with B, its second choice. The step then waits for the leader's
        way back to the lobby. It can tap B again if a choice dialog
        stays open or appears again."""
        seen = history.get(self.copy.name, {})
        in_lobby = seen.get(SESSION_MARK % SESSION_PRE_GAME) if RESULTS_SCREEN not in screens and LOBBY_SCREEN in screens else None
        after_game = (SESSION_MARK % SESSION_POST_GAME) in seen
        if in_lobby is not None and (self.results is not None or any_machine):
            early = self.results is None
            self.note(t, "the lobby again%s (%s, the session's owner state %d since %.1f s)%s" % (
                " before this copy's B" if early else "", LOBBY_SCREEN, SESSION_PRE_GAME, in_lobby,
                ": the session's leader went back" if early else ""))
            self.results = self.results_asked = self.results_since = None
            self.index += 1
        elif self.results is None:
            self.results_shown(t, screens, seen.get(RESULTS_SCREEN), seconds, after_game, any_machine)
        elif any_machine and DIALOG_SCREEN in screens:
            self.results_dialog(t)
        elif self.results_asked is not None:
            if self.results_asked[1]:
                self.note(t, "the dialog is gone: this copy waits for the leader's way back to the lobby")
                self.results_asked = [t, 0]         # (0 taps: the dialog is answered and gone)
        elif RESULTS_SCREEN in screens and after_game and t - self.results[0] >= CHANGE_WAIT:
            count = self.results[1]
            if count >= END_STEP_TAPS:
                self.give_up(t, "the results stay after %d taps of B" % count)
                return
            self.tap(t, "b-button", "step %d, the results: B again" % (self.index + 1))
            self.results = [t, count + 1]

    def results_shown(self, t, screens, since, seconds, after_game, any_machine):
        """Record when the results appear and press B after the requested wait.
        The screen first appears at since, or has yet to appear if since is None.
        Press B only in the post-game state with no dialog open."""
        if since is None:
            return
        if self.results_since != since:
            self.results_since = since
            self.note(t, "the results screen (%s) since %.1f s" % (RESULTS_SCREEN, since))
        if t - since >= seconds and after_game and DIALOG_SCREEN not in screens:
            self.tap(t, "b-button", "step %d, the results: %s" % (
                self.index + 1, "B (the lobby for the session's leader; any other machine is asked whether to leave)"
                if any_machine else "back to the lobby (the session's leader)"))
            self.results = [t, 1]

    def check_leave_dialog(self, t, view):
        """Return True for the results screen's leave question and stop the plan for any other dialog."""
        if view["number"] == DIALOG_LEAVE:
            return True
        self.give_up(t, "the dialog is 0x%x, not the results' question (0x%x)" % (view["number"], DIALOG_LEAVE))
        return False

    def results_dialog(self, t):
        """Answer the dialog that asks whether to leave with B, its second choice,
        so that this copy stays. The dialog follows the B of a machine that does
        not lead. Stop the plan if the first dialog is wrong or remains
        unreadable until the timeout. Stop if the dialog stays after
        END_STEP_TAPS taps. Later taps skip the dialog check."""
        if self.results_asked is None:
            # Record the first question here. While moving to leave, end_view logs only changes.
            view, text = read_focused_view(self.read_choice, ChoiceDialog)
            if view is None:
                self.end_view_timeout(t, self.results[0], "the dialog")
                return
            self.record_end_view(t, "the dialog", text)
            if not self.check_leave_dialog(t, view):
                return
            self.tap(t, "b-button", "step %d, the dialog: B, its second choice (this copy does not lead the "
                     "session, and stays)" % (self.index + 1))
            self.results_asked = [t, 1]
        elif t - self.results_asked[0] >= CHANGE_WAIT / 2:
            if self.results_asked[1] >= END_STEP_TAPS:
                self.give_up(t, "the dialog stays after %d taps of B" % self.results_asked[1])
                return
            self.tap(t, "b-button", "step %d, the dialog: B again" % (self.index + 1))
            self.results_asked = [t, self.results_asked[1] + 1]

    def look_is_done(self):
        """Finish the pause look and advance to the next step."""
        self.look = None
        self.index += 1

    def pause_look_step(self, t, screens, history, seconds):
        """("pause-look", SECONDS): what the copy's pause list
        holds. In the game (owner state 3, no screen) for SECONDS more: a
        tap of START, the pause list read from the copy's memory and
        noted, then a tap of B, which closes the pause screen and chooses
        nothing (c_mp_pause_game_list_item::on_event). The step ends when the
        pause screen is gone; when the game ends meanwhile, it ends there."""
        n = self.index + 1
        seen = history.get(self.copy.name, {})
        if (SESSION_MARK % SESSION_IN_GAME) not in seen:
            if self.look is not None or (SESSION_MARK % SESSION_POST_GAME) in seen:
                self.note(t, "the game is over: the pause list's look ends (step %d)" % n)
                self.look_is_done()
            return
        if self.look is None:
            began = self.play_start_time(screens, seen)
            if began is None:
                return
            self.look = ["wait", began, 0]
        phase, at, count = self.look
        if phase == "wait":
            if not screens and t - at >= seconds:
                self.tap(t, "start-button", "step %d: the pause screen, for a look" % n)
                self.look = ["opening", t, 1]
        elif phase == "opening":
            if PAUSE_SCREEN in screens:
                self.look = ["shown", t, 0]
            elif t - at >= END_WAIT:
                if count >= END_STEP_TAPS:
                    self.note(t, "no pause screen after %d taps of START: the look is left out (step %d)" % (count, n))
                    self.look_is_done()
                    return
                self.tap(t, "start-button", "step %d: the pause screen, again" % n)
                self.look = ["opening", t, count + 1]
        elif phase == "shown":
            if PAUSE_SCREEN not in screens:
                self.note(t, "the pause screen closed by itself (step %d)" % n)
                self.look_is_done()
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
            if self.pause_has_closed(t, screens, self.look, END_WAIT, "the pause screen: close, again"):
                self.note(t, "the pause screen is closed")
                self.look_is_done()

    def leave_results_step(self, t, screens, history, seconds):
        """("leave-results", SECONDS): a machine that does not
        lead the session leaves from the results. B on the post-game
        statistics screen asks such a machine whether to leave (handle_back:
        choice dialog 0x98, whose first choice is postgame_on_leave_confirmed:
        session_lobby_leave_both). The dialog is read from the copy's memory
        (ChoiceDialog) and must be that one; the focus is moved onto its
        first choice a checked tap at a time, then A. The step ends when
        the post-game mark, the results and the dialog are gone. It
        marks the copy "=left"."""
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
            if count >= END_STEP_TAPS or RESULTS_SCREEN not in screens or not post_game:
                self.give_up(t, "no dialog after B on the results")
                return
            self.tap(t, "b-button", "step %d, the results: leave, again" % (self.index + 1))
            self.leaving = ["asked", t, count + 1]
        elif phase == "asked":
            self.answer_leaving(t, at)
        elif not post_game and RESULTS_SCREEN not in screens and DIALOG_SCREEN not in screens:
            state = session_state(seen)
            self.note(t, "left: the session's owner state is %s; screens: %s" % (
                describe_owner_state(state), ", ".join(screens) or "none"))
            seen["=left"] = t
            self.leaving = None
            self.index += 1
        elif t - at >= CHANGE_WAIT * 2:
            self.give_up(t, "the copy is still in the post-game state %d s after the first choice" % (CHANGE_WAIT * 2))

    def answer_leaving(self, t, at):
        """Move the focus to the first choice of the leave dialog and press
        A once it has focus. The copy asks to leave at time at."""
        if self.leave_move is None and t - self.since < END_SETTLE:
            return
        view = self.end_view(t, self.read_choice, ChoiceDialog, "the dialog", at)
        if view is None or not self.check_leave_dialog(t, view):
            return
        if self.leave_move is not None:
            if self.still_moving(t, self.leave_move, view["focus"], "the dialog"):
                return
            self.leave_move = None
        target = self.first_choice(t, view)
        if target is None:
            return
        if target == view["focus"]:
            self.tap(t, "a-button", "step %d, the dialog: the first choice (leave), in focus" % (self.index + 1))
            self.leaving = ["confirmed", t, 1]
        else:
            self.leave_move = self.move_towards(t, view["focus"], target, "the dialog", "the first choice (leave)")

    def shows_review(self):
        """Return True for the lobby's review, False for ordinary results, or None if unread."""
        return self.read_review() if self.read_review else None

    def review_step(self, t, screens, history, seconds, settled):
        """("review", SECONDS): the lobby's review of the last
        game's results. In the lobby a signed-in player's white button
        opens the post-game statistics again as screen 0xb9
        (c_session_lobby_screen::on_event, button 5: postgame_lobby_show_last_game_results, when the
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
                is_review = self.shows_review()
                if is_review is not True:
                    self.note(t, "the results screen after the white button is not read as the lobby's review "
                              "(%s): the plan stops at step %d, B not pressed" % (is_review, n))
                    self.halt()
                    return
                self.note(t, "the results screen again, as the lobby's review (its flag at +0x%x set)" % RESULTS_REVIEW)
                self.review = ["shown", t, 0]
            elif t - at >= CHANGE_WAIT / 2:
                if count >= END_STEP_TAPS:
                    self.give_up(t, "no results screen after %d taps of the white button" % count)
                    return
                self.tap(t, "white-button", "step %d, the lobby: again" % n)
                self.review = ["opening", t, count + 1]
            return
        if phase == "shown":
            if t - at < seconds:
                return
            if RESULTS_SCREEN not in screens or self.shows_review() is not True:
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
                if count >= END_STEP_TAPS or self.shows_review() is not True:
                    self.give_up(t, "the review stays after B")
                    return
                self.tap(t, "b-button", "step %d, the review: close, again" % n)
                self.review = ["closing", t, count + 1]
