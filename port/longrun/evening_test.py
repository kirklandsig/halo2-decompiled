#!/usr/bin/env python3
"""port/longrun/evening_test.py: checks evening.py and pads.py with no game data, no window and no run of the game.

    python3 port/longrun/evening_test.py        # about half a minute, most of it the compiler's

- the places in the game's memory that evening.py reads, against the game's own headers, and the sound device's for each
  host, against port/sound/state.h;
- pads.py's gamepads against a small program that asks and reads them as the runtime's Linux backend does: a pad's
  buttons, its end when it is pulled out, and its old address when it is put back;
- the player itself against a made-up game of a few screens: a press that is not answered is made again and counted, a
  setting that is forgotten and a stick that is not read are called faults, and a step that never comes is given up;
- the measure of the addresses against a made-up program's pieces;
- campaign.py's rules against made-up games: a right one with every step in it has no fault, and one in which a step goes
  wrong (another place after a death, a save of another time, another place after going on) has just that one; and
  the leaving at the end;
- trouble.py: its player's ways to the first screens and what it finds missing there, against a made-up game; each of its
  rules against a run that keeps it and runs that do not; the two libraries it puts before the game (a steady clock that
  goes on by a night, a sound card that is taken away) against small programs; the folder it closes and the small disk it
  fills, against real folders; and its Windows way: the settings a program under Wine gets, its Wine folder, its names
  from a map file, its status from the batch file, and the sound card as the wave library of Windows (nothing runs Wine);
- keys.py: every key and button of the window's default map is pressed in one of its games, each of its rules passes a
  press that did its work and fails one that did not, and it knows from the window's own lines when a press is made.
"""

import mmap
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.append(str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)
sys.dont_write_bytecode = True
import campaign  # noqa: E402
import evening   # noqa: E402
import keys      # noqa: E402
import pads      # noqa: E402
import trouble   # noqa: E402

GAME = ["clang++", "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2", "-std=gnu++11",
        "-fms-extensions", "-fms-compatibility", "-fasm-blocks", "-Xclang", "-fno-wchar",
        "-Wno-error=address-of-temporary", "-Wno-c++11-narrowing", "-fno-exceptions", "-fno-rtti", "-fcheck-new", "-w",
        "-Xclang", "-fdefault-calling-conv=fastcall", "-DGAME_BUILD=1", "-fsyntax-only", "-include", "port/compat/msvc.h",
        "-Iport/compat", "-Iport/platform", "-Iinclude"]
PLACES = [("c_window_channel", "focus", "%d + (int)offsetof(c_window_channel, current)" % evening.FOCUS),
          ("c_ui_screen", "screen_id", evening.SCREEN_ID), ("c_ui_widget", "type", evening.WIDGET_TYPE),
          ("c_ui_widget", "parent", evening.WIDGET_PARENT), ("s_game_time_globals", "is_paused", evening.TIME_PAUSED),
          ("s_game_time_globals", "game_time", evening.TIME_TICK), ("s_input_globals", "gamepads", evening.INPUT_HANDLES),
          ("s_input_globals", "gamepad_states", evening.INPUT_STATES),
          ("s_input_controller_sample", "thumbsticks", evening.INPUT_STATE_SIZE - 8), ("s_player_slot_view", "profile", evening.SLOT_SETTINGS),
          ("s_player_profile_settings", "controller_flags", evening.SETTING_FLAGS),
          ("s_player_profile_settings", "look_sensitivity", evening.SETTING_LOOK),
          ("s_player_slots_storage", "reconnect", evening.ASKED_BACK),
          ("s_game_state_globals", "has_valid_save", campaign.STORE_SAVED), ("s_game_state_globals", "time", campaign.STORE_TIME),
          ("s_havok_component", "rigid_bodies", keys.PARTS), ("s_havok_component_rigid_body", "rigid_body", keys.PART_BODY),
          ("hkRigidBody", "m_motion", keys.MOTION), ("c_havok_body_motion_state", "m_angular_velocity", keys.TUMBLES),
          ("c_havok_body_motion_state", "m_linear_velocity", keys.FLIES)]
PLACES += [(struct, field, dict((name, where) for name, where, _ in trouble.SCENE_BEGINS)[name]) for struct, field, name in (
    ("s_ai_globals", "vocalizations_enabled", "g_ai_shared_state"), ("s_current_game", "includes_camera_visibility", "g_current_game"), ("s_looping_sound_globals", "allows_cutscene_loops", "g_object_looping_sound_globals"))]
SIZES = [("s_input_controller_sample", evening.INPUT_STATE_SIZE), ("s_player_slot_view", evening.SLOT_SIZE),
         ("s_havok_component", keys.BODY_SIZE)]

ASKER = r"""
/* opens the first gamepad of the folder as the runtime's backend does, and says what it hears */
#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>
int main(int count, char **words)
{
	unsigned char keys[96] = {0};
	char where[64] = {0};
	struct input_absinfo stick = {0};
	struct input_event event;
	int fd = open(words[count - 1], O_RDWR | O_NONBLOCK);
	struct pollfd wait = {fd, POLLIN, 0};
	long got;
	if (fd < 0 || ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0 || ioctl(fd, EVIOCGUNIQ(63), where) < 0 ||
		ioctl(fd, EVIOCGABS(ABS_X), &stick) < 0)
		return 1;
	printf("a %d address %s stick %d\n", keys[BTN_A / 8] >> BTN_A % 8 & 1, where, stick.maximum);
	fflush(stdout);
	while (poll(&wait, 1, 10000) > 0 && (got = read(fd, &event, sizeof(event))) == sizeof(event))
	{
		if (event.type != EV_SYN)
			printf("event %d %d %d\n", event.type, event.code, event.value);
		fflush(stdout);
	}
	printf("ended\n");
	return 0;
}
"""


def check(good, what, more=""):
    print("%s: %s%s" % ("ok" if good else "FAILED", what, "" if good or not more else " (%s)" % more))
    return 0 if good else 1


def game_places(folder):
    lines = ["#include <xtl.h>", '#include "globals.h"', '#include "screen_widgets.h"', '#include "window_channels.h"',
             '#include "player_slots.h"', '#include "input_gamepads.h"', '#include "base_definitions.h"',
             '#include "game_state_memory.h"', '#include "havok_components.h"', "#include <stddef.h>"]
    lines += ["typedef char place_%d[(int)offsetof(%s, %s) == %s ? 1 : -1];" % (i, a, b, c)
              for i, (a, b, c) in enumerate(PLACES)]
    lines += ["typedef char size_%d[sizeof(%s) == %d ? 1 : -1];" % (i, a, b) for i, (a, b) in enumerate(SIZES)]
    source = folder / "places.cpp"
    source.write_text("\n".join(lines) + "\n")
    p = subprocess.run(GAME + [str(source)], cwd=ROOT, capture_output=True, text=True)
    wrong = re.findall(r"places\.cpp:(\d+).*?error", p.stderr)
    bad = check(p.returncode == 0, "%d places in the game's memory" % (len(PLACES) + len(SIZES)),
                "; ".join(lines[int(n) - 1] for n in wrong) or p.stderr[:300])
    # a record joined with another loses its name: the run would then find nothing
    text = "".join(f.read_text(errors="replace") for d, k in (("include", "*.h"), ("src", "*.cpp")) for f in sorted((ROOT / d).glob(k)))
    gone = [n for n in trouble.NAMES if n != evening.SOUND and
            (not re.search(r"\b%s\b[^;(]{0,40};" % n, text) or re.search(r"#define %s \(+[a-z(]" % n, text) and n != evening.SLOTS)]
    bad += check(not gone, "the game's records still have the names both files look for", ", ".join(gone))
    begins = re.search(r"@retail 0x13bff0\n.*?\n}\n", text, re.S).group(0)
    return bad + check((begins.count("= true;"), begins.count("= false;")) == (len([1 for m in trouble.SCENE_BEGINS if m[2]]), 2) and
                       len([1 for m in trouble.SCENE_BEGINS if not m[2]]) == 1,
                       "a scene's marks are the ones the game's own call sets (but for the one that is clear in a level already)")


def sound_places(folder):
    bad = 0
    (folder / "string.h").write_text("#include <stddef.h>\nvoid *memcpy(void *, const void *, size_t);\n"
                                     "void *memset(void *, int, size_t);\n")
    names = [("IDirectSound", "buffers", "buffers", 0), ("IDirectSound", "streams", "streams", 0),
             ("IDirectSoundBuffer", "playing", "playing", 0), ("IDirectSoundStream", "count", "packets", 0),
             ("IDirectSoundBuffer", "voice.gain", "gain", 0), ("IDirectSoundBuffer", "next", None, evening.BUFFER_NEXT),
             ("IDirectSoundStream", "next", None, evening.STREAM_NEXT)]
    for host, target, places in (("Linux", "i686-linux-gnu", evening.SOUND_LINUX),
                                 ("Windows", "i686-pc-windows-msvc", evening.SOUND_WINDOWS)):
        source = folder / "sound.c"
        source.write_text('#include "state.h"\n#include <stddef.h>\n' + "".join(
            "typedef char place_%d[offsetof(struct %s, %s) == %d ? 1 : -1];\n" % (i, a, b, places[c] if c else d)
            for i, (a, b, c, d) in enumerate(names)))
        p = subprocess.run(["clang", "--target=" + target, "-m32", "-std=c99", "-ffreestanding", "-fms-extensions",
                            "-D__int64=long long", "-w", "-fsyntax-only", "-Iport/platform", "-Iport/sound", "-I" + str(folder),
                            str(source)], cwd=ROOT, capture_output=True, text=True)
        bad += check(p.returncode == 0, "%d places in the sound device, %s" % (len(names), host), p.stderr[:300])
    return bad


def gamepads(folder):
    library, asker = pads.build(str(folder)), folder / "asker"
    (folder / "asker.c").write_text(ASKER)
    subprocess.run(["clang", "--target=i686-linux-gnu", "-m32", "-O1", "-w", str(folder / "asker.c"), "-o", str(asker)], check=True)
    place = folder / "input"
    hands = pads.Pads(str(place))
    env = dict(os.environ, LD_PRELOAD=library, HALO2_PORT_INPUT_DIR=str(place))
    heard = []
    for turn in range(2):
        hands.do("+0 plug")
        end = time.time() + 10
        while time.time() < end and not list(place.glob("event*")):
            time.sleep(0.01)
        p = subprocess.Popen([str(asker), str(sorted(place.glob("event*"))[-1])], env=env, stdout=subprocess.PIPE,
                             stderr=subprocess.DEVNULL, text=True)
        first = p.stdout.readline().strip()
        hands.do("+0 tap a-button", "+%g stick left 0 1" % (pads.TAP + 0.1))
        # (pulled out once all of it is heard, not by the clock: what a slow reader has not read by then goes with the gamepad)
        lines = [first]
        while lines[-1] not in ("event 3 1 -32767", "ended", ""):
            lines.append(p.stdout.readline().strip())
        hands.do("+0 unplug")
        heard.append(lines + p.communicate(timeout=30)[0].split("\n"))
    want = ["a 1 address stand-in:1 stick 32767", "event 1 304 1", "event 1 304 0", "event 3 0 0", "event 3 1 -32767", "ended", ""]
    # a link left over from a gamepad that has gone, whose terminal's number another program has got since
    hands.plug(1)
    link, who = list(place.glob("event*"))[0], list(place.glob("who-*"))
    for file in who:
        file.write_text("stand-in:1\n1 1\n")
    other = subprocess.run([str(asker), str(link)], env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    hands.unplug(1)
    return check(other.returncode == 1 and not other.stdout, "a terminal made at another time is no gamepad of ours", str(other)) + \
        check(heard[0] == want, "a gamepad's questions, presses and end", str(heard[0])) + \
        check(heard[1] == want and len(list(place.glob("event*"))) == 0, "the same gamepad put back", str(heard[1]))


class Screens:
    """A made-up game: one list of five rows, whose A opens the settings after LOST presses went unread."""

    def __init__(self, lost=0):
        self.screens, self.rows, self.dialogs, self.lost, self.stick = {"5.4": evening.MAIN}, {"5.4": 0}, {}, lost, (0, 32767, 0, 0)
        self.state, self.tick, self.map, self.paused, self.scene = evening.MENU, 0, "A", 0, 0
        self.pads, self.asked, self.slots = [True] * 4, [0] * 4, [(3, 0, 0), None, None, None]

    def look(self):
        self.tick += 30

    def top(self):
        return "5.4", self.screens["5.4"]

    def seen(self):
        return "%x:%d" % (self.screens["5.4"], self.rows["5.4"])

    def sticks(self, pad):
        return self.stick

    def press(self, line):
        button = line.split()[-1]
        if "tap" not in line:
            return
        if self.lost:
            self.lost -= 1
        elif button.startswith("dpad"):
            self.rows["5.4"] = (self.rows["5.4"] + (1 if button == "dpad-down" else -1)) % 5
        elif button == "start-button":
            self.screens.pop("2", None)
        elif button == "a-button" and self.rows["5.4"] == 4:
            self.screens["5.4"] = evening.SETTINGS


def play(folder, game, steps, looks=80):
    player = evening.Player(game, str(folder / "pad.txt"), str(folder / "out"), 1)
    say = player.say
    player.say = lambda *lines: (say(*lines), [game.press(line) for line in lines])
    running = steps(player)
    fault = None
    for second in range(looks):
        player.look(float(second))
        try:
            next(running)
        except StopIteration:
            break
        except evening.GaveUp as e:
            fault = str(e)
            break
    return player, fault, (folder / "out" / "events.tsv").read_text()


def person(folder):
    bad = 0
    player, fault, _ = play(folder, Screens(), lambda p: p.main_row(-1, evening.SETTINGS))
    bad += check(fault is None and player.lost == 0 and player.presses == 2, "the way to the settings in two presses",
                 "%s, %d presses, %d lost" % (fault, player.presses, player.lost))
    game = Screens()

    def one_lost(p):
        yield from p.row(4)
        game.lost = 1
        yield from p.press("a-button", evening.SETTINGS)
    player, fault, events = play(folder, game, one_lost)
    bad += check(fault is None and player.lost == 1 and "LOST press 1" in events, "a press with no answer is made again", str(fault))
    player, fault, _ = play(folder, Screens(99), lambda p: p.press("a-button", evening.SETTINGS))
    bad += check(fault is not None and player.lost == 3, "a screen that never comes is given up", str(fault))

    def covered(p):
        p.game.screens["2"] = evening.KEYBOARD
        yield from p.press("start-button", evening.MAIN, gone=evening.KEYBOARD)
    game = Screens(1)
    player, fault, _ = play(folder, game, covered)
    bad += check(fault is None and player.presses == 2 and "2" not in game.screens,
                 "a screen behind the one in front is no answer to a press", str(fault))

    class SignIn(Screens):
        """The sign-in screen: a second gamepad's list of players, then its keyboard, each a few looks after the A."""

        def __init__(self):
            super().__init__()
            self.screens, self.rows, self.comes = {"5.4": evening.SIGN_IN}, {"5.4": 0, "3.4": 0}, []

        def look(self):
            super().look()
            if self.comes:
                self.comes[0][0] -= 1
                if not self.comes[0][0]:
                    window, screen = self.comes.pop(0)[1:]
                    self.screens[window] = screen

        def press(self, line):
            button, here = line.split()[-1], self.screens.get("3.4")
            if button == "a-button":
                self.comes.append([4, "2", evening.KEYBOARD] if here else [4, "3.4", evening.PROFILES])
            elif button == "start-button" and "2" in self.screens:
                self.screens = {"5.4": evening.EDIT}
            elif button == "b-button" and self.screens["5.4"] == evening.EDIT:
                self.screens["5.4"], self.slots[1] = evening.SIGN_IN, (3, 0, 0)
    game = SignIn()
    player, fault, events = play(folder, game, lambda p: p.join(2, evening.SIGN_IN))
    bad += check(fault is None and "FAULT" not in events and game.slots[1] and game.screens == {"5.4": evening.SIGN_IN},
                 "a second player joins though each screen comes late", "%s, %s" % (fault, game.screens))

    class Lobby(Screens):
        """The lobby's settings; the list of maps goes a few looks after the A that takes one. The game stands still for a few looks
        after a step to the side, and an A in that time undoes the step."""

        def __init__(self):
            super().__init__()
            self.screens, self.rows, self.side, self.leaves, self.stands = {"5.4": evening.LOBBY}, {"5.4": 0, "3.4": 0}, 0, 0, 0

        def top(self):
            return ("3.4", self.screens["3.4"]) if "3.4" in self.screens else ("5.4", self.screens["5.4"])

        def look(self):
            if self.stands:
                self.stands -= 1
            else:
                super().look()
            if self.leaves:
                self.leaves -= 1
                if not self.leaves:
                    del self.screens["3.4"]

        def press(self, line):
            button, front = line.split()[-1], self.screens.get("3.4")
            if front == evening.SQUAD and button == "a-button":
                self.screens["3.4"] = evening.MAPS
            elif front == evening.MAPS and button == "a-button":
                self.leaves = 12
            elif front is None and button.startswith("dpad"):
                self.side, self.stands = int(button == "dpad-right") if button in ("dpad-left", "dpad-right") else self.side, 5
            elif front is None and self.stands:
                self.side = 0
            elif front is None and self.side:
                self.screens["3.4"] = evening.SQUAD
    game = Lobby()
    player, fault, _ = play(folder, game, lambda p: p.pick(0, evening.MAPS, 1))
    bad += check(fault is None and game.side == 0 and "3.4" not in game.screens,
                 "a map picked: the way back is pressed only once the list is gone", "%s, side %d" % (fault, game.side))

    def forgotten(p):
        p.expect = {1: (4, 0, 0)}
        p.check_settings("in a test")
        yield from p.walk(3, [1])
    game.stick, game.state = (0, 0, 0, 0), evening.SHARED
    _, _, events = play(folder, game, forgotten)
    bad += check("FAULT player 1's settings forgotten" in events and "FAULT gamepad 1's stick" in events,
                 "a forgotten setting and an unread stick are called faults")
    return bad + given_up(folder)


class Endless(Screens):
    """A campaign whose opening scene never ends, whatever is pressed."""
    def __init__(self):
        super().__init__()
        self.state, self.scene = evening.CAMPAIGN, 1

    def press(self, line):
        pass


def given_up(folder):
    """What has no end, or cannot go on, is told in events.tsv."""
    def steps(player):
        player.stop = lambda place: None        # (the reading of memory, sounds and threads: not this check's)
        return player.part("scene", player.skip_scene(40))

    player, fault, events = play(folder, Endless(), steps, 200)
    bad = check(fault is None and "GAVE UP scene: the scene did not end in 40 s" in events and player.presses <= 6,
                "a scene that never ends is given up", "%s, %d presses" % (fault, player.presses))

    # a plan that stops outside a part: as the run calls it, look by look
    class Memory:
        pid, sound = 12, evening.SOUND_LINUX
    ended, real, kill = [], evening.Game, evening.os.kill
    kept = dict(evening.PLAYER)
    before = folder / "before"
    before.mkdir()
    (before / "kept.tsv").write_text("3/0/0\tkey\t100\n")
    evening.Game, evening.os.kill = lambda memory: Screens(), lambda pid, number: ended.append(pid)
    evening.PLAYER.update(player=None, steps=None, ended=False)
    raised = 0
    try:
        for second in range(400):
            try:
                evening.play(float(second), Memory, ["again", str(folder / "pad.txt"), str(folder / "again"), str(before)])
            except evening.GaveUp:
                raised += 1
            if ended:
                break
    finally:
        evening.Game, evening.os.kill = real, kill
        evening.PLAYER.clear()
        evening.PLAYER.update(kept)
    events = (folder / "again" / "events.tsv").read_text()
    return bad + check(raised == 1 and ended == [12] and events.count("FAULT the plan ended before its end: GaveUp") == 1,
                       "a plan that cannot go on says so and the game is closed", "%d, %s, %s" % (raised, ended, events[-300:]))


def addresses():
    mb = 1 << 20
    got = [(1 * mb, 3 * mb, "r-xp", "/x/program.elf"), (3 * mb, 4 * mb, "rw-p", "[heap]"),
           (904 * mb, 914 * mb, "rw-s", "/memfd:x (deleted)"),
           (914 * mb, 916 * mb, "---p", ""), (3000 * mb, 3001 * mb, "rwxp", ""), (3001 * mb, 3001 * mb + 4096, "rw-p", ""),
           (4095 * mb, 4096 * mb, "r--p", "/x/some.so.1")]
    bad = check(evening.room(got) == (17, 2084), "the addresses taken and the largest free piece", str(evening.room(got)))
    # (one that ends at a hole up to the last address)
    bad += check(evening.room(got[:3]) == (13, 3182), "a free piece at the end", str(evening.room(got[:3])))
    want = {("libraries and programs", "to 4 MB"): (1, 2 * mb), ("the first heap", "to 1 MB"): (1, mb),
            ("shared memory", "to 32 MB"): (1, 10 * mb),
            ("held, not used", "to 4 MB"): (1, 2 * mb), ("code made at run time", "to 1 MB"): (1, mb), ("memory", "to 64 KB"): (1, 4096),
            ("libraries and programs", "to 1 MB"): (1, mb)}
    return bad + check(evening.kinds(got) == want, "what holds them, by kind and size", str(evening.kinds(got)))


def told(games):
    """campaign.Progress on a made-up run: (what it counted, its faults, its lines)"""
    lines = []
    progress = campaign.Progress(lines.append)
    for i, (state, where, tick, saved, at) in enumerate(games):
        progress.look(float(i), state, where, tick, saved, at)
    return progress.counts, progress.faults, lines


def saved_progress():
    level, menu = evening.CAMPAIGN, evening.MENU
    right = [(menu, "A", 50, 0, 0), (level, "B", 1, 0, 0), (level, "B", 30, 1, 2), (level, "B", 60, 1, 2), (level, "B", 90, 1, 70),
             (level, "B", 120, 1, 70), (level, "B", 72, 1, 70), (level, "B", 100, 1, 70), (level, "C", 1, 0, 0), (level, "C", 30, 0, 0),
             (level, "C", 5, 0, 0), (level, "C", 40, 1, 12), (level, "C", 70, 1, 12), (menu, "A", 5, 0, 0), (menu, "A", 35, 0, 0),
             (level, "C", 0, 0, 0), (level, "C", 14, 1, 13), (level, "C", 44, 1, 13)]
    counts, faults, lines = told(right)
    # (the save the game makes as it goes on is seen with it, in the one look: three saves are told, not four)
    want = {"BEGAN": 1, "SAVED": 3, "SET BACK": 1, "NEW LEVEL": 1, "BEGUN AGAIN": 1, "LEFT": 1, "WENT ON": 1}
    bad = check(faults == 0 and counts == want, "a right campaign has every step and no fault", "%d, %s, %s" % (faults, counts, lines))
    # a level that ends: its time falls a look before the map changes
    counts, faults, lines = told([(level, "B", 900, 1, 1), (level, "B", 974, 1, 1), (level, "B", 2, 1, 1), (level, "C", 0, 0, 0)])
    bad += check(counts == {"NEW LEVEL": 1} and "left at 974" in lines[0], "a level's end is not a way back to a save", str(lines))
    for what, change in (("a death that comes back to another time", (6, (level, "B", 10, 1, 70))),
                         ("a save of a time that was not", (4, (level, "B", 90, 1, 300))),
                         ("another place after going on", (16, (level, "C", 400, 1, 399)))):
        wrong = list(right)
        wrong[change[0]] = change[1]
        faults, lines = told(wrong[:change[0] + 1] + [wrong[change[0]]])[1:]
        bad += check(faults == 1 and "FAULT" in lines[-1], what + " is a fault", "%d, %s" % (faults, lines[-1:]))
    # and the leaving: the pause screen's lines, then, once the menus stand, the end
    ended, sent, notes = [], [], []
    kill, campaign.os = campaign.os, type("Kill", (), {"kill": staticmethod(lambda pid, number: ended.append((pid, number)))})
    try:
        leave = campaign.Leave(10, sent.append, notes.append)
        held = [leave.hold(second, state, ["+1 tap start-button"], 12) for second, state in (
            (9, level), (10, level), (11, level), (20, menu), (30, menu), (36, menu), (60, menu))]
    finally:
        campaign.os = kill
    return bad + check(held == [False] + [True] * 6 and len(sent) == 1 and sent[0][-1] == "+1 tap start-button" and
                       ended == [(12, campaign.signal.SIGTERM)], "the leaving, and the end from the menu",
                       "%s, %s, %s" % (held, sent, ended))

class Opening(Screens):
    """A made-up game from its title screen to the main menu and the settings; a new player if NEW."""

    def __init__(self, new=True, settings=(3, 0, 0)):
        super().__init__()
        self.screens["5.4"], self.new, self.tick, self.slots = evening.TITLE, new, 400, [None] * 4
        self.settings, self.memory, self.map_key = settings, None, "m"

    def press(self, line):
        button, now = line.split()[-1], self.screens["5.4"]
        if "tap" not in line:
            return
        go = {(evening.TITLE, "start-button"): evening.PROFILES,
              (evening.PROFILES, "a-button"): evening.KEYBOARD if self.new else evening.MAIN,
              (evening.KEYBOARD, "start-button"): evening.MAIN}.get((now, button))
        if go:
            self.screens["5.4"] = go
            self.slots[0] = self.settings if go == evening.MAIN else None
        elif now == evening.MAIN:
            super().press(line)


class Asked:
    """What trouble.py's player asks of its run."""

    def __init__(self, folder):
        self.folder, self.seconds, self.faults, self.told, self.closed, self.after = folder / "out", 1, [], [], 0, 0
        self.folder.mkdir(exist_ok=True)

    def close(self):
        self.closed += 1


def troubled(folder, game, steps, looks=120):
    run = Asked(folder)
    player = trouble.Careful(game, run)
    say = player.say
    player.say = lambda *lines: (say(*lines), [game.press(line) for line in lines])
    running = steps(player)
    for second in range(looks):
        player.look(float(second))
        try:
            next(running)
        except StopIteration:
            break
        if run.closed:
            break
    player.events.close()
    return run


def closes(folder):
    bad = 0
    for place, screen in (("title", evening.TITLE), ("players", evening.PROFILES), ("name", evening.KEYBOARD), ("main", evening.MAIN),
                          ("settings", evening.SETTINGS)):
        game, kept = Opening(), {}
        run = troubled(folder, game, lambda p: p.close_at(place, kept))
        bad += check(run.closed == 1 and game.screens["5.4"] == screen and not run.faults, "the window closed at %s" % place,
                     "%s, %s, %s" % (run.closed, game.seen(), run.faults))
    # (what the start before left: the last KEPT is that of "settings")
    run = troubled(folder, Opening(new=False), lambda p: p.close_at("main", dict(kept)))
    bad += check(run.closed == 1 and not run.faults, "the next start finds the player and the settings", str(run.faults))
    run = troubled(folder, Opening(new=False, settings=(5, 0, 0)), lambda p: p.close_at("main", dict(kept)))
    bad += check(len(run.faults) == 1 and "settings" in run.faults[0], "other settings are a fault", str(run.faults))
    run = troubled(folder, Opening(), lambda p: p.close_at("main", dict(kept)))
    return bad + check(len(run.faults) >= 1 and "profile is gone" in run.faults[0], "a player who is gone is a fault", str(run.faults))


def rules(folder):
    said, level = "port window: the window was closed; the game ends", "port window: the window was closed in a campaign level: leaving"
    drives, lost = "port runtime: drives: x", "sound: pulse output: no sound device now, silence until one opens"
    back = "sound: pulse output: a sound device opened, playing on it"
    bad = 0
    for what, got, faults in (
            ("a close in a menu", trouble.judge_close("main", 1, -2, [said]), 0),
            ("a close in a level", trouble.judge_close("level", 9, -2, [level, said]), 0),
            ("a close in a level that is not left first", trouble.judge_close("level", 1, -2, [said]), 1),
            ("a close that crashes", trouble.judge_close("maps", 1, -11, [said, "port runtime: crash: signal 11"]), 2),
            ("a close that never ends", trouble.judge_close("maps", 80, None, [said]), 1),
            ("a close under Wine", trouble.judge_close("main", 1, -1073741510, [said], trouble.UnderWine.usual_end), 0),
            ("an end under Wine that was no close", trouble.judge_close("main", 1, 0, [said], trouble.UnderWine.usual_end), 1),
            ("a close that takes long", trouble.judge_close("maps", 30, -2, [said]), 1),
            ("a sleep", trouble.judge_sleep("x", 100, 340, 8.0, "m", "m"), 0),
            ("a sleep on a slow machine", trouble.judge_sleep("x", 100, 160, 8.0, "m", "m"), 0),
            ("a sleep that is made up for", trouble.judge_sleep("x", 100, 1000, 8.0, "m", "m"), 1),
            ("a sleep it does not wake from", trouble.judge_sleep("x", 100, 100, 8.0, "m", "m"), 1),
            ("a sleep that ends the level", trouble.judge_sleep("x", 100, 340, 8.0, "m", "n"), 1),
            ("a card that comes back", trouble.judge_card(29, 5, 6, [lost, back]), 0),
            ("a card that stays away", trouble.judge_card(29, 5, 0, [lost]), 2),
            ("a card the game waits for", trouble.judge_card(0, 5, 5, [lost, back]), 1),
            ("three cards", trouble.judge_cards(3, [lost, back, "sound: pulse output: the host stopped 3 times"]), 0),
            ("three cards, one not seen", trouble.judge_cards(3, [lost, back, "sound: pulse output: the host stopped 2 times"]), 1),
            ("a full disk", trouble.judge_folder("folder-full", ("k", 90), ("k", 91), [drives]), 0),
            ("a full disk that brings an older save back", trouble.judge_folder("folder-full", ("k", 90), ("k", 80), [drives]), 1),
            ("a full disk that costs the save", trouble.judge_folder("folder-full", ("k", 90), None, [drives]), 1),
            ("a full disk where every write had room", trouble.judge_folder("folder-full", ("k", 90), ("k", 90), []), 0),
            ("a closed folder nobody speaks of, and another map", trouble.judge_folder("folder-closed", ("k", 90), ("j", 1), []), 2),
            ("a folder that takes no new file", trouble.judge_folder("folder-no-new", ("k", 90), ("k", 91), []), 0),
            ("a folder that takes no new file, the save lost", trouble.judge_folder("folder-no-new", ("k", 90), ("k", 60), []), 1),
            ("nothing left beside the saves", trouble.judge_left([]), 0),
            ("a file left beside the saves", trouble.judge_left(["u/00000001/a.port-new-0000beef"]), 1),
            ("a kill before the new save counts", trouble.judge_killed(-9, -9, {"a": 1, "b": 2}, {"a": 1, "b": 2}, ["b.port-new-1"])[0], 0),
            ("a kill the program outlived", trouble.judge_killed(-2, -9, {"a": 1}, {"a": 1}, [])[0], 1),
            ("a kill that costs a file", trouble.judge_killed(-9, -9, {"a": 1, "b": 2}, {"a": 1}, [])[0], 1)):
        bad += check(len(got) == faults, "%s: %d faults" % (what, faults), "; ".join(got) or "none found")
    counts = [trouble.judge_killed(-9, -9, {"a": 1}, {"a": now}, left)[1] for now, left in (
        (1, []), (1, ["a.port-new-1"]), (2, []), (1, ["a.port-whole"]))]
    bad += check(counts == [False, False, True, True], "which save counts after a kill: the new one once its file is whole", str(counts))
    # an unfinished file goes with a save that comes half a minute later, not before
    left, now = folder / "left", 1000000.0
    (left / "u" / "1").mkdir(parents=True, exist_ok=True)
    waits = [trouble.left_too_young(left, now)]
    for name, age in (("a", 500), ("a.port-new-1", 90), ("a.port-new-2", 20)):
        (left / "u" / "1" / name).write_text(name)
        os.utime(left / "u" / "1" / name, (now - age, now - age))
        waits.append(trouble.left_too_young(left, now))
    said = re.search(r"#define PORT_SAVE_LEFT_SECONDS (\d+)", (ROOT / "port" / "runtime" / "saves.c").read_text())
    return bad + check(waits == [0, 0, 0, trouble.LEFT_SECONDS - 18] and said and int(said.group(1)) == trouble.LEFT_SECONDS,
                       "the wait until a save clears an unfinished file away", "%s, %s" % (waits, said and said.group(1)))


CLOCK = r"""
/* waits a tenth of a second in each of the ways the port has, then says how far the steady clock went meanwhile */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <time.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int main(void)
{
	pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; pthread_cond_t c; pthread_condattr_t a;
	struct timespec t; double from; char line[8]; int i;
	pthread_condattr_init(&a); pthread_condattr_setclock(&a, CLOCK_MONOTONIC); pthread_cond_init(&c, &a);
	setvbuf(stdout, 0, _IONBF, 0);
	for (i = 0; i < 2; i++)
	{
		from = now(); t.tv_sec = 0; t.tv_nsec = 100000000; nanosleep(&t, 0); printf("%.3f ", now() - from);
		from = now(); clock_gettime(CLOCK_MONOTONIC, &t); t.tv_nsec += 100000000;
		if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
		pthread_mutex_lock(&m); while (!pthread_cond_timedwait(&c, &m, &t)) ; pthread_mutex_unlock(&m); printf("%.3f ", now() - from);
		from = now(); if (!i) { printf("go\n"); if (!fgets(line, sizeof line, stdin)) return 1;
			t.tv_sec = 0; t.tv_nsec = 200000000; nanosleep(&t, 0); printf("%.0f ", now() - from); }
	}
	return 0;
}
"""
CARD = r"""
/* plays to the stand-in card in blocks; says when a write is refused and when the card opens again, in milliseconds */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
struct spec { int format; unsigned rate; unsigned char channels; };
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int argc, char **argv)
{
	void *l = dlopen(argv[1], RTLD_NOW), *c; static char block[3840]; struct spec s = { 3, 48000, 2 }; int e = 0, i; double lost = 0;
	void *(*open_)() = (void *(*)())dlsym(l, "pa_simple_new"); int (*write_)() = (int (*)())dlsym(l, "pa_simple_write");
	void (*free_)() = (void (*)())dlsym(l, "pa_simple_free"); FILE *f;
	c = open_(0, "x", 1, 0, "x", &s, 0, 0, &e);
	if (!c) return 2;
	for (i = 0; i < 400; i++)
	{
		if (i == 1 && argc > 2) { printf("asked\n"); fflush(stdout); }
		if (i == 5 && argc < 3) { f = fopen(getenv("STAND_IN_CARD_ASK"), "w"); fprintf(f, "300 1,2"); fclose(f); }
		if (c && write_(c, block, sizeof block, &e) < 0) { free_(c); c = 0; lost = now(); printf("lost at %d\n", i); }
		if (!c)
		{
			struct timespec t = { 0, 20000000 }; nanosleep(&t, 0);
			c = open_(0, "x", 1, 0, "x", &s, 0, 0, &e);
			if (c) { printf("back after %.0f\n", now() - lost); return 0; }
		}
	}
	return 3;
}
"""


def stand_ins(folder):
    if not shutil.which("clang"):
        return check(False, "clang builds the two stand-ins")
    trouble.build(folder)
    cc = ["clang", "--target=i686-linux-gnu", "-std=gnu99", "-O1", "-w", "-D_FILE_OFFSET_BITS=64", "-D_TIME_BITS=64"]
    for name, text in (("clock", CLOCK), ("card", CARD)):
        (folder / (name + "_user.c")).write_text(text)
        subprocess.run(cc + [str(folder / (name + "_user.c")), "-o", str(folder / (name + "_user")), "-lpthread", "-ldl"], check=True)
    ask = folder / "clock.txt"
    ask.write_text("0\n")
    p = subprocess.Popen([str(folder / "clock_user")], env=dict(os.environ, LD_PRELOAD=str(folder / "clock.so"), STAND_IN_CLOCK=str(ask)),
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    first = p.stdout.readline().split()
    (folder / "clock.new").write_text("%d\n" % trouble.CLOCK_NIGHT)
    os.replace(folder / "clock.new", ask)
    rest = p.communicate("\n", timeout=30)[0].split()
    waits = [float(w) for w in first[:2] + rest[1:]]
    bad = check(len(waits) == 4 and all(0.1 <= w < 2 for w in waits) and abs(float(rest[0]) - trouble.CLOCK_NIGHT) < 20,
                "a night on the steady clock, and waits as long as before", "%s %s" % (first, rest))
    ask = folder / "card.txt"
    p = subprocess.run([str(folder / "card_user"), str(folder / "card.so")], capture_output=True, text=True, timeout=60,
                       env=dict(os.environ, STAND_IN_CARD_ASK=str(ask), SOUND_STAND_IN_LOST="0" * 20, SOUND_STAND_IN_SPEAKERS="1,2"))
    got = re.findall(r"\d+", p.stdout)
    bad += check(p.returncode == 0 and len(got) == 2 and int(got[0]) <= 7 and 200 <= int(got[1]) < 3000 and not ask.exists(),
                 "a card that is taken away when asked, and comes back", "%s %s %s" % (p.returncode, p.stdout, p.stderr))
    # the same card asked to end its program in a save: not for a file left from before, only for a new one
    place = folder / "00000001"
    place.mkdir()
    (place / "save.port-new-00000001").write_text("left")
    ask.write_text("end 5 %s\n" % place)
    p = subprocess.Popen([str(folder / "card_user"), str(folder / "card.so"), "waits"], stdout=subprocess.PIPE, text=True, env=dict(
        os.environ, STAND_IN_CARD_ASK=str(ask), SOUND_STAND_IN_LOST="0" * 20, SOUND_STAND_IN_SPEAKERS="1,2"))
    p.stdout.readline()
    time.sleep(0.3)
    early = p.poll()
    (place / "save.port-new-00000002").write_text("being written")
    try:
        ended = p.wait(20)
    except subprocess.TimeoutExpired:
        p.kill()
        ended = p.wait()
    return bad + check(early is None and ended == -signal.SIGKILL and not ask.exists(),
                       "a program that is gone in the middle of a save", "%s, then %s" % (early, ended))


def folders(folder):
    class Args:
        image, disk, out, pictures = pathlib.Path("/bin/sleep"), "1m", folder, False

    def run(case):
        r = trouble.Run(Args, case, case, folder / case, folder / (case + "-drives"), None, {}, 1)
        shutil.rmtree(r.drives, ignore_errors=True)
        for part in ("u/a", "z"):
            (r.drives / part).mkdir(parents=True)
        (r.drives / "u" / "a" / "save").write_text("whole")
        return r

    def writes(path):
        try:
            path.write_bytes(b"x" * 200000)
            return path.stat().st_size == 200000
        except OSError:
            return False
    r = run("folder-closed")
    if os.geteuid() == 0:
        print("not tried: a folder closed to writing (the administrator writes everywhere)")
        bad = 0
    else:
        r.block(True)
        shut = [writes(r.drives / p) for p in ("u/a/save", "u/new", "u/a/new", "z/new")]
        r.block(False)
        bad = check(shut == [False, False, False, True] and writes(r.drives / "u" / "a" / "save") and writes(r.drives / "u" / "new"),
                    "the saves' folder closed to writing and open again, the cache's never closed", str(shut))
        r = run("folder-no-new")
        r.block(True)
        shut = [writes(r.drives / p) for p in ("u/a/save", "u/new", "u/a/new", "z/new")]
        r.block(False)
        bad += check(shut == [True, False, False, True] and writes(r.drives / "u" / "a" / "new"),
                     "the saves' folder taking no new file, the ones there written, and open again", str(shut))
    r = run("folder-closed")
    (r.drives / "u" / "a" / "save.port-new-0a0b0c0d").write_text("half")
    whole, left = trouble.saves(r.drives)
    bad += check(list(whole) == ["u/a/save"] and left == ["u/a/save.port-new-0a0b0c0d"], "the saves' files, and one that was not finished",
                 "%s %s" % (whole, left))
    r = run("folder-full")
    p = subprocess.Popen(["unshare", "-rm", "sh", "-c", 'mount -t tmpfs -o size=1m none "$1" && echo there && read x', "sh", str(r.drives)],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    if p.stdout.readline() != "there\n":
        print("not tried: a small disk that is full (this machine lets no user mount one)")
    else:
        r.process = p
        disk = pathlib.Path(r.inside(r.drives))
        before = writes(disk / "one")
        r.block(True)
        full = writes(disk / "two")
        r.block(False)
        bad += check((before, full, writes(disk / "three")) == (True, False, True) and not (r.drives / "one").exists(),
                     "a small disk of the run's own, full and with room again", "%s %s" % (before, full))
    p.communicate("\n")
    return bad


def windows(folder):
    """trouble.py's Windows way without Wine."""
    of, image = folder / "wine", folder / "image.exe"
    (of / "drive_c").mkdir(parents=True)
    for name in ("system.reg", "user.reg", "userdef.reg", ".update-timestamp"):
        (of / name).write_text(name)
    names = trouble.NAMES
    image.with_suffix(".map").write_text(" Address         Publics by Value              Rva+Base       Lib:Object\n\n" + "".join(
        " 0003:%08x       %s 00000000%08x     one.obj\n" % (i * 4, "?%s@@3HA" % n if i % 2 else "_" + n, 0x500000 + i * 4)
        for i, n in enumerate(names)))
    bad = check(trouble.windows_symbols(image) == {n: 0x500000 + i * 4 for i, n in enumerate(names)},
                "the names of a Windows image from its map file")
    program = folder / "one image.exe"          # (a program of that name, and another one that only reads its file)
    shutil.copy(os.path.realpath(sys.executable), program)
    game = subprocess.Popen([str(program), "-c", "print(1, flush=True); input()"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            env=dict(os.environ, PYTHONHOME=sys.base_prefix))
    game.stdout.readline()
    with open(program, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ):
        bad += check(trouble.image_at(game.pid, program) and trouble.image_at(os.getpid(), program) is None,
                     "the game's own process is found, not one that has its file in memory")
    game.communicate(b"\n")
    class Begun:
        def __init__(self, pid, *_):
            self.pid = pid

        def pointed(self, *_):
            return None if self.pid == waits.pid else 7
    keep = trouble.below, trouble.image_at, trouble.evening.Memory
    try:
        run = trouble.UnderWine.__new__(trouble.UnderWine)
        run.prefix, run.args = folder, type("A", (), {"image": image, "symbols": {}})
        waits, plays = [subprocess.Popen(["sleep", "20"], env=dict(os.environ, WINEPREFIX=str(folder))) for _ in range(2)]
        time.sleep(0.2)
        trouble.below, trouble.image_at, trouble.evening.Memory = lambda top: [waits.pid, plays.pid], lambda pid, image: 0x400000, Begun
        bad += check(run.attach().pid == plays.pid and run.game[0] == plays.pid,
                     "of two processes of the program the one is taken in which the game has begun")
    finally:
        trouble.below, trouble.image_at, trouble.evening.Memory = keep
        for p in (waits, plays):
            p.kill()
            p.wait()

    class Args:
        out, data, xbe, pictures, windows, wine_prefix = folder / "out", "/games", "/games/one.xbe", False, True, of
    Args.image = image
    for case in ("closes-menus", "sleep-night"):
        run = trouble.UnderWine(Args, case, case, folder / case, folder / (case + "-drives"), None, {}, 100)
        run.folder.mkdir()
        trouble.own_prefix(of, run.prefix)
        env, batch = run.environment(), (run.folder / "start.bat").read_text()
        drive = "Z:" + str(folder).replace("/", "\\")
        bad += check(env["HALO2_PORT_ROOT"] == drive + "\\" + case + "-drives" and env["HALO2_PORT_WINDOWS_SECONDS"] == "130" and
                     env["HALO2_PORT_DRIVE_D"] == "Z:\\games" and env["WINEPREFIX"] == str(run.prefix) and
                     not [n for n in env if n.startswith("SDL_") or n in ("DISPLAY", "HALO2_PORT_WINDOW_DRIVER")] and
                     ("LD_PRELOAD" in env) == (case == "sleep-night") and drive + "\\image.exe" in batch,
                     "%s: the settings of the Windows program, its paths as it sees them and a time limit" % case)
        none = run.status()
        (run.folder / "status.txt").write_text("0 \n")
        bad += check(none is None and run.status() == 0, "%s: its status from the batch file" % case)
        bad += check((run.prefix / "user.reg").read_text() == "user.reg" and (run.prefix / "drive_c").resolve() == (of / "drive_c").resolve(),
                     "%s: a Wine folder of its own" % case)
    try:
        trouble.build_windows(folder)
    except SystemExit as e:
        print("not tried: the sound card for Windows (%s)" % str(e).splitlines()[0])
        return bad
    probe = trouble.load("probe", ROOT / "port" / "probe.py")
    listed = subprocess.run([probe.windows_tools()["readobj"], "--coff-exports", str(folder / "card.dll")], capture_output=True, text=True).stdout
    return bad + check(set(re.findall(r"Name: (wave\w+)", listed)) == {"waveOut" + n for n in (
        "Open", "PrepareHeader", "UnprepareHeader", "Write", "Reset", "Close", "Pause", "Restart")},
        "the sound card as the wave library of Windows", listed[-200:])


class Read:
    """A made-up reading of keys.py's: a player at rest on the ground, with MORE as given."""

    def __init__(self, **more):
        self.tick, self.screen, self.row, self.scores, self.actions, self.across, self.up, self.kind, self.zoom = 0, None, None, 0, 0, 90.0, 0.0, 0, -1
        self.place, self.speed, self.light, self.right, self.left, self.weapons = (0.0, 0.0, 0.0), 0.0, False, 0, -1, (7, 8, -1, -1)
        self.grenades, self.rounds, self.target = (2, 2), [(60, 30, 0), (90, 12, 0), None, None], -1
        self.offer, self.seat, self.rides, self.sits, self.ride_place = 0, 0, -1, -1, None
        self.gun_works, self.watched, self.roof, self.switched = False, -1, -1.0, b"off"
        self.__dict__.update(more)

    loaded = keys.Reading.loaded


def key_rules(folder):
    bad = check(keys.pressed() == keys.default_map(), "every key and button of the default map is pressed in a game",
                sorted(keys.pressed() ^ keys.default_map()))
    own = set(re.findall(r":\s*(\w+)", keys.OWN_FILE.decode("utf-8-sig"))) - {"enter", "g"}       # (the menus' key, and the slip)
    bad += check(own <= {inputs for inputs, _, _ in keys.OWN}, "every key of the player's own file is pressed in a game", sorted(own))
    both = dict(left=1)
    # (the rule, before, meanwhile and after a press that did its work, then after ones that did not)
    for name, rule, before, seen, after, wrong in (
            ("W", keys.goes(1, 0), {}, {}, dict(place=(0, 1, 0)), ({}, dict(place=(0, -1, 0)), dict(place=(1, .2, 0)))),
            ("A", keys.goes(0, 1), {}, {}, dict(place=(-1, 0, 0)), (dict(place=(1, 0, 0)),)),
            ("the mouse to the left", keys.looks(1, 0), dict(across=179.0), {}, dict(across=-175.0), (dict(across=170.0), dict(across=179.0))),
            ("the mouse down", keys.looks(0, -1), {}, {}, dict(up=-4.0), (dict(up=4.0), {})),
            ("crouch", keys.acts(keys.CROUCH, "crouch"), {}, dict(actions=keys.CROUCH), {}, ()),
            ("jump", keys.jumps, {}, dict(actions=keys.JUMP, place=(0, 0, 1.0)), {}, ()),
            ("fire", keys.loads("right", False), {}, {}, dict(rounds=[(60, 27, 0), (90, 12, 0)]), ({}, dict(right=-1))),
            ("load", keys.loads("right", True), dict(rounds=[(60, 27, 0)]), {}, dict(rounds=[(57, 30, 0)]), (dict(rounds=[(60, 27, 0)]),)),
            ("fire the left hand's", keys.loads("left", False), both, {}, dict(both, rounds=[(60, 30, 0), (90, 9, 0)]), (both, {})),
            ("fire one with a charge", keys.loads("left", False), dict(both, rounds=[None, (0, 0, 0.1)]), {}, dict(both, rounds=[None, (0, 0, 0.3)]),
             (dict(both, rounds=[None, (0, 0, 0.1)]),)),
            ("the other weapon", keys.changes, {}, {}, dict(right=1), ({}, dict(right=-1))),
            ("zoom", keys.zooms, {}, {}, dict(zoom=0), ({},)),
            ("the other kind", keys.other_kind, {}, {}, dict(kind=1), ({}, dict(kind=-1))),
            ("throw", keys.throws, {}, {}, dict(grenades=(1, 2)), ({}, dict(grenades=(2, 1)))),
            ("the light", keys.lights, {}, {}, dict(light=True), ({},)),
            ("the scores", keys.scores, {}, dict(scores=8), {}, (dict(scores=8),)),
            ("pause", keys.opens(*keys.PAUSED), {}, {}, dict(screen=evening.PAUSE), ({}, dict(screen=evening.CHOICE))),
            ("back", keys.shuts, dict(screen=evening.PAUSE), {}, {}, (dict(screen=evening.PAUSE),)),
            ("down", keys.row(1), dict(row=0), {}, dict(row=1), (dict(row=0), {})),
            ("up, round the list's end", keys.row(-1), dict(row=0), {}, dict(row=4), (dict(row=1),)),
            ("a second weapon", keys.takes_left, {}, {}, both, ({},)),
            ("the second put down", keys.puts_down, both, {}, {}, (both,)),
            ("the weapon on the ground", keys.swaps, dict(target=9), {}, dict(weapons=(9, 8, -1, -1)),
             ({}, dict(right=1, weapons=(8, 7, -1, -1)), dict(weapons=(7, 9, -1, -1)), dict(right=-1, weapons=(7, 8, -1, 9)))),
            ("into a vehicle", keys.gets_in, dict(offer=5, target=5), {}, dict(rides=5, sits=0), ({}, dict(rides=6, sits=0))),
            ("the seat beside the driver", keys.gets_in, dict(offer=5, target=5, seat=1), {}, dict(rides=5, sits=1), (dict(rides=5, sits=0),)),
            ("a vehicle's gun", keys.shoots, dict(rides=6), dict(gun_works=True), dict(rides=6), ()),
            ("a vehicle on its back", keys.sets_upright, dict(offer=8, target=5, watched=5, roof=-0.9), {}, dict(roof=1.0),
             (dict(roof=-0.9), dict(roof=0.3))),
            ("a switch", keys.switches, dict(offer=3, target=5, watched=5, switched=b"off"), dict(switched=b"off"), dict(switched=b"on"),
             (dict(switched=b"off"),)),
            ("a way in it", keys.drives, dict(rides=5, ride_place=(1, 1, 0)), {}, dict(rides=5, ride_place=(1, 3, 0)),
             (dict(rides=5, ride_place=(1, 1.1, 0)), {})),
            ("out of it", keys.gets_out, dict(rides=5), {}, {}, (dict(rides=5),))):
        said = rule(Read(**before), [Read(**seen)], Read(**after))
        passed = [w for w in wrong if not rule(Read(**before), [Read()], Read(**w))]
        missed = [] if name not in ("crouch", "jump", "the scores", "a vehicle's gun") else [1] if not rule(Read(**before), [Read()], Read(**after)) else []
        bad += check(not said and not passed and not missed, "a key's rule: %s" % name, (said, passed, missed))
    seated = Read(rides=5, sits=0)
    bad += check(all(keys.gets_in(Read(target=5, **before), [], seated) for before in (dict(offer=1), dict(offer=5, rides=5)))
                 and keys.gets_out(Read(), [], Read()), "a key's rule: no seat in reach, or one that was sat in before, is no work of the press")
    bad += check(keys.shoots(Read(rides=6, gun_works=True), [Read(gun_works=True)], Read()) and
                 all(rule(Read(offer=offer, target=target, watched=5), [], Read(roof=1.0, switched=b"on")) for rule, offer, target in (
                     (keys.sets_upright, 5, 5), (keys.sets_upright, 8, 6), (keys.switches, 1, 5), (keys.switches, 3, 6))),
                 "a key's rule: a gun at work before the press, or a vehicle or a switch out of reach, is no work of the press")
    taken = Read(weapons=(9, 8, -1, -1))
    bad += check(keys.swaps(Read(), [], taken) and keys.swaps(Read(target=9, weapons=(9, 8, -1, -1)), [], taken),
                 "a key's rule: no weapon in reach, or one that was taken before the press, is no work of the press")
    full = Read(speed=0.1)
    bad += check(not keys.slower(full, [Read(speed=.05)], full, .1) and keys.slower(full, [Read(speed=.1)], full, .1) and
                 keys.slower(full, [Read()], full, .1), "a key's rule: slower than at full speed")
    form = re.search(r'"port window: (key script: %\.2f s \(line %d, read %lu\): %s%s%s)\\n"', (ROOT / "port" / "window" / "window_script.c").read_text())
    said, run = lambda *words: "port window: " + form.group(1).replace("%lu", "%d") % words, Asked(folder)
    player = keys.AtTheKeyboard(Opening(), run)
    lines = []
    run.lines = lambda: lines
    player.say("+0 press a-button 0.3", "+1 tap w")
    told, made = (run.folder / "keys.txt").read_text(), []
    player.lines_said = 7
    for lines in ([], [said(1.0, 6, 9, "w", " up", "")], [said(1.0, 7, 9, "w", " down", "")], [said(1.5, 7, 10, "w", " up", "")]):
        made.append((player.made("+0 press w 0.5"), player.made("+0 wheel up")))
    return bad + check(told == "+0 press enter 0.3\n+1 tap w\n" and made == [(False, False), (False, False), (False, True), (True, True)],
                       "keys.py's player: a gamepad's button by its key, and a press that is made", (told, made))


def main():
    folder = pathlib.Path(tempfile.mkdtemp(prefix="evening-test-", dir=str((ROOT / "build")) if (ROOT / "build").is_dir() else None))
    test_settings.own(folder / "root")
    try:
        bad = game_places(folder) + sound_places(folder) + gamepads(folder) + person(folder) + addresses() + saved_progress()
        bad += closes(folder) + rules(folder) + stand_ins(folder) + folders(folder) + windows(folder) + key_rules(folder)
    finally:
        shutil.rmtree(folder)
    print("%d failed" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
