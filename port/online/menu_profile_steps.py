"""Choose a profile and an account for a plan from menu_plans.py.

Start at profile_step for the title's profile list and the name screen.
Start at accounts_step for the account list. Planner in menu_planner.py
inherits both methods and keeps the state they use between calls."""
from menu_plans import (CHANGE_WAIT, SCREEN_OF_THE_MAIN_MENU, MENU_SETTLE, PRESSES, PRESS_HOLD_SECONDS, PROFILE_AGAIN,
                        PROFILE_DIALOGS, PROFILE_NAME, PROFILE_TASK, PROFILE_TITLE)
from menu_screens import (AccountList, PROFILE_ACCOUNTS, PROFILE_LIST, ProfileList,
                          create_profile_position, has_focused_item, is_cached_profile_index)


def profile_move_limit(item_count):
    """Allow two moves per item plus two extra moves for profile and account selection."""
    return 2 * item_count + 2


def profile_focus(view):
    """Return the focused row and its file index. Scrolling past the fourth
    visible row changes the file while the focus stays on that row."""
    position = view["focus"]
    return position, view["items"][position]["index"]


class ProfileSteps:
    """How a copy takes a profile, a saved one or a new one, and an account."""

    def profile_target(self, view):
        """Return (position, None) for the requested item in the visible list.
        Return (None, "more") if the requested name is missing and the
        list has more items than it shows. The caller then scrolls down.
        Otherwise return (None, reason) if the selection is impossible."""
        items, focus = view["items"], view["focus"]
        if self.profile_name is not None:
            for position, item in enumerate(items):
                if item["name"] == self.profile_name:
                    return position, None
            if view["data"] > len(items):
                return None, "more"      # not shown yet: the list holds more than its items show
            return None, "no item of the list is named %r" % self.profile_name
        if self.profile_want == "new":
            new = create_profile_position(items)
            if new is None:
                return None, ('the list has no "create new profile" (profile_list_rebuild leaves it out while a session '
                              'is not ready)')
            return new, None
        if self.profile_want == "kept":
            # Only profiles on the drive qualify. Skip the create entry and the cached Default.
            saved = [i for i, item in enumerate(items)
                     if item["index"] is not None and not is_cached_profile_index(item["index"])]
            if focus in saved:
                return focus, None
            return (saved[0], None) if saved else (None, "the list has no saved profile of the drive")
        return focus, None

    def take_listed_profile(self, t, screens):
        """Read the profile list from memory and decide the next action.
        Return True after pressing A, moving one item toward the target
        or stopping the plan. Return False if the list or its focused
        item cannot be read.
        The caller then stops for --profile-name or presses A on the
        item in focus."""
        view = self.read_list() if self.read_list else None
        if not has_focused_item(view):
            if self.read_list and not self.list_views:
                self.note(t, "the list of profiles: not read from the copy's memory%s; A on the item in focus" % (
                    "" if view is None else " (%s)" % ProfileList.describe(view)))
            return False
        text = ProfileList.describe(view)
        if not self.list_views or self.list_views[-1][1] != text:
            self.list_views.append((t, text))
            self.note(t, "the list of profiles (the copy's memory): " + text)
        target, why = self.profile_target(view)
        limit = profile_move_limit(max(view["data"], len(view["items"])))
        if target is None and why != "more":
            self.give_up(t, "the list of profiles: %s" % why)
            return True
        if target == view["focus"]:
            self.profile_item = dict(view["items"][target])
            self.press(t, "a-button", PRESS_HOLD_SECONDS, "step %d, the list of profiles: %s, in focus" % (
                self.index + 1, self.profile_item["name"]))
            self.profile = ["chosen", screens, t, 1]
            return True
        if self.profile_moves >= limit:
            self.give_up(t, "the list of profiles: %d moves and the focus not on the item wanted" % self.profile_moves)
            return True
        if target is None:
            # Scroll until the requested profile has a visible row.
            self.tap(t, "dpad-down", "step %d, the list of profiles: from item %d towards an item not shown yet" % (
                self.index + 1, view["focus"] + 1))
            self.profile_move = [t, 1, profile_focus(view), "dpad-down"]
        else:
            self.profile_move = self.move_towards(t, view["focus"], target, "the list of profiles",
                                                  focus=profile_focus(view))
        self.profile_moves += 1
        return True

    def await_profile_move(self, t, screens):
        """Check whether the focus has moved. Return False when it has.
        Return True while waiting or after stopping the plan because the
        list closed or the focus did not move within the retry limit."""
        if PROFILE_LIST not in screens:
            self.give_up(t, "the list of profiles left during a move")
            return True
        view = self.read_list()
        focus = profile_focus(view) if view is not None and view["focus"] is not None else self.profile_move[2]
        return self.still_moving(t, self.profile_move, focus, "the list of profiles")

    def profile_step(self, t, screens, settled):
        """Chooses a saved profile or creates a new one from the title's list.
        The step keeps [the phase, the screens it compares against, when it last
        pressed, how many presses]. Each phase waits on one press:
        "chosen", A on an item of the list;
        "named", START on the name screen, which accepts the name;
        "cancel", B on the name screen;
        "title", START on the title after that B;
        "signin-cancel", A on Cancel in the automatic sign-in's dialog;
        "retitle", START on the title after that Cancel."""
        if self.profile_move is not None:
            if self.await_profile_move(t, screens):
                return
            self.profile_move = None
            settled = True
        if self.profile is None:
            if settled and PROFILE_LIST in screens and not self.take_listed_profile(t, screens):
                self.take_unread_profile(t, screens)
            return
        phase, before, at, count = self.profile
        if screens == before:
            if t - at < CHANGE_WAIT:
                return
            if count >= PRESSES:
                self.give_up(t, "no change after %d presses" % count)
                return
            self.press(t, PROFILE_AGAIN[phase], PRESS_HOLD_SECONDS, "again, step %d" % (self.index + 1))
            self.profile = [phase, screens, t, count + 1]
        elif settled:
            self.profile = [phase, screens, at, count]
            {"chosen": self.after_profile, "named": self.after_profile_name, "cancel": self.after_name_cancel,
             "title": self.after_title, "signin-cancel": self.after_signin_cancel, "retitle": self.after_title}[phase](t, screens)

    def take_unread_profile(self, t, screens):
        """The list cannot be read: stop for --profile-name, otherwise A on whatever is in focus."""
        if self.profile_name is not None:
            self.give_up(t, "--profile-name needs the list read from the copy's memory")
            return
        self.press(t, "a-button", PRESS_HOLD_SECONDS, "step %d, the list of profiles: the item in focus" % (self.index + 1))
        self.profile = ["chosen", screens, t, 1]

    def after_profile(self, t, screens):
        """Decide whether A starts a new profile, takes a saved one or opens
        a dialog. The name screen means a new profile. A dialog after the
        online task screen belongs to automatic sign-in. Any other dialog
        stops the plan. If the list closes without the name screen or a dialog,
        the plan counts the profile as saved."""
        dialog = any(n in screens for n in PROFILE_DIALOGS)
        sign_in_tried = any(PROFILE_TASK in shown for when, shown in self.copy.screen_log if when >= self.profile[2])
        if PROFILE_NAME in screens:
            self.answer_profile_name(t, screens)
        elif dialog and sign_in_tried:
            self.after_signin_at_once(t, screens)
        elif dialog:
            # asked before the list's leaving is read as a profile taken: a dialog is neither outcome
            self.give_up(t, "the list of profiles: a dialog follows (a saved profile that does not load, or a "
                         "drive with no room for a new one)")
        elif PROFILE_LIST not in screens:
            self.note(t, "the list of profiles: no name screen, the list gone: a saved profile of the drive, taken as it "
                      "is" + (" and signed in at once with the account it remembers (the online task screen came after A)"
                              if sign_in_tried else ""))
            self.saved_profile_taken(t, sign_in_tried, "--profile new asked for a new profile (a drive seeded without u/ has "
                                     "none saved)")

    def saved_profile_taken(self, t, sign_in_tried, why):
        """Record the saved profile and whether the game tries automatic sign-in.
        Stop the plan if it requires a new profile. Otherwise advance one step."""
        self.profile_taken, self.profile_sign_in_tried, self.profile = ("kept", t), sign_in_tried, None
        if self.profile_want == "new":
            self.give_up(t, why)
        else:
            self.index += 1

    def answer_profile_name(self, t, screens):
        """Accept the suggested name for a new profile or handle an unexpected
        name screen. Stop if the plan requests a profile by name.

        For --profile kept, the focus can start on "create new profile" when
        the preferences name no profile on the drive. Try once more if the
        drive starts with a named save folder. That count includes game
        variants. B returns to the title and START reopens the list.
        Down and A try the item below the first, where profile_list_rebuild
        puts the first saved profile if there is one."""
        if self.profile_name is not None:
            self.give_up(t, "the list of profiles: the name screen follows A on the item named %r, no name taken" % self.profile_name)
        elif self.profile_want != "kept":
            self.note(t, "the list of profiles: the name screen follows: a new profile")
            self.press(t, "start-button", PRESS_HOLD_SECONDS, "step %d, the name the game offers: done" % (self.index + 1))
            self.profile = ["named", screens, t, 1]
        elif self.profile_moved or not self.copy.named_saves:
            self.give_up(t, "the list of profiles: the name screen follows, so the focus was on \"create new profile\" (%s), "
                         "where --profile kept asked for a saved one, no name taken" % (
                             "again, after the move down" if self.profile_moved else "the drive has no saved profile"))
        else:
            self.note(t, "the list of profiles: the name screen follows, so the focus was on \"create new "
                      "profile\" (the preferences name no profile of the drive)")
            self.press(t, "b-button", PRESS_HOLD_SECONDS,
                       "step %d, the name screen: back to the title, no name taken" % (self.index + 1))
            self.profile = ["cancel", screens, t, 1]

    def after_signin_at_once(self, t, screens):
        """Handles the dialog after a saved profile's automatic sign-in attempt.
        The online task screen between A and the dialog means profile_list_on_selection tries the remembered
        account with automatic sign-in enabled (online_find_automatic_signin_user). No service answers here,
        so the plan cannot reach the main menu that way.

        If the plan allows a saved profile, has not repeated the selection
        and needs the accounts step next, it presses A on Cancel, the
        initial choice. It presses START if the title returns and chooses
        a profile again using the same selection rules.
        Nothing clears g_online_auto_signin_attempted during the run, so
        the game now opens the account list (online_open_account_picker)
        for the next step."""
        following = self.next_step()
        if self.profile_want != "new" and following is not None and following[0] == "accounts" and not self.profile_retaken:
            self.profile_auto_dialog = t
            self.note(t, "the list of profiles: the list gone, the online task screen, then a dialog: the "
                      "game signed the profile in at once with the account it remembers, and the sign-in "
                      "ended there; the plan goes on to the main menu: Cancel, and the profile again")
            self.press(t, "a-button", PRESS_HOLD_SECONDS,
                       "step %d, the sign-in's dialog: Cancel, where its focus starts" % (self.index + 1))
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
        """Try the second profile item if B brings back the list.
        If the name screen closes without the list, press START to reopen it
        from the title."""
        if PROFILE_LIST in screens:
            self.profile_down(t, screens)
        elif PROFILE_NAME not in screens:
            self.press(t, "start-button", PRESS_HOLD_SECONDS, "step %d, the title again" % (self.index + 1))
            self.profile = ["title", screens, t, 1]

    def after_title(self, t, screens):
        """Try the second item when the list reopens after cancelling a name.
        After cancelling automatic sign-in, repeat the profile selection instead."""
        if PROFILE_LIST not in screens:
            return
        if self.profile[0] == "title":
            self.profile_down(t, screens)
        else:
            self.note(t, "the list of profiles again; the profile again")
            self.profile_retaken, self.profile = True, None

    def after_signin_cancel(self, t, screens):
        """Resume profile selection after canceling automatic sign-in.
        Wait for the dialog to close. If the list returns, choose again.
        If the title returns, press START to reopen the list. Stop the plan
        if neither returns."""
        if any(n in screens for n in PROFILE_DIALOGS):
            return
        if PROFILE_LIST in screens:
            self.note(t, "after Cancel: the list of profiles again; the profile again")
            self.profile_retaken, self.profile = True, None
        elif PROFILE_TITLE in screens:
            self.note(t, "after Cancel: the title")
            self.press(t, "start-button", PRESS_HOLD_SECONDS, "step %d, the title again" % (self.index + 1))
            self.profile = ["retitle", screens, t, 1]
        else:
            self.give_up(t, "after Cancel on the sign-in's dialog: %s, neither the title nor the list of profiles" % (
                ", ".join(screens) or "no screen"))

    def profile_down(self, t, screens):
        """Try the item below the first one, where the first saved profile
        appears if there is one. The focus starts on the first item.
        Send down and A as one tap. menu_pad.c presses A on the gamepad
        read immediately after the move."""
        self.tap(t, "dpad-down a-button", "step %d, the list of profiles: the item under the first" % (self.index + 1))
        self.profile_moved = True
        self.profile = ["chosen", screens, t, 1]

    def accounts_step(self, t, screens, settled, want, history):
        """Choose "Don't sign in" if WANT is None or the Nth account shown
        if WANT is N. Read the list (c_gamertag_select_screen) from the
        copy's memory with AccountList. Check the focus after each dpad
        tap, then press A on the requested item. The plan advances when
        the screens change and settle. In ("accounts", WANT, "a-button",
        HOLD), HOLD gives the retry button's hold time in seconds.
        With --taps, the planner ignores HOLD and taps the button.

        The focus starts on the account the profile remembers, if it is
        on this machine (focus_signed_in_gamertag). Otherwise the focus
        stays on the first item, "Don't sign in" when offered.
        If the list cannot be read, assume the focus
        is on "Don't sign in" unless a move is in progress. During a move,
        wait for a readable change in focus and retry the move as needed.
        Otherwise press A for that choice or tap down and A to try the
        first account for any numbered request.

        A copy without a network or a free network port can show the main
        menu without the list. Only a request for "Don't sign in" can
        advance there, once the menu has been up for MENU_SETTLE seconds."""
        what, where = "\"Don't sign in\"" if want is None else "account %d" % want, "the list of accounts"
        if self.accounts is not None:
            if PROFILE_ACCOUNTS not in screens:
                self.give_up(t, "the list of accounts left during a move")
                return
            view = self.read_accounts() if self.read_accounts else None
            if self.still_moving(t, self.accounts, self.accounts[2] if view is None or view["focus"] is None else view["focus"], where):
                return
            self.accounts = None
        since = history.get(self.copy.name, {}).get(SCREEN_OF_THE_MAIN_MENU)
        if want is None and since is not None and t - since >= MENU_SETTLE and SCREEN_OF_THE_MAIN_MENU in screens and \
                PROFILE_ACCOUNTS not in screens:
            self.note(t, "no list of accounts: the main menu came at once, as it does without a network")
            self.index += 1
            return
        if not settled and not self.account_moves or PROFILE_ACCOUNTS not in screens:
            return
        view = self.read_accounts() if self.read_accounts else None
        if not has_focused_item(view):
            self.note(t, "the list of accounts: not read from the copy's memory")
            if want is None:
                self.press(t, "a-button", PRESS_HOLD_SECONDS,
                           "step %d, the list of accounts: \"Don't sign in\", the first item" % (self.index + 1))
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
            self.press(t, "a-button", PRESS_HOLD_SECONDS, "step %d, the list of accounts: %s, in focus" % (
                self.index + 1, view["items"][targets[0]]["name"]))
            self.pressed = (t, screens, 1)
            self.account_moves = 0
        elif self.account_moves >= profile_move_limit(len(view["items"])):
            self.give_up(t, "the list of accounts: %d moves and the focus not on %s" % (self.account_moves, what))
        else:
            self.accounts = self.move_towards(t, view["focus"], targets[0], where, what)
            self.account_moves += 1
