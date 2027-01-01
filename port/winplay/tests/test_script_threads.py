"""Test how the harness reads a level's script threads from simulated program memory.

Start with script_reader for a thread that changes from due to sleeping. script_world builds the memory
it reads. The last two checks cover command options and requests for Windows thread locations."""

import os
import re
import struct
import types
from unittest import mock

from winplay import image, script_threads, session
from winplay.paths import ROOT, source_tree
from winplay.tests.support import Skip, capture, check, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.worlds import LONG_INTEGER, SHORT_INTEGER, ScriptMemory


SCRIPT_MAP = """ image

 Start         Length     Name                   Class
 0001:00000000 00001000H .text                   CODE
 0003:00000000 00010000H .data                   DATA

  Address         Publics by Value              Rva+Base               Lib:Object

 0001:00000100       ?function_test_inside@@YAXXZ 0000000000401100     a.obj
 0001:00000200       ?function_test_sleep@@YAXXZ 0000000000401200     a.obj
 0003:00000000       ?g_hs_threads@@3PAUs_record_pool@@A 0000000000410000     a.obj
 0003:00000004       ?g_hs_expression_nodes@@3PAUs_record_pool@@A 0000000000410004     a.obj
 0003:00000008       ?g_game_time_globals@@3PAUs_game_time_globals@@A 0000000000410008     a.obj
 0003:00000010       ?g_scenario@@3PAUs_scenario@@A 0000000000410010     a.obj
 0003:00000100       ?g_hs_functions_table@@3PAPAUs_function@@A 0000000000410100     a.obj
"""


CALL_NODE, VALUE_NODE = 0, 1
GLOBAL_NODE = VALUE_NODE | 4
GAME_CLOCK = 0x500000
THREAD_SALT = 0x1234           # high half of the thread ID, with pool index 0 in the low half
THREAD_ID = f"0x{THREAD_SALT << 16:08x}"


def set_game_tick(link, mem, tick):
    """Set the simulated game clock to the tick the script reader should see."""
    mem.word(GAME_CLOCK + link.GAME_TIME_OFFSET, tick)


def script_world(link, mem, base, waiting=True):
    """Populate mem with the script runtime of a simulated image loaded at base, using port/link.py's layout.
    The scenario has bodies for scripts 0 and 1. At tick 900 the single thread reports script 7.
    With waiting=True it calls function 34 with short 3 and global 5. Otherwise it calls function 12
    with long 60 and sleeps until tick 960."""
    delta = base - image.IMAGE_BASE
    addresses = dict((n, a + delta) for n, a in (
        ("g_hs_threads", 0x410000), ("g_hs_expression_nodes", 0x410004), ("g_game_time_globals", 0x410008),
        (link.SCENARIO_GLOBAL, 0x410010), ("g_hs_functions_table", 0x410100)))
    mem.word(addresses["g_game_time_globals"], GAME_CLOCK)
    set_game_tick(link, mem, 900)

    def write_pool(name, header, data, size, count):
        """Point the named global at a pool of count records, each size bytes long."""
        mem.word(addresses[name], header)
        mem.word(header + link.POOL_SIZE, size)
        mem.word(header + link.POOL_HIGH_WATER, count)
        mem.word(header + link.POOL_DATA, data)

    # Call 0 points to name 1, which links to arguments 2 and 3.
    # Call 4 points to name 5, which links to argument 6. Node 7 is unused.
    # Each node holds a function or type, flags, the next node and a value.
    nodes = [(34, CALL_NODE, -1, 1), (34, CALL_NODE, 2, 0),
             (SHORT_INTEGER, VALUE_NODE, 3, 3), (0, GLOBAL_NODE, -1, 5),
             (12, CALL_NODE, -1, 5), (12, CALL_NODE, 6, 0),
             (LONG_INTEGER, VALUE_NODE, -1, 60), (0, VALUE_NODE, -1, 0)]
    node_data = 0x520000
    write_pool("g_hs_expression_nodes", 0x510000, node_data, link.HS_NODE_SIZE, len(nodes))
    for i, (fi, flags, nxt, value) in enumerate(nodes):
        mem.put(node_data + i * link.HS_NODE_SIZE, struct.pack("<hhhBBiii", i, fi, 0, flags, 0, nxt, 0, value))

    # One thread with its bottom frame at the start of its stack.
    thread_data = 0x540000
    write_pool("g_hs_threads", 0x530000, thread_data, link.HS_THREAD_SIZE, 1)
    frame = thread_data + link.HS_THREAD_STACK
    thread = bytearray(link.HS_THREAD_SIZE)
    kind, flags, script = 0, 0, 7
    sleep_until, saved_sleep_until = (0 if waiting else 960), 0
    previous_frame, root_node = 0, (0 if waiting else 4)
    struct.pack_into("<hBBiiiI", thread, 0, THREAD_SALT, kind, flags, script, sleep_until, saved_sleep_until, frame)
    struct.pack_into("<Ii", thread, link.HS_THREAD_STACK, previous_frame, root_node)
    mem.put(thread_data, bytes(thread))

    # the function table: the global itself, each entry's evaluator at +4
    for fi, entry, evaluator in ((34, 0x550000, 0x401100 + delta), (12, 0x550010, 0x401200 + delta)):
        mem.word(addresses["g_hs_functions_table"] + 4 * fi, entry)
        mem.word(entry + 4, evaluator)

    mem.word(addresses[link.SCENARIO_GLOBAL], 0x560000)
    roots = (0, 4)
    mem.word(0x560000 + link.HS_SCENARIO_SCRIPT_COUNT, len(roots))
    mem.word(0x560000 + link.HS_SCENARIO_SCRIPTS, 0x570000)
    kind_of_script, return_type = 1, 0
    for i, root in enumerate(roots):
        header = struct.pack("<hhi", kind_of_script, return_type, root)
        mem.put(0x570000 + i * link.HS_SCRIPT_SIZE, bytes(link.HS_SCRIPT_TYPE) + header)


SCRIPTS_BASE = 0x10000000       # where the made-up image lies


def require_script_link():
    """Load the link module or skip the check if its script reader is unavailable."""
    link = image.load_link()
    if link is None:
        raise Skip("port/link.py is not there, or lacks the Windows run's script reader")
    return link


class ReaderStage:
    """A folder with the map of a made-up image, the image's memory, and the clock of the run that reads it."""

    def __init__(self, folder):
        self.link = require_script_link()
        self.folder, self.map, self.now = folder, os.path.join(folder, "image.map"), 1000.0
        self.mem = ScriptMemory()
        script_world(self.link, self.mem, SCRIPTS_BASE)
        with open(self.map, "w") as f:
            f.write(SCRIPT_MAP)

    def reader(self, *options, every=2.0):
        return script_threads.ScriptReader(self.link, self.map, every, *options)

    def poll(self, reader, second, mem):
        """Let READER poll the made-up image once, with both clocks set SECOND seconds into the run.
        MEM is the image's open memory, None while there is no process yet."""
        watcher = types.SimpleNamespace(mem=mem, base=SCRIPTS_BASE, pid=None)
        with mock.patch("time.time", lambda: self.now + second), mock.patch("time.monotonic", lambda: self.now + second):
            reader.poll_and_sample(watcher, second)

    def written(self, name):
        with open(os.path.join(self.folder, name)) as f:
            return f.read()


@check
def script_thread_kinds():
    """The word for each kind of script thread is the one that the game's own list of kinds has."""
    link = require_script_link()
    with open(os.path.join(ROOT, source_tree.path_of("hs_scheduler.h")), encoding="utf-8") as f:
        kinds = re.findall(r"^\s*_hs_thread_kind_(\w+)", f.read(), re.M)
    assert [kind.replace(" ", "_") for kind in link.HS_THREAD_KINDS] == kinds, kinds


@check
def script_reader():
    """Check that --scripts relocates the globals from the map and samples at the requested interval.
    The same thread changes from due to sleeping. Check its expressions, both script bodies and the
    single span covering all three samples. The live table records only the first sample and the change."""
    with scratch_folder() as d:
        stage = ReaderStage(d)
        link, live = stage.link, os.path.join(d, "scripts-live.tsv")
        with open(live, "w") as f:
            f.write("an earlier attempt's rows\n")
        reader = stage.reader(True, live)
        assert not os.path.exists(live), "an earlier attempt's live rows kept"
        assert reader.problem is None and sorted(reader.sampler.script_addrs) == sorted(
            list(link.SCRIPT_GLOBALS) + [link.SCENARIO_GLOBAL]), reader.sampler.script_addrs
        stage.poll(reader, 0.0, None)           # no process yet: nothing read
        assert not reader.sampler.samples
        for second in (1.0, 1.5, 2.0, 3.0, 4.0):
            stage.poll(reader, second, stage.mem)
        assert [s[0] for s in reader.sampler.samples] == [1.0, 3.0], [s[0] for s in reader.sampler.samples]
        script_world(link, stage.mem, SCRIPTS_BASE, waiting=False)
        stage.poll(reader, 5.0, stage.mem)
        got = reader.write(d)
        rows, live_rows = stage.written("scripts.tsv").splitlines(), stage.written("scripts-live.tsv").splitlines()
        bodies, samples = stage.written("script-bodies.txt"), stage.written("samples.tsv")
    assert got["reads"] == 3 and got["faults"] == 0 and got["bodies"] and samples, got
    idx, kind, script, sleep, frames, expr = got["last"][0]
    assert (idx, kind, script) == (THREAD_ID, "script", 7) and sleep.startswith("until tick 960"), got["last"]
    assert "function_test_sleep" in frames and "(function 12)" in frames and \
        re.search(r"function_test_sleep\S* \(function 12\)\[0x3c\]$", expr), (frames, expr)
    assert got["spans"] == [[7, "script", 1.0, 5.0, 3]], got["spans"]
    assert len(rows) == 3 and re.search(r"function_test_inside\S* \(function 34\)\[0x3, global 5\]", rows[1]) \
        and "due" in rows[1] and "until tick 960" in rows[2], rows
    # (as the run goes: the thread's first read and its change, not the read between them that saw the same)
    assert len(live_rows) == 3 and live_rows[1].startswith(f"1.0\t900\t{THREAD_ID}\tscript\t7\tdue\t") and \
        "(function 34)[0x3, global 5]" in live_rows[1] and live_rows[2].startswith(f"5.0\t900\t{THREAD_ID}") and \
        "until tick 960" in live_rows[2], live_rows
    assert bodies.count("== script ") == 2 and "short_integer 3" in bodies and "global 0x5" in bodies and \
        "long_integer 60" in bodies, bodies
    text = "\n".join(script_threads.scripts_text(got))
    assert "3 reads" in text and "script 7, script: 1.0 to 5.0 s, 3 reads" in text and \
        f"{THREAD_ID} script, script 7, until tick 960" in text, text
    return "3 reads, a thread's wait and its change, 2 bodies"


@check
def script_time_back():
    """Check that the report gives the read's second when game time goes back by more than 50 ticks between reads.
    The report keeps the first 40 such drops."""
    with scratch_folder() as d:
        stage = ReaderStage(d)
        reader = stage.reader()
        for second, tick in ((11.0, 900), (13.0, 2), (15.0, 40)):
            set_game_tick(stage.link, stage.mem, tick)
            stage.poll(reader, second, stage.mem)
        got = reader.write(d)
    assert got["reads"] == 3 and got["game time back"] == [[13.0, 900, 2]], got
    text = "\n".join(script_threads.scripts_text(got))
    assert "the game time went back (a level's start, a scene's end or a revert): at 13.0 s, tick 900 to 2" in text, text


@check
def script_reader_faults():
    """Check what happens when the script reader is missing or fails.
    Without port/link.py's reader a check is skipped. Sampling stops at FAULTS_MOST reader faults.
    A missing script global gets a diagnostic."""
    with mock.patch.object(image, "load_link", return_value=None):
        try:
            require_script_link()
        except Skip as skipped:
            assert "port/link.py" in str(skipped), skipped
        else:
            raise AssertionError("missing script reader did not skip the check")
    with scratch_folder() as d:
        stage = ReaderStage(d)
        bad = ScriptMemory()
        bad.fail = True
        faulty = stage.reader(every=0.2)
        for k in range(script_threads.FAULTS_MOST + 5):
            stage.poll(faulty, float(k), bad)
        assert faulty.faults == script_threads.FAULTS_MOST and "made-up fault" in faulty.fault, faulty.fault
        with open(stage.map, "w") as f:
            f.write(SCRIPT_MAP.replace("g_hs_threads", "g_0f9384"))
        reader_missing_threads = stage.reader()
        stage.poll(reader_missing_threads, 1.0, stage.mem)
        problem = reader_missing_threads.problem
        assert problem and "g_hs_threads" in problem and not reader_missing_threads.sampler.samples, problem
        text = "\n".join(script_threads.scripts_text(reader_missing_threads.write(d)))
        assert "lacks the script runtime's globals" in text, text
    return "a bare map and %d faults" % script_threads.FAULTS_MOST


@check
def script_options():
    """--scripts and --script-bodies: what a dry run says of them, and what is refused."""
    with Stage() as stage:
        for argv, want in ((("--script-bodies",), "--script-bodies needs --scripts"),
                           (("--scripts", "0.1"), "--scripts is 0.2 seconds or more")):
            status, o, err = capture(stage.argv("--dry-run", "--no-data", *argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--scripts", "--script-bodies"), stage.env())
        assert status == 0 and "script threads: read every 2 s with port/link.py's reader, with every script's " \
            "body" in o and '"scripts": {"bodies": true, "every": 2.0}' in o, err + o
        assert not os.path.exists(stage.seen), "something ran"


# A sample Windows start-up reply on stderr with a shortened header. It lists two threads and leaves out the request
# thread.
PLACES_SAID = """\
port windows: the threads at request 1: 2 threads, up to 0 stack words each
port windows: thread 0x00000024 (the main thread) at 0x00401200 (image base 0x00400000); stack pointer 0x0012ff00, top 0x00130000
port windows: thread 0x00000028 at 0x7bc01000 (image base 0x00400000); stack pointer 0x00b2ff00, top 0x00b30000
port windows: the threads' places end (lines written: 2)
"""


@check
def script_places():
    """Checks that --script-places requests Windows thread locations for each of two samples and attaches the
    first reply from stderr on the next poll, before the next sample is due. The environment gives the request
    file's Windows path. Shutdown drops the unanswered request and removes its file.
    Without the option there are no requests."""
    def make_plain_sampler(map_file, every, frame, watches, bodies):
        """Stand in for a sampler that only accepts the five arguments for reading scripts."""
        return types.SimpleNamespace(script_addrs={"g_hs_threads": 1})

    with scratch_folder() as d:
        stage = ReaderStage(d)
        link = types.SimpleNamespace(WindowsSampler=make_plain_sampler)
        assert script_threads.ScriptReader(link, stage.map).requests is None
        if not hasattr(stage.link, "WindowsPlaceRequests"):
            raise Skip("port/link.py makes no place requests")
        request, said = os.path.join(d, session.PLACES_REQUEST), os.path.join(d, "stderr.txt")
        open(said, "w").close()
        reader = stage.reader(False, None, request)
        env = reader.environment({})
        assert env == {stage.link.WINDOWS_PLACES_FILE_SETTING: "Z:" + request}, env
        stage.poll(reader, 1.0, stage.mem)
        assert len(reader.sampler.samples) == 1 and os.path.exists(request), "no request made with the read"
        with open(said, "a") as f:
            f.write(PLACES_SAID)
        os.unlink(request)
        stage.poll(reader, 1.5, stage.mem)      # not due: the answer is taken all the same
        rows = reader.sampler.samples[0][1]
        assert len(reader.sampler.samples) == 1 and [r[0] for r in rows] == [0x24, 0x28] and rows[0][1], rows
        stage.poll(reader, 3.5, stage.mem)
        assert len(reader.sampler.samples) == 2 and os.path.exists(request)
        reader.finish(None)
        assert not os.path.exists(request), "the request still out was left"
        got, plain = reader.write(d), stage.reader()
    assert got["places"].startswith("2 requests, 1 answered") and got["reads with threads"] == 1, got
    text = "\n".join(script_threads.scripts_text(got))
    assert "the threads' places asked of the start-up at each read (--script-places): 2 requests, 1 answered" \
        in text and "1 reads have a row a thread" in text, text
    assert plain.requests is None and plain.environment({}) == {}
    return "2 requests: 1 answered with 2 threads' rows, 1 dropped at the end"
