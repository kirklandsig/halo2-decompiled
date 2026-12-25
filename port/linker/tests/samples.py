"""--sample and --watch: a running program read as it goes."""

import contextlib
import json
import os
import re
import shlex
import shutil
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

from .case import ROOT, failed, fresh, passed, refusals_missed, rel, verdict
from .windows_run import WINSAMPLE_CHILD, WINSAMPLE_PLACES, winsample_map


WATCH_SPECS = ["g_game_time_globals->8:4", "g_hs_threads", "port_test_absent:2", "unit=port_test_place_index",
               "port_test_places_at->4+[unit&0xffff]*12:float2",
               "port_test_places+[port_test_place_index&0xffff]*12:float3",
               "port_test_places+[port_test_none_index&0xffff]*12:float", "port_test_double:double",
               "lost=port_test_absent", "port_test_places+[lost]*4:float"]

# what each kept watch reads (watch_text), and the watches not read with why
WATCH_WANT = ["0x28", None, "0x56780001", "5 6.75", "-4.25 5 6.75", "", "2.25"]

WATCH_BAD = {"port_test_absent:2": "not in the image: port_test_absent",
             "lost=port_test_absent": "not in the image: port_test_absent",
             "port_test_places+[lost]*4:float": "the watch its index names was left out"}

# specs watch_parse refuses (before anything is built), with a word of why
WATCH_REFUSED = [(["port_test_places+[unit"], "missing"), (["port_test_double:9"], "1 to 8"),
                 (["d=port_test_double:double", "port_test_places+[d]*4"], "not a whole number"),
                 (["a=port_test_double", "a=port_test_byte"], "twice"),
                 (["port_test_places+[" * 5 + "port_test_byte" + "]" * 5], "nest")]


def check_sample(link, out, image, unlink):
    """--sample: the test program three calls deep, spinning (its 'deep' mode), sampled every 0.2 s for 1.5 s: each sample
    stops the run and finds the main thread in port_test_deep_b, called from port_test_deep_a, port_test_calls and main, in
    that order and with nothing between them; the stand-in script runtime gives game time 40 and one thread (script 5, until
    tick 100, evaluating function 3, port_test_evaluate, whose expression is a call of function 3 in a call of function 3, six
    deep, the last with the value 7); and the samples' files and run.txt lines are written. --watch (WATCH_SPECS): a pointer's
    field, a global's value, an index by an earlier watch's label and masked (the salt in the high half) times a record's
    size, the same index read by an expression of its own, the game's none as an index (no value), floats and a double, a
    global the image lacks and a watch whose index names it (not read, with why); and the specs watch_parse refuses
    (WATCH_REFUSED)."""
    bodies = link.ScriptBodies([0, 1, 2, 5])
    sampler = link.Sampler(image, 0.2, unlink, {}, watch=WATCH_SPECS, bodies=bodies)
    link.Run(image, out, 1.5, ["deep"], sampler=sampler).go()
    code = sampler.code
    want = ["port_test_deep_a", "port_test_calls", "main"]
    bad = []
    for seconds, rows, scripts, picture in sampler.samples:
        main_r = [r for r in rows if r[1]]
        if not main_r:
            bad.append("%.1f s: no main thread" % seconds)
            continue
        tid, is_main, nr, sp, pc, chain = main_r[0]
        at = code.function(pc) if pc is not None else None
        names = [code.function(a - 1) for a, how in chain]
        got = [n[1] for n in names if n]
        if nr != -1 or not at or "port_test_deep_b" not in at[1] or len(got) < 3 or \
                any(w not in g for w, g in zip(want, got)) or any(how == "indirect" for a, how in chain[:3]):
            bad.append("%.1f s: %s at %s, calls %s" % (seconds, nr, at[1] if at else pc,
                                                         [(g, h) for g, (a, h) in zip(got, chain)]))
        gt, threads = scripts if scripts else (None, [])
        if gt != 40 or len(threads) != 1 or threads[0][0] != (0x1234 << 16 | 1) or threads[0][2:4] != (5, 100) or \
                len(threads[0][5]) != 1 or threads[0][5][0][:2] != ("function", 3) or \
                not code.function(threads[0][5][0][2] or 0) or \
                "port_test_evaluate" not in code.function(threads[0][5][0][2])[1] or \
                len(threads[0][5][0]) < 4 or threads[0][5][0][3] != expression_levels(threads[0][5][0][2]):
            bad.append("%.1f s: script threads %s at game time %s" % (seconds, threads, gt))
    sdir = out / "sample"
    sdir.mkdir(exist_ok=True)
    note, lines = link.write_samples(sdir, sampler, lambda a: "0x%08x" % a, lambda fn: "port_test" in fn[1])
    # --watch: each kept watch's value in every sample, as watch.tsv writes it
    texts = [[link.watch_text(v, w[3]) for v, w in zip(vals, sampler.watches)] for t, vals in sampler.watched]
    why = dict((b, sampler.watch_why.get(b)) for b in sampler.watch_bad)
    if why != WATCH_BAD or [w[0] for w in sampler.watches] != [w for w in WATCH_SPECS if w not in WATCH_BAD] or \
            not texts or any(len(t) != len(WATCH_WANT) or t[1] in ("", "0x0") or
                             any(w is not None and g != w for g, w in zip(t, WATCH_WANT)) for t in texts) or \
            "g_game_time_globals->8:4 changed 0 times" not in note or "the watch its index names was left out" not in note or \
            not (sdir / "watch.tsv").exists() or \
            "\t-4.25 5 6.75\t" not in (sdir / "watch.tsv").read_text():
        bad.append("watched %s, not read %s" % (texts[:1], why))
    refused = []
    for specs, word in WATCH_REFUSED:
        labels, why_not = {}, None
        for i, spec in enumerate(specs):
            try:
                label, expr, kind = link.watch_parse(spec, labels)
                if label:
                    labels[label] = (i, kind)
            except link.WatchError as e:
                why_not = str(e)
        if why_not is None or word not in why_not:
            refused.append("%s: %s" % (specs[-1], why_not or "taken"))
    if refused:
        bad.append("watch_parse took or refused wrongly: %s" % "; ".join(refused))
    text = (sdir / "scripts.tsv").read_text()
    full = "port_test_evaluate (function 3)[" * 6 + "0x7" + "]" * 6
    if len(sampler.samples) < 3 or bad or "port_test_deep_b" not in note or \
            "until tick 100 (+60)" not in text or full not in text:
        return failed("sample: %d samples; %s; %s" % (len(sampler.samples), bad[:2], note[:300]))
    # --script-body 0,1,2,5: each body once (they never change), whole; script 5 is past the scenario's three
    btext = (sdir / "script-bodies.txt").read_text() if (sdir / "script-bodies.txt").exists() else ""
    chain = "\n".join("  " * (1 + i) + "port_test_evaluate (function 3)" for i in range(6)) + \
        "\n" + "  " * 7 + "unparsed 0x7\n"
    if [r[3] for r in bodies.rows] != [0, 1, 2] or bodies.reads != len(sampler.samples) or \
            any(not re.search(w, btext) for w in BODY_WANT) or chain not in btext or \
            "script bodies" not in [r[1] for r in lines]:
        return failed("sample: --script-body read %s in %d of %d samples; script-bodies.txt: %r" % (
            [r[3] for r in bodies.rows], bodies.reads, len(sampler.samples), btext[-700:]))
    tid, is_main, nr, sp, pc, chain = [r for r in sampler.samples[0][1] if r[1]][0]
    print("ok   sample: %d samples, each with the run stopped: in %s, called from %s; the script thread: script "
          "5 until tick 100 at game time 40, evaluating %s, its expression read through six calls to the value 7; "
          "watched: the game time 40 through its pointer, a record's "
          "floats by an index another watch holds (%s) and by an index of its own, the game's none as an index "
          "(no value), a double; %d watches not read, with why; %d specs refused" % (
              len(sampler.samples), code.function(pc)[1], " <- ".join(
                  code.function(a - 1)[1] + " (%s)" % how for a, how in chain[:3]),
              code.function(sampler.samples[0][2][1][0][5][0][2])[1], texts[0][3], len(WATCH_BAD),
              len(WATCH_REFUSED)))
    return passed("sample: --script-body 0,1,2,5: scripts 0, 1 and 2 read whole once in %d samples (script 0 six "
                  "calls deep, script 1 a real, a boolean, a short, a global and a script call, script 2 no root), "
                  "script 5 never (the scenario has 3)" % bodies.reads)


# script-bodies.txt's lines for the test program's scenario (patterns)
BODY_WANT = [r"== script 0 of 3, read at [0-9.]+ s \(game time 40\): type 0, returns void, root node 0x00720002, "
             r"7 nodes\n",
             r"== script 1 of 3 named \"port_test_one\", read at [0-9.]+ s \(game time 40\): type 1, returns void, "
             r"root node 0x007e000e, "
             r"6 nodes\n  port_test_evaluate \(function 3\)\n    real 0\.5\n    boolean true\n    short_integer -2\n"
             r"    global 0x8003\n    script 0\n",
             r"== script 2 of 3, read at [0-9.]+ s \(game time 40\): type 2, returns void, root node 0xffffffff, "
             r"0 nodes\n  \.\.\.\n",
             r"\nNever read: script 5 \(the scenario had 3 scripts\)\n$"]


class BodyMemory:
    """A made-up process memory for check_script_bodies: little-endian words and bytes at addresses, read as read_scripts'
    read_mem reads (None where nothing was put), with a count of the reads."""

    def __init__(self):
        self.bytes, self.reads = {}, 0

    def put(self, addr, data):
        for i, b in enumerate(data):
            self.bytes[addr + i] = b

    def word(self, addr, value):
        self.put(addr, struct.pack("<I", value & 0xffffffff))

    def read(self, addr, n):
        self.reads += 1
        got = [self.bytes.get(addr + i) for i in range(n)]
        return bytes(got) if None not in got else None


def check_script_bodies(link):
    """--script-body with no run: every script (all) and some by index, read from a made-up memory laid out as
    include/hs_scheduler.h says: the scenario's count and block, each record's type, return type and root, the nodes' pool; a
    body that reads the same again is neither walked again nor written again, one that changes (a new constant) is written
    again, every one is written again when the script block's bytes differ (another map with the same bodies), and an index
    past the count is never read; script_body_list's refusals; a sample before the scenario is set up reads nothing. The
    number of failures (0 or 1)."""
    mem = BodyMemory()
    addrs = {"g_hs_threads": 0x1000, "g_hs_expression_nodes": 0x1004, "g_game_time_globals": 0x1008, "g_hs_functions_table": 0x1100,
             link.SCENARIO_GLOBAL: 0x1010}
    mem.word(0x1010, 0)
    for name in ("g_hs_threads", "g_hs_expression_nodes", "g_game_time_globals", "g_hs_functions_table"):
        mem.word(addrs[name], 0)
    early = link.ScriptBodies(None)
    early.take(mem.read, addrs, 0.5, None)
    # the nodes: script 0 a call of function 9 (name node 1) with a real 2.5 and a long -70000; script 1 a call of script 0
    # (name node 5)
    nodes = [(9, 0, -1, 1), (9, 1, 2, 0), (6, 1, 3, 0x40200000), (8, 1, -1, -70000), (0, 2, -1, 5), (0, 1, -1, 0)]
    mem.word(0x1004, 0x3000)
    mem.word(0x3000 + link.POOL_SIZE, link.HS_NODE_SIZE)
    mem.word(0x3000 + link.POOL_HIGH_WATER, len(nodes))
    mem.word(0x3000 + link.POOL_DATA, 0x4000)
    for i, (fi, flags, nxt, value) in enumerate(nodes):
        mem.put(0x4000 + i * link.HS_NODE_SIZE, struct.pack("<hhhBBiii", i, fi, 0, flags, 0, nxt, 0, value))
    # the function table is the global itself (as read_scripts reads it); function 9's entry gives its evaluator at +4
    mem.word(0x1100 + 4 * 9, 0x6000)
    mem.word(0x6004, 0x7700)
    mem.word(0x1010, 0x2000)
    mem.word(0x2000 + link.HS_SCENARIO_SCRIPT_COUNT, 2)
    mem.word(0x2000 + link.HS_SCENARIO_SCRIPTS, 0x2400)
    for i, (stype, rtype, root) in enumerate([(1, 6, 0x00010000), (3, 4, 0x00020004)]):
        mem.put(0x2400 + i * link.HS_SCRIPT_SIZE, bytes(link.HS_SCRIPT_TYPE) + struct.pack("<hhi", stype, rtype, root))
    # script 0's name (s_hs_script::name), with a byte outside printable ASCII; script 1's is empty
    mem.put(0x2400, b"port_test\x01zero\0")
    every, some = link.ScriptBodies(None), link.ScriptBodies([1, 7])
    every.take(mem.read, addrs, 1.0, 30)
    some.take(mem.read, addrs, 1.0, 30)
    walked = every.cache.get("got")
    every.take(mem.read, addrs, 2.0, 60)
    again = every.cache.get("got") is walked
    mem.put(0x4000 + 2 * link.HS_NODE_SIZE + link.HS_NODE_VALUE, struct.pack("<I", 0x3f800000))
    every.take(mem.read, addrs, 3.0, 90)
    some.take(mem.read, addrs, 3.0, 90)
    # another map whose scripts read as these do: the script block's own bytes differ (a record's first byte), so every body
    # is written again
    mem.put(0x2400 + link.HS_SCRIPT_SIZE, b"m")
    every.take(mem.read, addrs, 4.0, 5)
    some.take(mem.read, addrs, 4.0, 5)

    def name_of(addr):
        return "port_test_nine" if addr == 0x7700 else None
    out = ROOT / "build" / "port" / "link-test" / "bodies"
    out.mkdir(parents=True, exist_ok=True)
    note = link.write_script_bodies(out, every, name_of, addrs)
    text = (out / "script-bodies.txt").read_text()
    snote = link.write_script_bodies(out, some, name_of, addrs)
    stext = (out / "script-bodies.txt").read_text()
    enote = link.write_script_bodies(out, early, name_of, addrs)
    first = "== script 0 of 2 named \"port_test\\x01zero\", read at 1.00 s (game time 30): type 1, returns real, " \
            "root node 0x00010000, 3 nodes\n  port_test_nine (function 9)\n    real 2.5\n    long_integer -70000\n"
    changed = "== script 0 of 2 named \"port_test\\x01zero\", read at 3.00 s (game time 90): type 1, returns real, " \
              "root node 0x00010000, 3 nodes\n  port_test_nine (function 9)\n    real 1\n    long_integer -70000\n"
    # another map's script 1 is named by the byte that differs
    renamed = "== script 1 of 2 named \"m\", read at 4.00 s (game time 5): type 3, returns void, root node " \
              "0x00020004, 1 nodes\n  script 0\n"
    call = "== script 1 of 2, read at 1.00 s (game time 30): type 3, returns void, root node 0x00020004, 1 nodes\n" \
           "  script 0\n"
    refused = [link.script_body_list(t)[1] for t in (["x"], ["3,-1"], ["0x8000"])]
    if [(r[0], r[3]) for r in every.rows] != [(1.0, 0), (1.0, 1), (3.0, 0), (4.0, 0), (4.0, 1)] or not again or \
            first not in text or changed not in text or call not in text or "Never read" in text or \
            renamed not in text or renamed not in stext or \
            [(r[0], r[3]) for r in some.rows] != [(1.0, 1), (4.0, 1)] or call not in stext or \
            "Never read: script 7 (the scenario had 2 scripts)" not in stext or \
            "5 bodies written, of 2 scripts, read at 4 samples" not in note or "never read: 7" not in snote or \
            early.rows or early.reads or "no sample found the scenario" not in enote or \
            link.script_body_list(["all", "4"]) != (None, None) or \
            link.script_body_list(["4,2", "4"]) != ([2, 4], None) or None in refused:
        return failed("bodies: rows %s, %s; walked again %s; refused %s; %s; %s; %r" % (
            every.rows and [(r[0], r[3]) for r in every.rows], [(r[0], r[3]) for r in some.rows], not again,
            refused, note, snote, text[-600:]))
    return passed("bodies: every script and some by index from a made-up memory: a body read the same is not walked "
                  "or written again, one with a new constant is, and every one is again when the script block reads "
                  "otherwise (another map); each under its name (a byte outside printable ASCII escaped, none for an "
                  "empty one); a real, a long, a function by its evaluator's name, a "
                  "script call; an index past the count is never read; a sample before the scenario reads nothing; %d "
                  "values refused" % len(refused))


def expression_levels(function):
    """The expression of the test program's script thread as read_scripts gives it: six calls of function 3, one in another,
    the last with the value 7."""
    tree = ("value", 0, 7)
    for _ in range(6):
        tree = ("call", 3, function, [tree])
    return tree


SAMPLE_MODULE_FILE = r"""
# generated by port/link/link_test.py: a --sample-module file. Each call
# writes what its view holds as a line of JSON to the file its first word
# names; with the word 'raise' its sample then raises.
import json


def record(which, view):
    chain = []
    main = [r for r in view.threads if r[1]]
    if main and main[0][4] is not None:
        code = view.sampler.code
        at = code.function(main[0][4])
        chain = [at[1] if at else "?"] + [(code.function(a - 1) or (0, "?"))[1] for a, how in main[0][5][:3]]
    row = {"which": which, "number": view.number, "seconds": view.seconds, "pid": view.pid,
           "game_time": view.game_time, "texts": view.texts, "reads": sorted(view.reads),
           "labels": dict((k, v) for k, v in view.labels.items() if not isinstance(v, bytes)),
           "threads": len(view.threads), "chain": chain,
           "scripts": len(view.scripts[1]) if view.scripts else None, "picture": view.picture,
           "output": view.output, "errors": view.errors, "streams": [len(st.chunks) for st in view.streams],
           "words": view.words, "folder": str(view.folder)}
    with open(view.words[0], "a") as f:
        f.write(json.dumps(row) + "\n")
    view.say("%s %d" % (which, view.number))
    if "raise" in view.words and which == "sample":
        raise ValueError("made-up failure %d" % view.number)


def begin(view):
    record("begin", view)


def sample(view):
    record("sample", view)


def end(view):
    record("end", view)
"""

SAMPLE_LINES_COUNT = 40

SAMPLE_LINES_SOURCE = r"""
/* generated by port/link/link_test.py: a numbered line to each stream every
   50 ms, then the end (--sample-module's view of the run's streams) */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <time.h>
int main(void)
{
	struct timespec wait = { 0, 50000000 };
	int i;
	for (i = 0; i < %d; i++)
	{
		printf("out %%d\n", i);
		fflush(stdout);
		fprintf(stderr, "err %%d\n", i);
		nanosleep(&wait, 0);
	}
	return 0;
}
""" % SAMPLE_LINES_COUNT


class SampleTestStream(object):
    """A stream reader's lines so far, as Sampler.module_view reads them."""

    def __init__(self, chunks):
        self.chunks = list(chunks)


def json_rows(path):
    return [json.loads(line) for line in path.read_text().splitlines()] if path.exists() else []


@contextlib.contextmanager
def module_files(out, name):
    """(a folder of its own, a --sample-module file there), deleted at the end."""
    folder = fresh(out / name)
    module = folder / "module.py"
    module.write_text(SAMPLE_MODULE_FILE)
    yield folder, module
    shutil.rmtree(folder)


def check_module_loader(link, out):
    """--sample-module's file, its path and the words after it (load_sample_module), and what is refused; port/link.py itself
    stops at such a value with one line, before it makes the tag's folder."""
    faults = []
    with module_files(out, "module-loader") as (folder, good):
        bare, broken, other = folder / "bare.py", folder / "broken.py", folder / "words.txt"
        bare.write_text("# generated by port/link/link_test.py: no sample function\ndef begin(view):\n    pass\n")
        broken.write_text("# generated by port/link/link_test.py: does not load\nimport port_test_no_such_module\n")
        other.write_text("generated by port/link/link_test.py: no Python at all\n")
        module, path, words = link.load_sample_module("%s first 'two words'" % shlex.quote(str(good)))
        if not callable(getattr(module, "sample", None)) or Path(path) != good.resolve() or words != ["first", "two words"]:
            faults.append("the loader gave %s, %s" % (path, words))
        for text, why in (("", "no file named"), (str(folder / "absent.py"), "no such file"),
                          (str(bare), "has no sample(view) function"), (str(broken), "does not load: ModuleNotFoundError"),
                          (str(other), "does not load: SyntaxError"), ("'unclosed", "--sample-module:")):
            try:
                link.load_sample_module(text)
                faults.append("%r is taken" % text)
            except SystemExit as e:
                if why not in str(e):
                    faults.append("%r: %s" % (text, e))
        faults += refusals_missed("link-test-module-refused", (
            (["--run", "5", "--sample", "1", "--sample-module", ""], "--sample-module: no file named"),
            (["--run", "5", "--sample-module", str(good)], "--sample-module goes with --run and --sample")))
        # a file with no begin or end is not called for them
        only = bare_sampler(link, (bare, bare, []), None)
        only.run_module("sample", 1, 0.0)
        if only.module_runs:
            faults.append("a file with no such function was called: %s" % only.module_runs)
    return verdict("module loader", faults, "the file loaded with its words; a value with no file, an absent one, one with no "
                   "sample function, one that does not load, one that is no Python and an open quote refused before a build")


def bare_sampler(link, module, log):
    """A Sampler with no program, for its calls of a --sample-module file alone."""
    sampler = link.Sampler.__new__(link.Sampler)
    sampler.module, sampler.module_log, sampler.module_runs, sampler.module_raised = module, log, [], 0
    sampler.streams, sampler.streams_seen, sampler.module_lock = (), [0, 0], threading.Lock()
    sampler.samples, sampler.watches, sampler.watched = [], [], []
    return sampler


@contextlib.contextmanager
def wrapped_sampler(link):
    """(what a caller sees that wraps Sampler.take, the streams one sees that wraps StreamLines.__init__), as a program that loads
    link.py as a module does: a row for each sample, (seconds, {watch: value}, the scripts' row, the streams' lengths)."""
    take, init = link.Sampler.take, link.StreamLines.__init__
    seen, streams = [], []

    def init_and_keep(self, stream, t0, keep=None):
        init(self, stream, t0, keep)
        streams.append(self)

    def take_and_note(self, pid, seconds, may_stop):
        take(self, pid, seconds, may_stop)
        seen.append((seconds, dict((w[0], link.watch_text(v, w[3])) for w, v in zip(self.watches, self.watched[-1][1])),
                     self.samples[-1][2], [len(stream.chunks) for stream in streams]))
    link.StreamLines.__init__, link.Sampler.take = init_and_keep, take_and_note
    try:
        yield seen, streams
    finally:
        link.Sampler.take, link.StreamLines.__init__ = take, init


def view_faults(rows, sampler, specs, words, folder):
    """What is wrong with the views the module's calls wrote down: begin, one a sample, end."""
    count = len(sampler.samples)
    if count < 3 or [r["which"] for r in rows] != ["begin"] + ["sample"] * count + ["end"]:
        return ["%d samples, calls %s" % (count, [r["which"] for r in rows])]
    first, last, faults = rows[0], rows[-1], []
    if first["number"] or first["texts"] or first["threads"] or first["game_time"] is not None or first["seconds"] or \
            first["words"] != words or first["folder"] != str(folder) or first["pid"] <= 0:
        faults.append("begin's view %s" % first)
    if last["number"] or last["texts"] or last["seconds"] < rows[-2]["seconds"] or last["pid"] != first["pid"]:
        faults.append("end's view %s" % last)
    for number, (r, sample) in enumerate(zip(rows[1:-1], sampler.samples), 1):
        texts = [r["texts"].get(spec) for spec in specs]
        chain = zip(("port_test_deep_b", "port_test_deep_a", "port_test_calls"), r["chain"])
        right = r["number"] == number and abs(r["seconds"] - sample[0]) <= 1e-6 and r["game_time"] == 40 and r["scripts"] == 1 and \
            r["reads"] == sorted(specs) and len(texts) == len(WATCH_WANT) and \
            all(want is None or got == want for got, want in zip(texts, WATCH_WANT)) and \
            r["labels"] == {"unit": 0x56780001} and r["threads"] >= 1 and len(r["chain"]) >= 3 and all(n in c for n, c in chain)
        if not right:
            return faults + ["sample %d's view %s" % (number, r)]
    return faults


def check_module_views(link, out, image, unlink):
    """The test program's 'deep' run with a --sample-module file: its begin, a call a sample and its end, each with what the
    sample holds; a caller that wraps link.py's own functions sees the same values."""
    if image is None:
        return passed("module views: left out (no test program)")
    specs = [spec for spec in WATCH_SPECS if spec not in WATCH_BAD]
    with module_files(out, "module-views") as (folder, file):
        module, path, _ = link.load_sample_module(shlex.quote(str(file)))
        log, calls = folder / link.SAMPLE_MODULE_LOG, folder / "calls.txt"
        words = [str(calls), "two words"]
        sampler = link.Sampler(image, 0.2, unlink, {}, watch=specs, module=(module, path, words), module_log=log)
        with wrapped_sampler(link) as (seen, streams):
            status = link.Run(image, out, 1.5, ["deep"], sampler=sampler).go().status
        rows, count = json_rows(calls), len(sampler.samples)
        faults = view_faults(rows, sampler, specs, words, folder)
        if len(seen) != count or len(streams) != 2 or any(
                texts != r["texts"] or abs(seconds - r["seconds"]) > 1e-6 or (scripts or (None,))[0] != 40
                for (seconds, texts, scripts, _), r in zip(seen, rows[1:-1])):
            faults.append("the wrapped take saw %d samples and %d streams: %s" % (len(seen), len(streams), seen[:1]))
        line, said = sampler.module_words(), log.read_text() if log.exists() else ""
        if "called %d times and for its begin and end, no call raised" % count not in line or link.SAMPLE_MODULE_LOG not in line or \
                "begin 0\nsample 1\n" not in said or not said.endswith("end 0\n"):
            faults.append("the words %r, the log %r" % (line, said[-120:]))
    return verdict("module views", faults and ["exit %s" % status] + faults, "%d samples of the test program, each with its %d "
                   "watched values, the label's, the game time, the script thread and the main thread's chain, begin before and "
                   "end after; a wrapped Sampler.take and StreamLines.__init__ see the same" % (count, len(specs)))


def check_module_streams(link, out):
    """A program's two streams as the module's calls get them: each line once and in order, some while the program runs and the
    rest at its end."""
    with module_files(out, "module-streams") as (folder, file):
        module, path, _ = link.load_sample_module(shlex.quote(str(file)))
        source_file, image, calls = folder / "lines.c", folder / "lines.elf", folder / "calls.txt"
        source_file.write_text(SAMPLE_LINES_SOURCE)
        command = [f for f in (link.folder_c_command("port/link") or ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS)
                   if f != "-c"]
        p = link.run(command + ["-o", rel(image), rel(source_file)])
        if p.returncode:
            return failed("module streams: the program does not build: %s" % p.stderr[-300:])
        sampler = link.Sampler(image, 0.3, None, {}, module=(module, path, [str(calls)]), module_log=folder / link.SAMPLE_MODULE_LOG)
        run = link.Run(image, folder, 20, sampler=sampler).go()
        rows = json_rows(calls)
    want = dict((stream, ["%s %d" % (word, i) for i in range(SAMPLE_LINES_COUNT)]) for stream, word in (("output", "out"), ("errors", "err")))
    got = dict((stream, [line for r in rows for line in r[stream]]) for stream in want)
    early = sum(len(r["output"]) for r in rows if r["which"] == "sample")
    right = run.status == 0 and got == want and early and rows[-1]["which"] == "end" and \
        rows[-1]["streams"] == [SAMPLE_LINES_COUNT] * 2 and run.out.splitlines() == want["output"] and len(sampler.samples) >= 2
    return verdict("module streams", [] if right else ["exit %s, %d calls, %d samples, output %s..., errors %s..., %d lines "
                                                       "given at samples" % (
        run.status, len(rows), len(sampler.samples), got["output"][:3], got["errors"][:3], early)],
        "%d lines of each stream given once each and in order, %d of the output's at the %d samples and the rest at the end" % (
            SAMPLE_LINES_COUNT, early, len(sampler.samples)))


def check_module_raises(link, out):
    """A sample function that raises: each time is counted, the first few are whole in the log, and the calls go on with the
    streams' new lines."""
    with module_files(out, "module-raises") as (folder, file):
        module, path, _ = link.load_sample_module(shlex.quote(str(file)))
        calls, log = folder / "calls.txt", folder / "raises.log"
        sampler = bare_sampler(link, (module, path, [str(calls), "raise"]), log)
        sampler.streams = SampleTestStream([b"a\n", b"b\n"]), SampleTestStream([b"e\n"])
        count = link.SAMPLE_MODULE_KEPT + 2
        for number in range(count):
            sampler.samples.append((float(number), [], None, None))
            if number == 3:
                sampler.streams[0].chunks.append(b"c\n")
            sampler.run_module("sample", 77, float(number))
        rows, text, words = json_rows(calls), log.read_text() if log.exists() else "", sampler.module_words()
    right = sampler.module_raised == count and text.count(" raised (") == link.SAMPLE_MODULE_KEPT and \
        "ValueError: made-up failure 1" in text and "Traceback" in text and \
        "%d raised (the first, sample at 0.0 s: ValueError: made-up failure 1)" % count in words and \
        [r["output"] for r in rows] == [["a", "b"], [], [], ["c"]] + [[]] * (count - 4) and \
        [r["errors"] for r in rows] == [["e"]] + [[]] * (count - 1)
    return verdict("module raises", [] if right else ["%d raised, %d written, words %r, lines %s" % (
        sampler.module_raised, text.count(" raised ("), words, [r["output"] for r in rows])],
        "%d raising calls counted, %d written whole" % (count, link.SAMPLE_MODULE_KEPT))


# the --sample-module file of check_watch_growth: a watch at the run's start, two after sample 2 (one the image lacks), and
# the --watch-file's new lines after samples 3 and 4, the second of them in two parts
WATCH_GROWTH_FILE = r"""# generated by port/link/link_test.py
def begin(view):
    view.say("begin %s" % view.watch("port_test_double:double"))


def grow(view, text):
    with open(view.words[0], "a") as f:
        f.write(text)


def sample(view):
    if view.number == 2:
        view.say("second %s" % view.watch("port_test_places+[port_test_none_index&0xffff]*12:float",
                                          "port_test_absent", "port_test_double:double"))
    elif view.number == 3:
        grow(view, "port_test_places_at->4+[unit&0xffff]*12:float2\nport_test_pl")
    elif view.number == 4:
        grow(view, "aces+[port_test_place_index&0xffff]*12:float3   # a comment\n"
                   "d=port_test_double:double\nport_test_places+[d]*4\n")
"""


def check_watch_file(link, out):
    """What WatchFile's looks at a file that grows give: nothing new, nothing given; a last line with no end once it stays the
    same; and the others again when a line is taken out."""
    folder = fresh(out / "watch-file")
    file, whole = folder / "looks.txt", folder / "whole.txt"
    reader = link.WatchFile(str(file))
    looks = [reader.look()]
    for text in ("# a comment\n\n a:2 # and one\nb", None, None, "b\nc\n", None, "c\n"):
        if text is not None:
            with open(file, "a" if text == "b\nc\n" else "w") as f:
                f.write(text)
        looks.append(reader.look())
    whole.write_text("x\ny")
    looks.append(link.WatchFile(str(whole)).look(True))
    short, wrong = folder / "short.txt", folder / "wrong.txt"
    short.write_text("unit=g_player_records->0x44->0x2c\n")
    wrong.write_text("unit=g_player_records->0x44->0x2c\ng_object_headers->0x44->8+[unit\n")
    run, sampled = ["--run", "5"], ["--run", "5", "--sample", "1"]
    faults = refusals_missed("link-test-watch-refused", (
        (run + ["--watch-file", str(short)], "--watch-file goes with --sample"),
        (sampled + ["--watch-file", str(folder / "absent.txt")], "--watch-file: no such file"),
        (sampled + ["--watch-file", ""], "--watch-file: no such file: none named"),
        (sampled + ["--watch-file", str(wrong)], "']' is missing"),
        (sampled + ["--watch", "unit=g_player_records", "--watch-file", str(short)], "the label unit is given twice")))
    if looks != [[], ["a:2"], ["a:2", "b"], [], ["a:2", "bb", "c"], [], ["c"], ["x", "y"]]:
        faults.append("the file's looks gave %s" % looks)
    shutil.rmtree(folder)
    return verdict("watch file", faults, "read when it has changed, a half-written last line kept back; port/link.py stops at "
                   "--watch-file without --sample, with no file or one that is not there, at a line that cannot be read and at a "
                   "label --watch has")


# what check_watch_growth's program is asked for: at the run's start, by the --watch-file's first look and by the module's begin;
# then by its later calls (WATCH_GROWTH_FILE). Each with its text; and those that cannot be read, with why
GROWTH_WANT = [("g_game_time_globals->8:4", "0x28"), ("port_test_double:double", "2.25"), ("unit=port_test_place_index", "0x56780001"),
               ("port_test_places+[port_test_none_index&0xffff]*12:float", ""),
               ("port_test_places_at->4+[unit&0xffff]*12:float2", "5 6.75"),
               ("port_test_places+[port_test_place_index&0xffff]*12:float3", "-4.25 5 6.75"), ("d=port_test_double:double", "2.25")]
GROWTH_WHY = {"port_test_absent": "not in the image: port_test_absent",
              "port_test_places+[d]*4": "the index d is a double, not a whole number"}
GROWTH_FROM = [3, 3, 4, 5, 7]               # how many are read at each of the first samples; all of them from the fifth on


def growth_values(link, sampler):
    """What is wrong with what was watched, and with the values of each sample."""
    specs, wanted = zip(*GROWTH_WANT)
    counts = [len(values) for _, values in sampler.watched]
    texts = [[link.watch_text(v, w[3]) for v, w in zip(values, sampler.watches)] for _, values in sampler.watched]
    faults = []
    if tuple(w[0] for w in sampler.watches) != specs or sampler.watch_why != GROWTH_WHY or sorted(sampler.watch_bad) != sorted(GROWTH_WHY):
        faults.append("watched %s, not read %s" % ([w[0] for w in sampler.watches], sampler.watch_why))
    if len(counts) < 6 or counts != GROWTH_FROM + [len(specs)] * (len(counts) - 5) or any(t != list(wanted[:len(t)]) for t in texts):
        faults.append("%d samples, values %s, %s" % (len(counts), counts, texts[-1:]))
    return faults


def growth_lists(link, sampler, folder, log, added):
    """What is wrong with watch.tsv, the report's words, the answers in the added watches' file and the module's log."""
    specs, wanted = zip(*GROWTH_WANT)
    note, _ = link.write_samples(folder, sampler, lambda a: "0x%08x" % a, lambda fn: "port_test" in fn[1])
    table = [line.split("\t") for line in (folder / "watch.tsv").read_text().splitlines()]
    times = tuple("%.1f" % seconds for seconds, _ in sampler.watched)
    faults = []
    if any(len(r) != 2 + len(specs) for r in table) or len(table) != 5 or tuple(table[0][2:]) != specs or \
            table[1][5:] != [""] * 4 or tuple(table[-1][2:]) != wanted:
        faults.append("watch.tsv %s" % table)
    for words in ("added while the run went: 1 watch read from %s s, 1 watch read from %s s, 2 watches read from %s "
                  "s" % times[2:5],
                  "unit=port_test_place_index changed 0 times", "port_test_absent (not in the image: port_test_absent)"):
        if words not in note:
            faults.append("the words lack %r: %s" % (words, note[-700:]))
    told = [line.split("\t") for line in added.read_text().splitlines()]
    answer = lambda spec: [spec, "no: " + GROWTH_WHY[spec] if spec in GROWTH_WHY else "from the next sample"]
    asked = list(specs[1:4]) + ["port_test_absent"] + list(specs[4:]) + ["port_test_places+[d]*4"]
    if [r[1:] for r in told] != [["watch", "read"]] + [answer(spec) for spec in asked] or told[1][0] != "0.00":
        faults.append("%s %s" % (added.name, told))
    if log.read_text() != "begin {}\nsecond {'port_test_absent': 'not in the image: port_test_absent'}\n":
        faults.append("view.watch gave %r" % log.read_text())
    return faults


def check_watch_growth(link, out, image, unlink):
    """Watches added while the test program's 'deep' run goes, by a module and by the --watch-file that it makes grow
    (WATCH_GROWTH_FILE): each is read from the next sample on, and one that cannot be read is named once."""
    if image is None:
        return passed("watch growth: left out (no test program)")
    folder = fresh(out / "watch-growth")
    module, listed = folder / "module.py", folder / "watches.txt"
    module.write_text(WATCH_GROWTH_FILE)
    listed.write_text("unit=port_test_place_index\n")
    log, added = folder / link.SAMPLE_MODULE_LOG, folder / link.WATCH_ADDED_FILE
    added.write_text("an earlier run's\n")
    first = GROWTH_WANT[0][0]
    sampler = link.Sampler(image, 0.2, unlink, {}, watch=[first], module=(link.load_sample_module(str(module))[0], module, [str(listed)]),
                           module_log=log, watch_file=link.WatchFile(str(listed)), watch_log=added)
    status = link.Run(image, out, 3.0, ["deep"], sampler=sampler).go().status
    faults = growth_values(link, sampler) or growth_lists(link, sampler, folder, log, added)
    # what cannot be read is said once, however often it comes again
    again = sampler.add_watches(["port_test_absent", first])
    if again != {"port_test_absent": GROWTH_WHY["port_test_absent"]} or added.read_text().count("port_test_absent") != 2 or \
            len(sampler.watches) != len(GROWTH_WANT) or len(sampler.watch_bad) != 2:
        faults.append("given again: %s, %s" % (again, added.read_text()[-200:]))
    # a sample that finds the program ended leaves no row of nothing behind the last values
    gone, count = subprocess.Popen(["true"]), len(sampler.watched)
    gone.wait()
    sampler.module = None
    sampler.take(gone.pid, 99.0, False)
    if len(sampler.watched) != count:
        faults.append("a sample of an ended program left the row %s" % (sampler.watched[-1],))
    shutil.rmtree(folder)
    return verdict("watch growth", faults and ["exit %s" % status] + faults, "1 watch at the run's start and 6 more by the file "
                   "and by view.watch, each read from its own sample on (%s watches in %d samples), 2 that cannot be read named "
                   "at once" % (
                       ", ".join(str(n) for n in GROWTH_FROM), count))


def check_windows_watch_growth(link, out):
    """The same of a Windows run, over a stand-in for its process (WINSAMPLE_CHILD) with the program moved in memory: the file
    grows once the program's place is known."""
    folder = fresh(out / "watch-growth-windows")
    image, map_file, listed = folder / "image-run.exe", folder / "image-run.map", folder / "windows.txt"
    image.write_bytes(b"MZ" + bytes(0x2000 - 2))
    map_file.write_text(winsample_map(link.WINDOWS_BASE))
    listed.write_text("")
    log, setting = folder / link.WATCH_ADDED_FILE, "Z:" + str(folder / "run" / "root")
    sampler = link.WindowsSampler(map_file, 0.2, None, ["g_4e0001"], watch_file=link.WatchFile(str(listed)), watch_log=log)
    reader = link.WindowsProgressReader(image, "HALO2_PORT_ROOT=" + setting, [], time.monotonic(), sampler)
    reader.start()
    child = subprocess.Popen([sys.executable, "-I", "-c", WINSAMPLE_CHILD % dict(WINSAMPLE_PLACES, offset=link.GAME_TIME_OFFSET),
                              str(image)], env=dict(os.environ, HALO2_PORT_ROOT=setting))
    while not sampler.watched and child.poll() is None:
        time.sleep(0.02)
    listed.write_text("deep=port_test_pointer->8\ng_4e0999\nport_test_pointer->4+[deep&0x6]:2\n")
    child.wait()
    reader.join(5)
    reader.stop()
    sampler.take(lambda place, size: None, 99.0)             # a sample that comes as the program ends leaves no row
    values = [v for _, v in sampler.watched]
    note, _ = link.write_samples(folder, sampler, lambda a: "0x%x" % a, lambda f: True)
    right = values and len(values[0]) == 1 and values[-1] == [3, 0xabcd, 0xabcd] and sampler.delta and \
        sampler.watch_bad == ["g_4e0999"] and "added while the run went: 2 watches read from" in note and \
        "g_4e0999\tno: not in the image" in log.read_text()
    shutil.rmtree(folder)
    return verdict("windows watch growth", [] if right else ["%s, moved by %#x, not read %s; %s" % (
        values[:1] + values[-1:], sampler.delta, sampler.watch_bad, note[-300:])],
        "the Windows run's sampler, the program moved by %#x, 2 more read from the next sample on" % sampler.delta)


# a program with idle threads and a busy main thread, both many calls deep
CHAINS_SOURCE = r"""
#include <pthread.h>
#include <unistd.h>
static volatile unsigned count;
__attribute__((noinline)) int port_test_down(int n, int busy)
{
	volatile char room[64];
	room[0] = (char)n;
	if (n > 0)
		return port_test_down(n - 1, busy) + room[0];
	for (;;) {
		if (busy)
			count++;
		else
			pause();
	}
}
static void *waiting(void *p) { return (void *)(long)port_test_down(20, 0); }
int main(void)
{
	pthread_t t;
	int i;
	for (i = 0; i < 6; i++)
		pthread_create(&t, 0, waiting, 0);
	return port_test_down(300, 1);
}
"""


def check_sample_chains(link, out, cc):
    """The samples' call chains: a program with 6 waiting threads and a busy main thread 300 calls deep is sampled every 0.1
    s. No chain is worked out while the run stands still; the main thread's goes on past the bytes that are searched for its
    start, up to SAMPLE_CHAIN_LINKS, each link the same function; a waiting thread's is worked out once and kept while its
    stack is the same; and the sampler's `chains` leaves out the other threads' or every one, each keeping its place. The
    number of failures (0 or 1)."""
    d = out / "chains"
    d.mkdir(parents=True, exist_ok=True)
    (d / "chains.c").write_text(CHAINS_SOURCE)
    image = d / "chains.elf"
    p = link.run(cc + ["-O0", "-fno-omit-frame-pointer", "-no-pie", "-o", os.path.relpath(image, ROOT),
                       os.path.relpath(d / "chains.c", ROOT), "-lpthread"])
    if p.returncode != 0:
        return failed("chains: the test program does not build: %s" % p.stderr[-300:])
    fails, said = [], []
    for chains in ("all", "main", "none"):
        sampler = link.Sampler(image, 0.1, None, {})
        sampler.chains = chains
        whole, worked, pids = sampler.code.call_chain, [], []
        take = sampler.take

        def noted(pid, seconds, may_stop):
            pids[:] = [pid]
            take(pid, seconds, may_stop)

        def chain(sp, pc, data, read_mem):
            with open("/proc/%d/stat" % pids[0]) as f:
                st = f.read()
            worked.append((st[st.rindex(")") + 2], len(data)))
            return whole(sp, pc, data, read_mem)
        sampler.take, sampler.code.call_chain = noted, chain
        link.Run(image, d, 1.2, sampler=sampler).go()
        # the threads are all there from the second sample at the latest
        samples = [rows for seconds, rows, scripts, picture in sampler.samples if len(rows) == 7][1:]
        if len(samples) < 3:
            fails.append("%s: %d samples with 7 threads" % (chains, len(samples)))
            continue
        still = [w for w in worked if w[0] in "Tt"]
        if still:
            fails.append("%s: %d of %d chains worked out while the run stood still" % (chains, len(still), len(worked)))
        if any(n > link.SAMPLE_STACK_BYTES for state, n in worked):
            fails.append("%s: more than SAMPLE_STACK_BYTES searched for a chain's start" % chains)
        if len(sampler.held) != sampler.stops or not sampler.stops:
            fails.append("%s: %d stops, %d timed" % (chains, sampler.stops, len(sampler.held)))
        for rows in samples:
            main_r = [r for r in rows if r[1]][0]
            others = [r for r in rows if not r[1]]
            names = [(sampler.code.function(a - 1) or (0, "?"))[1] for a, how in main_r[5]]
            if any(r[3] is None or r[4] is None for r in rows):
                fails.append("%s: a thread without its place" % chains)
            elif chains == "none" and any(r[5] for r in rows) or chains == "main" and any(r[5] for r in others):
                fails.append("%s: chains of threads left out" % chains)
            elif chains != "none" and (len(names) < link.SAMPLE_CHAIN_LINKS or
                                       set(names[:link.SAMPLE_CHAIN_LINKS]) != {"port_test_down"}):
                fails.append("%s: the main thread's chain has %d links: %s" % (chains, len(names), names[-3:]))
            elif chains == "all" and any(len(r[5]) < 21 for r in others):
                fails.append("all: the waiting threads' chains have %s links" % [len(r[5]) for r in others])
            if fails:
                break
        # a waiting thread's stack stays the same, so most samples work out the main thread's chain alone. Not every one: a
        # thread is now and then caught as it goes back to its wait after the last stop, more often on a loaded machine (27
        # chains in 11 samples)
        if chains == "all" and len(worked) > 7 * len(sampler.samples) / 2:
            fails.append("all: %d chains worked out in %d samples of 7 threads" % (len(worked), len(sampler.samples)))
        # the rule itself, on a made-up sample: a chain is kept while the thread's place and stack are the same, and only then
        if chains == "all":
            rows = [(n, n == 1, 0, 4096 * n, 64, bytes(16)) for n in (1, 2, 3)]
            asked = []
            sampler.code.call_chain = lambda sp, pc, data, read_mem: asked.append(sp) or [(sp, "test")]
            first, second = sampler.chain_rows(rows, "all"), sampler.chain_rows(rows, "all")
            moved = [rows[0], rows[1][:5] + (b"\1" * 16,), rows[2][:4] + (65, rows[2][5])]
            sampler.chain_rows(moved, "all")
            sampler.chain_rows(moved[:1], "all")
            sampler.chain_rows(moved, "all")
            if asked != [4096, 8192, 12288, 8192, 12288, 8192, 12288] or first != second:
                fails.append("a made-up sample's chains worked out at the stacks %s" % asked)
        (d / chains).mkdir(exist_ok=True)
        note, lines = link.write_samples(d / chains, sampler, lambda a: "0x%08x" % a, lambda fn: True)
        want = {"all": None, "main": "the main thread's call chains alone", "none": "no call chains"}
        if any((words in note) != (chains == which) for which, words in want.items() if words) or "of the stops under" not in note:
            fails.append("%s: the samples' line: %s" % (chains, note[:200]))
        said.append("%s: %d worked out in %d samples" % (chains, len(worked), len(sampler.samples)))
    if fails:
        return failed("chains: " + "; ".join(fails)[:900])
    return passed("chains: worked out after the run went on again, %d links deep for the main thread, one a waiting "
                  "thread while its stack is the same (%s)" % (link.SAMPLE_CHAIN_LINKS, "; ".join(said)))
