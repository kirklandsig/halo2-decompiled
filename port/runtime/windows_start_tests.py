"""port/runtime/windows_start_tests.py: the tests of the port's Windows start (windows/start.c and the part for each of
Windows's two C libraries), for windows_tests.py. It also tests what a player starts the game with (launch_windows.c and
play.cmd), and the helper that runs a Windows program for a set time (windows/run_program.py).

Start with programs(), which builds the four test programs. StartProgram.run() runs the tests for one program.
Its run_launched() method covers the ways a player starts the game.

windows/start_test.c is linked with each C library's part, and once more with its main under the plain symbol "main":
four programs. Each is run

- in every mode of RUNS, which end it in some way or let it crash: the status, the lines of its output in their order, and
  what the start says on the standard error;
- under Wine's trace of calls, for what the start asks of Windows before the program's own first call (TRACE);
- by the system's command shell, which has to see its whole status.

The two with _main are also run by windows/run_program.py (RUNNER_RUNS), and, linked once more with a player's start
in it (launch_windows.c), by a double click and in the other ways a player may start the program (ALONE_RUNS), twice
from one folder, and behind the start file of a player's folder, play.cmd (PLAY_RUNS)."""

import collections
import concurrent.futures
import importlib.util
import pathlib
import re
import shutil
import subprocess
import time

import output_checks
import test_tools as tools

TEST = "windows/start_test.c"
# the status of a program that an event of its text window ended; Linux sees the lowest byte of a Windows status
CONSOLE_EVENT_STATUS = 0xC000013A
# and of one whose window answered no more, once Windows offered to close it and the player agreed
NO_ANSWER_STATUS = 0xCFFFFFFF
# Both on_exit and the command shell print the status as a signed 32-bit number.
SHELL_LINE = "status %d" % (CONSOLE_EVENT_STATUS - (1 << 32))
CONSOLE_EXIT_LINE = "exit-time on_exit %s data ok" % SHELL_LINE

# ---------------------------------------------------------------------------
# The lines the start writes of the program's threads (start_places.h, port_threads_places)

# a thread: its instruction and stack pointers, its stack's top and its words from the stack pointer up (group 2); or one
# that ended or could not be read
THREAD_LINE = re.compile(
    r"^port windows: thread 0x[0-9a-f]{8}( \(the main thread\))?(?: at 0x[0-9a-f]{8} \(image base 0x[0-9a-f]{8}\); "
    r"stack pointer 0x[0-9a-f]{8}, top (?:0x[0-9a-f]{8}|unknown)(?:; stack words:((?: 0x[0-9a-f]{8})+| none \(no "
    r"complete aligned word within the known stack bounds\)))?| could not be opened \(it may have ended\)| at an unknown "
    r"place \((?:its registers could not be read|it could not be held still)\))$")
THREAD_AT = re.compile(r"^port windows: thread 0x[0-9a-f]{8}( \(the main thread\))? at (0x[0-9a-f]{8}) ")
# the line before the threads: at the time limit, at a crash, at a request (HALO2_PORT_WINDOWS_PLACES_FILE)
STILL = r"held still in turn; up to (\d+) stack words each, from the stack pointer up$"
THREADS_HEAD = re.compile(r"^port windows: the threads at the time limit: (\d+) \(the time limit's own two left out\), each " + STILL)
CRASH_THREADS_HEAD = re.compile(r"^port windows: the threads at the crash: (\d+) \(the thread that crashed first, as the "
                                r"exception left it; the report's own thread left out\), each other " + STILL)
REQUEST_THREADS_HEAD = re.compile(r"^port windows: the threads at request (\d+): (\d+) \(the requests' own thread left out\), "
                                  r"each " + STILL)
# the line after them, and the one in its place when they took too long
THREADS_END = re.compile(r"^port windows: the threads' places end \(lines written: (\d+)\)$")
PLACES_LATE_LINE = "port windows: the threads' places were not done in 10 s; the process ends at once"
# the callers of a crash along its frames (start_crash.h), innermost first: group 1
FRAMES_LINE = re.compile(r"^port windows: the frames at the crash: (0x[0-9a-f]{8})(?: 0x[0-9a-f]{8}){3,}$")
# a thread of a game that shows no new picture (start_watch.h): group 1 is there for the main thread, group 2 where it is
STANDSTILL_LINE = re.compile(r"^port windows: at the standstill thread 0x[0-9a-f]{8}( \(the main thread\))? was at 0x[0-9a-f]{8} "
                             r"(in .+) \(image base 0x[0-9a-f]{8}\); callers(?: 0x[0-9a-f]{8})+$")
# the word that the test's waiting thread keeps on its stack
THREAD_MARK = "0x7e57c0de"
# a thread as it starts, with its stack, and as it ends (HALO2_PORT_WINDOWS_NEW_THREADS=1); and the test's own lines then: a
# thread and a word of its stack
NEW_THREAD_LINE = re.compile(r"^port windows: new thread (0x[0-9a-f]{8})( \(the main thread\))?; stack "
                             r"(0x[0-9a-f]{8}) to (0x[0-9a-f]{8})$")
ENDED_THREAD_LINE = re.compile(r"^port windows: ended thread (0x[0-9a-f]{8})$")
NEW_THREAD_SAID = re.compile(r"^(main|new) thread (0x[0-9a-f]{8}) word (0x[0-9a-f]{8})$")

# ---------------------------------------------------------------------------
# The modes: (the mode, its settings, the exit status, the lines the output must have in this order, the lines it must not
# have, what the standard error must have: a text, or a list of texts and of patterns that one of its lines must match).
# Status 3 is the end of a crash and of abort, 5 the end by the time limit. In "timed-return" and "end" the same numbers
# are the program's own, as every other small one is.
RUNS = [
    ("", {}, 7,
     ["checks failed: 0", "exit-time atexit registered after on_exit", "exit-time on_exit status 7 data ok",
      "exit-time atexit registered before on_exit"], [], None),
    ("return", {}, 9, ["ok on_exit takes a function", "exit-time on_exit status 9 data ok"], [], None),
    ("end", {}, 5, ["exit-time atexit registered after on_exit", "exit-time end status 5 data ok"],
     ["exit-time atexit registered before on_exit"], None),
    ("graphics", {}, 18, ["exit-time graphics ended", "exit-time atexit registered last",
                          "exit-time atexit registered before on_exit"], [], None),
    ("places", {}, 0,
     ["ok on_exit refuses a fifth function", "exit-time place 3 status 0", "exit-time place 2 status 0",
      "exit-time place 1 status 0", "exit-time place 0 status 0"], [], None),
    # a crash: the line, then every thread's place (the lines' count and
    # form, the thread that crashed first: CRASH_PLACES below)
    ("crash", {}, 3, [], [], ["port windows: crash: exception 0xc0000005 at ",
                              re.compile(r"^port windows: crash: .*; stack: 0x[0-9a-f]{8}(?: 0x[0-9a-f]{8})*$"),
                              "port windows: the threads at the crash: 1 (", "up to 256 stack words each"]),
    # a call into data: the report says "running", with the crash's own
    # address
    ("crash-data", {}, 3, [], ["the data ran"],
     [re.compile(r"^port windows: crash: exception 0xc0000005 at (0x[0-9a-f]{8}) \(image base 0x[0-9a-f]{8}\); running "
                 r"\1; stack: ")]),
    ("crash-thread", {}, 3, [], [], ["port windows: crash: exception 0xc0000005 at ",
                                     "port windows: the threads at the crash: 2 ("]),
    # the main thread's crash with a thread of the test's waiting: its
    # line holds its word
    ("crash-threads", {}, 3, ["ok the marked thread waits"], [],
     ["port windows: crash: exception 0xc0000005 at ", "port windows: the threads at the crash: 2 (",
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} at .*; stack words: .*" + THREAD_MARK),
      "port windows: the threads' places end (lines written: 2)"]),
    ("crash-words", {"HALO2_PORT_WINDOWS_STACK_WORDS": "3"}, 3, ["ok the marked thread waits"], [],
     ["port windows: crash: exception 0xc0000005 at ", "up to 3 stack words each",
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} \(the main thread\) at .*; stack words: 0x[0-9a-f]{8} "
                 r"0x[0-9a-f]{8} 0x[0-9a-f]{8}$")]),
    # the list cannot be made (the thread that crashed holds the heap's
    # lock): the crash line, the line that says so after the list's time,
    # no list
    ("crash-locked", {}, 3, ["ok the main thread holds the heap's lock"], [],
     ["port windows: crash: exception 0xc0000005 at ", PLACES_LATE_LINE]),
    # the time limit comes while a crash's report is being written: it
    # says nothing, and the crash ends the program
    ("crash-timed", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 3, ["ok the main thread holds the heap's lock"], [],
     ["port windows: crash: exception 0xc0000005 at ", PLACES_LATE_LINE]),
    # a crash in an exit-time function after the time limit's list: the
    # crash line and the crash in words, the one list the time limit's
    ("timed-crash", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 3, ["exit-time function crashes"],
     ["the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit",
      "port windows: the threads at the time limit: ", "port windows: crash: exception 0xc0000005 at "]),
    # the callers past the first 4096 words: three more calls of port_deep,
    # mode_crash_deep, main and the start-up; and at least
    # the first four of them along the frame pointers
    ("crash-deep", {}, 3, [], [], [re.compile(r"^port windows: crash: exception 0xc0000005 at .*; stack: "
                                              r"0x[0-9a-f]{8}(?: 0x[0-9a-f]{8}){4,}$"),
                                   FRAMES_LINE]),
    # a stack overflow of the main thread: the line with its callers, once
    # (by the report's own thread; checked below), and the threads' places
    # after it
    ("overflow", {}, 3, [], [], [output_checks.OVERFLOW_LINE_RE, "port windows: the threads at the crash: 1 ("]),
    ("abort", {}, 3, [], [], None),
    ("timed", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 5,
     ["exit-time thread: another", "exit-time atexit registered after on_exit", "exit-time on_exit status 5 data ok",
      "exit-time atexit registered before on_exit"], ["the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit",
      re.compile(r"^port windows: the main thread at 0x[0-9a-f]{8} \(image base 0x[0-9a-f]{8}\); stack: "
                 r"0x[0-9a-f]{8}(?: 0x[0-9a-f]{8})+$")]),
    # every thread's place at the limit: the
    # main thread's line and the waiting thread's with its word (and the
    # lines' count and form, below)
    ("timed-threads", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 5,
     ["ok the marked thread waits", "exit-time thread: another", "exit-time atexit registered after on_exit",
      "exit-time on_exit status 5 data ok", "exit-time atexit registered before on_exit"],
     ["the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit",
      "port windows: the threads at the time limit: ", "up to 256 stack words each",
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} \(the main thread\) at 0x[0-9a-f]{8} \(image base "
                 r"0x[0-9a-f]{8}\); stack pointer 0x[0-9a-f]{8}, top 0x[0-9a-f]{8}; stack words(?:: 0x[0-9a-f]{8})"
                 r"(?: 0x[0-9a-f]{8})+$"),
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} at .*; stack words: .*" + THREAD_MARK),
      "port windows: the threads' places end ("]),
    ("timed-words", {"HALO2_PORT_WINDOWS_SECONDS": "1", "HALO2_PORT_WINDOWS_STACK_WORDS": "3"}, 5,
     ["ok the marked thread waits", "exit-time thread: another", "exit-time on_exit status 5 data ok"],
     ["the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit", "up to 3 stack words each",
      re.compile(r"^port windows: thread 0x[0-9a-f]{8} \(the main thread\) at .*; stack words: 0x[0-9a-f]{8} "
                 r"0x[0-9a-f]{8} 0x[0-9a-f]{8}$")]),
    ("timed-hang", {"HALO2_PORT_WINDOWS_SECONDS": "1"}, 5,
     ["exit-time thread: another", "exit-time function begins and does not finish"],
     ["exit-time function done", "exit-time on_exit status 5 data ok", "the time limit did not come"],
     ["port windows: still running after 1 s; the program ends itself through exit",
      "port windows: the exit-time functions did not finish in 5 s; the process ends at once"]),
    # the threads' places on request: two requests, two whole lists (the
    # lists themselves checked below, request_places_problems)
    ("request", {"HALO2_PORT_WINDOWS_PLACES_FILE": "REQUEST"}, 0,
     ["ok the marked thread waits", "ok the request file is named",
      "ok request 1: the file was made and the start-up removed it",
      "ok request 2: the file was made and the start-up removed it"], [],
     ["port windows: the threads at request 1: ", "port windows: the threads at request 2: "]),
    # where the threads of a game are that shows no new picture, asked for twice
    # (the lines checked below, standstill_problems)
    ("standstill", {}, 0, ["ok the marked thread waits", "ok the program goes on after its threads' places"], [], [STANDSTILL_LINE]),
    ("timed-return", {"HALO2_PORT_WINDOWS_SECONDS": "30"}, 3, [], [], None),
    # the threads as they start:
    # the lines themselves checked below, new_thread_problems
    ("new-threads", {"HALO2_PORT_WINDOWS_NEW_THREADS": "1"}, 0, ["ok a thread of the test's begins"], [],
     [NEW_THREAD_LINE, ENDED_THREAD_LINE]),
    # an exit-time function that outlasts the 15 s limit, by exit or the window's close
    ("exit-hang", {}, 15, ["exit-time function begins and does not finish"],
     ["exit-time function done", "exit-time on_exit status 15 data ok"],
     "port windows: the exit-time functions did not finish in 15 s; the process ends at once"),
    ("window-hang", {}, CONSOLE_EVENT_STATUS, ["exit-time function begins and does not finish"],
     ["exit-time function done", "no end came"],
     "port windows: the exit-time functions did not finish in 15 s; the process ends at once"),
    # a library whose last call must not be waited for (LAST_CALL)
    ("library-exit", {}, 16, ["ok the library is loaded"], [], None),
    ("library-end", {}, 17, ["ok the library is loaded", "exit-time end status 17 data ok"], [], None),
    ("library-window", {}, CONSOLE_EVENT_STATUS, ["ok the library is loaded"], ["no end came"], None),
    ("library-crash", {}, 3, ["ok the library is loaded"], [], ["port windows: crash: exception 0xc0000005 at "]),
    # a crash in a library's code, and one that is no bad address
    ("crash-library", {}, 3, [], [], ["port windows: crash: exception 0xc0000005 at "]),
    # the same in one that uses the frame pointer's register for something else
    ("crash-driver", {}, 3, [], [], ["port windows: crash: exception 0xc0000005 at ", FRAMES_LINE]),
    ("crash-divide", {}, 3, [], [], ["port windows: crash: exception 0xc0000094 at "]),
    ("two-exits", {}, 11,
     ["exit-time slow function begins", "exit-time slow function done", "exit-time on_exit status 11 data ok"],
     [], None),
    ("exit-in-exit", {}, 13, ["exit-time function calls exit"], [], None),
    ("interrupt", {}, CONSOLE_EVENT_STATUS,
     ["waiting for Ctrl+C", "exit-time thread: another", "exit-time atexit registered after on_exit",
      CONSOLE_EXIT_LINE, "exit-time atexit registered before on_exit"],
     ["no event came"], "port windows: Ctrl+C; the program ends through exit"),
    ("interrupt-hang", {}, CONSOLE_EVENT_STATUS,
     ["waiting for Ctrl+C", "exit-time thread: another", "exit-time function begins and does not finish"],
     ["exit-time function done", CONSOLE_EXIT_LINE, "no event came"],
     "port windows: Ctrl+C; the program ends through exit"),
    ("host-interrupt", {}, CONSOLE_EVENT_STATUS,
     ["exit-time thread: another", "exit-time atexit registered after on_exit",
      CONSOLE_EXIT_LINE, "exit-time atexit registered before on_exit"],
     ["no end came"], "port windows: an interrupt from the program (port_host_interrupt); the program ends through "
                      "exit, as at Ctrl+C"),
    ("interrupt-main", {}, 14,
     ["exit-time function waits for Ctrl+C", "exit-time function done", "exit-time on_exit status 14 data ok"],
     [], "port windows: Ctrl+C; the program ends through exit"),
    ("break", {}, CONSOLE_EVENT_STATUS,
     ["exit-time thread: another", "exit-time atexit registered after on_exit",
      CONSOLE_EXIT_LINE, "exit-time atexit registered before on_exit"],
     ["no event came"], "port windows: Ctrl+Break; the program ends through exit"),
    ("close", {}, CONSOLE_EVENT_STATUS,
     ["exit-time thread: the event's", "exit-time atexit registered after on_exit",
      CONSOLE_EXIT_LINE, "exit-time atexit registered before on_exit"],
     ["no event came", "the system's routine returned"], "port windows: the console closed; the program ends through exit"),
]
# the crash runs whose list of threads is checked: whether the thread that
# crashed, the first of the list, is the main thread
CRASH_PLACES = {"crash": True, "crash-thread": False, "crash-threads": True, "crash-words": True,
                "crash-deep": True, "overflow": True}
# the crash runs with no list of the crash's own, and what the standard
# error must not have in each
CRASH_NO_PLACES = {
    "crash-locked": ["port windows: the threads at ", "port windows: thread "],
    "crash-timed": ["port windows: the threads at ", "port windows: thread ", "port windows: still running"],
    "timed-crash": ["port windows: the threads at the crash"],
}
# the last line of the report after a crash, which the launcher shows the
# player: what it was and whose code it came in (LIBRARY: the C library DLL
# the program is linked against), with the crash line's own exception and
# address
CRASH_WORDS = {
    **{mode: ("it wrote to memory it does not have, at 0x00000010", "the program itself")
       for mode in ("crash", "crash-thread", "crash-threads", "crash-words", "crash-locked", "crash-timed",
                    "timed-crash", "crash-deep", "library-crash")},
    "crash-data": ("it ran memory that holds no code, at 0x[0-9a-f]{8}, called from 0x[0-9a-f]{8} in the program itself",
                   "the program itself"),
    **{mode: ("it wrote to memory it does not have, at 0x000000[0-9a-f]{2}", "LIBRARY")
       for mode in ("crash-library", "crash-driver")},
    "crash-divide": ("it divided a number by zero", "the program itself"),
    "overflow": ("a thread's stack was full", "the program itself"),
}
# the library of the start-up test's "library-" runs: the test's own source
# built with a define, its entry point, and what its last call writes
TEST_LIBRARY = ("port_start_library.dll", "-DPORT_START_LIBRARY", "port_start_library_entry@12")
LAST_CALL = "the library's last call"
# the modes in which Ctrl+C is typed: the line of the output it waits for, and how many times
PRESSES = {
    "interrupt": ("waiting for Ctrl+C", 1),
    "interrupt-hang": ("waiting for Ctrl+C", 2),
    "interrupt-main": ("exit-time function waits for Ctrl+C", 1),
}
# what the start-up test's own checks (no mode) print about the C library
# DLL it is linked against, which each run names in HALO2_PORT_TEST_LIBRARY:
# ucrtbase.dll holds the start-up's abort setting (no fault reported to
# the system); msvcrt.dll has no such setting
LIBRARY_LINES = {
    "msvcrt": ["the C library: msvcrt.dll"],
    "ucrtbase": ["the C library: ucrtbase.dll", "ok ucrtbase.dll has _set_abort_behavior",
                 "ok ucrtbase.dll's abort reports no fault to the system",
                 "ok ucrtbase.dll's abort still writes its message"],
}
ARGUMENTS = ["first", "two words"]
# what the start reads of the environment: only the run's own reaches it
SETTINGS = ("HALO2_PORT_TEST_MODE", "HALO2_PORT_WINDOWS_SECONDS", "HALO2_PORT_WINDOWS_STACK_WORDS",
            "HALO2_PORT_WINDOWS_PLACES_FILE", "HALO2_PORT_WINDOWS_NEW_THREADS")


def crash_words_problems(errors, mode, library):
    """what is wrong with the crash report's last line"""
    lines = [line for line in errors.splitlines() if line.strip()]
    what, where = CRASH_WORDS[mode]
    crash = next((m for m in map(re.compile(r"^port windows: crash: exception (0x[0-9a-f]{8}) at (0x[0-9a-f]{8}) ").match,
                                 lines) if m), None)
    if not crash:
        return ["no crash line"]
    want = r"port windows: the program crashed: %s; in %s, exception %s at %s \(the line \"port windows: crash:\" further " \
           r"up has its callers\)" % (what, where.replace("LIBRARY", re.escape(library + ".dll")), *crash.groups())
    if not re.fullmatch(want, lines[-1]):
        return ["the last line is '%s'" % lines[-1]]
    return [] if errors.count("port windows: the program crashed: ") == 1 else ["the crash's words more than once"]


def check_thread_list(places, count, ended, before, main_error):
    """Return the problems in one thread list and the stack word counts on its valid lines.
    The caller supplies the words after the first count and the message
    for a missing or repeated main thread."""
    problems, bad, stack_sizes = [], [], []
    if not count or count != len(places) or ended is None or count != int(ended):
        problems.append("%d said before %s, %d lines, %s said after them" % (count, before, len(places), ended))
    for line in places:
        match = THREAD_LINE.match(line)
        if not match:
            bad.append(line)
        elif match.group(2):
            stack_sizes.append(match.group(2).count("0x"))
    if bad:
        problems.append("%d lines not in their form, the first: %s" % (len(bad), bad[0][:200]))
    # Count the marker even on malformed lines so a format error stands on its own.
    main_count = sum(" (the main thread) " in line for line in places)
    if main_count != 1:
        problems.append(main_error.format(main_count))
    return problems, stack_sizes


def thread_places_problems(lines, crash_main=None):
    """What is wrong with the threads' places a start-up test run
    wrote on its standard error (start_places.h, port_threads_places): the count
    before them, the lines and the count after them must agree, every
    line must have its form (THREAD_LINE), the main thread must be
    listed once, and no line may give more words than the count before
    them says. For a crash's list (crash_main: whether the main thread
    crashed) the line before them is the crash's, the crash line comes
    before it, once, and the first thread's line is the thread that
    crashed: at the crash line's address, the main thread or not as
    given, with stack words."""
    problems = []
    if crash_main is not None:
        crashes = [i for i, l in enumerate(lines) if l.startswith("port windows: crash: ")]
        heads_at = [i for i, l in enumerate(lines) if CRASH_THREADS_HEAD.match(l)]
        if len(crashes) != 1 or len(heads_at) != 1 or crashes[0] > heads_at[0]:
            return ["the threads' places at a crash: %d crash lines and %d lines before the places, not one each in "
                    "that order" % (len(crashes), len(heads_at))]
        if any(THREADS_HEAD.match(l) for l in lines):
            problems.append("the threads' places: the time limit's list as well as the crash's")
        first = lines[heads_at[0] + 1] if heads_at[0] + 1 < len(lines) else ""
        at, crash_at = THREAD_AT.match(first), output_checks.CRASH_AT.match(lines[crashes[0]])
        if not at or not crash_at or at.group(2) != crash_at.group(1):
            problems.append("the threads' places: the first line is not the thread that crashed, at the crash "
                            "line's address (%s)" % first[:120])
        elif bool(at.group(1)) != crash_main:
            problems.append("the threads' places: the thread that crashed is %sthe main thread"
                            % ("" if at.group(1) else "not "))
        elif "; stack words: 0x" not in first:
            problems.append("the threads' places: the thread that crashed has no stack words")
    heads = [m for m in ((THREADS_HEAD if crash_main is None else CRASH_THREADS_HEAD).match(l)
                         for l in lines) if m]
    ends = [m for m in (THREADS_END.match(l) for l in lines) if m]
    places = [l for l in lines if l.startswith("port windows: thread ")]
    if len(heads) != 1 or len(ends) != 1:
        return ["the threads' places: %d lines before them and %d after, not one each" % (len(heads), len(ends))]
    count, words = int(heads[0].group(1)), int(heads[0].group(2))
    wrong, stack_sizes = check_thread_list(places, count, ends[0].group(1), "them",
                                           "the main thread listed {} times, not once")
    problems.extend("the threads' places: " + problem for problem in wrong)
    many = sum(size > words for size in stack_sizes)
    if many:
        problems.append("the threads' places: %d lines give more than %d words" % (many, words))
    return problems


def new_thread_problems(lines, errors):
    """What is wrong with the lines a start-up test run wrote as its
    threads began and ended (start_watch.h, port_thread_seen; the "new-threads"
    run): every such line in its form, one "new thread" line a thread, the
    main thread's marked and the other's not, the word each thread said it
    keeps on its stack inside the stack its line gives, and the second
    thread's "ended thread" line after its "new thread" line."""
    problems, new, ended, said = [], {}, {}, {}
    for at, line in enumerate(errors):
        if line.startswith("port windows: new thread") or line.startswith("port windows: ended thread"):
            m, e = NEW_THREAD_LINE.match(line), ENDED_THREAD_LINE.match(line)
            if m:
                if m.group(1) in new:
                    problems.append("thread %s: two 'new thread' lines" % m.group(1))
                new[m.group(1)] = (at, bool(m.group(2)), int(m.group(3), 16), int(m.group(4), 16))
            elif e:
                ended[e.group(1)] = at
            else:
                problems.append("a thread's line not in its form: %s" % line[:200])
    for line in lines:
        m = NEW_THREAD_SAID.match(line)
        if m:
            said[m.group(1)] = (m.group(2), int(m.group(3), 16))
    if set(said) != {"main", "new"}:
        return problems + ["the test did not say both threads' ids and words: %s" % sorted(said)]
    for who, (tid, word) in sorted(said.items()):
        if tid not in new:
            problems.append("the %s thread %s: no 'new thread' line" % (who, tid))
            continue
        _, main, low, top = new[tid]
        if main != (who == "main"):
            problems.append("the %s thread %s: marked %s" % (who, tid, "the main thread" if main else "not the main"))
        if not low <= word < top:
            problems.append("the %s thread %s: its word 0x%08x outside its line's stack 0x%08x to 0x%08x"
                            % (who, tid, word, low, top))
    tid = said["new"][0]
    if tid not in ended:
        problems.append("the second thread %s: no 'ended thread' line" % tid)
    elif tid in new and ended[tid] < new[tid][0]:
        problems.append("the second thread %s: its 'ended thread' line before its 'new thread' line" % tid)
    main_count = sum(1 for thread in new.values() if thread[1])
    if main_count != 1:
        problems.append("%d lines marked the main thread, not one" % main_count)
    return problems


def request_places_problems(lines, requests):
    """Return problems in the thread lists that port_requests in start_watch.h
    writes on request. Each request must have one list in request order.
    The counts at the start and end must match the number of thread lines.
    Each line must match THREAD_LINE. Each list must include the main thread
    exactly once and contain the word the test leaves on the marked thread's stack."""
    problems, lists, now = [], [], None
    for line in lines:
        head = REQUEST_THREADS_HEAD.match(line)
        if head:
            now = {"request": int(head.group(1)), "said": int(head.group(2)), "places": [], "ended": None}
            lists.append(now)
        elif now is not None and line.startswith("port windows: thread "):
            now["places"].append(line)
        elif now is not None:
            end = THREADS_END.match(line)
            if end:
                now["ended"] = int(end.group(1))
                now = None
    numbers = [group["request"] for group in lists]
    if numbers != list(range(1, requests + 1)):
        return ["the threads' places on request: lists for requests %s, not 1 to %d" % (numbers, requests)]
    for group in lists:
        prefix = "request %d: " % group["request"]
        places = group["places"]
        wrong, _ = check_thread_list(places, group["said"], group["ended"], "the places", "the main thread not listed once")
        problems.extend(prefix + problem for problem in wrong)
        if not any(THREAD_MARK in line for line in places):
            problems.append(prefix + "no line holds the marked thread's word")
    return problems


def standstill_problems(lines):
    """Return problems in the thread reports from two requests during a standstill.
    Each request should list the main thread and the marked thread, both waiting
    in a DLL. The thread that asks should stay out of the report.
    This check counts both reports together. It requires four lines in the
    expected format, all in DLLs, with two marked as the main thread.
    It does not check thread IDs or which lines belong to each request."""
    said = [line for line in lines if line.startswith("port windows: at the standstill ")]
    whole = [m for m in map(STANDSTILL_LINE.match, said) if m and m.group(2).endswith(".dll")]
    if len(said) == len(whole) == 4 and sum(1 for m in whole if m.group(1)) == 2:
        return []
    return ["the threads' places at a standstill: not twice the main thread's and the marked one's: %s" % said]


def output_problems(lines, wanted, unwanted):
    """what is wrong with a run's own lines"""
    problems, at = ["failed: " + line[len("FAIL "):] for line in lines if line.startswith("FAIL ")], 0
    for want in wanted:
        if want in lines[at:]:
            at = lines.index(want, at) + 1
        else:
            problems.append("no line '%s'%s" % (want, " in its place" if want in lines else ""))
    return problems + ["the line '%s'" % line for line in unwanted if line in lines]


def first_caller_problems(output, errors):
    """Returns any problem with the first caller listed for a crash in a library.
    The test accepts an address 1 to 255 bytes past the start of the calling
    function. The program prints that function's address."""
    called = re.search(r"^called in (0x[0-9a-f]{8})$", output, re.M)
    first = next((m for m in map(FRAMES_LINE.match, errors.splitlines()) if m), None)
    if called and first and 0 < int(first.group(1), 16) - int(called.group(1), 16) < 0x100:
        return []
    return ["the first caller is %s, not in the function at %s" % (
        first and first.group(1), called and called.group(1))]


def error_problems(mode, errors, wanted, library):
    """what is wrong with a run's standard error"""
    lines, problems = errors.splitlines(), []
    for want in [wanted] if isinstance(wanted, str) else wanted or []:
        if isinstance(want, str):
            problems += ["no '%s' on the standard error" % want] * (want not in errors)
        elif not any(map(want.match, lines)):
            problems.append("no line like '%s' on the standard error" % want.pattern)

    def said(words):
        return errors.count(words)

    once = {"host-interrupt": "(port_host_interrupt)", "overflow": "port windows: crash: "}
    once.update(dict.fromkeys(CRASH_NO_PLACES, "port windows: crash: "))
    if mode in once and said(once[mode]) != 1:
        problems.append("'%s' %d times on the standard error, not once" % (once[mode], said(once[mode])))
    unwanted = list(CRASH_NO_PLACES.get(mode, ())) + [LAST_CALL]
    unwanted += ["still running"] if mode == "timed-return" else []
    unwanted += ["port windows: new thread", "port windows: ended thread"] if mode != "new-threads" else []
    problems += ["'%s' on the standard error" % words for words in unwanted if words in errors]

    if mode in ("timed-threads", "timed-words", "timed-crash"):
        problems += thread_places_problems(lines)
    if mode in CRASH_PLACES:
        problems += thread_places_problems(lines, CRASH_PLACES[mode])
    if mode in CRASH_WORDS:
        problems += crash_words_problems(errors, mode, library)
    if mode == "request":
        problems += request_places_problems(lines, 2)
    if mode == "standstill":
        problems += standstill_problems(lines)
    return problems


# ---------------------------------------------------------------------------
# The trace of calls

# The calls the program makes on its first thread before its own first one, which is the first constructor's getenv
# (TRACE_STOP): (the call, a pattern of its arguments, what it has to return, or None for anything), in this order and no
# others. Wine's DLLs make the program's arguments and environment as they load, so the trace shows whether the start asks
# for them, as Windows's need. What Windows then does with each is for a run on Windows.
TRACE_STOP = ("getenv", r'[0-9a-f]{8} "HALO2_PORT_TEST_VALUE"')
TRACE_BEGIN = [
    ("SetUnhandledExceptionFilter", r"[0-9a-f]{8}", None),
    # room on the stack for the report of a full one
    ("NtQueryVirtualMemory", r"ffffffff,[0-9a-f]{8},00000000,[0-9a-f]{8},0000001c,00000000", "00000000"),
    ("SetThreadStackGuarantee", r"[0-9a-f]{8}", "00000001"),
    ("NtQueryVirtualMemory", r"ffffffff,[0-9a-f]{4}4000,00000000,[0-9a-f]{8},0000001c,00000000", "00000000"),
    ("VirtualProtectEx", r"ffffffff,[0-9a-f]{4}4000,00001000,00000104,[0-9a-f]{8}", "00000001"),
    # the timer's period of 1 ms, also while the window is hidden, which an older Windows does not know
    ("timeBeginPeriod", r"00000001", "00000000"),
    ("LoadLibraryA", r'[0-9a-f]{8} "kernel32.dll"', None),
    ("GetProcAddress", r'[0-9a-f]{8},[0-9a-f]{8} "SetProcessInformation"', None),
    ("SetProcessInformation", r"ffffffff,00000004,[0-9a-f]{8},0000000c", None),
    # no window comes up for a drive that is not ready: the lowest bit
    ("GetErrorMode", r"", None),
    ("SetErrorMode", r"0000000[13579bdf]", None),
]
# the arguments, with no patterns of file names expanded; ucrtbase.dll makes them only when it is asked, and is told first
# not to report an abort to the system
TRACE_ARGUMENTS = {
    "msvcrt": [
        ("__set_app_type", r"00000001", None),
        ("__getmainargs", r"[0-9a-f]{8},[0-9a-f]{8},[0-9a-f]{8},00000000,[0-9a-f]{8}", "00000000"),
    ],
    "ucrtbase": [
        ("_set_app_type", r"00000001", None),
        ("_set_abort_behavior", r"00000000,00000002", None),
        ("_configure_narrow_argv", r"00000001", "00000000"),
        ("_initialize_narrow_environment", r"", "00000000"),
        ("__p___argc", r"", None),
        ("__p___argv", r"", None),
        ("__p__environ", r"", None),
    ],
}
TRACE_END = [
    # Ctrl+C is answered before any constructor runs
    ("SetConsoleCtrlHandler", r"[0-9a-f]{8},00000001", "00000001"),
    # the program's folder, for the file that a crash's last line names
    ("memcpy", r"[0-9a-f]{8},[0-9a-f]{8},[0-9a-f]{8}", None),
    ("_access", r'[0-9a-f]{8} "[^"]*make-report\.cmd",00000000', "ffffffff"),
    # the start's settings, none of them set here
    ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_NEW_THREADS"', "00000000"),
    ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_SECONDS"', "00000000"),
    ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_STACK_WORDS"', "00000000"),
    ("getenv", r'[0-9a-f]{8} "HALO2_PORT_WINDOWS_PLACES_FILE"', "00000000"),
]
TRACE = {library: TRACE_BEGIN + own + TRACE_END for library, own in TRACE_ARGUMENTS.items()}
# a line of Wine's trace: a call, and its return
TRACE_CALL_RE = re.compile(r"^([0-9a-f]{4}):Call [\w.-]+\.(\w+)\((.*)\) ret=([0-9a-f]{8})$")
TRACE_RET_RE = re.compile(r"^([0-9a-f]{4}):Ret  [\w.-]+\.(\w+)\(\) retval=([0-9a-f]{8}) ret=([0-9a-f]{8})$")


# The first offset is from the start of the file, the others from the PE signature.
PE_HEADER_POINTER = 0x3c
PE_IMAGE_BASE = 0x34
PE_SIZE_OF_IMAGE = 0x50


def image_span(exe):
    """a 32-bit Windows image's load address and size, from its PE header"""
    data = pathlib.Path(exe).read_bytes()

    def read_u32(offset):
        """Read a little-endian 32-bit field at a file offset."""
        return int.from_bytes(data[offset:offset + 4], "little")

    pe = read_u32(PE_HEADER_POINTER)
    return read_u32(pe + PE_IMAGE_BASE), read_u32(pe + PE_SIZE_OF_IMAGE)


def traced_calls(text, exe):
    """the calls an image makes into DLLs on the first thread that makes
    one, in Wine's trace of calls (WINEDEBUG=+relay): [name, arguments,
    returned value or None, return address], in order. A call counts as
    the image's when its return address is inside the image."""
    base, size = image_span(exe)
    calls, thread = [], None
    for line in text.splitlines():
        m = TRACE_CALL_RE.match(line)
        if m:
            if not base <= int(m.group(4), 16) < base + size or (thread is not None and m.group(1) != thread):
                continue
            thread = m.group(1)
            calls.append([m.group(2), m.group(3), None, m.group(4)])
            continue
        m = TRACE_RET_RE.match(line)
        if m and m.group(1) == thread:
            for call in reversed(calls):
                if call[0] == m.group(2) and call[3] == m.group(4) and call[2] is None:
                    call[2] = m.group(3)
                    break
    return calls


def start_trace_problems(calls, library):
    """what differs between the image's traced calls before the program's
    own first one and TRACE[library]"""
    stop_name, stop_args = TRACE_STOP
    ends = [i for i, c in enumerate(calls) if c[0] == stop_name and re.fullmatch(stop_args, c[1])]
    if not ends:
        return ["the program's own first call (%s of HALO2_PORT_TEST_VALUE) is not in the trace" % stop_name]
    seen, want = calls[:ends[0]], TRACE[library]
    problems = []
    for i in range(max(len(seen), len(want))):
        if i >= len(seen):
            problems.append("no call %s where the start-up's call %d should be" % (want[i][0], i + 1))
        elif i >= len(want):
            problems.append("an extra call %s(%s)" % (seen[i][0], seen[i][1]))
        elif seen[i][0] != want[i][0] or not re.fullmatch(want[i][1], seen[i][1]) or \
                (want[i][2] is not None and seen[i][2] != want[i][2]):
            problems.append("call %d is %s(%s) returning %s, not %s with %s returning %s"
                            % (i + 1, seen[i][0], seen[i][1], seen[i][2], want[i][0], want[i][1] or "nothing",
                               want[i][2] or "anything"))
    return problems


# ---------------------------------------------------------------------------
# Started as a player does

# Test how launch_windows.c handles each way a player starts the program.
# Each run gets a copy of the test program in its own folder.
# Each row gives the description, executable name, whether play.cmd is
# beside it, settings, whether it has its own text window, test mode and
# expected outcome.
#
# "game" enters the game directly. "player" shows the launcher's greeting
# and runs the game. Four other outcomes show the greeting and keep the
# window open until the player presses Enter.
# "told" reports a failure. "advised" reports something the player can
# improve after a successful run. "stopped" follows a Ctrl+C that ends
# the game. "left" follows a Ctrl+C at the question whether to start with
# files that are not in order (ALONE_QUESTION): the game must not start.
# For "other build", the test expects status 2, no launcher greeting and
# no keys typed.
ALONE_WAIT = "Press Enter to close this window."
ALONE_SAYS = "Halo 2, the native port."
ALONE_PLACE = "its folder"  # a setting's value: the folder the copy is in
ALONE_GAME = "has all the controls"  # the last words before the game
ALONE_QUESTION = "To put it right first, close this window."  # whether to start with files that are not in order
# each outcome's exit status, whether the launcher greets the player, and how many keys the test types
AloneEnd = collections.namedtuple("AloneEnd", "status greets keys")
ALONE_ENDS = {"game": AloneEnd(0, False, 0), "player": AloneEnd(0, True, 0), "told": AloneEnd(1, True, 1),
              "advised": AloneEnd(0, True, 1), "stopped": AloneEnd(0, True, 2), "left": AloneEnd(1, True, 3),
              "other build": AloneEnd(2, False, 0)}
# a line of the game's log for each thing that a player can have better: any one of them keeps the window
ALONE_ADVICE = [
    ("a game without sound", "sound: windows output: no sound device now, silence until one opens."),
    ("a game without music", "sound: music: a stand-in does not take the game's music, the music is silent. Install another"),
    ("a game that the processor drew", "graphics: Vulkan backend off: a stand-in's"),
    ("a map cut short", "port link: game data: a stand-in's shared.map is cut short"),
    ("a map pack that is not whole", "port runtime: map packs: fault: pack 1: a stand-in's"),
    ("a full disk", "port runtime: drives: the disk of a stand-in's folder is full: the profile could not be written."),
    ("a slip in the settings file", "port runtime: settings: a stand-in's settings.txt, line 3: no setting has this name"),
    ("a file of keys that is not there",
     "port window: map: the file a stand-in's keys.txt cannot be read, so its keys do not count."),
]
ALONE_RUNS = [
    ("beside play.cmd", "image-test.exe", True, {}, False, "play-fine", "player"),
    ("beside play.cmd, by the name a player has it under", "Halo2-Port.exe", True, {}, False, "play-fine", "player"),
    ("in capitals", "IMAGE-TEST.EXE", True, {}, False, "play-fine", "player"),
    ("by a double click", "halo2-port.exe", False, {}, True, "play-fine", "player"),
    ("by a double click, a folder for the saves set", "halo2-port.exe", True, {"HALO2_PORT_ROOT": ALONE_PLACE}, True, "play-fine", "player"),
    ("by a double click, and a crash", "halo2-port.exe", True, {}, True, "play-crash", "told"),
    *(("by a double click, and " + what, "halo2-port.exe", True, {"HALO2_PORT_TEST_LINE": line}, True, "play-line", "advised")
      for what, line in ALONE_ADVICE),
    ("by a double click, and a game that closed itself", "halo2-port.exe", True, {}, True, "play-addresses", "advised"),
    ("by a double click, and ended by Ctrl+C", "halo2-port.exe", True, {}, True, "play-wait", "stopped"),
    ("by a double click, and left by Ctrl+C with files that are not in order", "halo2-port.exe", True, {}, True, "play-question", "left"),
    ("with the player's copy set", "image-test.exe", True, {"HALO2_PORT_DRIVE_D": ALONE_PLACE}, False, "play-fine", "game"),
    ("with a drives folder set", "image-test.exe", True, {"HALO2_PORT_ROOT": ALONE_PLACE}, False, "play-fine", "game"),
    ("with the window set", "image-test.exe", True, {"HALO2_PORT_WINDOW": "1"}, True, "play-fine", "game"),
    ("by another program, no play.cmd", "image-test.exe", False, {}, False, "play-fine", "game"),
    ("another program by a double click", "check-test.exe", True, {}, True, "play-fine", "game"),
    ("by another build's play.cmd", "halo2-port.exe", True, {"HALO2_PORT_START_FILE": "port build: another"}, False, "play-fine",
     "other build"),
]
# The runs of the same program behind play.cmd (port/runtime/windows/play.cmd), by Wine's command interpreter. Each row
# has: the start, the mode, the status the program is to end with (0 where the mode has its own), play.cmd's own status,
# the words it must say, the words it must not say, whether a crash is in log.txt afterwards, and whether log-before.txt
# must hold one.
# The rows up to a None or PLAY_BARE run one after another in one folder, the rows after it in the next. The folders run
# side by side.
# After PLAY_BARE the program has no launch_windows.c in it. Its status is then that of a program that Windows did not let
# begin, or of an older one.
# Before the row of PLAY_CLOSED the folder is made as a player leaves it who closed the text window while it told them
# what is wrong with their files. That log is no game's, and the crash's log stays.
# Before the row of PLAY_HELD another program opens log-before.txt for a second.
PLAY_HELP = "To ask for help, "
PLAY_STOPPED = "The game had shown no new picture for a while"
PLAY_CLOSED = "closed while it spoke"
PLAY_HELD = "while a reader has the log before it open"
PLAY_BARE = "bare"
PLAY_LOOK = "port start: this start got as far as the look at your copy of the game"
PLAY_RUNS = [
    ("a first game", "play-fine", 0, 0, ["Close the game's window to end", "not this text window", "The game ended by itself."],
     [PLAY_HELP, "the program crashed", "ended with status", "had no sound", "settings file", "Something was wrong"], False, False),
    ("a crash", "play-crash", 0, 1, ["The game stopped at a fault: the end of", "port windows: the program crashed: ",
                                     "in the program itself, exception 0xc0000005", PLAY_HELP], ["ended by itself"], True, False),
    ("a start after the crash", "play-fine", 0, 0, ["The game ended by itself."], [PLAY_HELP, "the program crashed"], False, True),
    ("a game that could be better", "play-advice", 0, 0, [
        "What is wrong with the folder of the game's files:", "shared.map is cut short",
        "What is wrong with your map packs:", "pack 1: a stand-in's, by the look", "pack 1: a stand-in's, by the game",
        "Something was wrong with a disk or a folder", "The game had no sound as it ended.", "What the game could not use of your settings file, settings.txt:",
        "line 3: no setting has this name", "What it could not use of your own keys in that file:", "\"keybord\" is left out",
        "What was wrong with your file of keys:", "keys.txt cannot be read", "The game ended by itself."],
     [PLAY_HELP, "no key is left", "2 found with 3 maps"], False, False),
    ("a game that closed itself", "play-addresses", 0, 0, ["The game closed itself"], ["ended by its window's close", PLAY_HELP],
     False, False),
    ("a game whose pictures stopped, ended in the Task Manager", "play-standstill", 1, 1, [PLAY_STOPPED, PLAY_HELP], ["may say why"],
     False, False),
    ("a game whose pictures stopped, ended by its text window's Ctrl+C", "play-standstill", CONSOLE_EVENT_STATUS, 1, [PLAY_STOPPED, PLAY_HELP],
     ["by Ctrl+C"], False, False),
    ("a game whose pictures stopped, closed as Windows offered it", "play-standstill", NO_ANSWER_STATUS, 1, [PLAY_STOPPED, PLAY_HELP], ["Windows ended"],
     False, False),
    ("a window that did not answer, closed as Windows offered it before the log had a word of it", "play-status", NO_ANSWER_STATUS, 1, [
        "its window had not answered for some seconds.", "Wait 15 seconds the next time", PLAY_HELP], [PLAY_STOPPED], False, False),
    ("a second crash", "play-crash", 0, 1, ["port windows: the program crashed: "], [], True, False),
    ("a start that was " + PLAY_CLOSED, "play-fine", 0, 0, ["The game ended by itself."], [], False, True),
    ("a third crash", "play-crash", 0, 1, ["port windows: the program crashed: "], [], True, False),
    ("a start " + PLAY_HELD, "play-fine", 0, 0, ["The game ended by itself."], [], False, True),
    None,
    ("no fixed place", "play-refused", 0, 1, ["The game cannot run on this PC as it is now:",
                                              "port runtime: a place of the test's is taken", PLAY_HELP], ["may say why"], False, False),
    ("a fault with no report", "play-status", 0xc0000005, 1, ["status 0xc0000005:\nit stopped at a fault that its own report did not catch",
                                                              "check-pc.exe", PLAY_HELP], ["may say why"], False, False),
    ("a damaged heap", "play-status", 0xc0000374, 1, ["its memory was damaged"], [], False, False),
    None,
    ("a library that stops the program", "play-status", 0xc0000409, 1, ["the graphics card's driver"], [], False, False),
    ("another status", "play-status", 77, 1, ["The game ended with status 77: the end of", PLAY_HELP], ["Windows ended"], False, False),
    ("the window's close", "play-status", CONSOLE_EVENT_STATUS, 0, ["ended by its window's close"], [PLAY_HELP], False, False),
    None,
    ("a crash with make-report.cmd beside the program", "play-crash", 0, 1, [
        "has its callers). For help send report.txt, which make-report.cmd beside the program makes"], [], True, False),
    PLAY_BARE,
    ("a library missing", "play-status", 0xc0000135, 0xc0000135, ["A library of Windows that the game's program needs is missing",
                                                                  "check-pc.exe"], [], False, False),
    ("an older Windows", "play-status", 0xc0000139, 0xc0000139, ["This Windows is older than"], [], False, False),
    ("a library that does not start", "play-status", 0xc0000142, 0xc0000142, ["needs could not start"], [], False, False),
    None,
    ("a start that is not allowed", "play-status", 0xc0000022, 0xc0000022, ["did not let the game's program run", "31 in by-hand.txt",
                                                                                "what to compare first"], [], False, False),
    ("a start refused", "play-status", 5, 5, ["did not let the game's program run"], [], False, False),
    ("an older program", "play-refused", 0, 2, ["is not the one of this file's"], [], False, False),
    ("another status of Windows's", "play-status", 193, 193, ["Windows did not start the game's program", "(status 193)"], [], False, False),
]
# the helper that runs a Windows program of the port's for a set time
# (windows/run_program.py), with the start-up test as the program, side by
# side: (what it is, the mode, by a start file, how long it may run, the
# seconds each request to end gets, what it takes to end it, the program's
# status, words its output must have). The first two are programs of one
# name at one time: the second is asked to close and the first is not. The
# last has an exit-time function that hangs: it must be named as left
# unless the start-up's 15 s run out while the helper asks and waits
RUNNER = "windows/run_program.py"
RUNNER_RUNS = [
    ("a program of the same name beside it", "window-short", False, 600, 120, "itself", 21, ["ok the window is open"]),
    ("the window's close", "window-open", False, 3, 120, "window", CONSOLE_EVENT_STATUS, ["the window is asked to close"]),
    ("the window's close, by a start file", "window-open", True, 3, 120, "window", CONSOLE_EVENT_STATUS, ["the window is asked to close"]),
    ("a window that does not answer", "window-deaf", False, 2, 20, "interrupt", CONSOLE_EVENT_STATUS,
     ["the window is asked to close", "port windows: Ctrl+C"]),
    ("a program that does not end", "window-stuck", False, 2, 1, "left", None,
     ["port windows: Ctrl+C", "exit-time function begins and does not finish"]),
]
# The status as a Windows parent reads it: a batch file starts the program in this mode and prints what the shell got, which
# has to be the whole of the status, as a signed number.
SHELL_MODE = "break"


def wide_lines():
    """the lines of the start's own words that a text window of 80 letters would break (an end at the 80th letter counts: the
    window goes to the next line by itself, and then once more)"""
    source = (tools.ROOT / "port/runtime/launch_windows.c").read_text()
    words = re.sub(r'\\n"\s*"', "\\\\n", source)
    return [line for text in re.findall(r'"((?:[^"\\\n]|\\.)*)"', words) for line in text.replace('\\"', '"').split("\\n") if len(line) > 79]


def without_port_settings(env):
    """Copy the Wine environment so each launch can set its own HALO2_PORT_ values."""
    return {key: value for key, value in env.items() if not key.startswith("HALO2_PORT_")}


def start_file_problems(launching, bare, library, wine, env):
    """Runs play.cmd for each row of PLAY_RUNS, with the start-up test as
    the game's program. Returns (each run's name with what was wrong with it,
    the log's text). One command file makes all the runs of a folder.
    LAUNCHING is the program with launch_windows.c in it, BARE the one without."""
    start = (tools.ROOT / "port" / "runtime" / "windows" / "play.cmd").read_bytes().replace(b"\n", b"\r\n")
    run_env = without_port_settings(env)
    run_env.update(HALO2_PORT_TEST_LIBRARY=library, LC_ALL="C.UTF-8")
    groups, exe = [(launching, [])], launching
    for one in PLAY_RUNS:
        exe = bare if one == PLAY_BARE else exe
        if one in (None, PLAY_BARE):
            groups.append((exe, []))
        else:
            groups[-1][1].append(one)

    def play(number, group):
        exe, group = group
        top = exe.parent / ("%s.play-%d" % (exe.stem, number))
        folder = top / "play (1) x86"
        shutil.rmtree(top, ignore_errors=True)
        (top / "data" / "maps").mkdir(parents=True)
        folder.mkdir()
        (folder / "play.cmd").write_bytes(start)
        shutil.copyfile(exe, folder / "halo2-port.exe")
        if "make-report.cmd" in group[0][0]:
            (folder / "make-report.cmd").write_bytes(b"@rem the test's\r\n")
        lines = ["@echo off", "cd /d \"%~dp0" + folder.name + "\""]
        for at, (name, mode, ends, _, _, _, _, _) in enumerate(group):
            if name.endswith(PLAY_CLOSED):
                # the start before it moved the crash's log aside, looked at
                # the player's files, spoke, and was closed
                (top / "look.txt").write_bytes((PLAY_LOOK + "\nport link: game data: a stand-in's\n").encode())
                lines += ["move /y log.txt log-before.txt > nul", "copy /y ..\\look.txt log.txt > nul"]
            if name.endswith(PLAY_HELD):
                # (for a second; the crash's log has to take that one's place all the same)
                lines += ["start /b cmd /c \"ping -n 2 127.0.0.1 < log-before.txt > nul\""]
            lines += ["set HALO2_PORT_TEST_MODE=" + mode, "set HALO2_PORT_TEST_STATUS=%d" % (ends - (1 << 32) if ends >> 31 else ends),
                      "cmd /c play.cmd \"%%~dp0data\" < nul > ..\\screen-%d.txt 2>&1" % at,
                      "(echo status %%errorlevel%%)> ..\\status-%d.txt" % at,
                      "if exist log.txt copy log.txt ..\\log-%d.txt > nul" % at,
                      "if exist log-before.txt copy log-before.txt ..\\before-%d.txt > nul" % at]
        (top / "all.cmd").write_bytes(("\r\n".join(lines) + "\r\n").encode("ascii"))
        said, results = [], []
        tools.run_under_wine([wine, "cmd", "/c", tools.windows_path(top / "all.cmd")], said, top / "all.out", env=run_env,
                             timeout=3000)

        def text(name):
            return (top / name).read_text(errors="replace").replace("\r", "") if (top / name).exists() else ""

        for at, (name, mode, _, status, has, has_not, crash, crash_before) in enumerate(group):
            screen, ended = text("screen-%d.txt" % at), re.search(r"status (-?\d+)", text("status-%d.txt" % at))
            wrong = [] if ended and int(ended.group(1)) & 0xffffffff == status else \
                ["%s, not status 0x%x" % (ended.group(0) if ended else "no status", status)]
            wrong += ["no '%s'" % words for words in has if words not in screen]
            wrong += ["it says '%s'" % words for words in has_not if words in screen]
            for log, where, want in (("log-%d.txt", "log.txt", crash), ("before-%d.txt", "log-before.txt", crash_before)):
                kept = "port windows: the program crashed: " in text(log % at)
                if kept != want and (want or where == "log.txt"):
                    wrong.append("the crash is %s %s" % ("in" if kept else "not in", where))
            said.append("$ (under Wine) play.cmd, %s\n%s" % (name, screen))
            results.append((name, wrong))
        shutil.rmtree(top)
        return results, said

    with concurrent.futures.ThreadPoolExecutor(len(groups)) as pool:
        played = list(pool.map(play, range(len(groups)), groups))
    return [one for results, _ in played for one in results], "\n".join(line for _, said in played for line in said)


def second_start_problems(exe, library, wine, env):
    """Checks what happens when a second game starts from the same folder.
    The second game must explain why it stops and exit with status 1.
    The first must report that it ends by itself and exit with status 0.
    Returns the list of problems and the text of the test log."""
    folder = exe.parent / (exe.stem + ".second")
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir()
    shutil.copyfile(exe, folder / "halo2-port.exe")
    run_env = without_port_settings(env)
    run_env.update(HALO2_PORT_TEST_LIBRARY=library, HALO2_PORT_START_FILE="port build: ", HALO2_PORT_TEST_MODE="play-wait")
    command, log = [wine, str(folder / "halo2-port.exe")], []
    with open(folder / "first.out", "wb") as out:
        first = subprocess.Popen(command, cwd=folder, env=run_env, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
        # (the launcher creates output.txt for the file check before the game starts)
        end = time.monotonic() + 60
        while not (folder / "output.txt").exists() and time.monotonic() < end:
            time.sleep(0.05)
        second = subprocess.run(command, cwd=folder, env=run_env, stdin=subprocess.DEVNULL, capture_output=True, timeout=120)
        (folder / "go").touch()
        first_status = first.wait(120)
    said, first_said = second.stdout.decode(errors="replace"), (folder / "first.out").read_text(errors="replace")
    log.append("$ (under Wine) a second start\n%s\n%s" % (said, first_said))
    wrong = [] if (first_status, second.returncode) == (0, 1) else ["status %s and %s, not 0 and 1" % (first_status, second.returncode)]
    if "A game started from this folder still runs, on this PC or on another one" not in said:
        wrong.append("the second start does not say why it ends")
    if "The game ended by itself." not in first_said:
        wrong.append("the first game did not end by itself")
    if not wrong:
        shutil.rmtree(folder)
    return wrong, "\n".join(log)


def runner_problems(exe, library, env):
    """Lets run_program.py start and end this program for each row of
    RUNNER_RUNS. Returns (each run's name with what was wrong with it, the
    log's text)."""
    spec = importlib.util.spec_from_file_location("port_run_program", tools.ROOT / "port" / "runtime" / RUNNER)
    runner = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(runner)
    # (its own commands under Wine take long on a busy PC, and the program's own time limit is to come after them)
    runner.PATIENCE, runner.LIMIT_AFTER = 120, 600
    run_env = without_port_settings(env)
    said = []

    def running(number):
        """whether the process is there and has not ended (one that has, and
        nobody asked for its status yet, has no command line)"""
        try:
            return bool(pathlib.Path("/proc/%d/cmdline" % number).read_bytes())
        except OSError:
            return False

    def one(number, name, mode, by_file, seconds, patience, how, status, has):
        # names a start file must hold whole (Wine's %~dp0, which play.cmd
        # asks for its own folder, loses a "%")
        folder = exe.parent / ("%s.run (%d) %s" % (exe.stem, number, "x86" if by_file else "100%"))
        shutil.rmtree(folder, ignore_errors=True)
        folder.mkdir()
        program = pathlib.Path(shutil.copyfile(exe, folder / exe.name))
        if by_file:
            program = folder / "play.cmd"
            program.write_bytes(b'@echo off\r\n"%%~dp0%s"\r\n' % exe.name.encode())
        # a start file as a person names one: by its name in the run's folder
        named, place = (program.name, folder) if by_file else (program, None)
        begun = time.monotonic()
        result = runner.run([named, "two words"], seconds, folder / "out", place, patience=patience, environment=run_env,
                            settings={"HALO2_PORT_TEST_MODE": mode, "HALO2_PORT_TEST_LIBRARY": library})
        text = (folder / "out" / "output.txt").read_text(errors="replace")
        end = time.monotonic() + 60
        while result.left and not all(words in text for words in has) and time.monotonic() < end:
            time.sleep(0.2)         # one that is left comes to its last words later
            text = (folder / "out" / "output.txt").read_text(errors="replace")
        said.append("$ (under Wine) run_program.py, %s: %s\n%s" % (name, result, text))
        if how == "left" and not result.left and time.monotonic() - begun - result.seconds > 15:
            # on a busy host the asking and waiting took longer than the start-up gives a program that hangs
            how, status = "interrupt", CONSOLE_EVENT_STATUS
        wrong = [] if (result.how, result.status) == (how, status) else ["ended by %s, status %s" % result[:2]]
        wrong += ["no '%s'" % words for words in has if words not in text]
        if how == "itself" and "asked to close" in text:
            wrong.append("it was asked to close with the other one")
        if bool(result.left) != (how == "left"):
            wrong.append("left: %s" % result.left)
        # the start-up's own time limit ends what was left
        end = time.monotonic() + 600
        while any(running(number) for number, _ in result.left) and time.monotonic() < end:
            time.sleep(0.2)
        if time.monotonic() >= end:
            wrong.append("what was left did not end")
        else:
            shutil.rmtree(folder)
        return name, wrong

    with concurrent.futures.ThreadPoolExecutor(len(RUNNER_RUNS)) as pool:
        results = [f.result() for f in [pool.submit(one, n, *run) for n, run in enumerate(RUNNER_RUNS)]]
    return results, "\n".join(said)


# ---------------------------------------------------------------------------

class StartProgram:
    """One of the four programs and all its runs."""

    def __init__(self, build, obj, variant, library):
        self.build, self.obj, self.library = build, obj, library
        self.uses_c_main_name = not variant
        self.program = build.link([obj, build.start["start"], build.start[library]],
                                  build.out / ("start_test%s_%s.exe" % (variant, library)), library=library)
        self.stem = self.program.stem
        self.env = {name: value for name, value in build.env.items() if name not in SETTINGS}
        self.env.update(HALO2_PORT_TEST_VALUE="start", HALO2_PORT_TEST_LIBRARY=library)

    def run(self):
        """Runs this start-up program's tests and returns their results in one Part. Runs the modes two at a time."""
        self.part = tools.Part()
        self.part.programs = 1
        with concurrent.futures.ThreadPoolExecutor(2) as pool:
            for (mode, *_), problems in zip(RUNS, pool.map(lambda one: self.run_mode(*one), RUNS)):
                self.record(mode or "checks", problems)
            self.run_trace()
        if self.uses_c_main_name:
            self.run_launched()
            self.record_each("by run_program.py", *runner_problems(self.program, self.library, self.build.env))
        self.record("shell", self.run_shell())
        return self.part

    def run_launched(self):
        """the program with a player's start in it, in every way a player starts it"""
        build = self.build
        self.launching = build.link([self.obj, build.start["start"], build.start[self.library], *build.launch_files(self.library)],
                                    build.out / ("start_launch_%s.exe" % self.library), library=self.library)
        with concurrent.futures.ThreadPoolExecutor(2) as pool:
            for (what, *_), problems in zip(ALONE_RUNS, pool.map(self.run_alone, range(len(ALONE_RUNS)))):
                self.record("started " + what, problems)
        problems, said = second_start_problems(self.launching, self.library, build.wine, build.env)
        self.part.log.append(said)
        self.record("a second start", problems)
        self.record_each("behind play.cmd", *start_file_problems(self.launching, self.program, self.library, build.wine, build.env))

    def record_each(self, where, runs, said):
        self.part.log.append(said)
        for what, problems in runs:
            self.record("%s, %s" % (where, what), problems)

    def record(self, what, problems):
        name = "the start-up, %s, %s" % (self.stem, what)
        self.part.runs += 1
        self.part.wrong_runs += [name] * bool(problems)
        if problems:
            self.part.say("  FAIL %s: %s" % (name, "; ".join(problems)), True)

    def start(self, command, out_path, env, presses=None, **keys):
        """Runs a command under Wine to its end. Returns (the output, the standard error, the status, how many keys were
        typed). presses: the line to wait for and how many times a key is typed then; keys: which one and when
        (run_under_wine_terminal)"""
        if presses:
            output, code, typed = tools.run_under_wine_terminal(command, self.part.log, out_path, *presses, env=env, **keys)
        else:
            (output, code), typed = tools.run_under_wine(command, self.part.log, out_path, env=env, timeout=600), 0
        return output, pathlib.Path(str(out_path) + ".err").read_text(errors="replace").replace("\r", ""), code, typed

    def run_mode(self, mode, extra, status, wanted, unwanted, wanted_errors):
        env = dict(self.env, **extra)
        if mode:
            env["HALO2_PORT_TEST_MODE"] = mode
        if env.get("HALO2_PORT_WINDOWS_PLACES_FILE") == "REQUEST":
            request = self.build.out / (self.stem + ".request")
            request.unlink(missing_ok=True)
            env["HALO2_PORT_WINDOWS_PLACES_FILE"] = "Z:" + str(request)
        presses = PRESSES.get(mode)
        output, errors, code, typed = self.start([self.build.wine, str(self.program)] + ARGUMENTS,
                                                 self.build.out / ("%s.%s.out" % (self.stem, mode or "checks")), env, presses)
        lines = output.splitlines()
        problems = ["exit %s, not %d" % (code, status & 0xff)] * (code != status & 0xff)   # (Linux sees the lowest byte)
        problems += ["Ctrl+C typed %d times, not %d" % (typed, presses[1])] if presses and typed != presses[1] else []
        problems += output_problems(lines, wanted, unwanted) + error_problems(mode, errors, wanted_errors, self.library)
        if not mode:
            problems += ["no line '%s'" % line for line in LIBRARY_LINES[self.library] if line not in lines]
        if mode == "new-threads":
            problems += new_thread_problems(lines, errors.splitlines())
        if mode == "crash-driver":
            problems += first_caller_problems(output, errors)
        return problems

    def run_trace(self):
        """The checks once more under Wine's trace of calls into its DLLs. The trace is large; the calls are kept."""
        out_path, log = self.build.out / (self.stem + ".trace.out"), []
        output, code = tools.run_under_wine([self.build.wine, str(self.program)] + ARGUMENTS, log, out_path,
                                            env=dict(self.env, WINEDEBUG="-all,+relay"), timeout=600)
        errors = pathlib.Path(str(out_path) + ".err")
        calls = traced_calls(errors.read_text(errors="replace").replace("\r", ""), self.program)
        errors.write_text("(Wine's trace of calls; the program's own are in %s.trace.calls)\n" % self.stem)
        (self.build.out / (self.stem + ".trace.calls")).write_text("".join("%s(%s) = %s from %s\n" % tuple(call) for call in calls))
        if not calls:
            self.part.say("  NOTE the start-up, %s, trace: Wine's trace of calls (WINEDEBUG=+relay) gave no call of the "
                          "program's here; the start-up's calls are not checked" % self.stem)
            return
        self.record("trace", ["exit %s, not 7" % code] * (code != 7) + output_problems(output.splitlines(), [], []) +
                    start_trace_problems(calls, self.library))

    def run_alone(self, number):
        what, name, start_file, settings, alone, mode, comes = ALONE_RUNS[number]
        folder = self.build.out / ("%s.alone-%d" % (self.launching.stem, number))
        folder.mkdir()
        shutil.copyfile(self.launching, folder / name)
        if start_file:
            (folder / "play.cmd").write_text("@rem a stand-in\r\n")
        env = without_port_settings(self.build.env)
        env.update({setting: "Z:%s" % folder if value == ALONE_PLACE else value for setting, value in settings.items()},
                   HALO2_PORT_TEST_MODE=mode)
        presses, keys = ((ALONE_WAIT, 1), {"key": b"\r"}) if alone else (None, {})
        if comes == "stopped":
            presses, keys = (ALONE_GAME, 1), {"key": b"\x03", "then": [(ALONE_WAIT, b"\r")], "delay": 1}
        if comes == "left":
            # (Windows ends the question at Ctrl+C. Wine waits for Enter all the same, and then the game must not start either)
            presses, keys = (ALONE_QUESTION, 1), {"key": b"\x03", "then": [(ALONE_QUESTION, b"\r"), (ALONE_WAIT, b"\r")], "delay": 1}
        output, _, code, typed = self.start([self.build.wine, str(folder / name)], folder / "run.out", env, presses, **keys)
        end = ALONE_ENDS[comes]
        problems = ["exit %s, not %d" % (code, end.status)] * (code != end.status)
        if (ALONE_SAYS in output) != end.greets:
            problems.append("it %s a player's start" % ("is" if ALONE_SAYS in output else "is not"))
        problems += ["the game starts all the same"] * (comes == "left" and ALONE_GAME in output)
        problems += ["%d keys typed" % typed] * (typed != end.keys)
        return problems

    def run_shell(self):
        batch = self.build.out / (self.stem + ".status.bat")
        words = " ".join('"%s"' % word if " " in word else word for word in ARGUMENTS)
        batch.write_bytes(('@echo off\r\ncd /d "%%~dp0"\r\n%s %s\r\necho status %%errorlevel%%\r\n'
                           % (self.program.name, words)).encode())
        output, errors, _, _ = self.start([self.build.wine, "cmd", "/c", tools.windows_path(batch)],
                                          self.build.out / (self.stem + ".shell.out"),
                                          dict(self.env, HALO2_PORT_TEST_MODE=SHELL_MODE))
        problems = [] if SHELL_LINE in output.splitlines() else [
            "no line '%s' from the shell (%s)" % (SHELL_LINE, ", ".join(
                line for line in output.splitlines() if line.startswith("status")) or "no status line")]
        if "port windows: Ctrl+Break; the program ends through exit" not in errors:
            problems.append("no handler's line on the standard error")
        return problems


def programs(build, part):
    """Builds and returns the four programs. What does not build is said in the part, and so is each line of
    launch_windows.c that is too wide for a text window. The library of the "library-" runs lies beside them."""
    made = []
    for line in wide_lines():
        part.say("  FAIL the start-up, launch_windows.c: too wide for a text window: %s" % line, True)
    try:
        library, _, entry = TEST_LIBRARY
        build.link_dll(build.start_library, build.out / library, entry, libraries=build.system)
        for variant, defines in (("", []), ("_plain", ["-DPORT_TEST_PLAIN_MAIN"])):
            obj = build.host_object(TEST, defines, "start_test" + variant)
            made += [StartProgram(build, obj, variant, name) for name in ("msvcrt", "ucrtbase")]
    except tools.BuildFailed as failed:
        part.say("the start-up: %s" % failed, True)
    return made


def summary(parts):
    runs, wrong = sum(part.runs for part in parts), sum(len(part.wrong_runs) for part in parts)
    names = [run[0] or "checks" for run in RUNS] + ["trace", "shell"] + \
        ["started " + run[0] for run in ALONE_RUNS] + ["a second start"] + \
        ["behind play.cmd, " + run[0] for run in PLAY_RUNS if isinstance(run, tuple)] + \
        ["by run_program.py, " + run[0] for run in RUNNER_RUNS]
    return "the start-up (with msvcrt.dll and ucrtbase.dll, main as _main and as \"main\") under Wine: %d programs, %d of %d " \
           "runs as they must be (%s)" % (len(parts), runs - wrong, runs, ", ".join(names))
