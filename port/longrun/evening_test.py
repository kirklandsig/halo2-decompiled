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
  the leaving at the end.
"""

import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
import campaign  # noqa: E402
import evening   # noqa: E402
import pads      # noqa: E402

GAME = ["clang++", "--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10", "-msse", "-msse2", "-std=gnu++11",
        "-fms-extensions", "-fms-compatibility", "-fasm-blocks", "-Xclang", "-fno-wchar",
        "-Wno-error=address-of-temporary", "-Wno-c++11-narrowing", "-fno-exceptions", "-fno-rtti", "-fcheck-new", "-w",
        "-Xclang", "-fdefault-calling-conv=fastcall", "-DGAME_BUILD=1", "-fsyntax-only", "-include", "port/compat/msvc.h",
        "-Iport/compat", "-Iport/platform", "-Iinclude"]
PLACES = [("c_window_channel", "focus", "%d + (int)offsetof(c_window_channel, current)" % evening.FOCUS),
          ("c_class_1473c9", "screen_id", evening.SCREEN_ID), ("c_class_1a2c81", "type", evening.WIDGET_TYPE),
          ("c_class_1a2c81", "parent", evening.WIDGET_PARENT), ("s_game_time_globals", "unknown01", evening.TIME_PAUSED),
          ("s_game_time_globals", "game_time", evening.TIME_TICK), ("s_input_globals", "gamepads", evening.INPUT_HANDLES),
          ("s_input_globals", "gamepad_states", evening.INPUT_STATES),
          ("s_type_ff3a2a", "thumbsticks", evening.INPUT_STATE_SIZE - 8), ("s_player_slot_view", "profile", evening.SLOT_SETTINGS),
          ("s_player_profile_settings", "controller_flags", evening.SETTING_FLAGS),
          ("s_player_profile_settings", "look_sensitivity", evening.SETTING_LOOK),
          ("s_player_slots_storage", "reconnect", evening.ASKED_BACK),
          ("s_game_state_globals", "flag2", campaign.STORE_SAVED), ("s_game_state_globals", "time", campaign.STORE_TIME)]
SIZES = [("s_type_ff3a2a", evening.INPUT_STATE_SIZE), ("s_player_slot_view", evening.SLOT_SIZE)]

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
    lines = ["#include <xtl.h>", '#include "globals.h"', '#include "screen_widgets.h"', '#include "unknown_234c64.h"',
             '#include "player_slots.h"', '#include "unknown_1248b0.h"', '#include "unknown_11c920.h"',
             '#include "unknown_123b30.h"', "#include <stddef.h>"]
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
    gone = [n for n in evening.NAMES + (campaign.STORE,) if n != evening.SOUND and
            (not re.search(r"\b%s\b[^;(]{0,40};" % n, text) or re.search(r"#define %s \(+[a-z(]" % n, text) and n != evening.SLOTS)]
    return bad + check(not gone, "the game's records still have the names both files look for", ", ".join(gone))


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
        hands.do("+0 tap a-button", "+%g stick left 0 1" % (pads.TAP + 0.1), "+0.1 unplug")
        heard.append([first] + p.communicate(timeout=30)[0].split("\n"))
    want = ["a 1 address stand-in:1 stick 32767", "event 1 304 1", "event 1 304 0", "event 3 0 0", "event 3 1 -32767", "ended", ""]
    return check(heard[0] == want, "a gamepad's questions, presses and end", str(heard[0])) + \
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

    class Lobby(Screens):
        """The lobby's settings; the list of maps goes a few looks after the A that takes one."""

        def __init__(self):
            super().__init__()
            self.screens, self.rows, self.side, self.leaves = {"5.4": evening.LOBBY}, {"5.4": 0, "3.4": 0}, 0, 0

        def top(self):
            return ("3.4", self.screens["3.4"]) if "3.4" in self.screens else ("5.4", self.screens["5.4"])

        def look(self):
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
                self.side = int(button == "dpad-right") if button in ("dpad-left", "dpad-right") else self.side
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
    return bad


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


def main():
    folder = pathlib.Path(tempfile.mkdtemp(prefix="evening-test-", dir=str((ROOT / "build")) if (ROOT / "build").is_dir() else None))
    try:
        bad = game_places(folder) + sound_places(folder) + gamepads(folder) + person(folder) + addresses() + saved_progress()
    finally:
        shutil.rmtree(folder)
    print("%d failed" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
