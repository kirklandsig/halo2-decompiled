#!/usr/bin/env python3
"""port/longrun/trouble.py: what a player and a PC do to the game that no evening had: the window closed on every screen, a PC that
sleeps, a sound card that goes and comes back another one, a folder for the saves that is full or may not be written to.

    python3 port/longrun/trouble.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE [--only NAME ...] [--out FOLDER]
    python3 port/longrun/trouble.py --list

Linux, headless (the window is on the library's driver that shows nothing), with the player's own files. The image is started as a
player's start file does, with no link before it, two at a time (--jobs). The player is evening.py's: it reads the running game and
presses when the screen it wants is there. Each case is judged by the functions below, which evening_test.py tries on made-up runs
with no data. What each case does and must show is in README.md, "What a player and a PC do to it".

    closes-menus, closes-campaign, closes-shared    one start after another on the same drives; each goes on to the next screen of
                                                    the list, sees on its way that the player, the settings and the campaign are
                                                    as the start before left them, and closes the window there
    sleep-stop      the program stood still for some seconds, in the menus, in a loading screen, in a level and in a shared game
    sleep-night     the steady clock eight hours further in the same places (host/stand_in_clock.c)
    card            the sound card gone in a level for some seconds, and back with six speakers for two (host/stand_in_card.c)
    folder-closed   the saves' folder made read-only while a level is played, and open again
    folder-full     the disk of the drives full while a level is played, and with room again (a small disk of the run's own)
"""

import argparse
import concurrent.futures
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import time

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import campaign                                                                                             # noqa: E402
import evening                                                                                              # noqa: E402
from evening import CAMPAIGN, MENU, SHARED, GaveUp                                                          # noqa: E402

CLOSES = {"closes-menus": ("name", "title", "players", "main", "settings", "controller", "saving", "sign-in", "lobby", "maps"),
          "closes-campaign": ("campaign menu", "difficulty", "loading", "scene", "level", "pause", "question"),
          "closes-shared": ("shared loading", "shared game", "shared pause", "statistics")}
CASES = tuple(CLOSES) + ("sleep-stop", "sleep-night", "card", "folder-closed", "folder-full")
LEVEL = ("scene", "level", "pause", "question")         # where a close leaves the level first
RATE = 30                                               # the game's ticks a second
CLOCK_NIGHT = 8 * 3600


# ---- what is judged: each gives the faults it finds
def judge_close(place, seconds, status, lines):
    """A start whose window was closed at PLACE, SECONDS before the program was gone with STATUS (none: it had to be ended)."""
    faults = []
    waits = place in LEVEL
    if status is None:
        faults.append("the program did not end")
    elif status != -signal.SIGINT:
        faults.append("the program ended with %s, not as at Ctrl+C" % status)
    if status is not None and seconds > (45 if waits else 10):
        faults.append("the program took %.0f s to end" % seconds)
    if not any("port window: the window was closed; " in line for line in lines):
        faults.append("the window did not say that it was closed")
    if waits != any("the window was closed in a campaign level" in line for line in lines):
        faults.append("the level was not left first" if waits else "a level was left where none is played")
    if any("the level did not end" in line for line in lines):
        faults.append("the level did not end")
    return faults + crashes(lines)


CRASH = re.compile(r"port runtime: .*(?:crash|signal (?:11|4|6|7|8)\b)|Segmentation|AddressSanitizer|terminate called", re.I)


def crashes(lines):
    return ["a crash: " + line[:160] for line in lines if CRASH.search(line)][:3]


def judge_sleep(place, before, after, seconds, state_before, state_after):
    """BEFORE and AFTER: the game's ticks at the PC's waking and SECONDS later. The game must not have gone on in its sleep, nor
    make up for it now, and be where it was."""
    faults = []
    if state_after != state_before:
        faults.append("the game is in another place after it (%s, was %s)" % (state_after, state_before))
    elif None in (before, after):
        faults.append("the game's time cannot be read")
    elif after - before > (seconds + 1) * RATE * 1.15 + 6:
        faults.append("the game runs ahead: %d ticks in %.1f s" % (after - before, seconds))
    elif after <= before:
        faults.append("the game stands still")
    return ["%s: %s" % (place, fault) for fault in faults]


def judge_card(ticks, heard_before, heard_after, lines):
    """TICKS a second while the card was away; the sounds HEARD (buffers playing) before and after; the port's lines (which say
    the first time it goes and comes; the others are counted, judge_cards)."""
    faults = []
    if ticks < 1:
        faults.append("the game stood still while there was no card")
    if heard_before and not heard_after:
        faults.append("nothing plays after the card is back")
    if not any(line.startswith("sound: ") and "no sound device now" in line for line in lines):
        faults.append("nobody said that the card is gone")
    if not any(line.startswith("sound: ") and "a sound device opened" in line for line in lines):
        faults.append("the card was not taken again")
    return faults + crashes(lines)


def judge_cards(times, lines):
    """What the port counted by the end of a run whose card was taken TIMES times."""
    counted = [int(m.group(1)) for m in (re.match(r"sound: .* the host stopped (\d+) times", line) for line in lines) if m]
    return [] if counted == [times] else ["the card went %d times, the port counted %s" % (times, counted or "none")]


def judge_folder(kind, kept, found, lines):
    """A level saved and left while the saves' folder could not take it, then with the folder as it was. KEPT: (map, tick) of
    the last save that did get there; FOUND: what the campaign goes on with. That save must not be lost (a newer one may have
    been written over it where it lay), and the player be told why."""
    faults = []
    if found is None:
        faults.append("the campaign does not go on")
    elif kept and found[0] != kept[0]:
        faults.append("another map (%s) than the last whole save's (%s)" % (found[0], kept[0]))
    elif kept and found[1] < kept[1]:
        faults.append("an older place (tick %d) than the last whole save's (%d)" % (found[1], kept[1]))
    if not any("port runtime: drives: " in line for line in lines):
        faults.append("nobody said that the folder is %s" % ("full" if kind == "folder-full" else "closed to writing"))
    return faults + crashes(lines)


# ---- the player
class Careful(evening.Player):
    """evening.py's player with the ways to each screen of CLOSES, and the troubles."""

    def __init__(self, game, run):
        self.run = run
        super().__init__(game, str(run.folder / "pad.txt"), str(run.folder), run.seconds)
        self.progress = campaign.Progress(lambda what: self.note("RULES " + what))
        self.saved = self.saved_at = None

    def look(self, now):
        super().look(now)
        store = self.game.memory.at(campaign.STORE) if getattr(self.game, "memory", None) else None
        if store:
            self.saved = self.game.memory.word(store + campaign.STORE_SAVED, "<B")
            self.saved_at = self.game.memory.word(store + campaign.STORE_TIME, "<i")
            self.progress.look(now, self.game.state, self.game.map, self.game.tick, self.saved, self.saved_at)

    def fault(self, what):
        self.run.faults.append(what)
        self.note("FAULT " + what)

    def begin(self, kept):
        """From the title to the main menu; KEPT is what an earlier start on these drives left: {"player": bool, "settings": words}."""
        if not (yield from self.until(lambda: self.shows(evening.TITLE), 180)):
            raise GaveUp("no title screen")
        yield from self.until(lambda: self.game.tick >= 230, 90)
        yield from self.press("start-button", (evening.PROFILES, evening.MAIN))
        yield from self.wait(1)
        yield from self.press("a-button", (evening.KEYBOARD, evening.MAIN))
        if self.shows(evening.KEYBOARD):
            if kept.get("player"):
                self.fault("the player's profile is gone")
            yield from self.press("start-button", (evening.MAIN,), seconds=30)
        yield from self.until(lambda: self.game.slots[0] is not None, 10)
        kept["player"] = True
        now = self.words_of(self.game.slots[0])
        if kept.get("settings") and now not in kept["settings"]:
            self.fault("the settings are %s, left as %s" % (now, " or ".join(kept["settings"])))
        kept["settings"] = (now,)
        self.known.add(1)

    def to_controller(self):
        yield from self.main_row(-1, evening.SETTINGS)
        yield from self.choose(0, evening.PROFILE_LIST)
        yield from self.press("a-button", evening.PROFILE_ACTIONS)
        yield from self.choose(0, evening.EDIT)
        yield from self.choose(0, evening.CONTROLLER)

    def new_look_speed(self):
        """The look speed a row on, taken, back on the profile's page: not saved until that is left. Gives the settings with it, as
        words_of writes them (the slot shows them only once they are saved)."""
        look, *rest = (self.words_of(self.game.slots[0]) or "").split("/")
        yield from self.choose(2, evening.LOOK_SPEED)
        down = (self.game.rows.get(self.game.top()[0]) or 0) < 5
        self.tap("dpad-down" if down else "dpad-up")
        yield from self.wait(1.5)
        self.tap("a-button")
        if not (yield from self.until(lambda: self.shows(evening.CONTROLLER), 5)):
            yield from self.press("b-button", evening.CONTROLLER)
        yield from self.wait(1)
        return "/".join([str(int(look) + (1 if down else -1))] + rest) if look.isdigit() else None

    def to_level(self, kept, new=True):
        """The campaign begun, or gone on with when an earlier start left it."""
        yield from self.main_row(0, evening.CAMPAIGN_MENU)
        if kept.get("place"):
            self.progress.out = self.game.letters.setdefault(kept["place"][0], chr(65 + len(self.game.letters))), kept["place"][1], True
            yield from self.row(0)
            self.tap("a-button")
        else:
            yield from self.choose(0, (evening.LEVELS, evening.DIFFICULTY))
            if self.shows(evening.LEVELS):
                yield from self.press("a-button", evening.DIFFICULTY)
            self.tap("a-button")

    def in_level(self):
        if not (yield from self.until(lambda: self.game.state == CAMPAIGN and self.game.tick, 420)):
            raise GaveUp("the campaign did not start")
        yield from self.wait(4)

    def played(self, seconds=600):
        """Until the level itself is played: scenes skipped as a player does, and the next level read. (A film that was left goes on
        with its end: the game's time then stands until the level behind it is there.)"""
        end = self.now + seconds
        while self.now < end and self.game.state == CAMPAIGN:
            tick = self.game.tick or 0
            if self.game.scene:
                self.say("+0 press a-button 1")
            yield from self.wait(6)
            if not self.game.scene and (self.game.tick or 0) > tick + 40:
                return
        raise GaveUp("no level to play came")

    def place_of(self):
        return self.game.map_key, self.saved_at if self.saved else self.game.tick

    def to(self, place, kept):
        """The way to PLACE of CLOSES from the program's start."""
        if place in ("title", "players", "name"):
            if not (yield from self.until(lambda: self.shows(evening.TITLE), 180)):
                raise GaveUp("no title screen")
            if place == "title":
                return (yield from self.wait(3))
            yield from self.until(lambda: self.game.tick >= 230, 90)
            yield from self.press("start-button", (evening.PROFILES, evening.MAIN))
            if place == "name":
                yield from self.press("a-button", evening.KEYBOARD)
                self.tap("dpad-right")
                yield from self.wait(1)
                self.tap("a-button")
            return (yield from self.wait(2))
        yield from self.begin(kept)
        yield from self.wait(2)
        if place == "settings":
            yield from self.main_row(-1, evening.SETTINGS)
        elif place in ("controller", "saving"):
            yield from self.to_controller()
            old = self.words_of(self.game.slots[0])
            kept["settings"] = (old, (yield from self.new_look_speed()))    # (either is whole)
            if place == "saving":
                yield from self.press("b-button", evening.EDIT)
                self.tap("b-button")                                        # (this one writes the profile)
                yield from self.wait(self.run.after)
        elif place in ("sign-in", "lobby", "maps") or place.startswith(("shared", "statistics")):
            yield from self.main_row(2, evening.SIGN_IN)
            if place != "sign-in":
                if kept.get("second"):
                    self.known.add(2)
                yield from self.wait(2)
                yield from self.join(2, evening.SIGN_IN)
                kept["second"] = True
                yield from self.press("a-button", evening.LOBBY, seconds=25)
                yield from self.wait(3)
            if place == "maps":
                self.tap("dpad-right")
                yield from self.wait(1.5)
                yield from self.press("a-button", evening.SQUAD)
                yield from self.choose(0, evening.MAPS)
            elif place.startswith(("shared", "statistics")):
                yield from self.shared(place)
        elif place in ("campaign menu", "difficulty"):
            yield from self.main_row(0, evening.CAMPAIGN_MENU)
            if place == "difficulty":
                yield from self.choose(0, (evening.LEVELS, evening.DIFFICULTY))
                if self.shows(evening.LEVELS):
                    yield from self.press("a-button", evening.DIFFICULTY)
        elif place == "loading":
            yield from self.to_level(kept)
            yield from self.until(lambda: self.shows(evening.CAMPAIGN_WAIT), 20)
            yield from self.wait(2)
            if self.game.state == CAMPAIGN:
                self.note("the level is there already")
        elif place in LEVEL:
            yield from self.to_level(kept)
            yield from self.in_level()
            if place != "scene":
                yield from self.played()                # (no pause screen in a scene that plays, either)
                yield from self.walk(12, [1], fire=False)
            if place in ("pause", "question"):
                yield from self.press("start-button", evening.PAUSE)
            if place == "question":
                yield from self.onto(evening.PAUSE_LAST[evening.PAUSE])
                yield from self.press("a-button", evening.CHOICE)
        yield from self.wait(2)

    def shared(self, place):
        self.tap("a-button")
        if place == "shared loading":
            return (yield from self.wait(3))
        if not (yield from self.until(lambda: self.game.state == SHARED and (self.game.tick or 0) > 0, 300)):
            raise GaveUp("the shared game did not start")
        yield from self.wait(10)
        if place == "shared pause":
            yield from self.press("start-button", evening.SHARED_PAUSE)
        elif place == "statistics":
            for _ in range(4):
                if self.game.state != SHARED:
                    break
                self.tap("start-button")
                if not (yield from self.until(lambda: self.shows(evening.SHARED_PAUSE), 8)):
                    continue
                yield from self.wait(1.5)
                yield from self.onto(evening.PAUSE_LAST[evening.SHARED_PAUSE])
                yield from self.press("a-button", evening.CHOICE)
                yield from self.onto(0)
                self.tap("a-button")
                yield from self.until(lambda: self.game.state != SHARED, 25)
            yield from self.until(lambda: self.shows(evening.STATISTICS), 60)

    def close_at(self, place, kept):
        yield from self.to(place, kept)
        if place in LEVEL:
            kept["place"] = self.place_of()
        self.note("CLOSE at %s: %s" % (place, self.game.seen()))
        self.run.close()
        yield from self.wait(90)                        # (the program is gone long before that)

    # ---- a PC that sleeps
    def sleeps(self, kept):
        yield from self.begin(kept)
        yield from self.wait(3)
        yield from self.sleep("main menu")
        yield from self.to_level(kept)
        yield from self.until(lambda: self.shows(evening.CAMPAIGN_WAIT), 20)
        yield from self.wait(2)
        yield from self.sleep("loading screen", loading=True)
        yield from self.in_level()
        yield from self.sleep("opening scene")
        yield from self.played()
        self.say("+0 stick left 0 1")
        yield from self.wait(1)
        yield from self.sleep("level")
        self.say("+0 release")
        yield from self.press("start-button", evening.PAUSE)
        yield from self.wait(1)
        yield from self.sleep("pause screen", stands=True)
        yield from self.press("b-button", (evening.MAIN,), tries=1, seconds=1) if self.game.state == MENU else self.off_pause()
        yield from self.quit_campaign()
        yield from self.main_row(2, evening.SIGN_IN)
        yield from self.wait(2)
        yield from self.join(2, evening.SIGN_IN)
        yield from self.press("a-button", evening.LOBBY, seconds=25)
        yield from self.wait(3)
        yield from self.shared("shared game")
        yield from self.sleep("shared game")
        self.note("END of the sleeps")
        self.run.close()
        yield from self.wait(60)

    def off_pause(self):
        self.tap("b-button")
        yield from self.until(lambda: not self.shows(evening.PAUSE), 8)
        yield from self.wait(1)

    def sleep(self, place, stands=False, loading=False):
        """The PC sleeps at PLACE; the game must be there after it, at its own pace."""
        state = self.game.state
        heard = self.game.sounds()[0]
        before = self.game.tick
        self.run.sleep(self)
        yield
        woke, tick = self.now, self.game.tick
        if tick is not None and before is not None and tick - before > RATE * 8:
            self.fault("%s: %d ticks went by in the sleep" % (place, tick - before))
        yield from self.wait(8)
        words = "SLEPT at %s: ticks %s before, %s at the waking, %s after %.1f s; %s sounds before, %s after" % (
            place, before, tick, self.game.tick, self.now - woke, heard, self.game.sounds()[0])
        self.note(words)
        self.run.told.append(words)
        if not (stands or loading):
            for fault in judge_sleep(place, tick, self.game.tick, self.now - woke, state, self.game.state):
                self.fault(fault)
        elif stands and self.game.tick != tick:
            self.fault("%s: the level goes on behind it" % place)

    # ---- a card that goes
    def card(self, kept):
        yield from self.begin(kept)
        yield from self.to_level(kept)
        yield from self.in_level()
        yield from self.played()
        for wait, speakers in self.run.cards:
            tick, began = self.game.tick, self.now
            yield from self.wait(4)
            usual = ((self.game.tick or 0) - (tick or 0)) / (self.now - began)
            before, tick, began = self.game.sounds()[0], self.game.tick, self.now
            (self.run.folder / "card.txt.new").write_text("%d %s\n" % (wait * 1000, speakers))
            os.replace(self.run.folder / "card.txt.new", self.run.folder / "card.txt")
            yield from self.wait(wait)
            ticks = ((self.game.tick or 0) - (tick or 0)) / (self.now - began)
            yield from self.wait(8)
            words = "CARD gone for %d s, back with %s: %.1f ticks a second meanwhile, %.1f before; %d sounds before, %d after" % (
                wait, "the same speakers" if not speakers else "%d speakers" % len(speakers.split(",")), ticks, usual, before,
                self.game.sounds()[0])
            self.note(words)
            self.run.told.append(words)
            for fault in judge_card(ticks, before, self.game.sounds()[0], self.run.lines()):
                self.fault(fault)
        self.run.close()
        yield from self.wait(60)

    # ---- a folder that takes nothing
    def folder(self, kept):
        kind = self.run.case
        yield from self.begin(kept)
        yield from self.to_level(kept)
        yield from self.in_level()
        yield from self.played()
        yield from self.walk(12, [1], fire=False)
        yield from self.quit_campaign()                 # a whole save, with room for it
        kept["place"] = self.progress.out and (self.run.key, self.progress.out[1])
        self.note("KEPT with room: %s" % (kept["place"],))
        yield from self.to_level(kept)
        yield from self.in_level()
        yield from self.played()
        yield from self.walk(12, [1], fire=False)
        self.run.block(True)
        self.note("the folder takes nothing from here")
        yield from self.quit_blocked()
        self.run.told.append("left with the folder %s: the game shows %s" % (
            "full" if kind == "folder-full" else "closed", self.game.seen()))
        self.stop("after the save that could not be")
        yield from self.to_menu()
        # settings changed meanwhile: what does the game say?
        yield from self.to_controller()
        yield from self.new_look_speed()
        yield from self.press("b-button", evening.EDIT)
        self.tap("b-button")
        yield from self.wait(6)
        self.run.told.append("settings saved there: the game shows %s" % self.game.seen())
        self.stop("settings that could not be saved")
        self.run.block(False)
        self.note("the folder takes files again")
        yield from self.to_menu()
        found = None
        self.progress.out = None
        yield from self.main_row(0, evening.CAMPAIGN_MENU)
        yield from self.row(0)
        self.tap("a-button")
        if (yield from self.until(lambda: self.game.state == CAMPAIGN and self.game.tick, 300)):
            found = self.game.map_key, self.game.tick
        self.run.told.append("gone on with after it at tick %s, the whole save's %s" % (
            found and found[1], kept["place"] and kept["place"][1]))
        for fault in judge_folder(kind, kept["place"], found, self.run.lines()):
            self.fault(fault)
        if found:
            yield from self.wait(5)
            yield from self.quit_campaign()             # and one with room again
        self.run.close()
        yield from self.wait(60)

    def quit_blocked(self):
        """The pause screen's quit, whatever comes after it."""
        yield from self.press("start-button", evening.PAUSE)
        yield from self.wait(1)
        yield from self.onto(evening.PAUSE_LAST[evening.PAUSE])
        yield from self.press("a-button", evening.CHOICE)
        yield from self.onto(0)
        self.tap("a-button")
        yield from self.until(lambda: self.game.state != CAMPAIGN, 40)
        yield from self.wait(8)


# ---- one start of the game
class Run:
    def __init__(self, args, case, name, folder, drives, step, kept, seconds):
        self.args, self.case, self.name, self.folder, self.drives, self.kept = args, case, name, folder, drives, kept
        self.step, self.seconds, self.faults, self.told, self.after = step, seconds, [], [], 0.0
        self.process = self.closed_at = self.memory = self.player = self.key = None
        self.cards = ((8, ""), (3, "1,2,3,7,5,6"), (3, "1,2"))      # card: seconds without one, the speakers of the next

    def environment(self):
        env = {k: v for k, v in os.environ.items() if not k.startswith(("HALO2_PORT_", "SDL_", "SOUND_STAND_IN", "STAND_IN_"))
               and k not in ("DISPLAY", "WAYLAND_DISPLAY", "WAYLAND_SOCKET", "LD_PRELOAD")}
        f = self.folder
        env.update({
            "LP_NUM_THREADS": env.get("LP_NUM_THREADS", "2"), "HALO2_PORT_ROOT": str(self.drives),
            "HALO2_PORT_DRIVE_D": self.args.data, "HALO2_PORT_XBE": self.args.xbe, "HALO2_PORT_GAMEPAD_SCRIPT": str(f / "pad.txt"),
            "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW": "1", "HALO2_PORT_WINDOW": "1", "HALO2_PORT_WINDOW_SCALE": "1",
            "HALO2_PORT_WINDOW_DRIVER": "dummy", "SDL_VIDEODRIVER": "dummy", "HALO2_PORT_WINDOW_KEY_SCRIPT": str(f / "keys.txt"),
            "HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW": "1", "HALO2_PORT_GRAPHICS": "vulkan", "HALO2_PORT_DRAW_FRAMES": "4",
            "HALO2_PORT_SOUND_OUTPUT": "pulse", "HALO2_PORT_SOUND_PULSE_LIBRARY": str(self.args.out / "card.so"),
            "STAND_IN_CARD_ASK": str(f / "card.txt"), "SOUND_STAND_IN_LOST": "0" * 20, "SOUND_STAND_IN_SPEAKERS": "1,2"})
        if self.case == "sleep-night":
            (f / "clock.txt").write_text("0\n")
            env.update(STAND_IN_CLOCK=str(f / "clock.txt"), LD_PRELOAD=str(self.args.out / "clock.so"))
        if self.args.pictures:
            env["HALO2_PORT_FRAME_FILE"] = os.environ["HALO2_PORT_FRAME_FILE"] = str(f / "frame.bmp")
        return env

    def lines(self):
        try:
            return (self.folder / "stderr.txt").read_text(errors="replace").splitlines()
        except OSError:
            return []

    def close(self):
        self.closed_at = time.monotonic()
        with open(self.folder / "keys.txt", "a") as f:
            f.write("+0 close\n")

    def sleep(self, player):
        """The PC asleep: the program stopped for some seconds, or its steady clock a night further on."""
        if self.case == "sleep-stop":
            os.kill(self.process.pid, signal.SIGSTOP)
            time.sleep(self.args.stopped)
            os.kill(self.process.pid, signal.SIGCONT)
        else:
            ahead = int((self.folder / "clock.txt").read_text()) + CLOCK_NIGHT
            (self.folder / "clock.new").write_text("%d\n" % ahead)
            os.replace(self.folder / "clock.new", self.folder / "clock.txt")
            time.sleep(0.3)
        player.look(time.monotonic() - self.began)

    def inside(self, path):
        """A path as the program sees it (a small disk of its own is mounted for it alone)."""
        return "/proc/%d/root%s" % (self.process.pid, path) if self.case == "folder-full" else str(path)

    def block(self, closed):
        if self.case == "folder-full":
            filler = self.inside(self.drives / "filler")
            if not closed:
                os.unlink(filler)
                return
            with open(filler, "wb", buffering=0) as f:
                try:
                    while f.write(b"\0" * 65536):
                        pass
                except OSError:
                    pass
            return
        for top, folders, files in os.walk(self.drives, topdown=False):
            if pathlib.Path(top).relative_to(self.drives).parts[:1] in (("z",), ("n",)):
                continue
            for name in files:
                os.chmod(os.path.join(top, name), 0o444 if closed else 0o644)
            if top != str(self.drives):
                os.chmod(top, 0o555 if closed else 0o755)

    def go(self):
        """Starts the program, plays, waits for its end; gives (seconds from the close to the end, status or None)."""
        f = self.folder
        shutil.rmtree(f, ignore_errors=True)
        f.mkdir(parents=True)
        self.drives.mkdir(parents=True, exist_ok=True)
        (f / "pad.txt").write_text("".join("100000 pad %d release\n" % pad for pad in (2, 3, 4)))
        (f / "keys.txt").write_text("")
        command = [str(self.args.image)]
        if self.case == "folder-full":
            command = ["unshare", "-rm", "sh", "-c", 'mount -t tmpfs -o size=%s none "$1" && shift && exec "$@"' % self.args.disk, "sh",
                       str(self.drives)] + command
        with open(f / "stdout.txt", "wb") as out, open(f / "stderr.txt", "wb") as err:
            self.process = subprocess.Popen(command, cwd=str(f), env=self.environment(), stdin=subprocess.DEVNULL, stdout=out, stderr=err)
        self.began = time.monotonic()
        steps = player = None
        try:
            while self.process.poll() is None:
                now = time.monotonic() - self.began
                if now > self.seconds or (self.closed_at and time.monotonic() - self.closed_at > 80):
                    break
                if player is None and now > 2 and self.args.image.name in os.path.realpath("/proc/%d/exe" % self.process.pid):
                    self.memory = evening.Memory(self.process.pid, self.args.symbols)
                    player = self.player = Careful(evening.Game(self.memory), self)
                    player.look(now)
                    steps = self.step(player)
                elif player:
                    player.look(now)
                    if player.game.state == CAMPAIGN:
                        self.key = player.game.map_key
                    try:
                        next(steps)
                    except StopIteration:
                        break
                    except GaveUp as e:
                        player.fault("gave up: %s" % e)
                        player.stop("gave up")
                        break
                time.sleep(0.2)
        finally:
            ended, status = time.monotonic(), self.process.poll()
            if status is None:
                self.process.terminate()
                try:
                    self.process.wait(30)
                except subprocess.TimeoutExpired:
                    self.process.kill()
                    self.process.wait()
        if player:
            player.events.close()
            self.faults += ["the campaign's rules: %s" % n for n in [player.progress.faults] if n]
        return ended - (self.closed_at or ended), status


def one(args, case):
    """A case from its first start to its last: (faults, what is to be told)."""
    top = args.out / case
    drives, kept, faults, told = top / "drives", {}, [], []
    shutil.rmtree(drives, ignore_errors=True)
    if case in CLOSES:
        places = [p for p in CLOSES[case] if not args.place or p in args.place]
        for number, place in enumerate(places):
            run = Run(args, case, place, top / place.replace(" ", "-"), drives,
                      lambda p, place=place: p.close_at(place, kept), kept, 600)
            seconds, status = run.go()
            run.faults += judge_close(place, seconds, status, run.lines()) if run.closed_at else \
                ["the close did not come"] + crashes(run.lines())
            faults += ["%s: %s" % (place, fault) for fault in run.faults]
            told.append("%-15s closed: gone after %4.1f s with %s%s" % (
                place, seconds, status, "; FAULT " + "; ".join(run.faults) if run.faults else ""))
            print("%s: %s" % (case, told[-1]), flush=True)
    else:
        step = {"card": Careful.card, "sleep-stop": Careful.sleeps, "sleep-night": Careful.sleeps}.get(case, Careful.folder)
        run = Run(args, case, case, top / "run", drives, lambda p: step(p, kept), kept, 1500)
        seconds, status = run.go()
        run.faults += judge_close("level" if case == "card" else "", seconds, status, run.lines()) if run.closed_at else \
            ["it did not come to its end"] + crashes(run.lines())
        run.faults += judge_cards(len(run.cards), run.lines()) if case == "card" else []
        faults, told = run.faults, run.told
        for line in told + ["FAULT " + fault for fault in faults]:
            print("%s: %s" % (case, line), flush=True)
    if not args.keep:
        for path in top.rglob("*"):
            if path.is_dir() and not path.is_symlink():
                os.chmod(path, 0o755)
        shutil.rmtree(drives, ignore_errors=True)
    return faults, told


def build(out):
    """The two stand-ins, as port/sound/test.py builds its own."""
    host = HERE / "host"
    flags = ["clang", "--target=i686-linux-gnu", "-O1", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-D_FILE_OFFSET_BITS=64",
             "-D_TIME_BITS=64"]
    subprocess.run(flags + ["-std=c99", "-DSTAND_IN_PULSE", str(host / "stand_in_card.c"), "-o", str(out / "card.so"), "-lpthread"],
                   check=True)
    subprocess.run(flags + ["-std=gnu99", str(host / "stand_in_clock.c"), "-o", str(out / "clock.so"), "-ldl"], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--list", action="store_true", help="the cases and their places; run nothing")
    parser.add_argument("--image", type=pathlib.Path, help="the linked game (image-run.elf of a port/link.py tag)")
    parser.add_argument("--data", help="the folder that holds the maps folder")
    parser.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE", ""), help="the player's executable, read in place")
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "build" / "port" / "longrun" / "trouble")
    parser.add_argument("--only", nargs="+", metavar="NAME", choices=CASES, help="these cases alone")
    parser.add_argument("--place", nargs="+", help="these places of a closes case alone")
    parser.add_argument("--jobs", type=int, default=2, help="copies of the game at a time (default 2)")
    parser.add_argument("--stopped", type=float, default=40, help="sleep-stop: how many seconds the program stands still (default 40)")
    parser.add_argument("--disk", default="1700m", help="folder-full: the size of the small disk (default 1700m)")
    parser.add_argument("--pictures", action="store_true", help="keep pictures of some places (the player's data: look, then delete)")
    parser.add_argument("--keep", action="store_true", help="keep the runs' drives")
    args = parser.parse_args()
    if args.list:
        for case in CASES:
            print("%-16s %s" % (case, ", ".join(CLOSES.get(case, ()))))
        return 0
    if not args.image or not args.image.exists() or not args.data or not os.path.isdir(os.path.join(args.data, "maps")):
        parser.error("needs --image and --data, the folder with the player's own maps folder")
    args.image, args.out = args.image.resolve(), args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    build(args.out)
    args.symbols = campaign.symbols(str(args.image))
    with concurrent.futures.ThreadPoolExecutor(max(1, args.jobs)) as pool:
        results = list(pool.map(lambda case: one(args, case), args.only or CASES))
    faults = sum(len(f) for f, _ in results)
    print("%d cases, %d faults" % (len(results), faults))
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
