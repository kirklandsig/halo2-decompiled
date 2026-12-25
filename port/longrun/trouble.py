#!/usr/bin/env python3
"""port/longrun/trouble.py: what a player and a PC do to the game that no evening had: the window closed on every screen, a PC that
sleeps, a sound card that goes and comes back another one, a folder for the saves that is full or may not be written to.

    python3 port/longrun/trouble.py --image build/port/TAG/image-run.elf --data FOLDER --xbe FILE [--only NAME ...] [--out FOLDER]
    python3 port/longrun/trouble.py --image build/port/TAG/windows/image-ucrtbase.exe --wine-prefix FOLDER --data FOLDER --xbe FILE
    python3 port/longrun/trouble.py --list

Headless, with the player's own files: the Linux program with its window on the library's driver that shows nothing, or the
Windows program (an image that ends in .exe, its map file beside it) with the system's own window calls under Wine, on a desktop
of its own with no display driver. The image is started as a player's start file does, with no link before it, two at a time
(--jobs). Every start has a time limit that ends the game; under Wine the game ends itself then, and nothing of Wine's is ever
stopped from here. The player is evening.py's: it reads the running game and
presses when the screen it wants is there. Each case is judged by the functions below, which evening_test.py tries on made-up runs
with no data. What each case does and must show is in README.md, "What a player and a PC do to it".

    closes-menus, closes-campaign, closes-shared    one start after another on the same drives; each goes on to the next screen of
                                                    the list, sees on its way that the player, the settings and the campaign are
                                                    as the start before left them, and closes the window there
    sleep-stop      the program stood still for some seconds, in the menus, in a loading screen, in a level and in a shared game
    sleep-night     the steady clock eight hours further in the same places (host/stand_in_clock.c; under Wine its server's too)
    card            the sound card gone in a level for some seconds, and back with six speakers for two (host/stand_in_card.c, as
                    the sound server's library or as the wave library of Windows)
    folder-closed   the saves' folder and its files made read-only while a level is played, and open again
    folder-no-new   the folder alone made read-only: it takes no new file, and those in it can be written
    folder-full     the disk of the drives full while a level is played, and with room again (a small disk of the run's own)
    killed-saving   the program gone at once, as by the list of tasks, at several moments of a level's save; each next start goes on
                    (the stand-in card ends it, from inside, when the save's new file is there)
"""

import argparse
import concurrent.futures
import ctypes
import hashlib
import importlib.util
import os
import pathlib
import re
import shutil
import signal
import struct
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

# (a place's name is a folder's too, and Windows's command interpreter takes a comma in one for the end of a word)
CLOSES = {"closes-menus": ("name", "title", "players", "main", "settings", "controller", "saving", "sign-in", "lobby", "maps"),
          "closes-campaign": ("campaign menu", "difficulty", "loading", "scene", "level", "scene in the level", "pause",
                              "question"),
          "closes-own-scene": ("own scene", "past own scene"),
          "closes-shared": ("shared loading", "shared game", "shared pause", "statistics")}
CASES = tuple(CLOSES) + ("sleep-stop", "sleep-night", "card", "folder-closed", "folder-no-new", "folder-full", "killed-saving")
# killed-saving's starts: the milliseconds from the moment the save's new file is there to the program's end (None: left as usual)
KILLS = (None, 0, 5, 40, None)
LEVEL = ("scene", "level", "scene in the level", "pause", "question", "own scene", "past own scene")  # a close leaves the level first
# what the game's own script call sets as a scene begins (src/cutscene_begin_end.cpp, 0x13bff0): (the record, where, what)
SCENE_BEGINS = (("g_cutscene_globals", 0x4, 1), ("g_cutscene_globals", 0x5, 1), ("g_local_player_assignments", 0x6, 1), ("g_object_globals", 0x80, 1), ("g_object_globals", 0x81, 1),
                ("g_ai_shared_state", 0x20, 0), ("g_bloom_settings", 0x0, 1), ("g_current_game", 0x11f8, 1), ("g_object_looping_sound_globals", 0x240, 1))
# A scene of a level's own, in its middle. The seventh level of the list has one that its script 296 begins, as soon as a player
# is in the level's volume 53 there (its script 293 is the scene: the camera, the figures, the words). Its script 391 is the
# level's own way to begin at that part of it: the part's structure, the players put to their places in it, the scripts of the
# parts before it ended and those of this part woken. Nothing in the game calls it. So the thread of the level's first script is
# given that one to run, and from there on the level does all of it. (All by number, read from the scripts with port/link.py's
# --script-body.)
OWN_LEVEL, OWN_FIRST, OWN_MIDDLE, OWN_SCENE, OWN_VOLUME = 6, 377, 391, 296, 53
# the levels a profile has come to (include/player_profile_storage.h: a number for each difficulty), and the last ones there are
PROFILE_LEVELS, LAST_LEVELS = evening.SLOT_SETTINGS + 0xec, (805, 801, 705, 701)
THREADS, THREAD_NOW, SCENARIO, STRUCTURE = "g_hs_threads", "g_hs_running_thread_index", "g_scenario", "g_scenario_loaded_structure"
THREAD_SIZE, THREAD_SCRIPT, THREAD_STACK = 0x418, 0x4, 0x18        # include/hs_scheduler.h: s_hs_thread
VOLUMES, VOLUME_SIZE, VOLUME_PLACE = 0x10c, 0x44, 0x24             # a volume's corner, then its extents
NAMES = tuple(dict.fromkeys(evening.NAMES + (campaign.STORE, THREADS, THREAD_NOW, SCENARIO, STRUCTURE) + tuple(
    name for name, _, _ in SCENE_BEGINS)))
RATE = 30                                               # the game's ticks a second
CLOCK_NIGHT = 8 * 3600


# ---- what is judged: each gives the faults it finds
def judge_close(place, seconds, status, lines, usual=-signal.SIGINT):
    """A start whose window was closed at PLACE, SECONDS before the program was gone with STATUS (none: it had to be ended; USUAL:
    how the system says that a program ended as at Ctrl+C)."""
    faults = []
    waits = place in LEVEL
    if status is None:
        faults.append("the program did not end")
    elif status != usual:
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


def drives_said(lines):
    """What the port told the player of the folders the game writes in."""
    return [line.split("drives: ", 1)[1] for line in lines if "port runtime: drives: " in line]


def judge_folder(kind, kept, found, lines):
    """A level saved and left while the saves' folder could not take it, then with the folder as it was. KEPT: (map, tick) of
    the last save that must have got there; FOUND: what the campaign goes on with. That save must not be lost, and the player be
    told why a folder takes nothing. (Where only a second file has no place, on a full disk or in a folder that takes no new one,
    a save that is there already is written over where it lies: nothing fails and there is nothing to tell.)"""
    faults = judge_found(kept, found)
    if kind == "folder-closed" and not drives_said(lines):
        faults.append("nobody said that the folder is closed to writing")
    return faults + crashes(lines)


def judge_found(kept, found):
    """What the campaign goes on with, FOUND, against KEPT, the save that must be there (or a newer one): (map, tick) both."""
    faults = []
    if found is None:
        faults.append("the campaign does not go on")
    elif kept and found[0] != kept[0]:
        faults.append("another map (%s) than the last whole save's (%s)" % (found[0], kept[0]))
    elif kept and found[1] < kept[1]:
        faults.append("an older place (tick %d) than the last whole save's (%d)" % (found[1], kept[1]))
    return faults


def judge_killed(status, killed, before, after, unfinished):
    """A start whose program ended at once in a level's save, with STATUS (KILLED: the system's word for it). BEFORE and AFTER: the
    saves' files and their sums; UNFINISHED: what lies beside them. Every file that was there must be there, and the save's either
    as it was or the new one, whole (the next start says which goes on). Gives the faults, and whether the new one counts."""
    faults, new = [], any(name.endswith(WHOLE) for name in unfinished)
    if status != killed:
        faults.append("the program ended with %s, not at once in the save" % status)
    gone = sorted(set(before) - set(after))
    if gone:
        faults.append("%d of the saves' files are gone" % len(gone))
    changed = [name for name in before if after.get(name, before[name]) != before[name]]
    return faults, new or bool(changed)


SIDE, WHOLE = ".port-new-", ".port-whole"               # a save's file while it is written, and before it has its name (port/runtime)


def saves(drives):
    """({file: its sum} of the saves' files, the names of those that are not finished) under a run's drives."""
    whole, unfinished = {}, []
    for path in sorted(pathlib.Path(drives, "u").rglob("*")):
        if path.is_file():
            name = str(path.relative_to(drives))
            if SIDE in name or name.endswith(WHOLE):
                unfinished.append(name)
            else:
                whole[name] = hashlib.sha1(path.read_bytes()).hexdigest()
    return whole, unfinished


LEFT_SECONDS = 30               # a save clears away an unfinished file that is older than that (PORT_SAVE_LEFT_SECONDS, port/runtime/saves.c)


def left_too_young(drives, now):
    """The seconds until every unfinished file of the saves is old enough for the next save to clear it away."""
    ages = [now - pathlib.Path(drives, name).stat().st_mtime for name in saves(drives)[1]]
    return max(0.0, LEFT_SECONDS + 2 - min(ages)) if ages else 0.0


def judge_left(unfinished):
    """After a start that ended as it should nothing half written may lie beside the saves."""
    return ["%d files of a save that was not finished are left" % len(unfinished)] if unfinished else []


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
        end, began = self.now + seconds, None
        while self.now < end and self.game.state == CAMPAIGN:
            tick = self.game.tick or 0
            if self.game.scene:
                self.say("+0 press a-button 1")
            yield from self.wait(6)
            now = self.game.tick or 0
            if self.game.scene or now < tick:
                began = None
                continue
            began = tick if began is None else began        # (a slow machine needs several turns for these ticks)
            if now > began + 40:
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
        elif place == "own scene":
            yield from self.own_scene(2)
        elif place == "past own scene":
            yield from self.past_own_scene(kept, 5)
        elif place in LEVEL:
            yield from self.to_level(kept)
            yield from self.in_level()
            if kept.get("scene") and self.game.scene:       # (each start of the save made in it has it again)
                self.note("the scene goes on where the level was left")
                kept["scene"] = "seen"
                yield from self.scene(False)
            elif kept.get("scene") is True:
                self.fault("the scene the level was left in is over")
            if place != "scene":
                yield from self.played()                # (no pause screen in a scene that plays, either)
                yield from self.walk(12, [1], fire=False)
            if place == "scene in the level":
                yield from self.scene(True)
                kept["scene"] = not self.saved      # (with no save yet the level keeps this very place)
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

    # ---- a scene of a level's own
    def poke(self, address, raw):
        with open("/proc/%d/mem" % self.game.memory.pid, "r+b", buffering=0) as f:
            f.seek(address)
            f.write(raw)

    def thread_of(self, script):
        """The address of the script's thread, or None."""
        m = self.game.memory
        pool = m.word(m.at(THREADS))
        count, data = m.word(pool + 0x38, "<i"), m.word(pool + 0x44)          # (s_record_pool)
        for i in range(max(0, min(count, 0x140))):
            at = data + i * THREAD_SIZE
            if m.word(at, "<H") and m.word(at + THREAD_SCRIPT, "<i") == script:
                return at
        return None

    def own_middle(self):
        """The thread of the level's first script given the level's own start at that part."""
        m = self.game.memory
        run, was = False, m.word(m.at(STRUCTURE), "<h")
        for _ in range(40):
            os.kill(m.pid, signal.SIGSTOP)          # (between two of the game's ticks: no script runs)
            try:
                thread = self.thread_of(OWN_FIRST)
                if thread and m.word(m.at(THREAD_NOW), "<i") == -1:
                    self.poke(thread + THREAD_SCRIPT, struct.pack("<iiiI", OWN_MIDDLE, 0, 0, thread + THREAD_STACK))
                    self.poke(thread + 3, b"\0")
                    run = True
            finally:
                os.kill(m.pid, signal.SIGCONT)
            if run:
                break
            yield from self.wait(0.3)
        if not run:
            raise GaveUp("the level's first script never stood still")
        if not (yield from self.until(lambda: m.word(m.at(STRUCTURE), "<h") != was, 20)):
            raise GaveUp("the level did not go to that part of it")

    def own_begins(self):
        """The level played at that part of it, and its scene begun there."""
        m = self.game.memory
        yield from self.played()
        if self.thread_of(OWN_SCENE) is None:
            raise GaveUp("the level's scripts are others")
        if self.thread_of(OWN_MIDDLE) is None:          # (else the save the level goes on with was made in that part of it)
            yield from self.own_middle()
        yield from self.wait(4)
        # (from the part's beginning a player rides and walks to the scene's volume; here the volume becomes the whole level)
        volume = m.word(m.word(m.at(SCENARIO)) + VOLUMES) + OWN_VOLUME * VOLUME_SIZE
        self.poke(volume + VOLUME_PLACE, struct.pack("<6f", *[-1000.0] * 3 + [2000.0] * 3))
        if not (yield from self.until(lambda: self.game.scene, 40)):
            raise GaveUp("no scene of the level's own began")

    def own_scene(self, seconds):
        """The level with a scene in its middle: chosen from the list of levels, begun at that part of it, and SECONDS of the scene."""
        self.poke(self.game.memory.at(evening.SLOTS) + PROFILE_LEVELS, struct.pack("<4i", *LAST_LEVELS))
        yield from self.main_row(0, evening.CAMPAIGN_MENU)
        yield from self.choose(0, evening.LEVELS, seconds=20)
        yield from self.wait(1)
        yield from self.row(OWN_LEVEL)
        yield from self.press("a-button", evening.DIFFICULTY, seconds=20)
        self.tap("a-button")
        yield from self.in_level()
        yield from self.own_begins()
        self.note("a scene of the level's own begins")
        yield from self.wait(seconds)
        if not self.game.scene:
            self.fault("the scene was over before the close")
        self.stop("a scene of the level's own")

    def past_own_scene(self, kept, seconds):
        """The level gone on with that was left in its scene. Its last save is the one the scene makes as it begins; from there the
        scene ends by itself within a second and the level is played, as after a skip."""
        yield from self.to_level(kept)
        yield from self.in_level()
        if not (yield from self.until(lambda: not self.game.scene, 60)):
            raise GaveUp("the scene that was left does not end")
        self.note("the level goes on without the scene")
        tick = self.game.tick or 0
        yield from self.wait(seconds)
        if self.game.scene or (self.game.tick or 0) <= tick:
            self.fault("the level does not go on after its scene")
        self.stop("past the scene")

    def scene(self, plays):
        """A scene in the middle of the level, begun or ended as a level's script does it: its marks are set from outside."""
        memory, tick = self.game.memory, self.game.tick
        with open("/proc/%d/mem" % memory.pid, "r+b", buffering=0) as f:
            for name, where, what in SCENE_BEGINS:
                f.seek(memory.word(memory.at(name)) + where)
                f.write(bytes([what if plays else 1 - what]))
        yield from self.wait(4)
        if bool(self.game.scene) != plays or self.game.tick <= tick:
            raise GaveUp("no scene %s in the level" % ("began" if plays else "ended"))
        self.note("a scene %s in the level" % ("begins" if plays else "ends"))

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
            self.run.ask("%d %s\n" % (wait * 1000, speakers))
            yield from self.wait(wait)
            ticks = ((self.game.tick or 0) - (tick or 0)) / (self.now - began)
            yield from self.wait(8)
            words = "CARD gone for %d s, back with %s: %.1f ticks a second meanwhile, %.1f before; %d sounds before, %d after" % (
                wait, "the same speakers" if not speakers else "%s speakers" % (
                    speakers.split(":")[0] if ":" in speakers else len(speakers.split(","))), ticks, usual, before,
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
        if kind == "folder-no-new" and self.progress.out:
            kept["place"] = self.run.key, self.progress.out[1]      # (this one has its place: the file that is there)
        self.run.told.append("left with the folder %s: the game shows %s" % (
            {"folder-full": "full", "folder-no-new": "taking no new file"}.get(kind, "closed"), self.game.seen()))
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
        found = yield from self.goes_on()
        self.run.told.append("gone on with after it at tick %s, the whole save's %s" % (
            found and found[1], kept["place"] and kept["place"][1]))
        self.run.told.append("the port told the player %s" % (
            "why" if drives_said(self.run.lines()) else "nothing: every write had its room in the file that was there"))
        for fault in judge_folder(kind, kept["place"], found, self.run.lines()):
            self.fault(fault)
        if found:
            yield from self.wait(5)
            yield from self.quit_campaign()             # and one with room again
            for fault in judge_left(saves(self.run.inside(self.run.drives))[1]):
                self.fault(fault)
        self.run.close()
        yield from self.wait(60)

    def goes_on(self):
        """The campaign gone on with: (map, tick) it begins at, or None."""
        self.progress.out = None                        # (the case judges it, not the rules)
        yield from self.main_row(0, evening.CAMPAIGN_MENU)
        yield from self.row(0)
        self.tap("a-button")
        if (yield from self.until(lambda: self.game.state == CAMPAIGN and self.game.tick, 420)):
            return self.game.map_key, self.game.tick
        return None

    # ---- a program that is gone in the middle of a save
    def killed(self, kept, moment):
        """The campaign, gone on with where the start before was killed, left with a save; MOMENT ms after the save's new file is
        there the program is gone (None: it is left as usual, and the window closed)."""
        yield from self.begin(kept)
        if kept.get("place"):
            found = yield from self.goes_on()
            for fault in judge_found(kept["place"], found):
                self.fault(fault)
            if not found:
                raise GaveUp("the campaign does not go on")
            self.run.told.append("goes on at tick %d, the save's %d" % (found[1], kept["place"][1]))
        else:
            yield from self.to_level(kept)
        yield from self.in_level()
        yield from self.played()
        yield from self.walk(12, [1], fire=False)
        if moment is None:
            yield from self.wait(left_too_young(self.run.drives, time.time()))
            yield from self.quit_campaign()
            kept["place"] = self.run.key, self.progress.out[1]
            self.run.close()
            return (yield from self.wait(60))
        kept["before"], _ = saves(self.run.drives)
        kept["newer"] = self.game.map_key, (self.saved_at if self.saved else self.game.tick)
        self.run.ask("end %d %s\n" % (moment, self.run.seen_as(self.save_folder())))
        yield from self.wait(1)
        yield from self.quit_blocked()
        yield from self.wait(20)
        self.fault("no save's new file was seen as the level was left")

    def save_folder(self):
        """The folder of the player's saves (one player: one folder; else the one written last)."""
        return max((p for p in (self.run.drives / "u").iterdir() if p.is_dir()), key=lambda p: max(
            [f.stat().st_mtime for f in p.iterdir()] or [0]))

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

    person = Careful                    # who plays (keys.py has one without a gamepad)
    usual_end = -signal.SIGINT          # the program's status when it ends as at Ctrl+C
    killed_end = -signal.SIGKILL        # and when it is gone at once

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

    def ask(self, words):
        """Something asked of the stand-in card (host/stand_in_card.c)."""
        (self.folder / "card.txt.new").write_text(words)
        os.replace(self.folder / "card.txt.new", self.folder / "card.txt")

    def sleep(self, player):
        """The PC asleep: the program stopped for some seconds, or its steady clock a night further on."""
        if self.case == "sleep-stop":
            os.kill(self.game_pid(), signal.SIGSTOP)
            time.sleep(self.args.stopped)
            os.kill(self.game_pid(), signal.SIGCONT)
        else:
            ahead = int((self.folder / "clock.txt").read_text()) + CLOCK_NIGHT
            (self.folder / "clock.new").write_text("%d\n" % ahead)
            os.replace(self.folder / "clock.new", self.folder / "clock.txt")
            time.sleep(0.3)
        player.look(time.monotonic() - self.began)

    def inside(self, path):
        """A path as the program sees it (a small disk of its own is mounted for it alone)."""
        return "/proc/%d/root%s" % (self.game_pid(), path) if self.case == "folder-full" else str(path)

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
            for name in files if self.case != "folder-no-new" else ():
                os.chmod(os.path.join(top, name), 0o444 if closed else 0o644)
            if top != str(self.drives):
                os.chmod(top, 0o555 if closed else 0o755)

    # what the Windows program has its own way for (UnderWine)
    def seen_as(self, path):
        """A path as the program's own calls want it."""
        return str(path)

    def game_pid(self):
        """The game's process, once it is there."""
        return self.process.pid

    def command(self):
        return [str(self.args.image)]

    def attach(self):
        """The game's memory, once the program is there, or None."""
        if self.args.image.name in os.path.realpath("/proc/%d/exe" % self.process.pid):
            return evening.Memory(self.process.pid, self.args.symbols)
        return None

    def status(self):
        return self.process.poll()

    def end(self):
        """A start that has to be ended from here."""
        self.process.terminate()
        try:
            self.process.wait(30)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()

    def go(self):
        """Starts the program, plays, waits for its end; gives (seconds from the close to the end, status or None)."""
        f = self.folder
        shutil.rmtree(f, ignore_errors=True)
        f.mkdir(parents=True)
        self.drives.mkdir(parents=True, exist_ok=True)
        (f / "pad.txt").write_text("".join("100000 pad %d release\n" % pad for pad in (2, 3, 4)))
        (f / "keys.txt").write_text("")
        command = self.command()
        if self.case == "folder-full":
            command = ["unshare", "-rm", "sh", "-c", 'mount -t tmpfs -o size=%s none "$1" && shift && exec "$@"' % self.args.disk, "sh",
                       str(self.drives)] + command
        with open(f / "stdout.txt", "wb") as out, open(f / "stderr.txt", "wb") as err:
            self.process = subprocess.Popen(command, cwd=str(f), env=self.environment(), stdin=subprocess.DEVNULL, stdout=out, stderr=err)
        self.began = time.monotonic()
        steps = player = None
        try:
            while self.status() is None:
                now = time.monotonic() - self.began
                if now > self.seconds or (self.closed_at and time.monotonic() - self.closed_at > 80):
                    break
                if player is None and now > 2:
                    self.memory = self.attach()
                    if self.memory is None:
                        time.sleep(0.5)
                        continue
                    player = self.player = self.person(evening.Game(self.memory), self)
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
            ended, status = time.monotonic(), self.status()
            if status is None:
                self.end()
        if player:
            player.events.close()
            self.faults += ["the campaign's rules: %s" % n for n in [player.progress.faults] if n]
        return ended - (self.closed_at or ended), status


# ---- the same with the Windows program under Wine
IMAGE_BASE = 0x400000                   # where the map file has the image


def wine_path(path):
    """A path of this system as a program under Wine sees it."""
    return "Z:" + str(path).replace("/", "\\")


def windows_symbols(image):
    """{name: address} of NAMES from the image's map file."""
    got = {}
    for line in image.with_suffix(".map").read_text(errors="replace").splitlines():
        part = line.split()
        if len(part) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", part[0]) and re.match(r"^[0-9a-f]{8,16}$", part[2]):
            for name in NAMES:
                if part[1].startswith("?%s@@" % name) or part[1] in (name, "_" + name):
                    got.setdefault(name, int(part[2], 16))
    lacking = [name for name in NAMES if name not in got]
    if lacking:
        sys.exit("trouble.py: the image's map file has no %s" % ", ".join(lacking))
    return got


def below(top):
    """Every process below TOP."""
    children, got, todo = {}, [], [top]
    for name in os.listdir("/proc"):
        if name.isdigit():
            try:
                with open("/proc/%s/stat" % name) as f:
                    children.setdefault(int(f.read().rsplit(")", 1)[1].split()[1]), []).append(int(name))
            except (OSError, ValueError, IndexError):
                pass
    while todo:
        for pid in children.get(todo.pop(), ()):
            got.append(pid)
            todo.append(pid)
    return got


def image_at(pid, image):
    """Where the process, if it is the image's own, has the image file's first page, or None. (The batch file's interpreter has the
    file in its memory too for a moment, as it starts the program.)"""
    try:
        with open("/proc/%d/comm" % pid) as f:
            if f.read().strip() != image.name[:15]:
                return None
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                part = line.split(None, 5)
                if len(part) == 6 and part[5].strip() == str(image) and int(part[2], 16) == 0:
                    return int(part[0].split("-")[0], 16)
    except (OSError, ValueError):
        pass
    return None


def own_prefix(of, folder):
    """A Wine folder for one case: the registry of OF copied, its drive C: linked. So each case has a Wine server of its own,
    which the case's clock and its small disk need, and none meets another's."""
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "dosdevices").mkdir(parents=True)
    for name in ("system.reg", "user.reg", "userdef.reg", ".update-timestamp"):
        shutil.copy2(of / name, folder / name)
    (folder / "drive_c").symlink_to((of / "drive_c").resolve())
    (folder / "dosdevices" / "c:").symlink_to("../drive_c")
    (folder / "dosdevices" / "z:").symlink_to("/")
    return folder


class UnderWine(Run):
    """A start of the Windows program: on a desktop of its own with no display driver, through a batch file that keeps what the
    program writes and its status. The program ends itself at the time limit (HALO2_PORT_WINDOWS_SECONDS)."""
    usual_end = 0xC000013A - (1 << 32)      # (the system's own status for Ctrl+C, as a batch file writes it)
    killed_end = 137                        # (host/stand_in_card.c's)

    def seen_as(self, path):
        return wine_path(path)

    def __init__(self, *args):
        super().__init__(*args)
        self.game = None                # (pid, where the image is)
        self.prefix = self.args.out / self.case / "prefix"
        self.cards = ((8, ""), (3, "6:3f"), (3, "2:3"))

    def environment(self):
        env = super().environment()
        f = self.folder
        for name in ("HALO2_PORT_ROOT", "HALO2_PORT_DRIVE_D", "HALO2_PORT_XBE", "HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_WINDOW_KEY_SCRIPT",
                     "HALO2_PORT_FRAME_FILE", "STAND_IN_CARD_ASK"):
            if env.get(name):
                env[name] = wine_path(env[name])
        for name in ("HALO2_PORT_WINDOW_DRIVER", "SDL_VIDEODRIVER", "HALO2_PORT_SOUND_PULSE_LIBRARY", "SOUND_STAND_IN_LOST"):
            env.pop(name, None)
        card = wine_path(self.args.out / "card.dll")
        env.update(WINEPREFIX=str(self.prefix), WINEDEBUG="-all", LC_ALL="C", WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d",
                   HALO2_PORT_WINDOWS_SECONDS="%d" % (self.seconds + 30), HALO2_PORT_SOUND_OUTPUT="windows",
                   HALO2_PORT_SOUND_WINDOWS_LIBRARY=card, HALO2_PORT_SOUND_WINDOWS_SPEAKERS_LIBRARY=card, SOUND_STAND_IN_SPEAKERS="2:3")
        if self.case == "sleep-night":
            env["LD_PRELOAD"] = "%s:%s" % (self.args.out / "clock.so", self.args.out / "clock64.so")
        (f / "start.bat").write_text('@echo off\r\n"%s" > "%s" 2> "%s"\r\necho %%errorlevel%% > "%s"\r\n' % tuple(
            wine_path(p) for p in (self.args.image, f / "game.txt", f / "game-errors.txt", f / "status.txt")))
        return env

    def command(self):
        return ["wine", "explorer", "/desktop=trouble-%s,800x600,null" % self.case, "cmd", "/c", wine_path(self.folder / "start.bat")]

    def lines(self):
        try:
            return (self.folder / "game-errors.txt").read_text(errors="replace").splitlines()
        except OSError:
            return []

    def game_pid(self):
        return self.game[0]

    def attach(self):
        """The process in which the game has begun. (The port's start-up may start the program a second time, for the addresses it
        needs, and the first one then only waits for it.)"""
        mark = b"WINEPREFIX=" + os.fsencode(str(self.prefix))
        for pid in below(os.getpid()):
            at = image_at(pid, self.args.image)
            try:
                with open("/proc/%d/environ" % pid, "rb") as f:
                    ours = at is not None and mark in f.read().split(b"\0")
            except OSError:
                continue
            if not ours:
                continue
            memory = evening.Memory(pid, self.args.symbols, at - IMAGE_BASE, evening.SOUND_WINDOWS)
            if memory.pointed(evening.TIME, evening.TIME_TICK) is not None:
                self.game = pid, at
                return memory
        return None

    def status(self):
        """The program's status, from the batch file; what Wine started for it may stay a while."""
        try:
            word = (self.folder / "status.txt").read_text().split()
        except OSError:
            word = []
        if word:
            return int(word[0])
        if self.game and image_at(self.game[0], self.args.image) is None:
            for _ in range(40):         # (its end comes before the batch file's next line, on a busy machine by some seconds)
                time.sleep(0.25)
                try:
                    return int((self.folder / "status.txt").read_text().split()[0])
                except (OSError, ValueError, IndexError):
                    pass
            return "no status"
        return None

    def end(self):
        """The window closed twice, which ends the game at once; else its own time limit does."""
        for _ in range(2):
            with open(self.folder / "keys.txt", "a") as f:
                f.write("+0 close\n")
            time.sleep(2)
        until = self.began + self.seconds + 90
        while self.status() is None and time.monotonic() < until:
            time.sleep(1)


def empty(drives):
    """The drives of a case deleted, also where it closed a folder of theirs."""
    for path in drives.rglob("*") if drives.is_dir() else ():
        if path.is_dir() and not path.is_symlink():
            os.chmod(path, 0o755)
    shutil.rmtree(drives, ignore_errors=True)


def one(args, case):
    """A case from its first start to its last: (faults, what is to be told)."""
    kind = UnderWine if args.windows else Run
    top = args.out / case
    drives, kept, faults, told = top / "drives", {}, [], []
    shutil.rmtree(drives, ignore_errors=True)
    if args.windows:
        own_prefix(args.wine_prefix, top / "prefix")
    if case in CLOSES:
        places = [p for p in CLOSES[case] if not args.place or p in args.place]
        for number, place in enumerate(places):
            run = kind(args, case, place, top / place.replace(" ", "-"), drives,
                      lambda p, place=place: p.close_at(place, kept), kept, 600)
            seconds, status = run.go()
            run.faults += judge_close(place, seconds, status, run.lines(), run.usual_end) if run.closed_at else \
                ["the close did not come"] + crashes(run.lines())
            run.faults += judge_left(saves(drives)[1])
            faults += ["%s: %s" % (place, fault) for fault in run.faults]
            told.append("%-15s closed: gone after %4.1f s with %s%s" % (
                place, seconds, status, "; FAULT " + "; ".join(run.faults) if run.faults else ""))
            print("%s: %s" % (case, told[-1]), flush=True)
    elif case == "killed-saving":
        for number, moment in enumerate(KILLS):
            name = "%d %s" % (number + 1, "left as usual" if moment is None else "killed at %d ms" % moment)
            run = kind(args, case, name, top / name.replace(" ", "-"), drives, lambda p, moment=moment: p.killed(kept, moment), kept, 900)
            seconds, status = run.go()
            after, unfinished = saves(drives)
            if moment is None:
                run.faults += judge_close("", seconds, status, run.lines(), run.usual_end) if run.closed_at else \
                    ["the close did not come"] + crashes(run.lines())
                run.faults += judge_left(unfinished)
                run.told.append("left with a save at tick %s" % (kept.get("place") or (0, "none"))[1])
            else:
                bad, new = judge_killed(status, run.killed_end, kept.get("before", {}), after, unfinished)
                run.faults += bad
                if new and kept.get("newer"):
                    kept["place"] = kept["newer"]
                run.told.append("gone with %s: %s; %d unfinished file(s) beside it" % (
                    status, "the new save is there" if new else "the save from before is there", len(unfinished)))
            faults += ["%s: %s" % (name, fault) for fault in run.faults]
            words = ["%-18s %s" % (name, line) for line in run.told]
            told += words
            for line in words + ["%-18s FAULT %s" % (name, fault) for fault in run.faults]:
                print("%s: %s" % (case, line), flush=True)
            if not kept.get("place"):
                break
    else:
        step = {"card": Careful.card, "sleep-stop": Careful.sleeps, "sleep-night": Careful.sleeps}.get(case, Careful.folder)
        run = kind(args, case, case, top / "run", drives, lambda p: step(p, kept), kept, 1500)
        seconds, status = run.go()
        run.faults += judge_close("level" if case == "card" else "", seconds, status, run.lines(), run.usual_end) if run.closed_at else \
            ["it did not come to its end"] + crashes(run.lines())
        run.faults += judge_cards(len(run.cards), run.lines()) if case == "card" else []
        faults, told = run.faults, run.told
        for line in told + ["FAULT " + fault for fault in faults]:
            print("%s: %s" % (case, line), flush=True)
    if not args.keep:
        empty(drives)
    return faults, told


def build(out):
    """The two stand-ins, as port/sound/test.py builds its own."""
    host = HERE / "host"
    flags = ["clang", "--target=i686-linux-gnu", "-O1", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-D_FILE_OFFSET_BITS=64",
             "-D_TIME_BITS=64"]
    subprocess.run(flags + ["-std=c99", "-DSTAND_IN_PULSE", str(host / "stand_in_card.c"), "-o", str(out / "card.so"), "-lpthread"],
                   check=True)
    subprocess.run(flags + ["-std=gnu99", str(host / "stand_in_clock.c"), "-o", str(out / "clock.so"), "-ldl"], check=True)


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.path.insert(0, str(path.parent))
    try:
        spec.loader.exec_module(module)
    finally:
        sys.path.remove(str(path.parent))
    return module


def build_windows(out):
    """The same two for the Windows program: the card as the wave library of Windows, linked as port/sound/test_build.py links its own,
    and the clock for the 64-bit programs of Wine (its server) as well."""
    probe, sound = load("probe", ROOT / "port" / "probe.py"), load("sound_test_build", ROOT / "port" / "sound" / "test_build.py")
    tools, libraries = probe.windows_tools(), probe.windows_dll_dir(argparse.Namespace(windows_dlls=None))
    if not tools or not libraries:
        sys.exit("trouble.py: the stand-in card for Windows needs lld-link, llvm-readobj, llvm-dlltool and a folder of 32-bit Windows DLLs")
    subprocess.run(["clang", "-O1", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", "-std=gnu99", str(HERE / "host" / "stand_in_clock.c"),
                    "-o", str(out / "clock64.so"), "-ldl"], check=True)

    def quiet(command):
        p = subprocess.run([str(c) for c in command], cwd=str(ROOT), capture_output=True, text=True, errors="replace")
        if p.returncode:
            sys.exit("trouble.py: %s\n%s" % (" ".join(map(str, command)), (p.stdout + p.stderr)[-2000:]))
        return p.stdout
    card, layer = out / "card.obj", probe.load_runtime_test().WINDOWS_HOST_LAYER
    host = [out / name.replace(".c", ".obj") for name in layer]
    quiet(probe.WINDOWS_PORT_CC + ["-I" + probe.WINDOWS_HOST_HEADERS, "-DSTAND_IN_WAVE", "-c", "port/longrun/host/stand_in_card.c", "-o", card])
    for name, made in zip(layer, host):
        quiet(probe.WINDOWS_START_CC + ["-c", "port/runtime/" + name, "-o", made])
    wanted, listed = {}, quiet([tools["nm"], card])         # the system's calls, by their argument bytes
    there = set(line.split()[-1] for line in listed.splitlines() if " T " in line)
    for line in listed.splitlines() + quiet([tools["nm"], *host]).splitlines():
        found = re.search(r" U __imp__(\w+)@(\d+)$", line)
        if found:
            wanted[found.group(1)] = found.group(2)
    imports = []
    for name in ("msvcrt",) + tuple(probe.WINDOWS_DECORATED_LIBRARIES):
        names = re.findall(r"^\s*Name: (\S+)$", quiet([tools["readobj"], "--coff-exports", os.path.join(libraries, name + ".dll")]), re.M)
        definition, library = out / (name + ".def"), out / (name + ".lib")
        definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(
            "%s@%s" % (e, wanted[e]) if name != "msvcrt" and e in wanted else e for e in names)))
        quiet([tools["dlltool"], "-m", "i386", "-k", "-d", definition, "-l", library, "-D", name + ".dll"])
        imports.append(library)
    exports = {name: at for name, at in sound.WINDOWS_STAND_IN_EXPORTS.items() if at in there}
    quiet([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/DLL", "/NOENTRY", "/NODEFAULTLIB", "/SAFESEH:NO", "/OUT:%s" % (out / "card.dll")] +
          ["/EXPORT:%s=%s" % pair for pair in sorted(exports.items())] + [card] + host + imports)


def main(cases=CASES, one=one, doc=__doc__, places=CLOSES):
    parser = argparse.ArgumentParser(description=doc.split("\n\n")[0])
    parser.add_argument("--list", action="store_true", help="the cases and their places; run nothing")
    parser.add_argument("--image", type=pathlib.Path, help="the linked game (image-run.elf of a port/link.py tag, or its "
                        "windows/image-ucrtbase.exe, which runs under Wine)")
    parser.add_argument("--wine-prefix", type=pathlib.Path, help="the Windows program: a Wine folder that has been started before (its "
                        "registry is copied for each case and its drive C: linked; nothing is written to it but there)")
    parser.add_argument("--data", help="the folder that holds the maps folder")
    parser.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE", ""), help="the player's executable, read in place")
    parser.add_argument("--out", type=pathlib.Path, default=ROOT / "build" / "port" / "longrun" / "trouble")
    parser.add_argument("--only", nargs="+", metavar="NAME", choices=cases, help="these cases alone")
    parser.add_argument("--place", nargs="+", help="these places of a closes case alone")
    parser.add_argument("--jobs", type=int, default=2, help="copies of the game at a time (default 2)")
    parser.add_argument("--stopped", type=float, default=40, help="sleep-stop: how many seconds the program stands still (default 40)")
    parser.add_argument("--disk", default="1700m", help="folder-full: the size of the small disk (default 1700m)")
    parser.add_argument("--pictures", action="store_true", help="keep pictures of some places (the player's data: look, then delete)")
    parser.add_argument("--keep", action="store_true", help="keep the runs' drives")
    args = parser.parse_args()
    if args.list:
        for case in cases:
            print("%-16s %s" % (case, ", ".join(places.get(case, ()))))
        return 0
    if not args.image or not args.image.exists() or not args.data or not os.path.isdir(os.path.join(args.data, "maps")):
        parser.error("needs --image and --data, the folder with the player's own maps folder")
    args.image, args.out = args.image.resolve(), args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    args.windows = args.image.suffix == ".exe"
    build(args.out)
    if args.windows:
        if not args.wine_prefix or not (args.wine_prefix / "system.reg").exists():
            parser.error("the Windows program needs --wine-prefix, a Wine folder that has been started before")
        args.wine_prefix = args.wine_prefix.resolve()
        build_windows(args.out)
        args.symbols = windows_symbols(args.image)
        ctypes.CDLL(None).prctl(36, 1, 0, 0, 0)     # what Wine leaves without a parent comes to this process, which may then read it
    else:
        args.symbols = evening.symbols(str(args.image), NAMES)
    with concurrent.futures.ThreadPoolExecutor(max(1, args.jobs)) as pool:
        results = list(pool.map(lambda case: one(args, case), args.only or cases))
    faults = sum(len(f) for f, _ in results)
    print("%d cases, %d faults" % (len(results), faults))
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
