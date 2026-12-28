"""Made-up games of a few screens, and the player let loose on them."""

from evening import Evening
from person import screens
from person.hands import GaveUp
from person.reading import CAMPAIGN, MENU
from person.troubled import Troubled
from rules.troubles import RATE


def player_settings(*, look_speed=3, inverted=0, vibration_disabled=0):
    """Build the settings tuple that Game.slot() reads and the player writes to the log."""
    return look_speed, inverted, vibration_disabled


DEFAULT_SETTINGS = player_settings()


class Screens:
    """A five-row main menu. Ignore the first LOST taps. A on the last row opens settings."""

    def __init__(self, lost=0):
        # The keys are window identifiers from person.reading.WINDOWS. Rows start at zero.
        self.screens, self.rows, self.dialogs = {"5.4": screens.MAIN}, {"5.4": 0}, {}
        self.lost, self.stick = lost, (0, 32767, 0, 0)
        self.state, self.tick, self.map, self.map_key, self.paused, self.scene = MENU, 0, "A", "m", 0, 0
        self.pads, self.asked, self.slots = [True] * 4, [0] * 4, [DEFAULT_SETTINGS, None, None, None]
        self.memory = None

    def look(self):
        self.tick += RATE

    def top(self):
        return "5.4", self.screens["5.4"]

    def seen(self):
        return "%x:%d" % (self.screens["5.4"], self.rows["5.4"])

    def sticks(self, pad):
        return self.stick

    def press(self, line):
        """A line of the gamepad's script; only a tap does anything."""
        button = line.split()[-1]
        if "tap" not in line:
            return
        if self.lost:
            self.lost -= 1
        else:
            self.tapped(button)

    def tapped(self, button):
        if button.startswith("dpad"):
            self.rows["5.4"] = (self.rows["5.4"] + (1 if button == "dpad-down" else -1)) % 5
        elif button == "start-button":
            self.screens.pop("2", None)
        elif button == "a-button" and self.rows["5.4"] == 4:
            self.screens["5.4"] = screens.SETTINGS


class SignIn(Screens):
    """A second player signs in. The profile list and keyboard each appear four calls to look() after A."""

    def __init__(self):
        super().__init__()
        self.screens, self.rows = {"5.4": screens.SIGN_IN}, {"5.4": 0, "3.4": 0}
        self.pending_screens = []  # Each entry holds [looks remaining, window, screen].

    def look(self):
        super().look()
        if self.pending_screens:
            self.pending_screens[0][0] -= 1
            if not self.pending_screens[0][0]:
                window, screen = self.pending_screens.pop(0)[1:]
                self.screens[window] = screen

    def tapped(self, button):
        if button == "a-button":
            window, screen = ("2", screens.KEYBOARD) if "3.4" in self.screens else ("3.4", screens.PROFILES)
            self.pending_screens.append([4, window, screen])
        elif button == "start-button" and "2" in self.screens:
            self.screens = {"5.4": screens.EDIT}
        elif button == "b-button" and self.screens["5.4"] == screens.EDIT:
            self.screens["5.4"], self.slots[1] = screens.SIGN_IN, DEFAULT_SETTINGS


class Lobby(Screens):
    """Simulate a lobby where the map list stays open for 12 calls to look() after selection.
    When the lobby is in front, a directional tap freezes the game clock for five calls.
    Pressing A too soon cancels the move."""

    def __init__(self):
        super().__init__()
        self.screens, self.rows = {"5.4": screens.LOBBY}, {"5.4": 0, "3.4": 0}
        self.side = 0
        self.looks_until_map_list_closes = 0
        self.frozen_looks_left = 0

    def top(self):
        return ("3.4", self.screens["3.4"]) if "3.4" in self.screens else ("5.4", self.screens["5.4"])

    def look(self):
        if self.frozen_looks_left:
            self.frozen_looks_left -= 1
        else:
            super().look()
        if self.looks_until_map_list_closes:
            self.looks_until_map_list_closes -= 1
            if not self.looks_until_map_list_closes:
                del self.screens["3.4"]

    def tapped(self, button):
        front = self.screens.get("3.4")
        if front == screens.SQUAD and button == "a-button":
            self.screens["3.4"] = screens.MAPS
        elif front == screens.MAPS and button == "a-button":
            self.looks_until_map_list_closes = 12
        elif front is None and button.startswith("dpad"):
            self.frozen_looks_left = 5
            if button in ("dpad-left", "dpad-right"):
                self.side = int(button == "dpad-right")
        elif front is None and self.frozen_looks_left:
            self.side = 0
        elif front is None and self.side:
            self.screens["3.4"] = screens.SQUAD


class Endless(Screens):
    """A campaign whose opening scene never ends, whatever is pressed."""

    def __init__(self):
        super().__init__()
        self.state, self.scene = CAMPAIGN, 1

    def press(self, line):
        pass


class Opening(Screens):
    """From the title screen to the main menu and the settings; with a new player if NEW."""

    def __init__(self, new=True, settings=DEFAULT_SETTINGS):
        super().__init__()
        self.screens["5.4"], self.new, self.tick, self.slots = screens.TITLE, new, 400, [None] * 4
        self.settings = settings

    def tapped(self, button):
        now = self.screens["5.4"]
        go = {(screens.TITLE, "start-button"): screens.PROFILES,
              (screens.PROFILES, "a-button"): screens.KEYBOARD if self.new else screens.MAIN,
              (screens.KEYBOARD, "start-button"): screens.MAIN}.get((now, button))
        if go:
            self.screens["5.4"] = go
            self.slots[0] = self.settings if go == screens.MAIN else None
        elif now == screens.MAIN:
            super().tapped(button)


class Asked:
    """A test run that records faults, reports and requests to close the window."""

    def __init__(self, folder):
        self.folder, self.faults, self.told, self.closed = folder / "out", [], [], 0
        self.pads = None
        self.folder.mkdir(exist_ok=True)

    def close(self):
        self.closed += 1


def heard(player, game):
    """Replace the player's say method so it also sends each line to the made-up game.
    Return the same player."""
    say = player.say

    def send_lines(*lines):
        """Record the whole batch before sending its lines to the game in order."""
        say(*lines)
        for line in lines:
            game.press(line)

    player.say = send_lines
    return player


def advance_player(player, running, second):
    """Read the game and run one step at SECOND. Return False when the steps have ended."""
    player.look(float(second))
    try:
        next(running)
    except StopIteration:
        return False
    return True


def play(folder, game, steps, looks=80):
    """Advance STEPS once per simulated second for at most LOOKS seconds.
    Return the player, the GaveUp message or None, and the text of events.tsv."""
    player = heard(Evening(game, str(folder / "pad.txt"), str(folder / "out"), 1), game)
    running = steps(player)
    fault = None
    for second in range(looks):
        try:
            if not advance_player(player, running, second):
                break
        except GaveUp as e:
            fault = str(e)
            break
    return player, fault, (folder / "out" / "events.tsv").read_text()


def troubled(folder, game, steps, looks=120):
    """Run STEPS with trouble.py's player until they finish, the player asks to close the window or LOOKS seconds pass.
    Return the run so the caller can check its faults and close count."""
    run = Asked(folder)
    player = heard(Troubled(game, run), game)
    running = steps(player)
    for second in range(looks):
        if not advance_player(player, running, second) or run.closed:
            break
    player.events.close()
    return run
