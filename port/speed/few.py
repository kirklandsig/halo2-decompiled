#!/usr/bin/env python3
"""port/speed/few.py: does the game keep 30 frames a second on a small PC?

    python3 port/speed/few.py --image IMAGE --processors 4 --script campaign --seconds 300 --name four
    python3 port/speed/few.py --image IMAGE.exe --processors 2 --graphics quiet --script campaign --name two
    python3 port/speed/few.py --analyse four --window opening:100-150 --window steady:=697
    python3 port/speed/few.py --analyse four --by 10
    python3 port/speed/few.py --image IMAGE.exe --plain --processors 2 --graphics quiet --name bare --by 10

Runs a kept image of the whole game, Linux's or Windows's (by Wine, when its
name ends in .exe), held to a number of the host's processors, and has the
graphics device write down every frame's time by parts
(HALO2_PORT_GRAPHICS_TIMES). The game shows a frame every 33.3 ms, two of the
console's vertical blanks. A frame that took longer than LATE_MS came a blank
or more *late*; for each part of the run the table says how many did, how long
the frame's work was (its time less the waits for the blank) and which of its
parts were the longest. A frame of 33 to 40 ms is not late: on a busy host a
thread that slept until a blank wakes a few ms after it, and the next frame is
as much shorter.

Writing the times costs time itself, on Windows most, where each look at the
clock is a call of the system (0.3 us and more under Wine), several a draw.
--plain asks the device for no times and counts the frames in the program's
memory, once a second: the table then has the frames a second and the
processor time a frame alone.

The processors are the ones least at work when the run begins, all beside one
memory. Other programs still get their share of them, and the table says how
much that was: a run that lost a third of its processors to others says
nothing about a PC of its own. The game is only read from and never stopped.
Writes under build/speed/NAME/ and deletes the run's drives at its end.
"""

import argparse
import fcntl
import glob
import os
import re
import shutil
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import run  # noqa: E402
import turns  # noqa: E402

OUT = os.path.join(ROOT, "build", "speed")
LATE_MS = 41.7          # half way between two blanks (33.3 ms) and three (50 ms)
WINDOWS_GRACE = 60      # seconds a Windows program has to end itself after its time
NOT_WORK = ("pace",)    # the times' parts that are a wait for the blank


# ---- the processors ----

def processor_times(text):
    """{processor: (seconds at work, seconds of all)} in /proc/stat's text."""
    hz, out = float(os.sysconf("SC_CLK_TCK")), {}
    for line in text.splitlines():
        m = re.match(r"^cpu(\d+)\s+(.*)$", line)
        if m:
            v = [int(x) for x in m.group(2).split()[:8]]
            out[int(m.group(1))] = ((sum(v) - v[3] - v[4]) / hz, sum(v) / hz)
    return out


def quietest(before, after, count, allowed, nodes=()):
    """The COUNT processors of ALLOWED least at work between two looks, all of
    one memory of NODES where one has as many; the memory whose choice is the
    quietest is taken."""
    def busy(c):
        a, b = before.get(c, (0, 0)), after.get(c, (0, 0))
        return b[0] - a[0]
    groups = [sorted((c for c in node if c in allowed), key=lambda c: (busy(c), c)) for node in nodes]
    groups = [g for g in groups if len(g) >= count] or [sorted(allowed, key=lambda c: (busy(c), c))]
    if len(groups[0]) < count:
        raise ValueError("%d processors asked for, and only %d allowed" % (count, len(groups[0])))
    return sorted(min((g[:count] for g in groups), key=lambda g: sum(busy(c) for c in g)))


# ---- the run ----

def hold(folder, count, allowed, choose):
    """CHOOSE's processors for COUNT of ALLOWED, none of them another run's
    of this tool, and the open files that keep them from the next one: two
    runs that begin in the same second would find the same ones quiet."""
    os.makedirs(folder, exist_ok=True)
    held = {}
    for c in allowed:
        f = open(os.path.join(folder, str(c)), "w")
        try:
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
            held[c] = f
        except OSError:
            f.close()
    cpus = choose(sorted(held) if len(held) >= count else allowed)
    for c in [c for c in held if c not in cpus]:
        held.pop(c).close()
    return cpus, held


def host_path(path, windows):
    """A path as the program spells it: Wine's drive Z: is the host's root."""
    path = os.path.abspath(path)
    return "Z:" + path.replace("/", "\\") if windows else path


def environment(args, folder, windows, base=None):
    """The run's settings; no display, so that no window can open."""
    env = {k: v for k, v in (base if base is not None else os.environ).items()
           if not k.startswith("HALO2_PORT_") and k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    env.update({"HALO2_PORT_ROOT": host_path(args.root or os.path.join(folder, "root"), windows), "HALO2_PORT_GAMEPADS": "0"})
    if args.root:
        env["HALO2_PORT_KEEP_COPIES"] = "1"     # (a start else takes the copy of the menu's map away)
    if not getattr(args, "plain", False):
        env["HALO2_PORT_GRAPHICS_TIMES"] = host_path(os.path.join(folder, "times.tsv"), windows)
    if args.data:
        env["HALO2_PORT_DRIVE_D"] = host_path(args.data, windows)
    if args.xbe:
        env["HALO2_PORT_XBE"] = host_path(args.xbe, windows)
    if args.script:
        env["HALO2_PORT_GAMEPAD_SCRIPT"] = host_path(turns.script_path(args.script), windows)
    if args.graphics in ("vulkan", "quiet"):
        env["HALO2_PORT_GRAPHICS"] = "vulkan"
    if windows:
        env.update({"WINEPREFIX": os.path.abspath(args.wine_prefix), "WINEDEBUG": "-all", "LC_ALL": "C",
                    "WINEDLLOVERRIDES": "mscoree,mshtml=;winemenubuilder.exe=d" +
                    (";vulkan-1=n" if args.graphics == "quiet" else ""),
                    "HALO2_PORT_WINDOWS_SECONDS": "%d" % args.seconds})
        if args.processors:
            # Wine tells the program of every processor the host has, held to a few or not; a PC with so many
            # processors would say so many
            env["HALO2_PORT_RASTER_THREADS"] = "%d" % args.processors
    for e in args.env:
        name, _, value = e.partition("=")
        env[name] = value
    return env


def children(pid):
    """A process and all it started, by the host's own lists."""
    out, todo = [], [pid]
    while todo:
        p = todo.pop()
        out.append(p)
        for path in glob.glob("/proc/%d/task/*/children" % p):
            try:
                with open(path) as f:
                    todo += [int(x) for x in f.read().split()]
            except OSError:
                pass
    return out


def game_process(pid, image):
    """The game's process: the one started, or under Wine one that has the
    program's name, among those it started or, when Wine started it some
    other way, with this very program in its command. More than one may have
    the name, as the one that only started the game keeps it: the one that
    has worked the longest. None while there is none."""
    name, path = os.path.basename(image)[:15], os.path.abspath(image)

    def named(p):
        try:
            with open("/proc/%d/comm" % p) as f:
                return f.read().strip() == name
        except OSError:
            return False

    def commanded(p):
        try:
            with open("/proc/%d/cmdline" % p, "rb") as f:
                return path in f.read().decode(errors="replace").replace("\\", "/")
        except OSError:
            return False

    def worked(p):
        return sum(ran for _, ran, _ in thread_times(p).values())
    own = children(pid)
    found = [p for p in set(own + [int(d) for d in os.listdir("/proc") if d.isdigit()])
             if named(p) and (p in own or commanded(p))]
    return max(found, key=lambda p: (worked(p), p)) if found else None


def thread_times(pid):
    """{thread: (name, seconds run, seconds ready without a processor)}."""
    out = {}
    for path in glob.glob("/proc/%d/task/*/schedstat" % pid):
        try:
            with open(path) as f:
                ran, waited = f.read().split()[:2]
            with open(os.path.join(os.path.dirname(path), "comm")) as f:
                name = f.read().strip()
            out[int(path.split("/")[-2])] = (name, int(ran) / 1e9, int(waited) / 1e9)
        except (OSError, ValueError):
            pass
    return out


def memory_of(pid):
    """(MB in memory, MB of addresses) of a process; None when it is gone."""
    try:
        with open("/proc/%d/statm" % pid) as f:
            v = f.read().split()
        page = os.sysconf("SC_PAGESIZE") / 1048576.0
        return int(v[1]) * page, int(v[0]) * page
    except (OSError, IndexError, ValueError):
        return None


def frame_counter(image, map_file=None):
    """The address of the device's count of frames in a program: from its
    symbols, or a Windows one's from the map the link writes (IMAGE's name
    with .map unless MAP_FILE is given)."""
    if not image.lower().endswith(".exe"):
        at = turns.symbols(image, {"port_graphics"})["port_graphics"]
    else:
        map_file = map_file or os.path.splitext(image)[0] + ".map"
        try:
            with open(map_file, errors="replace") as f:
                found = re.search(r"^\s*[0-9a-f]+:[0-9a-f]+\s+_port_graphics\s+([0-9a-f]{8,16})\b", f.read(), re.M | re.I)
        except OSError:
            found = None
        if not found:
            raise SystemExit("few: --plain needs the program's link map (%s, or --map)" % map_file)
        at = int(found.group(1), 16)
    return at + turns.swaps_offset()


def counted(pid, address):
    """The count at ADDRESS of a program this one started; None when it
    cannot be read (not there yet, or gone)."""
    try:
        with open("/proc/%d/mem" % pid, "rb", 0) as f:
            f.seek(address)
            got = f.read(4)
    except (OSError, ValueError, OverflowError):
        return None
    return int.from_bytes(got, "little") if len(got) == 4 else None


def rows_of(path, at=0):
    """The number of whole lines in the times' file past byte AT, and the
    byte the next look begins at."""
    try:
        with open(path, "rb") as f:
            f.seek(at)
            data = f.read()
    except OSError:
        return 0, at
    whole = data.rfind(b"\n") + 1
    return data[:whole].count(b"\n"), at + whole


def go(args, folder):
    """One run: returns the program's end, and leaves times.tsv (the
    device's), looks.tsv (a look a second at the frames, the processors, the
    memory) and threads.tsv."""
    windows = args.image.lower().endswith(".exe")
    counter = frame_counter(args.image, args.map) if args.plain else None
    # a time limit around this one ends the run too, by the way below
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    allowed = sorted(os.sched_getaffinity(0))
    a = processor_times(open("/proc/stat").read())
    time.sleep(args.look)
    b = processor_times(open("/proc/stat").read())
    cpus, held = allowed, {}    # (held: until the run has ended)
    if args.processors:
        cpus, held = hold(os.path.join(OUT, "processors"),
                          args.processors, allowed,
                          lambda free: quietest(a, b, args.processors, free, turns.memory_nodes()))
    shutil.rmtree(folder, ignore_errors=True)
    for d in ("root", "run"):
        os.makedirs(os.path.join(folder, d))
    image = os.path.join(folder, "image-run.exe" if windows else "image-run.elf")
    run.keep_program(args.image, image)
    env = environment(args, folder, windows)
    if args.graphics == "quiet":
        if windows:
            run.build_quiet_card(folder, windows=True)
        else:
            env["LD_LIBRARY_PATH"] = os.pathsep.join([run.build_quiet_card(folder)] +
                                                     [p for p in (env.get("LD_LIBRARY_PATH"),) if p])
    if args.sample and not windows:
        env.update({"LD_PRELOAD": run.build_sampler(folder), "HALO2_SPEED_SAMPLES": os.path.join(folder, "samples.bin"),
                    "HALO2_SPEED_INTERVAL_US": "2000", "HALO2_SPEED_EXE": os.path.basename(image)})
    script = turns.script_path(args.script) if args.script else None
    with open(os.path.join(folder, "settings.txt"), "w") as f:
        f.write("processors\t%s\nof\t%d\ngraphics\t%s\nprogram\t%s\nscript\t%s\nsettings\t%s\n" % (
            ",".join(str(c) for c in cpus), len(allowed), args.graphics, "Windows" if windows else "Linux",
            os.path.basename(script) if script else "none", " ".join(args.env)))
    times, at, frames = os.path.join(folder, "times.tsv"), 0, -1    # (the file's first line is its heading)
    pid, threads, stopped = None, {}, False
    with open(os.path.join(folder, "run.out"), "w") as log, open(os.path.join(folder, "looks.tsv"), "w") as looks:
        looks.write("seconds\tframes\tran\twaited\tbusy\tmain\tmemory\taddresses\tload\n")
        t0 = time.time()
        proc = subprocess.Popen([args.wine, image] if windows else [image], cwd=os.path.join(folder, "run"), env=env,
                                stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, start_new_session=True,
                                preexec_fn=lambda: os.sched_setaffinity(0, cpus))
        try:
            while proc.poll() is None and time.time() - t0 < args.seconds:
                time.sleep(args.look)
                pid = game_process(proc.pid, image) or pid
                if counter is None:
                    more, at = rows_of(times, at)
                    frames += more
                elif pid:
                    frames = counted(pid, counter) or frames
                if not pid:
                    continue
                threads.update(thread_times(pid))
                mine = [v for v in threads.values()]
                main = threads.get(pid, ("", 0, 0))
                busy = processor_times(open("/proc/stat").read())
                memory = memory_of(pid) or (0, 0)
                looks.write("%.3f\t%d\t%.3f\t%.3f\t%.3f\t%.3f\t%.1f\t%.1f\t%s\n" % (
                    time.time() - t0, max(0, frames), sum(v[1] for v in mine), sum(v[2] for v in mine),
                    sum(busy[c][0] for c in cpus if c in busy), main[1], memory[0], memory[1],
                    open("/proc/loadavg").read().split()[0]))
                looks.flush()
        finally:
            if proc.poll() is None:
                stopped = True
                if windows:
                    # the program ends itself at the time it was given; nothing of Wine's is ever sent a signal
                    try:
                        proc.wait(WINDOWS_GRACE)
                    except subprocess.TimeoutExpired:
                        print("few: the Windows program has not ended by itself; it is left (process %s)" % pid)
                else:
                    proc.terminate()
                    try:
                        proc.wait(20)
                    except subprocess.TimeoutExpired:
                        os.killpg(proc.pid, signal.SIGKILL)
                        proc.wait()
    with open(os.path.join(folder, "threads.tsv"), "w") as f:
        f.write("thread\tname\tran\twaited\n")
        for t, (name, ran, waited) in sorted(threads.items(), key=lambda x: -x[1][1]):
            f.write("%d\t%s\t%.3f\t%.3f\n" % (t, name, ran, waited))
    for d in ("root", "run"):
        shutil.rmtree(os.path.join(folder, d), ignore_errors=True)
    if not args.keep_image:
        for p in (image, image + ".debug"):
            if os.path.exists(p):
                os.unlink(p)
    for f in held.values():
        f.close()
    return "was ended at its time" if stopped else "ended by itself with %s" % proc.returncode


# ---- the table ----

def read_times(path):
    """(the parts' names, the frames as {"ms", parts, "draws"}) of a times'
    file; a last line cut short is left out."""
    with open(path) as f:
        lines = f.read().split("\n")
    head = lines[0].split("\t")
    parts = head[2:head.index("waits")]
    rows = []
    for line in lines[1:-1]:
        v = line.split("\t")
        if len(v) != len(head):
            continue
        r = {n: int(x) / 1000.0 for n, x in zip(head[1:], v[1:]) if n in parts or n == "us"}
        r["draws"] = int(v[head.index("draws")])
        if "cpu" in head:
            r["cpu"] = int(v[head.index("cpu")]) / 1000.0
        r["ms"] = r.pop("us")
        rows.append(r)
    return parts, rows


def set_times(rows, looks):
    """Give every frame its second of the run ("at", its end): the frames
    follow each other without a gap, so one look at how many there were at a
    known second sets them all; the look that sets them earliest is the one
    the file's writing held up least."""
    total, sums = 0.0, []
    for r in rows:
        total += r["ms"] / 1000.0
        sums.append(total)
    starts = [k["seconds"] - sums[int(k["frames"]) - 1] for k in looks if 1 <= k["frames"] <= len(rows)]
    start = min(starts) if starts else 0.0
    for r, s in zip(rows, sums):
        r["at"] = start + s
    return rows


def read_looks(path):
    rows = []
    with open(path) as f:
        head = f.readline().rstrip("\n").split("\t")
        for line in f:
            v = line.rstrip("\n").split("\t")
            if len(v) == len(head):
                rows.append(dict(zip(head, (float(x) for x in v))))
    return rows


def parse_window(text):
    """NAME:FROM-TO, seconds of the run; or NAME:=DRAWS, the frames of a scene
    with about that many draws, wherever they are."""
    m = re.match(r"^([^:]+):(\d+(?:\.\d+)?)-(\d+(?:\.\d+)?)$", text)
    if m and float(m.group(2)) < float(m.group(3)):
        return {"name": m.group(1), "from": float(m.group(2)), "to": float(m.group(3))}
    m = re.match(r"^([^:]+):=(\d+)$", text)
    if m:
        return {"name": m.group(1), "draws": int(m.group(2))}
    raise ValueError("a window is NAME:FROM-TO in seconds or NAME:=DRAWS, not %r" % text)


def of_window(rows, window):
    if "draws" in window:
        return [r for r in rows if abs(r["draws"] - window["draws"]) <= 0.02 * window["draws"]]
    return [r for r in rows if window["from"] <= r["at"] < window["to"]]


def at_part(values, part):
    """The value below which PART of the values lie (0 to 1)."""
    v = sorted(values)
    return v[min(len(v) - 1, int(part * len(v)))] if v else 0.0


def work_of(r):
    return r["ms"] - sum(r.get(n, 0.0) for n in NOT_WORK)


def processors_in(looks, a, b):
    """(processors the run got, processors others had of the same ones,
    milliseconds of work a frame, the same of the game's thread, the load)
    between two seconds of the run; None with less than two looks there."""
    k = [x for x in looks if a <= x["seconds"] <= b]
    if len(k) < 2:
        return None
    s, n = k[-1]["seconds"] - k[0]["seconds"], max(1.0, k[-1]["frames"] - k[0]["frames"])
    ran = k[-1]["ran"] - k[0]["ran"]
    return (ran / s, max(0.0, (k[-1]["busy"] - k[0]["busy"] - ran) / s), 1000 * ran / n,
            1000 * (k[-1]["main"] - k[0]["main"]) / n, sum(x["load"] for x in k) / len(k))


def quiet_frames(rows, looks, most):
    """The frames that ended between two looks in which other programs had at
    most MOST of the run's processors: those tell what a PC of its own does."""
    out, i = [], 0
    for a, b in zip(looks, looks[1:]):
        s = b["seconds"] - a["seconds"]
        good = s > 0 and (b["busy"] - a["busy"] - (b["ran"] - a["ran"])) / s <= most
        while i < len(rows) and rows[i]["at"] < a["seconds"]:
            i += 1
        while i < len(rows) and rows[i]["at"] < b["seconds"]:
            if good:
                out.append(rows[i])
            i += 1
    return out


def summary(parts, rows, looks, name):
    """One line of the table, as a dictionary; None without a frame."""
    if not rows:
        return None
    whole = sum(r["ms"] for r in rows)
    work = [work_of(r) for r in rows]
    late = [r for r in rows if r["ms"] > LATE_MS]
    means = sorted(((sum(r[p] for r in rows) / len(rows), p) for p in parts if p not in NOT_WORK), reverse=True)
    late_means = {p: sum(r[p] for r in late) / len(late) for p in parts} if late else {}
    return {"name": name, "frames": len(rows), "fps": 1000.0 * len(rows) / whole, "late": len(late) / float(len(rows)),
            "work": sum(work) / len(work), "work95": at_part(work, 0.95), "work99": at_part(work, 0.99),
            "parts": means, "late parts": late_means, "draws": sum(r["draws"] for r in rows) / float(len(rows)),
            "from": rows[0]["at"], "to": rows[-1]["at"],
            "got": processors_in(looks, rows[0]["at"], rows[-1]["at"])}


def table(rows):
    out = ["| Part of the run | Seconds | Frames | Draws | Frames a second | Late frames | The frame's work, mean | "
           "95 of 100 are under | 99 of 100 | Its longest parts | Processors: ours, others' | All threads' work a frame |",
           "| " + " | ".join(["---"] * 12) + " |"]
    for r in rows:
        got = r["got"]
        out.append("| %s | %.0f to %.0f | %d | %.0f | %.1f | %.1f%% | %.1f ms | %.1f | %.1f | %s | %s | %s |" % (
            r["name"], r["from"], r["to"], r["frames"], r["draws"], r["fps"], 100 * r["late"], r["work"], r["work95"], r["work99"],
            ", ".join("%s %.1f" % (p, m) for m, p in r["parts"][:4] if m >= 0.05),
            "%.1f, %.1f" % got[:2] if got else "?", "%.1f ms" % got[2] if got else "?"))
    return out


def plain_table(looks, windows=(), by=None):
    """The table of a run that wrote no times: from its looks alone."""
    out = ["| Part of the run | Seconds | Frames a second | The main thread's processor time a frame | All threads' | "
           "Processors: ours, others' | Load |", "| " + " | ".join(["---"] * 7) + " |"]
    windows = list(windows)
    if by:
        t = by * int(looks[0]["seconds"] / by)
        while t < looks[-1]["seconds"]:
            windows.append({"name": "%.0f s" % t, "from": t, "to": t + by})
            t += by
    for w in windows or [{"name": "all", "from": looks[0]["seconds"], "to": looks[-1]["seconds"]}]:
        if "from" not in w:
            raise SystemExit("few: a run without times has no draws to tell a scene by; give the window's seconds")
        got = processors_in(looks, w["from"], w["to"])
        k = [x for x in looks if w["from"] <= x["seconds"] <= w["to"]]
        if got:
            out.append("| %s | %.0f to %.0f | %.1f | %.1f ms | %.1f ms | %.1f, %.1f | %.0f |" % (
                w["name"], k[0]["seconds"], k[-1]["seconds"],
                (k[-1]["frames"] - k[0]["frames"]) / (k[-1]["seconds"] - k[0]["seconds"]), got[3], got[2], got[0], got[1], got[4]))
    return "\n".join(out + ["", "The main thread's time has the game's wait for the blank in it, which does not sleep: where "
                            "the frames come at the game's own pace it is no measure of the work."]) + "\n"


def analyse(folder, windows=(), by=None, most=None):
    path = os.path.join(folder, "times.tsv")
    if not os.path.exists(path):
        looks = read_looks(os.path.join(folder, "looks.tsv")) if os.path.exists(os.path.join(folder, "looks.tsv")) else []
        if looks and looks[-1]["frames"] > 0:
            return plain_table(looks, windows, by)
        return "The run wrote no frame times (HALO2_PORT_GRAPHICS_TIMES), so there is no table; looks.tsv has its seconds.\n"
    parts, rows = read_times(path)
    looks = read_looks(os.path.join(folder, "looks.tsv"))
    set_times(rows, looks)
    out = []
    if most is not None:
        whole, rows = len(rows), quiet_frames(rows, looks, most)
        out = ["Only the %d of %d frames in whose second other programs had at most %g of these processors." % (
            len(rows), whole, most), ""]
    path = os.path.join(folder, "settings.txt")
    if os.path.exists(path):
        s = dict(l.rstrip("\n").split("\t", 1) for l in open(path) if "\t" in l)
        out += ["%s program, %s, %d processors (%s) of %s; load %.0f to %.0f. A frame is late past %g ms." % (
            s.get("program"), s.get("graphics"), len(s.get("processors", "").split(",")), s.get("processors"), s.get("of"),
            min([k["load"] for k in looks] or [0]), max([k["load"] for k in looks] or [0]), LATE_MS), ""]
    lines = []
    if by and rows:
        t = by * int(rows[0]["at"] / by)
        while t < rows[-1]["at"]:
            lines.append(summary(parts, of_window(rows, {"from": t, "to": t + by}), looks, "%.0f s" % t))
            t += by
    for w in windows:
        lines.append(summary(parts, of_window(rows, w), looks, w["name"]))
    if not lines:
        lines = [summary(parts, rows, looks, "all")]
    return "\n".join(out + table([l for l in lines if l])) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--name", default="few", help="the run's folder, build/speed/NAME")
    ap.add_argument("--image", help="a kept program: image-run.elf, or a Windows one (.exe), which Wine runs")
    ap.add_argument("--processors", type=int, default=0, help="how many processors the game may use (0: all)")
    ap.add_argument("--graphics", choices=("software", "vulkan", "quiet"), default="software",
                    help="the drawing; quiet: the Vulkan path on a card that takes no time (run.py)")
    ap.add_argument("--script", default="campaign", help="port/play's gamepad script or a path")
    ap.add_argument("--seconds", type=float, default=300)
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"))
    ap.add_argument("--xbe", default=os.environ.get("HALO2_PORT_XBE"))
    ap.add_argument("--root", help="the folder for the game's drives, kept (default: one of the run's own, deleted)")
    ap.add_argument("--env", action="append", default=[], help="NAME=VALUE for the run (repeatable)")
    ap.add_argument("--wine", default="wine")
    ap.add_argument("--wine-prefix", default=os.environ.get("HALO2_PORT_WINPLAY_PREFIX") or os.path.join(
        os.path.expanduser("~"), ".cache", "halo2-port-winplay", "prefix"),
                    help="a Wine folder that is ready (port/winplay's own unless told otherwise)")
    ap.add_argument("--sample", action="store_true", help="Linux: the sampler too, for run.py --analyse")
    ap.add_argument("--keep-image", action="store_true", help="leave the program beside its times")
    ap.add_argument("--plain", action="store_true", help="no times from the device, which cost time themselves: the frames "
                    "are counted in the program's memory")
    ap.add_argument("--map", help="--plain with a Windows program: its link map (default: its name with .map)")
    ap.add_argument("--look", type=float, default=1.0, help=argparse.SUPPRESS)
    ap.add_argument("--analyse", metavar="NAME", help="write the table of a run again")
    ap.add_argument("--window", action="append", default=[], help="NAME:FROM-TO in seconds, or NAME:=DRAWS (repeatable)")
    ap.add_argument("--by", type=float, help="a line for every so many seconds")
    ap.add_argument("--quiet", type=float, metavar="MOST", help="only the frames of the seconds in which other programs "
                    "had at most so many of the run's processors (0.2)")
    args = ap.parse_args(argv)
    windows = [parse_window(w) for w in args.window]
    name = args.analyse or args.name
    if not re.match(r"^[\w.-]+$", name):
        raise SystemExit("few: a run's name is letters, digits, '.', '_' and '-'")
    folder = os.path.join(OUT, name)
    if not args.analyse:
        if not args.image or not os.path.isfile(args.image):
            raise SystemExit("few: --image names no program")
        if args.image.lower().endswith(".exe") and not os.path.isdir(os.path.join(args.wine_prefix, "drive_c")):
            raise SystemExit("few: %s is no Wine folder that is ready (--wine-prefix)" % args.wine_prefix)
        print("few: the program %s" % go(args, folder))
    text = analyse(folder, windows, args.by, args.quiet)
    with open(os.path.join(folder, "few.md"), "w") as f:
        f.write(text)
    print(text, end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
