"""Sign extra gamepads into one copy for a plan from menu_plans.py.

Start at guests_step for both guest sign-in and profile creation.
Planner in menu_planner.py inherits these steps and keeps each guest's
progress between calls."""
from menu_plans import (CHANGE_WAIT, EDIT_SCREEN, END_SETTLE, GUESTS_MARK, GUEST_WAIT, PRESSES, PROFILE_DIALOGS,
                        PROFILE_NAME, SIGN_IN_SCREEN)
from menu_screens import LOBBY_SCREEN, PROFILE_LIST, ProfileList, create_profile_position


class GuestSteps:
    """How a copy's guests come in, one after another.

    self.guest is the turn under way: [the guest, counted from 0, its phase,
    when the phase began or last retried, how many attempts]. Presses to
    move through the profile list do not count. The phases are
    "next" (the guest's turn starts), "asked" (it asked for the list of
    profiles), "taken" (it pressed A on a profile), "named" (it accepted a
    new profile's name) and "closing" (B closes the list or the edit menu)."""

    def guests_step(self, t, screens, history, settled, make):
        """Signs guests in or creates profiles for them, one guest at a time.
        With MAKE each guest tries to create a profile from the sign-in screen.
        Without it each takes the profile in focus from the lobby.
        Opening the list, accepting a name and closing a menu take at most
        PRESSES tries, CHANGE_WAIT apart. Closing still waits after the last try."""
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
        self.guest_outcomes.append((t, guest + 1, how))
        self.guest = [guest + 1, "next", t, 0]

    def guest_fails(self, t, how, words):
        guest = self.guest[0]
        self.give_up(t, "guest %d: %s" % (guest + 1, words))
        self.guest_outcomes.append((t, guest + 1, how))

    def guest_starts(self, t, screens, history, settled, make, home):
        """A guest picks up a gamepad and asks for the list of profiles."""
        guest, count = self.guest[0], self.copy.made_guests if make else self.copy.guests
        if guest >= count:
            if not make:
                history.setdefault(self.copy.name, {})[GUESTS_MARK] = t
                self.note(t, "the guests: %d of %d are in" % (sum(1 for _, _, how in self.guest_outcomes if how == "in"), count))
            self.guest = None
            self.index += 1
        elif home in screens and PROFILE_LIST not in screens and settled:
            with open(self.pad_file, "a") as f:
                f.write("pad %d plug\n" % (guest + 2))
            self.tap(t, "a-button" if make else "start-button", "step %d, %s: guest %d" % (self.index + 1, home, guest + 1), guest + 2)
            self.guest = [guest, "asked", t, 1]

    def guest_picks(self, t, screens, history, settled, make, home):
        """Wait for the profile list and retry the opening press if needed.
        With make set, move up to "create new profile" if the entry and
        the focus are both known. Otherwise accept the item in focus.
        Close an empty list without signing in."""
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
        wanted = create_profile_position(items) if make else None
        if not items:
            self.guest_tap(t, "b-button", "no profile is left for it (the game offers only saved ones that nobody has): it stays out",
                           "closing")
        elif wanted is not None and focus not in (None, wanted):
            self.tap(t, "dpad-up", "step %d, guest %d: towards \"create new profile\"" % (self.index + 1, guest + 1), guest + 2)
            self.since = t
        else:
            self.guest_tap(t, "a-button", "the item in focus" if focus is None else items[focus]["name"], "taken")

    def guest_waits(self, t, screens, history, settled, make, home):
        """Its profile is taken: it comes into the session, or a new one asks for its name."""
        guest, _, at, _ = self.guest
        details = self.read_session_details() if self.read_session_details else None
        if make and PROFILE_NAME in screens:
            if t - self.since >= END_SETTLE:
                self.guest_tap(t, "start-button", "the name the game offers", "named")
        elif not make and details is not None and details["local"][guest + 1] and PROFILE_LIST not in screens:
            self.note(t, "guest %d is in: %d machine(s) and %d player(s) in the session, %.0f s after its A" % (
                guest + 1, details["members"] or 0, details["players"] or 0, t - at))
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
        """Finish this guest's turn when the original screen settles
        and both the profile list and the edit menu are gone.
        Retry B up to PRESSES total presses, then keep waiting."""
        _, _, at, presses = self.guest
        if home in screens and PROFILE_LIST not in screens and EDIT_SCREEN not in screens and settled:
            self.guest_done(t, "made" if make else "no profile left")
        elif t - at >= CHANGE_WAIT and presses < PRESSES:
            self.guest_tap(t, "b-button", "B again", "closing", presses + 1)
