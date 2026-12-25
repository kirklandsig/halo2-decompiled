"""port/winplay/tests/test_script_threads.py: the level's script threads, read from the running program's memory."""

import os
import re
import shutil
import struct
import time

from winplay import image, script_threads, session
from winplay.tests.support import Skip, capture, check, scratch
from winplay.tests.stage import Stage
from winplay.tests.worlds import ScriptMemory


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


def script_world(link, mem, base, waiting=True, scenario=True):
    """The script runtime of a made-up level at image base BASE (the map's addresses moved there), laid out as
    include/hs_scheduler.h and port/link.py's reader say: the game time, the threads' pool with one thread (script 7, a
    script thread) whose innermost frame is a call of function 34 (its evaluator function_test_inside) on a short 3 and
    global 5 (WAITING), or of function 12 (function_test_sleep) on a long 60; the nodes' pool; the function table; the
    scenario's two scripts."""
    d = base - 0x400000
    g = dict((n, a + d) for n, a in (("g_hs_threads", 0x410000), ("g_hs_expression_nodes", 0x410004), ("g_game_time_globals", 0x410008),
                                     (link.SCENARIO_GLOBAL, 0x410010), ("g_hs_functions_table", 0x410100)))
    mem.word(g["g_game_time_globals"], 0x500000)
    mem.word(0x500000 + link.GAME_TIME_OFFSET, 900)
    # the nodes: 0 the call (name node 1); 1 the name, its next the first argument; 2 and 3 the arguments; 4 to 7 the same
    # for function 12
    nodes = [(34, 0, -1, 1), (34, 0, 2, 0), (7, 1, 3, 3), (0, 5, -1, 5),
             (12, 0, -1, 5), (12, 0, 6, 0), (8, 1, -1, 60), (0, 1, -1, 0)]
    mem.word(g["g_hs_expression_nodes"], 0x510000)
    mem.word(0x510000 + link.POOL_SIZE, link.HS_NODE_SIZE)
    mem.word(0x510000 + link.POOL_HIGH_WATER, len(nodes))
    mem.word(0x510000 + link.POOL_DATA, 0x520000)
    for i, (fi, flags, nxt, value) in enumerate(nodes):
        mem.put(0x520000 + i * link.HS_NODE_SIZE, struct.pack("<hhhBBiii", i, fi, 0, flags, 0, nxt, 0, value))
    # the threads: one, its bottom frame at the stack's start
    mem.word(g["g_hs_threads"], 0x530000)
    mem.word(0x530000 + link.POOL_SIZE, link.HS_THREAD_SIZE)
    mem.word(0x530000 + link.POOL_HIGH_WATER, 1)
    mem.word(0x530000 + link.POOL_DATA, 0x540000)
    frame = 0x540000 + link.HS_THREAD_STACK
    thread = bytearray(link.HS_THREAD_SIZE)
    struct.pack_into("<hBBiiiI", thread, 0, 0x1234, 0, 0, 7, 0 if waiting else 960, 0, frame)
    struct.pack_into("<Ii", thread, link.HS_THREAD_STACK, 0, 0 if waiting else 4)
    mem.put(0x540000, bytes(thread))
    # the function table: the global itself, each entry's evaluator at +4
    for fi, entry, evaluator in ((34, 0x550000, 0x401100 + d), (12, 0x550010, 0x401200 + d)):
        mem.word(g["g_hs_functions_table"] + 4 * fi, entry)
        mem.word(entry + 4, evaluator)
    if scenario:
        mem.word(g[link.SCENARIO_GLOBAL], 0x560000)
        mem.word(0x560000 + link.HS_SCENARIO_SCRIPT_COUNT, 2)
        mem.word(0x560000 + link.HS_SCENARIO_SCRIPTS, 0x570000)
        for i, root in enumerate((0, 4)):
            mem.put(0x570000 + i * link.HS_SCRIPT_SIZE, bytes(link.HS_SCRIPT_TYPE) + struct.pack("<hhi", 1, 0, root))
    else:
        mem.word(g[link.SCENARIO_GLOBAL], 0)


@check
def script_reader():
    """--scripts' reader (port/link.py's WindowsSampler through the watcher's open memory; skipped when link.py lacks it):
    the script runtime's globals found in a made-up image map and moved to where the image is; a waiting thread's script,
    sleep and innermost expression read, by its evaluator's name and function index with its arguments; the reads paced by
    --scripts' seconds; a thread's change (a sleep on another call) and its span; scripts-live.tsv's rows as the run goes (an
    earlier attempt's dropped); scripts.tsv and samples.tsv written, with script-bodies.txt (--script-bodies: both of the
    scenario's scripts, once); the report's lines, with the game time's steps back (a level's start, a scene's end or a
    revert); a map without the globals refused in words; the reader's own faults counted and its reading stopped, the run
    going on; and the option's refusals."""
    link = image.load_link()
    if link is None:
        raise Skip("port/link.py is not there, or lacks the Windows run's script reader")
    d = scratch()
    try:
        map_file = os.path.join(d, "image.map")
        with open(map_file, "w") as f:
            f.write(SCRIPT_MAP)
        base = 0x10000000
        mem = ScriptMemory()
        script_world(link, mem, base)
        live = os.path.join(d, "scripts-live.tsv")
        with open(live, "w") as f:
            f.write("an earlier attempt's rows\n")
        reader = script_threads.ScriptReader(link, map_file, 2.0, True, live)
        assert not os.path.exists(live), "an earlier attempt's live rows kept"
        assert reader.problem is None and sorted(reader.sampler.script_addrs) == sorted(
            list(link.SCRIPT_GLOBALS) + [link.SCENARIO_GLOBAL]), reader.sampler.script_addrs

        class Watched:
            pass
        w = Watched()
        w.mem, w.base = None, base
        now = 1000.0
        reader.poll(w, now, 1.0)        # no process yet: nothing read
        assert not reader.sampler.samples
        w.mem = mem
        real = time.time, time.monotonic
        try:
            clock = [now]
            time.time = time.monotonic = lambda: clock[0]
            for second in (1.0, 1.5, 2.0, 3.0, 4.0):
                clock[0] = now + second
                reader.poll(w, clock[0], second)
            assert [s[0] for s in reader.sampler.samples] == [1.0, 3.0], [s[0] for s in reader.sampler.samples]
            # the thread now sleeps on another call
            script_world(link, mem, base, waiting=False)
            clock[0] = now + 5.0
            reader.poll(w, clock[0], 5.0)
            # another reader: the level sets its time again between two reads (a level's start, a scene's end or a revert),
            # kept as a step back with the read's second
            again = script_threads.ScriptReader(link, map_file, 2.0)
            for second, tick in ((11.0, 900), (13.0, 2), (15.0, 40)):
                mem.word(0x500000 + link.GAME_TIME_OFFSET, tick)
                clock[0] = now + second
                again.poll(w, clock[0], second)
            mem.word(0x500000 + link.GAME_TIME_OFFSET, 900)
        finally:
            time.time, time.monotonic = real
        d2 = os.path.join(d, "again")
        os.mkdir(d2)
        g2 = again.write(d2)
        assert g2["reads"] == 3 and g2["game time back"] == [[13.0, 900, 2]], g2
        assert "the game time went back (a level's start, a scene's end or a revert): at 13.0 s, tick 900 to 2" in \
            "\n".join(script_threads.scripts_text(g2)), script_threads.scripts_text(g2)
        got = reader.write(d)
        assert got["reads"] == 3 and got["faults"] == 0 and got["bodies"], got
        idx, kind, script, sleep, frames, expr = got["last"][0]
        assert (idx, kind, script) == ("0x12340000", "script", 7) and sleep.startswith("until tick 960"), got["last"]
        assert "function_test_sleep" in frames and "(function 12)" in frames and \
            re.search(r"function_test_sleep\S* \(function 12\)\[0x3c\]$", expr), (frames, expr)
        assert got["spans"] == [[7, "script", 1.0, 5.0, 3]], got["spans"]
        rows = open(os.path.join(d, "scripts.tsv")).read().splitlines()
        assert len(rows) == 3 and re.search(r"function_test_inside\S* \(function 34\)\[0x3, global 5\]", rows[1]) \
            and "due" in rows[1] and "until tick 960" in rows[2], rows
        assert os.path.isfile(os.path.join(d, "samples.tsv"))
        # the live rows: the thread's first read and its change, not the read between them that saw the same
        lrows = open(live).read().splitlines()
        assert len(lrows) == 3 and lrows[1].startswith("1.0\t900\t0x12340000\tscript\t7\tdue\t") and \
            "(function 34)[0x3, global 5]" in lrows[1] and lrows[2].startswith("5.0\t900\t0x12340000") and \
            "until tick 960" in lrows[2], lrows
        bodies = open(os.path.join(d, "script-bodies.txt")).read()
        assert bodies.count("== script ") == 2 and "short_integer 3" in bodies and "global 0x5" in bodies and \
            "long_integer 60" in bodies, bodies
        text = "\n".join(script_threads.scripts_text(got))
        assert "3 reads" in text and "script 7, script: 1.0 to 5.0 s, 3 reads" in text and \
            "0x12340000 script, script 7, until tick 960" in text, text
        # a map without the runtime's globals
        bare = os.path.join(d, "bare.map")
        with open(bare, "w") as f:
            f.write(SCRIPT_MAP.replace("g_hs_threads", "g_0f9384"))
        none = script_threads.ScriptReader(link, bare, 2.0)
        w2 = Watched()
        w2.mem, w2.base = mem, base
        none.poll(w2, now, 1.0)
        assert none.problem and "g_hs_threads" in none.problem and not none.sampler.samples, none.problem
        assert "lacks the script runtime's globals" in "\n".join(script_threads.scripts_text(none.write(d)))
        # the reader's own faults: counted, then no more reads
        faulty = script_threads.ScriptReader(link, map_file, 0.2)
        bad = ScriptMemory()
        bad.fail = True
        w3 = Watched()
        w3.mem, w3.base = bad, base
        for i in range(script_threads.FAULTS_MOST + 5):
            faulty.sampler.last = 0.0
            faulty.poll(w3, 1e9 + i, float(i))
        assert faulty.faults == script_threads.FAULTS_MOST and "made-up fault" in faulty.fault, faulty.fault
    finally:
        shutil.rmtree(d, ignore_errors=True)
    with Stage() as stage:
        for argv, want in ((("--script-bodies",), "--script-bodies needs --scripts"),
                           (("--scripts", "0.1"), "--scripts is 0.2 seconds or more")):
            status, o, err = capture(stage.argv("--dry-run", "--no-data", *argv), stage.env())
            assert status != 0 and want in err, (argv, err)
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--scripts", "--script-bodies"), stage.env())
        assert status == 0 and "script threads: read every 2 s with port/link.py's reader, with every script's " \
            "body" in o and '"scripts": {"bodies": true, "every": 2.0}' in o, err + o
        assert not os.path.exists(stage.seen), "something ran"
    return "3 reads, a thread's wait and its change, 2 bodies, a bare map and %d faults" % script_threads.FAULTS_MOST


@check
def script_places():
    """--script-places: the reader hands link.py's sampler a request file in the run folder, the run's environment names it
    as the Windows program sees it, a read makes the request, the start-up's answer (its lines on the standard error, the
    file taken away) becomes that read's thread rows at the next poll, before the next read is due, and the end of the run
    drops a request still out and its file; without the option nothing of it is made."""
    link = image.load_link()
    if link is None or not hasattr(link, "WindowsPlaceRequests"):
        raise Skip("port/link.py is not there, or makes no place requests")
    d = scratch()
    try:
        map_file = os.path.join(d, "image.map")
        with open(map_file, "w") as f:
            f.write(SCRIPT_MAP)
        base = 0x10000000
        mem = ScriptMemory()
        script_world(link, mem, base)
        request = os.path.join(d, session.PLACES_REQUEST)
        errs = os.path.join(d, "stderr.txt")
        open(errs, "w").close()
        reader = script_threads.ScriptReader(link, map_file, 2.0, False, None, request)
        env = reader.environment({})
        assert env == {link.WINDOWS_PLACES_FILE_SETTING: "Z:" + request}, env

        class Watched:
            pass
        w = Watched()
        w.mem, w.base, w.pid = mem, base, None
        real = time.time, time.monotonic
        try:
            clock = [1000.0]
            time.time = time.monotonic = lambda: clock[0]
            reader.poll(w, clock[0], 1.0)
            assert len(reader.sampler.samples) == 1 and os.path.exists(request), "no request made with the read"
            # the start-up answers: its lines, then the file taken away
            with open(errs, "a") as f:
                f.write("port windows: the threads at request 1: 2 threads, up to 0 stack words each\n"
                        "port windows: thread 0x00000024 (the main thread) at 0x00401200 (image base 0x00400000); "
                        "stack pointer 0x0012ff00, top 0x00130000\n"
                        "port windows: thread 0x00000028 at 0x7bc01000 (image base 0x00400000); stack pointer "
                        "0x00b2ff00, top 0x00b30000\n"
                        "port windows: the threads' places end (lines written: 2)\n")
            os.unlink(request)
            clock[0] += 0.5
            reader.poll(w, clock[0], 1.5)      # not due: the answer is taken all the same
            rows = reader.sampler.samples[0][1]
            assert len(reader.sampler.samples) == 1 and [r[0] for r in rows] == [0x24, 0x28] and rows[0][1], rows
            clock[0] += 2.0
            reader.poll(w, clock[0], 3.5)
            assert len(reader.sampler.samples) == 2 and os.path.exists(request)
            reader.finish(None)
            assert not os.path.exists(request), "the request still out was left"
        finally:
            time.time, time.monotonic = real
        got = reader.write(d)
        assert got["places"].startswith("2 requests, 1 answered") and got["reads with threads"] == 1, got
        text = "\n".join(script_threads.scripts_text(got))
        assert "the threads' places asked of the start-up at each read (--script-places): 2 requests, 1 answered" \
            in text and "1 reads have a row a thread" in text, text
        plain = script_threads.ScriptReader(link, map_file, 2.0)
        assert plain.requests is None and plain.environment({}) == {}
    finally:
        shutil.rmtree(d, ignore_errors=True)
    return "2 requests: 1 answered with 2 threads' rows, 1 dropped at the end"
