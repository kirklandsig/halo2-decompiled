"""Test how the linker samples a running program and reports what it finds.

Start with check_sample for threads and callers, check_watches for values in memory
and check_sampled_bodies for scripts. check_module_views tests what a sample module
sees. check_watch_growth tests watches added during a run. check_sample_chains
tests which threads get call chains and when the sampler computes them.
"""

import contextlib
import json
import re
import shlex
import shutil
import struct
import subprocess
import threading
import time
from collections import namedtuple
from pathlib import Path
from unittest.mock import patch

from .case import failed, fresh, passed, plain_c_command, refusals_missed, rel, verdict
from .windows_run import SampledProcess


WATCH_SPECS = ["g_game_time_globals->8:4", "g_hs_threads", "port_test_absent:2", "unit=port_test_place_index",
               "port_test_places_at->4+[unit&0xffff]*12:float2",
               "port_test_places+[port_test_place_index&0xffff]*12:float3",
               "port_test_places+[port_test_none_index&0xffff]*12:float", "port_test_double:double",
               "lost=port_test_absent", "port_test_places+[lost]*4:float"]

# What each kept watch reads (watch_text), in the order of WATCH_SPECS. None stands for an address, which only has to be
# other than 0. WATCH_BAD has the watches that are not read, each with why.
WATCH_WANT = ["0x28", None, "0x56780001", "5 6.75", "-4.25 5 6.75", "", "2.25"]

WATCH_BAD = {"port_test_absent:2": "not in the image: port_test_absent",
             "lost=port_test_absent": "not in the image: port_test_absent",
             "port_test_places+[lost]*4:float": "the watch its index names was left out"}
WATCH_KEPT = [spec for spec in WATCH_SPECS if spec not in WATCH_BAD]

# specs watch_parse refuses (before anything is built), with a word of why
WATCH_REFUSED = [(["port_test_places+[unit"], "missing"), (["port_test_double:9"], "1 to 8"),
                 (["d=port_test_double:double", "port_test_places+[d]*4"], "not a whole number"),
                 (["a=port_test_double", "a=port_test_byte"], "twice"),
                 (["port_test_places+[" * 5 + "port_test_byte" + "]" * 5], "nest")]


# Sampler.chain_rows replaces each thread's copied stack with its callers.
ThreadRow = namedtuple("ThreadRow", "id is_main waits_in stack_pointer place chain")


def read_thread_rows(rows):
    """Give the fields of the sampler's thread tuples names for the checks below."""
    return [ThreadRow(*row) for row in rows]


def caller_names(code, chain):
    """Look up each caller at the byte before its return address, using '?' for an unknown function."""
    return [(code.function(at - 1) or (0, "?"))[1] for at, _ in chain]


def main_thread_faults(code, seconds, rows):
    """What is wrong with a sample's main thread: it stands in port_test_deep_b, called from port_test_deep_a, port_test_calls
    and main, in that order and with nothing between them."""
    main_row = next((row for row in read_thread_rows(rows) if row.is_main), None)
    if main_row is None:
        return ["%.1f s: no main thread" % seconds]
    here = code.function(main_row.place) if main_row.place is not None else None
    expected = ("port_test_deep_a", "port_test_calls", "main")
    chain = main_row.chain[:len(expected)]
    callers = caller_names(code, chain)
    if main_row.waits_in != -1 or not here or "port_test_deep_b" not in here[1] or any(how == "indirect" for _, how in chain) or \
            len(callers) != len(expected) or any(want not in name for want, name in zip(expected, callers)):
        return ["%.1f s: %s at %s, called from %s" % (seconds, main_row.waits_in, here and here[1], callers)]
    return []


def nested_calls(evaluator):
    """The expression of the test program's script thread as read_scripts gives it: six calls of function 3, one in another,
    the last with the value 7."""
    tree = ("value", 0, 7)
    for _ in range(6):
        tree = ("call", 3, evaluator, [tree])
    return tree


def matches_script_thread(code, thread):
    """Return True if script 5 is waiting until tick 100 with the expected nested call in its only frame."""
    if thread.id != (0x1234 << 16 | 1) or thread.script != 5 or thread.sleep != 100:
        return False
    if len(thread.frames) != 1:
        return False
    frame, = thread.frames
    if len(frame) < 4:
        return False
    kind, number, evaluator, expression = frame[:4]
    named = code.function(evaluator or 0)
    return (kind, number) == ("function", 3) and bool(named) and "port_test_evaluate" in named[1] and \
        expression == nested_calls(evaluator)


def script_faults(code, seconds, scripts):
    """What is wrong with a sample's script threads: game time 40 and one thread, of script 5 until tick 100, which evaluates
    function 3 (port_test_evaluate) with the expression that nested_calls describes."""
    game_time, threads = scripts or (None, [])
    if game_time == 40 and len(threads) == 1 and matches_script_thread(code, threads[0]):
        return []
    return ["%.1f s: script threads %s at game time %s" % (seconds, threads, game_time)]


def sampled(link, folder, image, unlink, seconds=1.5, **options):
    """A Sampler after a run of the test program three calls deep, spinning (its 'deep' mode), sampled every 0.2 s."""
    sampler = link.Sampler(image, 0.2, unlink, {}, **options)
    link.Run(image, folder, seconds, ["deep"], sampler=sampler).go()
    return sampler


def lists_of(link, folder, sampler):
    """Write the sampler's reports in folder and return write_samples' (words for run.txt, rows for run.txt).
    An address without a name is shown in hex. A function with port_test in its name counts as the game's."""
    return link.write_samples(folder, sampler, lambda at: "0x%08x" % at, lambda function: "port_test" in function[1])


def check_sample(link, out, image, unlink):
    """--sample: each sample stops the run and finds the main thread with its callers, and the script runtime's clock and
    thread, whose expression is a call of function 3 in a call of function 3, six deep, the last with the value 7; and the
    samples' files are written and run.txt's lines returned."""
    folder = fresh(out / "sample")
    sampler = sampled(link, folder, image, unlink)
    faults = [] if len(sampler.samples) > 2 else ["%d samples" % len(sampler.samples)]
    for seconds, rows, scripts, _ in sampler.samples:
        faults += main_thread_faults(sampler.code, seconds, rows) + script_faults(sampler.code, seconds, scripts)
    note, _ = lists_of(link, folder, sampler)
    text = (folder / "scripts.tsv").read_text()
    if "port_test_deep_b" not in note or "until tick 100 (+60)" not in text or \
            "port_test_evaluate (function 3)[" * 6 + "0x7" + "]" * 6 not in text:
        faults.append("written: %s; %s" % (note[:300], text[-300:]))
    return verdict("sample", faults[:3], "%d samples, each with the run stopped: the main thread three calls deep with its callers; "
                   "the script thread: script 5 until tick 100 at game time 40, its expression read through six calls to the "
                   "value 7" % len(sampler.samples))


def format_watches(link, watches, values):
    """Yield each watch specification and its formatted value in the order the sampler read them."""
    for (spec, _, _, kind), value in zip(watches, values):
        yield spec, link.watch_text(value, kind)


def watched_texts(link, sampler):
    """Format the values present at each sample, including rows taken before later watches were added."""
    return [[text for _, text in format_watches(link, sampler.watches, values)] for _, values in sampler.watched]


def text_or_empty(path):
    """Read a report or log, treating a missing file as empty so the check can report what it lacks."""
    return path.read_text() if path.exists() else ""


def check_watches(link, out, image, unlink):
    """Check the values that --watch reads in the test program, and the reasons for the watches it leaves out.
    WATCH_SPECS tries these forms, in this order: a field through a pointer; a global's value; a global the image lacks; an
    index kept under the label unit; that index, masked because its high half is a salt, times a record's size; the same
    index read by an expression of its own; the game's none as an index, which gives no value; a double; a label for a
    global the image lacks; and an index by that label, which is left out too."""
    folder, faults = fresh(out / "watches"), []
    sampler = sampled(link, folder, image, unlink, watch=WATCH_SPECS)
    note, _ = lists_of(link, folder, sampler)
    texts = watched_texts(link, sampler)
    why = {spec: sampler.watch_why.get(spec) for spec in sampler.watch_bad}
    if why != WATCH_BAD or [watch[0] for watch in sampler.watches] != WATCH_KEPT:
        faults.append("not read: %s" % why)
    if not texts or any(len(text) != len(WATCH_WANT) or text[1] in ("", "0x0") or
                        any(want not in (None, got) for got, want in zip(text, WATCH_WANT)) for text in texts):
        faults.append("read: %s" % texts[:1])
    listed = text_or_empty(folder / "watch.tsv")
    if "g_game_time_globals->8:4 changed 0 times" not in note or "the watch its index names was left out" not in note or \
            "\t-4.25 5 6.75\t" not in listed:
        faults.append("written: %s; %s" % (note[:300], listed[-300:]))
    return verdict("watches", faults, "the game time through its pointer, a record's floats by an index another watch holds and by one "
                   "of its own, the game's none as an index (no value), a double; %d not read, with why" % len(WATCH_BAD))


def check_watch_refusals(link):
    """The watches that watch_parse refuses (WATCH_REFUSED), each with its reason."""
    faults = []
    for specs, word in WATCH_REFUSED:
        labels, why = {}, None
        for number, spec in enumerate(specs):
            try:
                label, _, kind = link.watch_parse(spec, labels)
                if label:
                    labels[label] = (number, kind)
            except link.WatchError as e:
                why = str(e)
        if why is None or word not in why:
            faults.append("%s: %s" % (specs[-1], why or "taken"))
    return verdict("watch refusals", faults, "%d specs refused, each with its reason" % len(WATCH_REFUSED))


def check_sampled_bodies(link, out, image, unlink):
    """--script-body 0,1,2,5: each body once, whole, since they never change; script 5 is past the scenario's three."""
    folder, faults, bodies = fresh(out / "sampled-bodies"), [], link.ScriptBodies([0, 1, 2, 5])
    sampler = sampled(link, folder, image, unlink, bodies=bodies)
    _, rows = lists_of(link, folder, sampler)
    text = text_or_empty(folder / "script-bodies.txt")
    chain = "\n".join("  " * (1 + i) + "port_test_evaluate (function 3)" for i in range(6)) + "\n" + "  " * 7 + "unparsed 0x7\n"
    indexes = [index for _, _, _, index, _ in bodies.rows]
    if indexes != [0, 1, 2] or bodies.reads != len(sampler.samples):
        faults.append("read %s in %d of %d samples" % (indexes, bodies.reads, len(sampler.samples)))
    if chain not in text or any(not re.search(want, text) for want in BODY_WANT) or "script bodies" not in [row[1] for row in rows]:
        faults.append("script-bodies.txt: %r" % text[-700:])
    return verdict("sampled bodies", faults, "scripts 0, 1 and 2 read whole once in %d samples (script 0 six calls deep, script 1 a "
                   "real, a boolean, a short, a global and a script call, script 2 no root), script 5 never (the scenario has 3)"
                   % bodies.reads)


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


class MadeUpScripts:
    """A made-up process memory with a scenario of two scripts, laid out as hs_scheduler.h says: script 0 calls function 9
    with a real 2.5 and a long -70000, script 1 calls script 0. read is as a run's: None where nothing lies."""

    ADDRESSES = {"g_hs_threads": 0x1000, "g_hs_expression_nodes": 0x1004, "g_game_time_globals": 0x1008, "g_hs_functions_table": 0x1100}
    SCENARIO, NODES, NODE_DATA, EVALUATOR = 0x2000, 0x3000, 0x4000, 0x7700
    SCRIPTS = SCENARIO + 0x400
    THREAD_POOL, THREAD_DATA, CLOCK = 0x7000, 0x8000, 0x9000

    def __init__(self, link):
        """The memory before a scenario is there: every global is 0."""
        self.link, self.bytes, self.addresses = link, {}, dict(self.ADDRESSES, **{link.SCENARIO_GLOBAL: 0x1010})
        for address in self.addresses.values():
            self.word(address, 0)

    def put(self, address, data):
        self.bytes.update((address + i, byte) for i, byte in enumerate(data))

    def word(self, address, value):
        self.put(address, struct.pack("<I", value))

    def read(self, address, count):
        got = [self.bytes.get(address + i) for i in range(count)]
        return bytes(got) if None not in got else None

    def load(self):
        """Load the two scripts, their expression nodes and function 9's evaluator into the simulated memory."""
        link = self.link
        self.word(self.addresses["g_hs_expression_nodes"], self.NODES)
        # each node: its function, script or type, its flags, the next node, its value (a call's value names its name node)
        nodes = [(9, 0, -1, 1), (9, link.HS_PRIMITIVE, 2, 0), (6, link.HS_PRIMITIVE, 3, 0x40200000),
                 (8, link.HS_PRIMITIVE, -1, -70000), (0, link.HS_SCRIPT_CALL, -1, 5), (0, link.HS_PRIMITIVE, -1, 0)]
        for place, value in ((link.POOL_SIZE, link.HS_NODE_SIZE), (link.POOL_HIGH_WATER, len(nodes)), (link.POOL_DATA, self.NODE_DATA)):
            self.word(self.NODES + place, value)
        for i, (kind, flags, following, value) in enumerate(nodes):
            self.put(self.NODE_DATA + i * link.HS_NODE_SIZE, struct.pack("<hhhBBiii", i, kind, 0, flags, 0, following, 0, value))
        signature = 0x6000
        self.word(self.addresses["g_hs_functions_table"] + link.HS_POINTER_SIZE * 9, signature)
        self.word(signature + link.HS_EVALUATE_OFFSET, self.EVALUATOR)
        self.word(self.addresses[link.SCENARIO_GLOBAL], self.SCENARIO)
        self.word(self.SCENARIO + link.HS_SCENARIO_SCRIPT_COUNT, 2)
        self.word(self.SCENARIO + link.HS_SCENARIO_SCRIPTS, self.SCRIPTS)
        for i, script in enumerate([(1, 6, 0x00010000), (3, 4, 0x00020004)]):       # type, return type, root node
            self.put(self.SCRIPTS + i * link.HS_SCRIPT_SIZE, bytes(link.HS_SCRIPT_TYPE) + struct.pack("<hhi", *script))
        self.name_script(0, b"port_test\x01zero\0")

    def load_thread(self):
        """Set the game clock to -1 and link three stack frames to the nodes for function 9, script 0 and a value."""
        link = self.link
        self.word(self.addresses["g_hs_threads"], self.THREAD_POOL)
        self.word(self.addresses["g_game_time_globals"], self.CLOCK)
        self.word(self.CLOCK + link.GAME_TIME_OFFSET, 0xffffffff)
        self.word(self.THREAD_POOL + link.POOL_SIZE, link.HS_THREAD_SIZE)
        self.word(self.THREAD_POOL + link.POOL_HIGH_WATER, 1)
        self.word(self.THREAD_POOL + link.POOL_DATA, self.THREAD_DATA)
        frame = self.THREAD_DATA + link.HS_THREAD_STACK
        self.put(self.THREAD_DATA, bytes(link.HS_THREAD_SIZE))
        self.put(self.THREAD_DATA, struct.pack("<hBBiiiI", 1, 0, 0, 0, 0, 0, frame))
        # Each pair holds the next frame's address and this frame's node index in load().
        self.put(frame, struct.pack("<IiIiIi", frame + 8, 0, frame + 16, 4, 0, 2))

    def name_script(self, index, name):
        self.put(self.SCRIPTS + index * self.link.HS_SCRIPT_SIZE, name)

    def body(self, index):
        """The body of a script, as the link's reader has it."""
        _, bodies, _ = self.link.read_script_bodies(self.read, self.addresses, [index])
        return bodies[index]

    def set_real(self, value):
        """Script 0's real gets another value."""
        self.put(self.NODE_DATA + 2 * self.link.HS_NODE_SIZE + self.link.HS_NODE_VALUE, struct.pack("<f", value))

    def written(self, bodies, folder):
        """(the summary's note, script-bodies.txt) of a ScriptBodies."""
        note = self.link.write_script_bodies(folder, bodies, {self.EVALUATOR: "port_test_nine"}.get, self.addresses)
        return note, (folder / "script-bodies.txt").read_text()


def body_text(index, name, seconds, tick, kind, returns, root, *lines):
    """A script's body as script-bodies.txt has it."""
    return "== script %d of 2%s, read at %.2f s (game time %d): type %d, returns %s, root node 0x%08x, %d nodes\n%s" % (
        index, ' named "%s"' % name if name else "", seconds, tick, kind, returns, root, len(lines), "".join("  %s\n" % l for l in lines))


def check_script_bodies(link, out):
    """--script-body on a made-up memory, for every script and for some: a body is written when it is first read,
    when a constant in it changes and when the script block changes. An index past the scenario's scripts is never read.
    A change to the script block's bytes makes every requested body appear again, even if only a script name changes."""
    memory, folder, faults = MadeUpScripts(link), fresh(out / "bodies"), []
    early, every, some = link.ScriptBodies(None), link.ScriptBodies(None), link.ScriptBodies([1, 7])
    early.take(memory.read, memory.addresses, 0.5, None)
    memory.load()
    for seconds, tick in ((1.0, 30), (2.0, 60), (3.0, 90), (4.0, 5)):
        if seconds == 3.0:
            memory.set_real(1.0)
        elif seconds == 4.0:
            memory.name_script(1, b"m")
        for bodies in (every, some):
            walked = bodies.cache.get("got")
            bodies.take(memory.read, memory.addresses, seconds, tick)
            if seconds == 2.0 and bodies.cache.get("got") is not walked:
                faults.append("a body that is the same was walked again")

    def script_0(seconds, tick, real):
        return body_text(0, "port_test\\x01zero", seconds, tick, 1, "real", 0x00010000, "port_test_nine (function 9)", "  real " + real,
                         "  long_integer -70000")
    one, renamed = (body_text(1, name, seconds, tick, 3, "void", 0x00020004, "script 0") for name, seconds, tick in (
        ("", 1, 30), ("m", 4, 5)))
    for what, bodies, note, texts, rows in (
            ("every script", every, "5 bodies written, of 2 scripts, read at 4 samples",
             [script_0(1, 30, "2.5"), one, script_0(3, 90, "1"), script_0(4, 5, "1"), renamed], [(1, 0), (1, 1), (3, 0), (4, 0), (4, 1)]),
            ("scripts 1 and 7", some, "never read: 7", [one, renamed, "Never read: script 7 (the scenario had 2 scripts)"], [(1, 1), (4, 1)]),
            ("before the scenario", early, "no sample found the scenario", [], [])):
        got_note, got_text = memory.written(bodies, folder)
        readings = [(seconds, index) for seconds, _, _, index, _ in bodies.rows]
        if readings != rows:
            faults.append("%s: read %s, expected %s" % (what, readings, rows))
        if note not in got_note or any(text not in got_text for text in texts) or ("Never read" in got_text) != (bodies is some):
            faults.append("%s: %s; %r" % (what, got_note, got_text[-900:]))
    return verdict("bodies", faults, "each written once, again with another constant and again for another map; script 7 of 2 never; none "
                   "before the scenario is there")


def check_script_body_list(link):
    """--script-body's values: indexes in any order, all, and what is no index."""
    faults = []
    for texts, want in ((["all", "4"], None), (["4,2", "4"], [2, 4])):
        got = link.script_body_list(texts)
        if got != (want, None):
            faults.append("%s: %s" % (texts, got))
    invalid = ("x", "3,-1", hex(link.HS_SCRIPTS_MOST))
    faults += ["%s is taken" % text for text in invalid if not link.script_body_list([text])[1]]
    return verdict("body list", faults, "indexes and all are taken; a word, a number below 0 and one past the most are refused")


SAMPLE_MODULE_FILE = r"""
# generated by port/link/link_test.py: a --sample-module file. Each call
# writes what its view holds as a line of JSON to the file its first word
# names; with the word 'raise' its sample then raises.
import json


def record(which, view):
    chain = []
    for _, is_main, _, _, place, callers in view.threads:
        if not is_main:
            continue
        if place is not None:
            code = view.sampler.code
            at = code.function(place)
            chain = [at[1] if at else "?"] + [(code.function(a - 1) or (0, "?"))[1] for a, _ in callers[:3]]
        break
    row = {"which": which, "number": view.number, "seconds": view.seconds, "pid": view.pid,
           "game_time": view.game_time, "texts": view.texts, "reads": sorted(view.reads),
           "labels": {k: v for k, v in view.labels.items() if not isinstance(v, bytes)},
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
    return [json.loads(line) for line in text_or_empty(path).splitlines()]


@contextlib.contextmanager
def module_files(out, name):
    """(a folder emptied on entry, a --sample-module file there), deleted on normal exit."""
    folder = fresh(out / name)
    module = folder / "module.py"
    module.write_text(SAMPLE_MODULE_FILE)
    yield folder, module
    shutil.rmtree(folder)


def load_test_module(link, file, words):
    """Load the test file as one quoted path and supply the words the sampler passes to it."""
    module, path, _ = link.load_sample_module(shlex.quote(str(file)))
    return module, path, words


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
        # a module with no sample function is not called for it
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
    """Temporarily wraps Sampler.take and StreamLines.__init__ to record the samples and streams for comparison.
    Yields the sample rows and the streams. Each row holds the time in seconds, watched values by name,
    the scripts' row and the streams' lengths."""
    take, init = link.Sampler.take, link.StreamLines.__init__
    seen, streams = [], []

    def init_and_keep(self, stream, t0, keep=None):
        init(self, stream, t0, keep)
        streams.append(self)

    def take_and_note(self, pid, seconds, may_stop):
        take(self, pid, seconds, may_stop)
        _, values = self.watched[-1]
        texts = dict(format_watches(link, self.watches, values))
        seen.append((seconds, texts, self.samples[-1][2], [len(stream.chunks) for stream in streams]))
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
            r["picture"] is None and r["reads"] == sorted(specs) and len(texts) == len(WATCH_WANT) and \
            all(want is None or got == want for got, want in zip(texts, WATCH_WANT)) and \
            r["labels"] == {"unit": 0x56780001} and r["threads"] >= 1 and len(r["chain"]) >= 3 and all(n in c for n, c in chain)
        if not right:
            return faults + ["sample %d's view %s" % (number, r)]
    return faults


def check_module_views(link, out, image, unlink):
    """Check what a sample module sees during the test program's 'deep' run.
    The module gets one begin call, one call per sample and one end call.
    Compare sample times, watched values and game time with what a wrapper around Sampler.take records.
    Check that the wrapper around StreamLines.__init__ sees both streams."""
    if image is None:
        return passed("module views: left out (no test program)")
    with module_files(out, "module-views") as (folder, file):
        log, calls = folder / link.SAMPLE_MODULE_LOG, folder / "calls.txt"
        words = [str(calls), "two words"]
        module = load_test_module(link, file, words)
        sampler = link.Sampler(image, 0.2, unlink, {}, watch=WATCH_KEPT, module=module, module_log=log)
        with wrapped_sampler(link) as (seen, streams):
            status = link.Run(image, out, 1.5, ["deep"], sampler=sampler).go().status
        rows, count = json_rows(calls), len(sampler.samples)
        faults = view_faults(rows, sampler, WATCH_KEPT, words, folder)
        # The 'deep' program spins without writing, so the stream lengths stay the same until take returns.
        if len(seen) != count or len(streams) != 2 or any(
                texts != r["texts"] or abs(seconds - r["seconds"]) > 1e-6 or (scripts or (None,))[0] != 40 or lengths != r["streams"]
                for (seconds, texts, scripts, lengths), r in zip(seen, rows[1:-1])):
            faults.append("the wrapped take saw %d samples and %d streams: %s" % (len(seen), len(streams), seen[:1]))
        line, said = sampler.module_words(), text_or_empty(log)
        if "called %d times and for its begin and end, no call raised" % count not in line or link.SAMPLE_MODULE_LOG not in line or \
                "begin 0\nsample 1\n" not in said or not said.endswith("end 0\n"):
            faults.append("the words %r, the log %r" % (line, said[-120:]))
    return verdict("module views", faults and ["exit %s" % status] + faults, "%d samples of the test program, each with its %d "
                   "watched values, the label's, the game time, the script thread and the main thread's chain, begin before and "
                   "end after; a wrapped Sampler.take and StreamLines.__init__ see the same" % (count, len(WATCH_KEPT)))


def check_module_streams(link, out):
    """A program's two streams as the module's calls get them: each line once and in order, some while the program runs and the
    rest at its end."""
    with module_files(out, "module-streams") as (folder, file):
        source_file, image, calls = folder / "lines.c", folder / "lines.elf", folder / "calls.txt"
        module = load_test_module(link, file, [str(calls)])
        source_file.write_text(SAMPLE_LINES_SOURCE)
        command = [f for f in plain_c_command(link, "port/link") if f != "-c"]
        p = link.run(command + ["-o", rel(image), rel(source_file)])
        if p.returncode:
            return failed("module streams: the program does not build: %s" % p.stderr[-300:])
        sampler = link.Sampler(image, 0.3, None, {}, module=module, module_log=folder / link.SAMPLE_MODULE_LOG)
        run = link.Run(image, folder, 20, sampler=sampler).go()
        rows = json_rows(calls)
    want = {stream: ["%s %d" % (word, i) for i in range(SAMPLE_LINES_COUNT)] for stream, word in (("output", "out"), ("errors", "err"))}
    got = {stream: [line for r in rows for line in r[stream]] for stream in want}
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
        calls, log = folder / "calls.txt", folder / "raises.log"
        module = load_test_module(link, file, [str(calls), "raise"])
        sampler = bare_sampler(link, module, log)
        sampler.streams = SampleTestStream([b"a\n", b"b\n"]), SampleTestStream([b"e\n"])
        count = link.SAMPLE_MODULE_KEPT + 2
        for number in range(count):
            sampler.samples.append((float(number), [], None, None))
            if number == 3:
                sampler.streams[0].chunks.append(b"c\n")
            sampler.run_module("sample", 77, float(number))
        rows, text, words = json_rows(calls), text_or_empty(log), sampler.module_words()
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
    """Check what WatchFile.look returns as the file changes and which --watch-file arguments the linker refuses.
    After an edit, including the removal of a line, it returns all watches still listed in the file.
    A missing or unreadable file gives an empty list. An unchanged file normally does too.
    A last line without a newline must stay the same for two reads unless the caller asks for the whole file."""
    folder = fresh(out / "watch-file")
    file, whole = folder / "looks.txt", folder / "whole.txt"
    reader = link.WatchFile(str(file))
    looks = [reader.look()]
    # A read with no edit lets the reader accept the unfinished 'b' before the append turns it into 'bb'.
    edits = [("w", "# a comment\n\n a:2 # and one\nb"), (None, ""), (None, ""),
             ("a", "b\nc\n"), (None, ""), ("w", "c\n")]
    for mode, text in edits:
        if mode is not None:
            with open(file, mode) as f:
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


# The watches of check_watch_growth in the order they are added, each with the text it must read: one at the run's start, one
# by the module's begin, one by the --watch-file's first look and four by the module's later calls (WATCH_GROWTH_FILE).
# GROWTH_WHY has those that cannot be read, with why.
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
    texts = watched_texts(link, sampler)
    faults = []
    if tuple(w[0] for w in sampler.watches) != specs or sampler.watch_why != GROWTH_WHY or sorted(sampler.watch_bad) != sorted(GROWTH_WHY):
        faults.append("watched %s, not read %s" % ([w[0] for w in sampler.watches], sampler.watch_why))
    later = len(counts) - len(GROWTH_FROM)
    if later < 1 or counts != GROWTH_FROM + [len(specs)] * later or any(t != list(wanted[:len(t)]) for t in texts):
        faults.append("%d samples, values %s, %s" % (len(counts), counts, texts[-1:]))
    return faults


def growth_lists(link, sampler, folder, log, added):
    """What is wrong with watch.tsv, the report's words, the answers in the added watches' file and the module's log."""
    specs, wanted = zip(*GROWTH_WANT)
    note, _ = lists_of(link, folder, sampler)
    table = [line.split("\t") for line in (folder / "watch.tsv").read_text().splitlines()]
    # After seconds and game time come the watches. Their values stay fixed, so only a new watch adds a row.
    header_and_changes = 1 + len(set(GROWTH_FROM))
    not_yet_added = len(specs) - GROWTH_FROM[0]
    watches = [row[2:] for row in table]
    times = tuple("%.1f" % seconds for seconds, _ in sampler.watched)
    faults = []
    if len(table) != header_and_changes or any(len(row) != len(specs) for row in watches) or tuple(watches[0]) != specs or \
            watches[1][GROWTH_FROM[0]:] != [""] * not_yet_added or tuple(watches[-1]) != wanted:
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
    answers = log.read_text()
    if answers != "begin {}\nsecond {'port_test_absent': 'not in the image: port_test_absent'}\n":
        faults.append("view.watch gave %r" % answers)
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
    # What cannot be read is said once, however often it comes again. Its one line holds the name twice: as the watch
    # and in the reason.
    again = sampler.add_watches(["port_test_absent", first])
    if again != {"port_test_absent": GROWTH_WHY["port_test_absent"]} or added.read_text().count("port_test_absent") != 2 or \
            len(sampler.watches) != len(GROWTH_WANT) or len(sampler.watch_bad) != len(GROWTH_WHY):
        faults.append("given again: %s, %s" % (again, added.read_text()[-200:]))
    # If the program has ended, sampling must not append an empty row after the last values.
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
    """Check that the Windows sampler reads new watches at the program's loaded address.
    WINSAMPLE_CHILD stands in for the Windows process and loads the program at a different address.
    After the first sample, the test adds two watches through a pointer and one for a missing global."""
    folder = fresh(out / "watch-growth-windows")
    process = SampledProcess(link, folder)
    listed, log = folder / "windows.txt", folder / link.WATCH_ADDED_FILE
    listed.write_text("")
    sampler = link.WindowsSampler(process.map, 0.2, None, ["g_4e0001"], watch_file=link.WatchFile(str(listed)), watch_log=log)

    def add_watches(child):
        """Wait for the first reading before adding watches that depend on the loaded address.
        The record's field at 8 is 0xabcd (WINSAMPLE_CHILD), so the index deep&0x6 is 4. The last watch then reads
        two bytes at 4 + 4, the same field."""
        while not sampler.watched and child.poll() is None:
            time.sleep(0.02)
        listed.write_text("deep=port_test_pointer->8\ng_4e0999\nport_test_pointer->4+[deep&0x6]:2\n")

    process.sampled(sampler, add_watches)
    sampler.take(lambda place, size: None, 99.0)             # failed reads leave no row of watched values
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


STOPPED_STATES = "Tt"              # /proc reports T for a signal stop and t for a tracing stop
CHAIN_THREADS = 7                   # the main thread and 6 that wait
WAITING_FRAMES = 20 + 1             # port_test_down(20, 0) has one frame for each n down to and including zero


class ChainRun:
    """The program of CHAINS_SOURCE sampled every 0.1 s with one of the sampler's three ways: the call chains of all threads, of
    the main one or of none. worked has (the main thread's state in /proc, the bytes searched) of each chain worked out."""

    def __init__(self, link, image, folder, chains):
        self.link, self.chains, self.worked, self.pid = link, chains, [], None
        self.sampler = link.Sampler(image, 0.1, None, {})
        self.sampler.chains = chains
        self.take, self.call_chain = self.sampler.take, self.sampler.code.call_chain
        self.sampler.take, self.sampler.code.call_chain = self.noted_take, self.noted_chain
        link.Run(image, folder, 1.2, sampler=self.sampler).go()
        # keep samples with all the threads, leaving out the first such sample
        self.samples = [rows for _, rows, _, _ in self.sampler.samples if len(rows) == CHAIN_THREADS][1:]

    def noted_take(self, pid, seconds, may_stop):
        self.pid = pid
        self.take(pid, seconds, may_stop)

    def noted_chain(self, sp, pc, data, read_mem):
        state = Path("/proc/%d/stat" % self.pid).read_text()
        self.worked.append((state[state.rindex(")") + 2], len(data)))
        return self.call_chain(sp, pc, data, read_mem)

    def work_faults(self):
        """Return a list of faults in how the sampler computes call chains.
        Check when and how often it computes them, how many stack bytes it searches
        and whether it times every stop."""
        faults, still = [], [work for work in self.worked if work[0] in STOPPED_STATES]
        if still:
            faults.append("%d of %d chains worked out while the run stood still" % (len(still), len(self.worked)))
        if any(size > self.link.SAMPLE_STACK_BYTES for _, size in self.worked):
            faults.append("more than SAMPLE_STACK_BYTES searched for a chain's start")
        if len(self.sampler.held) != self.sampler.stops or not self.sampler.stops:
            faults.append("%d stops, %d timed" % (self.sampler.stops, len(self.sampler.held)))
        # a waiting thread's stack stays the same, so most samples work out the main thread's chain alone. Not every one: a
        # thread is now and then caught as it goes back to its wait after the last stop, more often on a loaded machine (27
        # chains in 11 samples)
        if self.chains == "all" and len(self.worked) > CHAIN_THREADS * len(self.sampler.samples) / 2:
            faults.append("%d chains worked out in %d samples of %d threads" % (
                len(self.worked), len(self.sampler.samples), CHAIN_THREADS))
        return faults

    def sample_faults(self, rows):
        """One sample's threads: each with its place, and with a chain where one was asked for."""
        links = self.link.SAMPLE_CHAIN_LINKS
        rows = read_thread_rows(rows)
        main_row = next(row for row in rows if row.is_main)
        others = [row for row in rows if not row.is_main]
        names = caller_names(self.sampler.code, main_row.chain)
        if any(row.stack_pointer is None or row.place is None for row in rows):
            return ["a thread without its place"]
        if any(row.chain for row in {"none": rows, "main": others, "all": []}[self.chains]):
            return ["chains of threads left out"]
        if self.chains != "none" and (len(names) < links or set(names[:links]) != {"port_test_down"}):
            return ["the main thread's chain has %d links: %s" % (len(names), names[-3:])]
        if self.chains == "all" and any(len(row.chain) < WAITING_FRAMES for row in others):
            return ["the waiting threads' chains have %s links" % [len(row.chain) for row in others]]
        return []


def check_sample_chains(link, out, cc):
    """The samples' call chains: a program with 6 waiting threads and a busy main thread 300 calls deep. No chain is worked out
    while the run stands still; the main thread's goes on past the bytes that are searched for its start, up to
    SAMPLE_CHAIN_LINKS, each link the same function; a waiting thread's is worked out once and kept while its stack is the same;
    and the sampler's `chains` leaves out the other threads' or every one, each keeping its place."""
    folder, faults, said = fresh(out / "chains"), [], []
    (folder / "chains.c").write_text(CHAINS_SOURCE)
    image = folder / "chains.elf"
    p = link.run(cc + ["-O0", "-fno-omit-frame-pointer", "-no-pie", "-o", rel(image), rel(folder / "chains.c"), "-lpthread"])
    if p.returncode:
        return failed("chains: the test program does not build: %s" % p.stderr[-300:])
    for chains in ("all", "main", "none"):
        run = ChainRun(link, image, folder, chains)
        found = ["%d samples with %d threads" % (len(run.samples), CHAIN_THREADS)] if len(run.samples) < 3 else run.work_faults()
        found += next(filter(None, map(run.sample_faults, run.samples)), [])
        note, _ = lists_of(link, fresh(folder / chains), run.sampler)
        if "of the stops under" not in note or [word in note for word in ("the main thread's call chains alone", "no call chains")] != \
                [chains == "main", chains == "none"]:
            found.append("the samples' line: %s" % note[:200])
        faults += ["%s: %s" % (chains, fault) for fault in found]
        said.append("%s: %d worked out in %d samples" % (chains, len(run.worked), len(run.sampler.samples)))
    return verdict("chains", faults, "worked out after the run went on again, %d links deep for the main thread, one a waiting "
                   "thread while its stack is the same (%s)" % (link.SAMPLE_CHAIN_LINKS, "; ".join(said)))


def check_kept_chains(link, image):
    """A chain is kept while the thread's place and stack are the same, and only then (chain_rows, on made-up samples).
    Thread n has its stack pointer at 4096 * n. The first sample works out all three chains, and the same sample again
    works out none. Then thread 2 has another stack and thread 3 another place, so both are worked out. A sample without
    the two follows, and they are worked out once more when they come back."""
    sampler, asked = link.Sampler(image, 0.1, None, {}), []
    sampler.code.call_chain = lambda sp, pc, data, read_mem: asked.append(sp) or [(sp, "test")]

    def make_snapshot(n, place=64, stack=bytes(16)):
        """Build thread n's row before the sampler replaces the stack bytes with a call chain."""
        return n, n == 1, 0, 4096 * n, place, stack

    rows = [make_snapshot(n) for n in (1, 2, 3)]
    first, second = sampler.chain_rows(rows, "all"), sampler.chain_rows(rows, "all")
    moved = [rows[0], make_snapshot(2, stack=b"\1" * 16), make_snapshot(3, place=65)]
    for sample in (moved, moved[:1], moved):
        sampler.chain_rows(sample, "all")
    faults = [] if asked == [4096, 8192, 12288, 8192, 12288, 8192, 12288] and first == second else \
        ["worked out at the stacks %s" % asked]
    return verdict("kept chains", faults, "worked out again where a thread's place or stack is another one, and where it was away")


def verify_live_frames(memory, scripts, body):
    """Compare the innermost frame's expression with the script body and check the clock and all three frames."""
    tick, threads = scripts
    expected = [("function", 9, memory.EVALUATOR, body.expression), ("script", 0), ("value",)]
    if tick != -1 or len(threads) != 1 or threads[0].frames != expected:
        return ["%s, %s" % (tick, threads)]
    return []


def verify_sample_interval(sampler, memory, scripts, body):
    """Check that the caller's clock determines when a sample is due.
    Check that scripts, bodies and watches agree at the sample time."""
    if not sampler.due(0.25):
        return ["skipped the first interval"]
    sampler.begin_sample(1.5)
    if sampler.due(0.375) or not sampler.due(0.5):
        return ["wrong interval on the caller's clock"]
    tick, _ = scripts
    sampled_scripts = sampler.sample_memory(memory.read, 1.5)
    if sampled_scripts != scripts or sampler.bodies.rows != [(1.5, tick, 2, 0, body)] or sampler.watched != [(1.5, [memory.THREAD_POOL])]:
        return ["scripts, bodies and watches disagree"]
    return []


def verify_failed_reads(sampler):
    """Check that a sample with no readable memory leaves only the previous sample's rows."""
    sampler.sample_memory(lambda addr, size: None, 2)
    if len(sampler.watched) != 1 or len(sampler.bodies.rows) != 1:
        return ["added a row when all reads failed"]
    return []


def verify_signed_words(memory):
    """Check the signed limits of clock ticks and long_integer values and distinguish a missing word from zero."""
    link = memory.link
    _, signed, _ = link.script_readers(memory.read, memory.addresses)
    if signed(0) is not None:
        return ["missing word read as a clock tick"]
    types = link.hs_type_names()
    long_integer = next(number for number, name in types.items() if name == "long_integer")
    for raw, value in ((0, 0), (0x7fffffff, 2147483647), (0x80000000, -2147483648), (0xffffffff, -1)):
        memory.word(memory.CLOCK, raw)
        if signed(memory.CLOCK) != value or link.hs_value_text(long_integer, raw, types) != "long_integer %d" % value:
            return ["signed word %#x" % raw]
    return []


def verify_thread_limit(memory):
    """Check that an excessive pool high-water index leaves the game clock readable but gives no threads."""
    link = memory.link
    memory.word(memory.THREAD_POOL + link.POOL_HIGH_WATER, link.HS_MAX_THREADS + 1)
    if link.read_scripts(memory.read, memory.addresses) != (-1, []):
        return ["invalid thread count"]
    return []


def verify_caller_addresses(link, out):
    """Check that the report looks up the current instruction and the byte before each direct return address."""
    from types import SimpleNamespace

    places = []
    code = SimpleNamespace(function=places.append)
    row = (1, True, None, 0, 0, [(12, "direct"), (20, "indirect"), (32, "direct")])
    sampler = SimpleNamespace(code=code, samples=[(1, [row], None, None)])
    link.SampleReport(out, sampler, None, None).say_main_thread()
    if places != [0, 11, 31]:
        return ["looked up %s" % places]
    return []


def check_sample_frames(link, out):
    """Check how a made-up script thread is read and sampled.
    Also check how the report looks up the main thread's callers."""
    memory = MadeUpScripts(link)
    memory.load()
    memory.load_thread()
    scripts = link.read_scripts(memory.read, memory.addresses)
    body = memory.body(0)
    faults = verify_live_frames(memory, scripts, body)
    if not faults:
        sampler = link.MemorySampler(0.25, None, memory.addresses, link.ScriptBodies([0]))
        sampler.start_watches(None, memory.addresses, ["g_hs_threads"])
        faults = (verify_sample_interval(sampler, memory, scripts, body) or
                  verify_failed_reads(sampler) or
                  verify_signed_words(memory) or
                  verify_thread_limit(memory) or
                  verify_caller_addresses(link, out))
    return verdict("sample frames", faults, "live expression, signed clock and caller addresses")


def check_watch_numbers(link):
    """An invalid offset rejects just that watch and tells the caller which number was wrong."""
    watches = link.WatchList()
    watches.start_watches(None, {"g": 16}, [])
    rejected = watches.add_watches(["g+08", "g+0x8"])
    if list(rejected) != ["g+08"] or "08" not in rejected["g+08"] or [w[0] for w in watches.watches] != ["g+0x8"]:
        return failed("watch numbers: %s, %s" % (rejected, watches.watches))
    return passed("watch numbers: bad offset refused, next watch accepted")


def check_watch_updates(link, out):
    """Move nested indexes with the image and retry a rejected watch without repeating the log entry."""
    # Both steps read a word. Zero is a valid index but cannot be followed as a pointer.
    specs = ["a->4", "a+[b]*4"]
    placed, _, _ = link.watch_globals(None, specs, {"a": 16, "b": 32})
    for data, want in ((None, [None, None]), (bytes(3), [None, None]), (bytes(4), [None, 16]),
                       (b"\x02\0\0\0", [6, 24]), (b"\xff" * 4, [3, None])):
        got = [link.watch_address(lambda at, size: data, addr, steps, [], []) for _, addr, steps, _ in placed]
        if got != want:
            return failed("watch updates: pointer and index read %r gave %s" % (data, got))
    log = out / "watch-updates.tsv"
    watches = link.WatchList()
    watches.start_watches(None, {"a": 0xfffffff0, "b": 4, "c": 8}, [], log=log)
    watches.watch_shift = 32
    spec = "a+[b+[c]]"
    rejected = watches.add_watches([spec, "missing"], 1.0)
    if rejected != {"missing": "not in the image: missing"}:
        return failed("watch updates: wrong refusals %s" % rejected)
    rejected.clear()
    if not watches.watch_why or link.watch_place(link.watch_parse(spec, {})[1], {"a": 1, "b": 2}) is not None:
        return failed("watch updates: lost a refusal or accepted a missing nested index")
    read = watches.watches[0]
    if link.watch_names((read[1], read[2])) != [16, 36, 40]:
        return failed("watch updates: %s" % (read,))
    old = watches.watch_why
    watches.add_watches(["missing"], 2.0)
    watches.watch_addrs["missing"] = 12
    watches.add_watches(["missing"], 3.0)
    lines = log.read_text().splitlines()
    log.unlink()
    if not old or watches.watch_why or watches.watch_bad or len(lines) != 4 or \
            lines[2:] != ["1.00\tmissing\tno: not in the image: missing", "3.00\tmissing\tfrom the next sample"]:
        return failed("watch updates: %s, %s" % (watches.watch_why, lines))
    return passed("watch updates: nested indexes move and a repeated refusal is logged only once")


def check_script_links(link):
    """Stop at a missing name node, an unreadable argument or a cycle in the argument list."""
    memory = MadeUpScripts(link)
    memory.load()

    def expression():
        return memory.body(0).expression

    first_argument, missing_node = 2, 8     # places in the list of nodes that load() makes, which has six
    first_argument_address = memory.NODE_DATA + first_argument * link.HS_NODE_SIZE
    first_value = ("value", 6, 0x40200000)
    memory.word(first_argument_address + link.HS_NODE_NEXT, first_argument)
    if expression()[-1] != [first_value]:
        return failed("script links: repeated argument")
    memory.word(first_argument_address + link.HS_NODE_NEXT, missing_node)
    if expression()[-1] != [first_value, ("...",)]:
        return failed("script links: unreadable argument")
    memory.word(memory.NODE_DATA + link.HS_NODE_VALUE, missing_node)
    if expression() != ("call", 9, memory.EVALUATOR, []):
        return failed("script links: unreadable name")
    return passed("script links: missing names, missing arguments and cycles")


def check_watch_symbols(link):
    """Keep local and read-only data, skip weak symbols and show at most twelve characters of a bad expression."""
    output = "0001 b local\n0002 R table\n0003 V weak\n0004 v absent\n0005 T code\n0006 D table\n"
    with patch("linker.watches.subprocess.run", return_value=subprocess.CompletedProcess([], 0, output)):
        names = link.image_names("image")
    if names != {"local": 1, "table": 2}:
        return failed("watch symbols: %s" % names)
    for spec, message in (("a!abcdefghijkl", "'!abcdefghijk' cannot be read"),
                          ("a+bad_number_here", "a number is missing at 'bad_number_h'"),
                          ("a+[b", "']' is missing at ''")):
        try:
            link.watch_parse(spec, {})
        except link.WatchError as error:
            if str(error) != message:
                return failed("watch symbols: %s" % error)
        else:
            return failed("watch symbols: accepted %s" % spec)
    return passed("watch symbols: data sections and error previews")


def check_sample_reads(link):
    """Keep short reads for the caller and return None for bad addresses, missing memory and failed reads."""
    import io

    sampler = link.Sampler.__new__(link.Sampler)
    sampler.sample_memory = lambda read, seconds: [read(1, 2), read(2, 2), read(0, 1), read(1, 0), read(1 << 80, 1)]
    with patch("linker.samples.open", return_value=io.BytesIO(b"abc")):
        got = sampler.read_memory(1, 0)
    with patch("linker.samples.open", side_effect=OSError):
        missing = sampler.read_memory(1, 0)
    if got != [b"bc", b"c", None, None, None] or missing != [None] * 5:
        return failed("sample reads: %s, %s" % (got, missing))
    return passed("sample reads: short data, invalid requests and unavailable memory")


def check_module_words(link):
    """Count sample calls separately from begin, including the singular form."""
    sampler = bare_sampler(link, (None, "test.py", []), None)
    sampler.module_runs.append(("begin", 0, None, 0))
    for count, expected in enumerate(("0 times", "1 time", "2 times")):
        words = sampler.module_words()
        if "called %s and for its begin," % expected not in words:
            return failed("module words: " + words)
        sampler.module_runs.append(("sample", count, None, 0))
    return passed("module words: zero, one and two samples")


def check_script_limits(link):
    """A live expression shares its 256 nodes across all calls. Each call has its own argument limit."""
    # The root has 16 calls with 15 values each. Only the last of the 257 nodes exceeds the budget.
    def node_at(index):
        if index == 0:
            flags, following, value = 0, -1, 1
        elif 2 <= index <= 17:
            flags, following, value = 0, index + 1 if index < 17 else -1, 18
        else:
            flags, following, value = link.HS_PRIMITIVE, index + 1 if index < 33 else -1, 7
        return struct.pack("<hhhBBiii", index, 0, 0, flags, 0, following, 0, value)

    budget = [link.HS_TREE_NODES]
    calls = link.hs_expression(node_at, lambda i: None, 0, link.HS_TREE_DEPTH, budget)[-1]
    values = [("value", 0, 7)] * 15
    if budget != [0] or [call[-1] for call in calls] != [values] * 15 + [values[:-1] + [("...",)]]:
        return failed("script limits: wrong truncation at the shared node limit")
    if link.hs_expression(node_at, lambda i: None, 0, 1, [10], 0)[-1] != [("...",)]:
        return failed("script limits: zero arguments treated as the default")
    return passed("script limits: shared node count and zero arguments")
