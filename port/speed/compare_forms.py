#!/usr/bin/env python3
"""port/speed/compare_forms.py: forms of the drawing compared in turns inside one running game.

A form is one way to do the drawing: a name with settings of the program, or with another program. A turn is a stretch
of a run, a few seconds long, that one form draws.

Two runs side by side, or one after the other, meet another load on the host, and the processor time of the same work
can then differ by half. This tool keeps one program going: a kept program, which was built before and is run again
without a build. It changes the drawing's settings in it every few seconds, so that the host's other programs weigh on
each form alike. (The settings are numbers in the program's memory, whose places its symbols give; the tool started the
run, so the host lets it write there.) Each round of turns has every form once, every other round in the opposite order,
and each form is compared with the first form's turns of the same round alone.

    python3 port/speed/compare_forms.py --image IMAGE --script FILE --from 45 --turns 14 \\
        --form every: --form rows:port_raster_half_value=1 --form both:port_raster_half_value=2
    python3 port/speed/compare_forms.py --image IMAGE --script campaign --scene 697 --turns 14 ...
                                # the turns begin in the scene of about 697 draws a frame
    python3 port/speed/compare_forms.py ... --form start@OTHER_IMAGE: --form end:
                                # forms of two programs: the one whose turn it is runs, the other stands still
    python3 port/speed/compare_forms.py ... --beside    # a run a form, all at once, over the same seconds
    python3 port/speed/compare_forms.py ... --cpus 4    # the run held to four processors
    python3 port/speed/compare_forms.py ... --graphics quiet    # the Vulkan path on a card that takes no time: the
                                # main thread's own work (host/quiet_card.c)
    python3 port/speed/compare_forms.py ... --main    # the main thread's work alone, with either drawing

Turns suit a scene that stands still. Behind the menus' panels a scene moves all the time, and two turns meet two parts
of it: --beside runs the forms at the same time, each in a run of its own begun together, and compares the same seconds.

A form is NAME[@IMAGE]:VARIABLE=NUMBER,VARIABLE=NUMBER...; a variable is an int of the program
(HALO2_PORT_RASTER_HALF's is port_raster_half_value).

The work is the processor time of all the run's threads, or with --main of the main one (the scheduler's own count, in
nanoseconds), from one frame's end to another's, over the frames between. It is time, not instructions: see
docs/measuring.md. The run has no frame file, as a player's has none. The folder build/speed/NAME keeps the table
(turns.md), the turns (turns.json) and each run's log; the runs' writable drives are deleted.

Start reading at play: it starts the games, waits for the scene and takes the turns (turns_in_turn, or turns_beside with
--beside). measure/turn_tables.py has the order of the turns and the table.
"""
import argparse
import collections
import json
import os
import signal
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from measure import folders, launch, processes, processors, run_files, scenes, symbols, turn_tables  # noqa: E402

FRAME_LIMIT = 20.0              # seconds that a frame may take before it is given up
FRAME_POLL = 0.001              # between two looks at the count of frames
SCENE_FRAMES, SCENE_LOOKS = 3, 3        # frames between two looks for the scene, and how many in a row must find it
# the frames after a change that belong to the turn before: the one under way, and one whose draws may still wait in the
# queue; two more where the program stood still; and one more with --beside, where it costs nothing, as each run gets its
# form once, before its first turn
SETTLE, SETTLE_STOOD, SETTLE_BESIDE = 2, 4, 3
DRAWS = "port_stream_draws"     # the program's count of draws
FrameEnd = collections.namedtuple("FrameEnd", "second frames draws work")
Form = collections.namedtuple("Form", "name image values")


def parse_form(text):
    """NAME[@IMAGE]:VARIABLE=NUMBER,... as a Form: its image, or None, and {variable: number}."""
    head, colon, rest = text.partition(":")
    if not colon or not head:
        raise argparse.ArgumentTypeError("a form is NAME[@IMAGE]:VARIABLE=NUMBER,... (%r)" % text)
    name, _, image = head.partition("@")
    values = {}
    for part in filter(str.strip, rest.split(",")):
        variable, equals, number = part.partition("=")
        if not equals:
            raise argparse.ArgumentTypeError("no number for %r" % part)
        values[variable.strip()] = int(number, 0)
    return Form(name, image or None, values)


class GameEnded(Exception):
    """A run ended before its turns did."""


class Game:
    """A run of a kept program whose memory is open for the settings and the counts. ADDRESSES: {name: address} of
    them, the count of frames under "frames". LOG: the open file that the run prints to, closed by end. MAIN: whether the
    main thread's work alone is counted."""

    def __init__(self, folder, process, addresses, log=None, main=False):
        self.name, self.folder = os.path.basename(folder), folder
        self.process, self.addresses, self.log, self.main = process, addresses, log, main
        self.memory = None

    def end_error(self):
        """The GameEnded to raise when the run is found to have ended."""
        return GameEnded("%s: the run ended (%s)" % (self.name, self.process.poll()))

    def at_number(self, name, act):
        """Return what ACT makes of the run's memory at the address of NAME. ACT gets the open memory and returns None when
        that gives or takes nothing. Then the memory is opened again and ACT called once more: the port may start itself
        again soon after its start, for a better layout of its addresses, and the open file is then still the first
        start's memory, which is gone. Raise GameEnded when ACT has no answer the second time either."""
        for _ in range(2):
            if self.memory is None:
                self.memory = open("/proc/%d/mem" % self.process.pid, "r+b", buffering=0)
            self.memory.seek(self.addresses[name])
            answer = act(self.memory)
            if answer is not None:
                return answer
            self.memory.close()
            self.memory = None
            if self.process.poll() is not None:
                break
        raise self.end_error()

    def read_number(self, name):
        """Return the number at the address of NAME in the run's memory. Raise GameEnded when there is none any more."""
        def read(memory):
            got = memory.read(4)
            return struct.unpack("<I", got)[0] if len(got) == 4 else None
        return self.at_number(name, read)

    def write_number(self, name, value):
        """Write VALUE to the address of NAME in the run's memory. Raise GameEnded when that takes nothing any more."""
        self.at_number(name, lambda memory: memory.write(struct.pack("<i", value)) == 4 or None)

    def set(self, values):
        for name, value in values.items():
            self.write_number(name, value)

    def frame_end(self):
        """Waits for the next frame's end and returns a FrameEnd: the time, the program's counts of frames and draws, and
        the processor seconds of the run so far. After FRAME_LIMIT seconds without a new frame it returns the numbers as
        they stand. Raises GameEnded when the run has ended."""
        frames, begun = self.read_number("frames"), time.time()
        while self.read_number("frames") == frames and time.time() - begun < FRAME_LIMIT:
            if self.process.poll() is not None:
                raise self.end_error()
            time.sleep(FRAME_POLL)
        end = FrameEnd(time.time(), self.read_number("frames"), self.read_number(DRAWS),
                       processes.processor_seconds(self.process.pid, self.main))
        if not end.work:
            raise self.end_error()
        return end

    def settle(self, frames):
        for _ in range(frames):
            self.frame_end()

    def pause(self):
        """Let the game stand still until go_on()."""
        os.killpg(self.process.pid, signal.SIGSTOP)

    def go_on(self):
        os.killpg(self.process.pid, signal.SIGCONT)

    def end(self):
        launch.end(self.process)
        for f in (self.memory, self.log):
            if f:
                f.close()
        folders.drop_drives(self.folder)


def start_game(image, folder, args, variables, held):
    """A run of IMAGE in FOLDER, held to the processors HELD, whose VARIABLES the forms set."""
    addresses = symbols.addresses_of(image, set(variables) | {processes.DEVICE, DRAWS})
    addresses["frames"] = addresses[processes.DEVICE] + processes.swaps_offset()
    folders.fresh(folder, *folders.DRIVES)
    env = launch.environment(os.path.join(folder, "root"), launch.script_path(args.script), args.data,
                             os.environ.get("HALO2_PORT_XBE"), args.graphics, args.env)
    if args.graphics == "quiet":
        env.update(launch.quiet_card(folder, env))
    log = open(os.path.join(folder, run_files.LOG), "w")
    return Game(folder, launch.start(image, folder, env, log, held), addresses, log, args.main)


class SceneFinder:
    """Tells when a game has come to the scene of DRAWS draws a frame."""

    def __init__(self, game, draws):
        self.game, self.draws, self.last, self.found = game, draws, None, 0

    def there(self):
        now = (self.game.read_number("frames"), self.game.read_number(DRAWS))
        if self.last and now[0] < self.last[0] + SCENE_FRAMES:
            return False
        if self.last:
            near = scenes.in_scene((now[1] - self.last[1]) / float(now[0] - self.last[0]), self.draws)
            self.found = self.found + 1 if near else 0
        self.last = now
        return self.found >= SCENE_LOOKS


def wait_for_start(games, args, begun):
    """Waits until every game is where the turns begin: so many seconds in, or in the scene."""
    finders = [SceneFinder(game, args.scene) for game in games]
    there = [False] * len(games)
    while not all(there):
        time.sleep(0.25)
        if time.time() - begun > args.limit:
            raise SystemExit("speed: the scene did not come in %g s" % args.limit)
        for i, game in enumerate(games):
            if game.process.poll() is not None:
                raise SystemExit("speed: %s" % game.end_error())
            there[i] = there[i] or (time.time() - begun >= args.at if args.scene is None else finders[i].there())


def turns_beside(games, forms, args):
    """Turns of games that go on at once, a form each, over the same seconds."""
    for game, form in zip(games, forms):
        game.set(form.values)
        game.settle(SETTLE_BESIDE)
    before = [game.frame_end() for game in games]
    for number in range(args.turns):
        time.sleep(max(0.0, args.turn + before[0].second - time.time()))
        after = [game.frame_end() for game in games]
        for i, (a, b) in enumerate(zip(before, after)):
            yield turn_tables.turn_of(i, number, a, b)
        before = after


def turns_in_turn(games, game_of, forms, args):
    """The forms' turns one after another. GAME_OF: the game of each form. With more than one game, only the one whose
    turn it is runs, and the others stand still."""
    if len(games) > 1:
        for game in games:
            game.pause()
    last = None
    for turn, i in enumerate(turn_tables.order_of(len(forms), args.turns)):
        game = game_of[i]
        if len(games) > 1 and game is not last:
            if last:
                last.pause()
            game.go_on()
        last = game
        game.set(forms[i].values)
        game.settle(SETTLE if len(games) == 1 else SETTLE_STOOD)
        a = b = game.frame_end()
        while b.second - a.second < args.turn or b.frames - a.frames < args.frames:
            b = game.frame_end()
        yield turn_tables.turn_of(i, turn // len(forms), a, b)


def play(args, forms, folder):
    """Runs the forms and returns (turns, cut). Each turn is turn_tables.turn_of's, with the host's load added and its
    time counted from the start of the run. CUT is true when a game ended before its turns were done: the turns so far
    are good. There is one run for each program the forms name, or with --beside one for each form."""
    images = [form.image or args.image for form in forms]
    if not args.beside:
        images = list(dict.fromkeys(images))        # (a run each)
    allowed, nodes = processors.allowed(), processors.memory_nodes()
    games, turns, cut, begun = [], [], False, time.time()
    try:
        for i, image in enumerate(images):
            held = processors.own_processors(allowed, args.cpus, i if args.beside else 0, nodes) if args.cpus else None
            variables = set(name for form in forms if (form.image or args.image) == image for name in form.values)
            games.append(start_game(image, os.path.join(folder, "image%d" % i), args, variables, held))
        wait_for_start(games, args, begun)
        print("turns from %.0f s on, load %s" % (time.time() - begun, processors.load()), flush=True)
        game_of = games if args.beside else [games[images.index(form.image or args.image)] for form in forms]
        for turn in turns_beside(games, forms, args) if args.beside else turns_in_turn(games, game_of, forms, args):
            turns.append(dict(turn, at=turn["at"] - begun, load=float(processors.load())))
    except GameEnded as e:
        print("speed: %s after %.0f s, in turn %d" % (e, time.time() - begun, len(turns)))
        cut = True
    finally:
        for game in games:
            game.end()
    return turns, cut


def arguments(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--image", required=True, help="a kept program (image-run.elf)")
    ap.add_argument("--script", default="campaign", help="port/play's gamepad script or a path")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D", ""), help="the data folder (read only)")
    ap.add_argument("--form", action="append", required=True, type=parse_form, help="NAME[@IMAGE]:VARIABLE=NUMBER,...")
    ap.add_argument("--from", dest="at", type=float, default=45, help="seconds into the run the turns begin")
    ap.add_argument("--scene", type=float, help="begin in the scene of this many draws a frame instead")
    ap.add_argument("--turns", type=int, default=12, help="turns of each form")
    ap.add_argument("--turn", type=float, default=2.0, help="the least seconds of a turn")
    ap.add_argument("--frames", type=int, default=6, help="the least frames of a turn")
    ap.add_argument("--limit", type=float, default=600, help="give up waiting for the scene after these seconds")
    ap.add_argument("--cpus", type=int,
                    help="hold a run to this many processors (the host's last ones; with --beside each to its own)")
    ap.add_argument("--graphics", choices=("software", "vulkan", "quiet"), default="software",
                    help="the drawing (quiet: the Vulkan path on a card that takes no time)")
    ap.add_argument("--main", action="store_true", help="count the main thread's work alone")
    ap.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run")
    ap.add_argument("--beside", action="store_true", help="a run a form, all at once, instead of turns in one run")
    ap.add_argument("--window", dest="windows", action="append", default=[], type=scenes.parse_window, metavar="NAME:FROM-TO",
                    help="a table of the turns begun in these seconds of the run too, or (NAME:DRAWS) of one scene's")
    ap.add_argument("--name", default="forms", help="the folder build/speed/NAME")
    args = ap.parse_args(argv)
    if not args.data or not os.path.isdir(args.data):
        raise SystemExit("speed: no data folder (HALO2_PORT_DRIVE_D or --data)")
    return args


def main(argv=None):
    args = arguments(argv)
    folder, names = os.path.join(folders.OUT, args.name), [form.name for form in args.form]
    begun = time.time()
    turns, cut = play(args, args.form, folder)
    if not turns:
        return 1
    print("load %.0f to %.0f; %.0f s in all" % (min(t["load"] for t in turns), max(t["load"] for t in turns),
                                                time.time() - begun))
    rows = turn_tables.summarize(names, turns, args.cpus)
    text = turn_tables.turns_table(rows)
    for window in args.windows:
        part = turn_tables.in_window(turns, window)
        if part:
            text += "\n\n%s\n%s" % (window.name, turn_tables.turns_table(turn_tables.summarize(names, part, args.cpus)))
    folders.write(os.path.join(folder, "turns.json"), json.dumps({"forms": names, "turns": turns, "rows": rows}, indent=1))
    folders.write(os.path.join(folder, "turns.md"), text + "\n")
    print(text)
    return 1 if cut else 0


if __name__ == "__main__":
    sys.exit(main())
