#!/usr/bin/env python3
# port/speed/turns.py: forms of the drawing compared inside one running game,
# in short turns, so that the host's other programs weigh on each alike.
"""Compare forms of the port's drawing in turns inside one running game.

Two runs side by side, or one after the other, meet another load on the
host, and the processor time of the same work can then differ by half. This
tool keeps one kept run image going and changes the drawing's settings in it
every few seconds (the settings are numbers in the image's memory, whose
places its symbol table gives; the tool started the run, so the host lets it
write there). Each round of turns has every form once, every other round in
the opposite order, and each form is compared with the first form's turns of
the same round alone.

    python3 port/speed/turns.py --image IMAGE --script FILE --from 45 --turns 14
        --form every: --form rows:port_raster_half_value=1 --form both:port_raster_half_value=2
    python3 port/speed/turns.py --image IMAGE --script campaign --scene 697 --turns 14 ...
    python3 port/speed/turns.py ... --form start@OTHER_IMAGE: --form end:
                                      # forms of two images: the one whose turn it is runs, the other stands still
    python3 port/speed/turns.py ... --beside      # a run a form, all at once, over the same seconds
    python3 port/speed/turns.py ... --cpus 4      # the run held to four processors
    python3 port/speed/turns.py ... --graphics quiet   # the Vulkan path on a card that takes no time: the main
                                      # thread's own work (host/quiet_card.c)

Turns suit a scene that stands still. Behind the menus' panels a scene moves
all the time, and two turns meet two parts of it: --beside runs the forms at
the same time, each in a run of its own begun together, and compares the same
seconds.

A form is NAME[@IMAGE]:VARIABLE=NUMBER,VARIABLE=NUMBER...; a variable is an
int of the image (HALO2_PORT_RASTER_HALF's is port_raster_half_value).

The work is the processor time of all the run's threads (the scheduler's
own count, in nanoseconds) from one frame's end to another's, over the
frames between. It is time, not instructions: see README.md. The run has no
frame file, as a player's has none. Nothing of the run is kept but the
table; the run's writable drives are deleted.
"""
import argparse
import glob
import json
import math
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
SPEED = os.path.join(ROOT, "build", "speed")

OFFSETS_C = """#include <stddef.h>
#include <stdio.h>
#include "graphics.h"
char const swaps_at[offsetof(__typeof__(port_graphics), swaps) + 1] = { 0 };
"""


def parse_form(text):
    """NAME[@IMAGE]:VARIABLE=NUMBER,... as (name, image or None, {variable: number})."""
    head, colon, rest = text.partition(":")
    if not colon or not head:
        raise ValueError("a form is NAME[@IMAGE]:VARIABLE=NUMBER,... (%r)" % text)
    name, _, image = head.partition("@")
    values = {}
    for part in rest.split(","):
        if part.strip():
            variable, equals, number = part.partition("=")
            if not equals:
                raise ValueError("no number for %r" % part)
            values[variable.strip()] = int(number, 0)
    return name, image or None, values


def parse_window(text):
    """NAME:FROM-TO as (name, from, to), in seconds of the run; NAME:DRAWS as
    (name, None, draws), the scene of that many draws a frame."""
    name, _, span = text.rpartition(":")
    a, dash, b = span.partition("-")
    if not name or not a:
        raise ValueError("a window is NAME:FROM-TO or NAME:DRAWS (%r)" % text)
    return (name, float(a), float(b)) if dash else (name, None, float(a))


def in_window(turns, window):
    """The turns of a window: those begun in its seconds, or those of the
    rounds whose every turn drew the scene's draws a frame (2% either way)."""
    _, a, b = window
    if a is not None:
        return [t for t in turns if a <= t["at"] < b]
    others = set(t["round"] for t in turns if abs(t["draws"] - b) > 0.02 * b)
    return [t for t in turns if t["round"] not in others]


def order_of(count, rounds):
    """The forms' numbers turn by turn: each round every form once, every
    other round the other way round (0 1 2, 2 1 0, ...)."""
    out = []
    for r in range(rounds):
        out += list(range(count)) if r % 2 == 0 else list(range(count))[::-1]
    return out


def mean_error(values):
    """(mean, standard error or None) of the values."""
    if not values:
        return None, None
    m = sum(values) / len(values)
    if len(values) < 2:
        return m, None
    return m, math.sqrt(sum((v - m) ** 2 for v in values) / (len(values) - 1) / len(values))


def summarise(names, turns, processors=None):
    """The table's rows from the turns [{"form", "round", "work", "fps",
    "got", "draws"}]: for each form its turns, mean work a frame (ms) and
    standard error, frames a second, processors got, draws a frame, the most
    frames a second its work leaves room for on PROCESSORS, and its work
    against the first form's in the same round (a share less, and that
    share's standard error)."""
    rows = []
    first = {t["round"]: t["work"] for t in turns if t["form"] == 0}
    for i, name in enumerate(names):
        mine = [t for t in turns if t["form"] == i]
        work, error = mean_error([t["work"] for t in mine])
        less = [1.0 - t["work"] / first[t["round"]] for t in mine if first.get(t["round"])]
        share, share_error = mean_error(less) if i else (None, None)
        rows.append({"form": name, "turns": len(mine), "work": work, "error": error,
                     "fps": mean_error([t["fps"] for t in mine])[0], "got": mean_error([t["got"] for t in mine])[0],
                     "draws": mean_error([t["draws"] for t in mine])[0],
                     "most": 1000.0 * processors / work if processors and work else None,
                     "less": share, "less_error": share_error})
    return rows


def table(rows):
    def number(v, form):
        return "-" if v is None else form % v
    out = ["| Form | Turns | Work a frame, ms of processor time | Standard error | Less than the first by | Standard error | "
           "Frames a second | Processors got | At most, with all of them | Draws a frame |",
           "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
    for r in rows:
        out.append("| %s | %d | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            r["form"], r["turns"], number(r["work"], "%.1f"), number(r["error"], "%.1f"),
            number(None if r["less"] is None else 100 * r["less"], "%.1f%%"),
            number(None if r["less_error"] is None else 100 * r["less_error"], "%.1f"),
            number(r["fps"], "%.1f"), number(r["got"], "%.2f"), number(r["most"], "%.1f"), number(r["draws"], "%.0f")))
    return "\n".join(out)


def symbols(image, wanted):
    """{name: address} of the image's symbols WANTED (local ones too)."""
    out = {}
    # (the link keeps the names in a file of their own beside the program)
    for path in (image, image + ".debug"):
        if not os.path.exists(path):
            continue
        for line in subprocess.run(["nm", path], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                   universal_newlines=True).stdout.splitlines():
            p = line.split()
            if len(p) == 3 and p[2] in wanted:
                out[p[2]] = int(p[0], 16)
    missing = sorted(set(wanted) - set(out))
    if missing:
        raise ValueError("%s has no %s" % (os.path.basename(image), ", ".join(missing)))
    return out


def swaps_offset(cc="clang"):
    """The place of the frame count in its structure: the size of an array
    compiled with the port's header, less one."""
    os.makedirs(SPEED, exist_ok=True)
    d = tempfile.mkdtemp(prefix="turns-", dir=SPEED)
    try:
        with open(os.path.join(d, "at.c"), "w") as f:
            f.write(OFFSETS_C)
        subprocess.run([cc, "--target=i686-linux-gnu", "-std=c99", "-w", "-msse2", "-Iport/platform", "-Iport/graphics", "-c",
                        "-o", os.path.join(d, "at.o"), os.path.join(d, "at.c")], cwd=ROOT, check=True)
        text = subprocess.run(["nm", "-S", os.path.join(d, "at.o")], stdout=subprocess.PIPE, check=True,
                              universal_newlines=True).stdout
        got = {m.group(2): int(m.group(1), 16) - 1 for m in re.finditer(r"^\S+ (\S+) \S (\S+)$", text, re.M)}
        return got["swaps_at"]
    finally:
        shutil.rmtree(d, ignore_errors=True)


def drawing(graphics, folder, extra, base=None):
    """The settings a run needs for its way of drawing, with EXTRA, the
    caller's own: the software path, the Vulkan path on the host's card, or
    on the card that takes no time (built into FOLDER)."""
    out = {} if graphics == "software" else {"HALO2_PORT_GRAPHICS": "vulkan"}
    out.update(extra)
    if graphics == "quiet":
        import run   # (run.py is large, and only this needs it)
        before = out.get("LD_LIBRARY_PATH", (os.environ if base is None else base).get("LD_LIBRARY_PATH"))
        out["LD_LIBRARY_PATH"] = os.pathsep.join([run.build_quiet_card(folder)] + [p for p in (before,) if p])
    return out


class Run:
    """One image's run, its memory open for the settings and the counts."""

    def __init__(self, image, folder, script, data, variables, cpus, extra):
        self.folder = folder
        shutil.rmtree(folder, ignore_errors=True)
        os.makedirs(os.path.join(folder, "root"))
        os.makedirs(os.path.join(folder, "run"))
        at = symbols(image, set(variables) | {"port_graphics", "port_stream_draws"})
        swaps = swaps_offset()
        self.at = dict(at, swaps=at["port_graphics"] + swaps)
        env = {k: v for k, v in os.environ.items()
               if not k.startswith("HALO2_PORT_") and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
        env.update({"HALO2_PORT_ROOT": os.path.join(folder, "root"), "HALO2_PORT_GAMEPADS": "0",
                    "HALO2_PORT_DRIVE_D": data, "HALO2_PORT_GAMEPAD_SCRIPT": script})
        if os.environ.get("HALO2_PORT_XBE"):
            env["HALO2_PORT_XBE"] = os.environ["HALO2_PORT_XBE"]
        env.update(extra)
        self.out = open(os.path.join(folder, "run.out"), "w")
        self.proc = subprocess.Popen([os.path.abspath(image)], cwd=os.path.join(folder, "run"), env=env, stdout=self.out,
                                     stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True,
                                     preexec_fn=(lambda: os.sched_setaffinity(0, cpus)) if cpus else None)
        self.mem = None

    def memory(self, name, value=None):
        """A number of the run's memory, or VALUE written to it. The port
        may start itself again soon after its start (for a better layout of
        its addresses): the file then still is the first start's memory,
        which is gone, and gives nothing, so it is opened again."""
        for _ in range(2):
            if self.mem is None:
                self.mem = open("/proc/%d/mem" % self.proc.pid, "r+b", buffering=0)
            self.mem.seek(self.at[name])
            if value is not None:
                if self.mem.write(struct.pack("<i", value)) == 4:
                    return value
            else:
                got = self.mem.read(4)
                if len(got) == 4:
                    return struct.unpack("<I", got)[0]
            self.mem.close()
            self.mem = None
            if self.proc.poll() is not None:
                break
        raise RuntimeError("%s: the run ended (%s)" % (os.path.basename(self.folder), self.proc.poll()))

    def read(self, name):
        return self.memory(name)

    def set(self, values):
        for name, value in values.items():
            self.memory(name, value)

    def work(self):
        """Every thread's processor time so far, in seconds."""
        total = 0
        d = "/proc/%d/task" % self.proc.pid
        for t in os.listdir(d):
            try:
                with open(os.path.join(d, t, "schedstat")) as f:
                    total += int(f.read().split()[0])
            except (OSError, ValueError, IndexError):
                pass
        return total / 1e9

    def frame_end(self, limit=20.0):
        """Wait for the next frame's end: (time, frames, draws, work)."""
        n, t0 = self.read("swaps"), time.time()
        while self.read("swaps") == n and time.time() - t0 < limit:
            if self.proc.poll() is not None:
                raise RuntimeError("%s: the run ended (%s)" % (os.path.basename(self.folder), self.proc.returncode))
            time.sleep(0.001)
        return time.time(), self.read("swaps"), self.read("port_stream_draws"), self.work()

    def stop(self):
        os.killpg(self.proc.pid, signal.SIGSTOP)

    def go(self):
        os.killpg(self.proc.pid, signal.SIGCONT)

    def end(self):
        try:
            self.go()
            os.killpg(self.proc.pid, signal.SIGTERM)
            self.proc.wait(20)
        except (OSError, subprocess.TimeoutExpired):
            os.killpg(self.proc.pid, signal.SIGKILL)
            self.proc.wait()
        if self.mem:
            self.mem.close()
        self.out.close()
        for d in ("root", "run"):
            shutil.rmtree(os.path.join(self.folder, d), ignore_errors=True)


def memory_nodes():
    """The host's processors by the memory they are nearest to."""
    nodes = []
    for path in sorted(glob.glob("/sys/devices/system/node/node[0-9]*/cpulist")):
        with open(path) as f:
            node = []
            for part in f.read().strip().split(","):
                a, _, b = part.partition("-")
                if a:
                    node += range(int(a), int(b or a) + 1)
            nodes.append(node)
    return nodes


def own_processors(allowed, count, number, nodes=()):
    """The processors run NUMBER is held to: COUNT of the ALLOWED, the last
    ones first, each run's its own and beside one memory of NODES where
    they fit (None: no count, so all)."""
    if not count:
        return None
    groups = [[c for c in node if c in allowed] for node in nodes]
    if not groups or max(len(g) for g in groups) < count:
        groups = [list(allowed)]
    sets = [g[len(g) - count * (k + 1):len(g) - count * k] for g in reversed(groups) for k in range(len(g) // count)]
    if number >= len(sets):
        raise ValueError("%d runs of %d processors need more than the host has" % (number + 1, count))
    return set(sets[number])


def turn_of(form, number, a, b):
    """A form's turn from two frame ends (time, frames, draws, work)."""
    n = float(max(1, (b[1] - a[1]) & 0xffffffff))
    return {"form": form, "round": number, "work": 1000 * (b[3] - a[3]) / n, "fps": n / (b[0] - a[0]),
            "at": a[0], "got": (b[3] - a[3]) / (b[0] - a[0]), "draws": ((b[2] - a[2]) & 0xffffffff) / n,
            "load": float(open("/proc/loadavg").read().split()[0])}


def ready(run, scene, at, t0, state):
    """Whether the run is where the turns begin: AT seconds in, or in the
    scene of SCENE draws a frame (2% either way, three looks in a row)."""
    if scene is None:
        return time.time() - t0 >= at
    n, d = run.read("swaps"), run.read("port_stream_draws")
    if state and n < state["n"] + 3:
        return False
    if state:
        near = abs((d - state["d"]) / float(n - state["n"]) - scene) <= 0.02 * scene
        state["hits"] = state["hits"] + 1 if near else 0
    else:
        state["hits"] = 0
    state["n"], state["d"] = n, d
    return state["hits"] >= 3


def script_path(name):
    own = os.path.join(ROOT, "port", "play", "scripts", name + ".txt")
    return own if os.path.exists(own) else os.path.abspath(name)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--image", required=True, help="a kept run image")
    ap.add_argument("--script", default="campaign", help="port/play's gamepad script or a path")
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D", ""), help="the data folder (read only)")
    ap.add_argument("--form", action="append", required=True, help="NAME[@IMAGE]:VARIABLE=NUMBER,...")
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
    ap.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run")
    ap.add_argument("--beside", action="store_true", help="a run a form, all at once, instead of turns in one run")
    ap.add_argument("--window", dest="windows", action="append", type=parse_window, metavar="NAME:FROM-TO",
                    help="a table of the turns begun in these seconds of the run too, or (NAME:DRAWS) of one scene's")
    ap.add_argument("--name", default="turns", help="the folder build/speed/NAME")
    args = ap.parse_args(argv)
    forms = [parse_form(f) for f in args.form]
    if not args.data or not os.path.isdir(args.data):
        print("turns: no data folder (HALO2_PORT_DRIVE_D or --data)")
        return 2
    images = []   # a run each
    for _, image, _ in forms:
        if args.beside or (image or args.image) not in images:
            images.append(image or args.image)
    allowed, nodes = sorted(os.sched_getaffinity(0)), memory_nodes()
    variables = set(v for _, _, values in forms for v in values)
    os.makedirs(SPEED, exist_ok=True)
    folder = os.path.join(SPEED, args.name)
    runs, turns, t0, ended = [], [], time.time(), 0
    try:
        for i, image in enumerate(images):
            own = set(v for _, im, values in forms for v in values if (im or args.image) == image)
            runs.append(Run(image, os.path.join(folder, "image%d" % i), script_path(args.script), args.data, own,
                            own_processors(allowed, args.cpus, i if args.beside else 0, nodes),
                            drawing(args.graphics, os.path.join(folder, "card"), dict(e.split("=", 1) for e in args.env))))
        states, there = [{} for _ in runs], [False] * len(runs)
        while not all(there):
            time.sleep(0.25)
            if time.time() - t0 > args.limit:
                print("turns: the scene did not come in %g s" % args.limit)
                return 1
            for i, r in enumerate(runs):
                if r.proc.poll() is not None:
                    print("turns: the run ended (%s)" % r.proc.returncode)
                    return 1
                there[i] = there[i] or ready(r, args.scene, args.at, t0, states[i])
        print("turns from %.0f s on, load %s" % (time.time() - t0, open("/proc/loadavg").read().split()[0]), flush=True)
        if len(runs) > 1 and not args.beside:
            for r in runs:
                r.stop()
        if args.beside:
            for r, (_, _, values) in zip(runs, forms):
                r.set(values)
                for _ in range(3):
                    r.frame_end()
            before = [r.frame_end() for r in runs]
            for k in range(args.turns):
                time.sleep(max(0.0, args.turn + before[0][0] - time.time()))
                after = [r.frame_end() for r in runs]
                turns += [turn_of(i, k, a, b) for i, (a, b) in enumerate(zip(before, after))]
                before = after
        last = None
        for k, i in enumerate([] if args.beside else order_of(len(forms), args.turns)):
            name, image, values = forms[i]
            r = runs[images.index(image or args.image)]
            if len(runs) > 1 and r is not last:
                if last:
                    last.stop()
                r.go()
            last = r
            r.set(values)
            # the frame under way and the one after it, whose draws may
            # still wait in the queue, belong to the turn before
            for _ in range(2 if len(runs) == 1 else 4):
                r.frame_end()
            a = r.frame_end()
            b = a
            while b[0] - a[0] < args.turn or b[1] - a[1] < args.frames:
                b = r.frame_end()
            turns.append(turn_of(i, k // len(forms), a, b))
    except RuntimeError as e:
        # (the turns so far are still good)
        print("turns: %s after %.0f s, in turn %d" % (e, time.time() - t0, len(turns)))
        ended = 1
        if not turns:
            return 1
    finally:
        for r in runs:
            r.end()
    for t in turns:
        t["at"] -= t0
    rows = summarise([f[0] for f in forms], turns, args.cpus)
    text = table(rows)
    loads = [t["load"] for t in turns]
    print("load %.0f to %.0f; %.0f s in all" % (min(loads), max(loads), time.time() - t0))
    if args.windows:
        for window in args.windows:
            part = in_window(turns, window)
            if part:
                text += "\n\n%s\n%s" % (window[0], table(summarise([f[0] for f in forms], part, args.cpus)))
    with open(os.path.join(folder, "turns.json"), "w") as f:
        json.dump({"forms": [f[0] for f in forms], "turns": turns, "rows": rows}, f, indent=1)
    with open(os.path.join(folder, "turns.md"), "w") as f:
        f.write(text + "\n")
    print(text)
    return ended


if __name__ == "__main__":
    sys.exit(main())
