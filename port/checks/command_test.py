"""port/checks/command_test.py: the tests of run.py, reports.py and the list known.tsv, and of menus.py. test.py runs them.

Begin with test_checkers: what run.py gives the compiler, the link and the run for each choice of checkers. The others:

- test_reports, test_function_names, test_list, test_open_places and test_table: how the checkers' reports are read, sorted
  against the list and, for values at odd addresses, put into a table by function;
- test_known: each row of the list names a function that is in the file it names;
- test_names: each game function that the linker puts one of this folder's in front of is in the game's source;
- test_menus and test_menus_image: menus.py hands the checkers on to the game of a menu path;
- test_menus_ended: menus.py, asked to end early, ends the suite and sorts what has come;
- test_menus_nobody_checked: menus.py --threads, where no path's program had the race detector in it;
- test_ended_early, test_other_command_without_room and test_menus_without_room: a game that ended before its time, or for which
  the race detector had no room, is no clean one;
- test_drawing_threads and test_drawing_threads_elsewhere: how many threads draw in a play with the race detector, and in a
  game of states.py's or menus.py's;
- test_other_command: a small program with a fault, built and run by another command (--command);
- test_minimal: a program with faults of four kinds in the smallest form of the checker, which a Windows program has
  (undefined.c): a line for each place once, and the function its map has there."""

import os
import re
import signal
import subprocess
import sys
import tempfile
from pathlib import Path
from unittest import mock

from testing import (
    A_LOG, CHECKS, HOST_CC, OUT, ROOT, check, lines_without_room, must, play_nothing, run, source_tree)

sys.path.append(str(ROOT / "port"))
from linker.link_copies import LINK_NAME_CHARS  # noqa: E402


# What the undefined-behavior checker writes, with made-up files and functions: an index past an array, two bools and two
# floats. The first float fits 32 bits and the second does not. The game's names have ~ where the compiler writes @, as
# the link gives them to the linker.
UNDEFINED_REPORT = """src/unknown_000000.cpp:12:9: runtime error: index 9 out of bounds for type 'long[8]'
    #0 0x813f966 in ?function_1000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)
    #1 0x8140071 in ?update~c_thing~~UAEXXZ (/somewhere/image-run.elf+0x8140071) (BuildId: 00)
    #2 0x8148d16 in main (/somewhere/image-run.elf+0x8148d16) (BuildId: 00)

SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior src/unknown_000000.cpp:12:9
src/unknown_000000.cpp:30:5: runtime error: load of value 255, which is not a valid value for type 'bool'
    #0 0x813f966 in ?function_2000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:31:5: runtime error: load of value 2, which is not a valid value for type 'bool'
    #0 0x813f966 in ?function_2000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:40:5: runtime error: 3e+09 is outside the range of representable values of type 'long'
    #0 0x813f966 in ?function_3000~~YIJM~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:41:5: runtime error: 1e+20 is outside the range of representable values of type 'long'
    #0 0x813f966 in ?function_3000~~YIJM~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)
"""
# values at odd addresses: three places of one game function (a load of a type
# the checker prints with its other name too, a store, a field's address), a
# member call in a second, an address alone in a third, a negative number
# shifted in a fourth, and a load in a file of the port's own
ODD_REPORT = """src/unknown_000000.cpp:50:5: runtime error: load of misaligned address 0x82d946e6 for type 'const dword' (aka 'const unsigned long'), which requires 4 byte alignment
0x82d946e6: note: pointer points here
    #0 0x813f966 in ?function_6000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:51:5: runtime error: store to misaligned address 0x82d946ea for type 'long', which requires 4 byte alignment
    #0 0x813f966 in ?function_6000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:52:5: runtime error: member access within misaligned address 0x82d94666 for type 's_thing', which requires 4 byte alignment
    #0 0x813f966 in ?function_6000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:60:5: runtime error: member call on misaligned address 0x82d94666 for type 's_thing', which requires 4 byte alignment
    #0 0x813f966 in ?function_6100~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:60:5: runtime error: member access within misaligned address 0x82d94666 for type 's_thing', which requires 4 byte alignment
    #0 0x813f966 in ?function_6100~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:70:5: runtime error: member access within misaligned address 0x82d94666 for type 's_thing', which requires 4 byte alignment
    #0 0x813f966 in ?function_6200~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:80:5: runtime error: left shift of negative value -1
    #0 0x813f966 in ?function_6300~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

port/runtime/files.c:90:5: runtime error: load of misaligned address 0x82d946e6 for type 'long', which requires 4 byte alignment
    #0 0x813f966 in port_test_read (/somewhere/image-run.elf+0x813f966) (BuildId: 00)
"""
ADDRESS_REPORT = """==123==ERROR: AddressSanitizer: use-after-poison on address 0x80a92d18 at pc 0x080f8a43 bp 0xffaa0468 sp 0xffaa0040
READ of size 64 at 0x80a92d18 thread T0
    #0 0x80f8a42 in __asan_memcpy (/somewhere/image-run.elf+0x80f8a42) (BuildId: 00)
    #1 0x8148c3c in ?function_4000~~YIXXZ (/somewhere/image-run.elf+0x8148c3c) (BuildId: 00)
    #2 0x813ff9d in ?function_5000~~YIXXZ (/somewhere/image-run.elf+0x813ff9d) (BuildId: 00)

Address 0x80a92d18 is a wild pointer inside of access range of size 0x00000040.
SUMMARY: AddressSanitizer: use-after-poison (/somewhere/image-run.elf+0x80f8a42) in __asan_memcpy
==123==ERROR: AddressSanitizer: use-after-poison on address 0x80a92d18 at pc 0x080f8a43 bp 0xffaa0468 sp 0xffaa0040
READ of size 64 at 0x80a92d18 thread T0
    #0 0x80f8a42 in __asan_memcpy (/somewhere/image-run.elf+0x80f8a42) (BuildId: 00)
    #1 0x8148c3c in ?function_4000~~YIXXZ (/somewhere/image-run.elf+0x8148c3c) (BuildId: 00)

SUMMARY: AddressSanitizer: use-after-poison (/somewhere/image-run.elf+0x80f8a42) in __asan_memcpy
"""


def refuses(call, *words):
    """Whether the call raises ValueError when it is given these words."""
    try:
        call(*words)
    except ValueError:
        return True
    return False


def test_checkers(checks):
    """What run.py gives the compiler, the link and the run for each choice of checkers."""
    none = checks.settings()
    check(none["override"] is None and not none["link_args"] and not none["run"] and none["tag"] == "plain",
          "command: with no checker nothing is given to the compiler, the link or the run")
    address = checks.settings(address=True)
    check("-fsanitize=address" in address["override"] and "--wrap=" in address["override"] and
          "port/link/thread_start.c=port/checks/host/thread_start.c" in address["link_args"] and
          "ASAN_OPTIONS" in address["run"] and "UBSAN_OPTIONS" not in address["run"] and address["tag"] == "ap",
          "command: --address gives the address checker, the pools' names and the thread start's form")
    check("--wrap=" not in checks.settings(address=True, pools=False)["override"],
          "command: --no-pools leaves the pool functions as they are")
    undefined = checks.settings(undefined=checks.undefined_words(""))
    check("address" not in undefined["override"] and "alignment" not in undefined["override"] and
          "array-bounds" in undefined["override"] and "--flag=-fno-wrapv" in undefined["link_args"] and
          "--source" not in undefined["link_args"] and undefined["tag"] == "u",
          "command: --undefined gives its default set, without the address checker's parts")
    check(checks.undefined_words("bounds,alignment") == ["bounds", "alignment"] and
          checks.settings(undefined=["bounds", "alignment"])["tag"] == "u-bounds-alignment",
          "command: --undefined=LIST gives the list")
    promises = checks.settings(undefined=["promises"])
    check(promises["override"] is None and promises["link_args"][-2:] == ["--define", "PORT_CHECKS_PROMISES"] and
          "UBSAN_OPTIONS" in promises["run"] and promises["tag"] == "u-promises" and
          "PORT_CHECKS_PROMISES" in undefined["link_args"] and "None" not in undefined["override"],
          "command: the source's promises are asked by a macro and no option of the compiler's", str(promises))

    # Other tests print from their own threads while we capture the command's output.
    def run_checks(*words, env=None):
        return subprocess.run([sys.executable, CHECKS / "run.py", *words], cwd=ROOT, env=env,
                              capture_output=True, text=True, timeout=60)

    # A preview must leave no compiled helpers or reports, even when the
    # working folder does not exist yet.
    with tempfile.TemporaryDirectory(dir=OUT) as name:
        folder = Path(name) / "preview"
        good, missing = Path(name) / "clean", Path(name) / "missing"
        good.write_text("")
        for checker, helper in (("--address", "command_clock.o"), ("--threads", "races.o")):
            p = run_checks("--name", folder, checker, "--command", "--dry-run", "--", "true",
                           env=dict(os.environ, PATH=""))
            check(p.returncode == 0 and not folder.exists() and helper in p.stdout,
                  "command: preview " + checker + " without compiling a helper", p.stderr)
        for dry, inputs in ((True, [good]), (True, [missing]), (False, [good, missing])):
            p = run_checks("--name", folder, *(["--dry-run"] if dry else []), "--sort", *inputs)
            said = p.stdout + p.stderr
            check(p.returncode == (1 if missing in inputs else 0) and not folder.exists() and str(inputs[-1]) in said,
                  "command: %s with %s writes no report and names the input" %
                  ("preview" if dry else "sort", inputs[-1].name), said[-300:])

    command = checks.command_environment(True, ["bounds", "bool"], OUT)
    check(all(word in command["CCC_OVERRIDE_OPTIONS"] for word in ("+-fsanitize=address,array-bounds ",
                                                               "+-asan-mapping-offset=")) and "--wrap=" not in command["CCC_OVERRIDE_OPTIONS"] and "log_path=%s/log" % OUT in command["ASAN_OPTIONS"],
          "command: --command gives another command the checkers, without the pools and the kinds the runtime answers itself")
    check(refuses(checks.undefined_words, "everything"), "command: a word --undefined does not know is refused")
    p = run_checks("--undefined=bool", "--command", "--", "true")
    check(p.returncode == 2 and "--command needs a checker" in p.stderr,
          "command: --command with none but the checks that it leaves out is refused", p.stderr[-300:])


def test_reports(reports):
    """The checkers' reports as findings."""
    found = reports.findings(UNDEFINED_REPORT + ADDRESS_REPORT)
    rows = [(f["checker"], f["kind"], f["function"], f["count"]) for f in found]
    check(rows == [("undefined", "bounds", "function_1000", 1), ("undefined", "bool", "function_2000", 1),
                   ("undefined", "bool", "function_2000", 1), ("undefined", "float", "function_3000", 1),
                   ("undefined", "float", "function_3000", 1), ("address", "use-after-poison", "function_4000", 2)],
          "reports: each place is one finding, named by the game's function below the checker's own", str(rows))
    check(found[0]["callers"] == ["c_thing::update", "main"] and found[0]["where"] == "src/unknown_000000.cpp:12:9",
          "reports: a finding has its place and its callers", str(found[0]))
    found = reports.findings("port/runtime/a_test.cpp:9:5: runtime error: division by zero\n"
                             "    #0 0x8143442 in ends(void) a_test.cpp\n"
                             "    #1 0x8142c08 in main (/somewhere/a_test+0x8142c08) (BuildId: 00)\n")
    check([(f["function"], f["callers"]) for f in found] == [("ends", ["main"])],
          "reports: a frame that ends with its source file counts like one that ends with the program", str(found))


def test_function_names(reports):
    """A function's name out of an image, with "@" and with each sign that the link can write in its place."""
    plain = {"?update@c_thing@@UAEXXZ": "c_thing::update", "?function_1000@@YIJJ@Z": "function_1000"}
    wrong = [name for sign in "@" + LINK_NAME_CHARS for name, own in plain.items()
             if reports.plain_function(name.replace("@", sign)) != own]
    wrong += [name for name in ("_step@8", "@step@8", "_step~8", "~step~8", "step") if reports.plain_function(name) != "step"]
    check(not wrong and reports.plain_function("step.8") == "step.8",
          "reports: a function's name with each sign that the link writes for @", str(wrong))


def test_list(reports):
    """The findings sorted against a list of what is known."""
    found = reports.findings(UNDEFINED_REPORT + ADDRESS_REPORT)
    known_file = OUT / "known_test.tsv"
    known_file.write_text("# a comment\n"
                          "undefined\tbounds\tsrc/unknown_000000.cpp\tfunction_1000\tconsole\tthe test's reason\n"
                          "undefined\tbounds\tsrc/another.cpp\tfunction_1000\tconsole\tanother file's function\n"
                          "address\tuse-after-poison\tsrc/unknown_000000.cpp\tfunction_9000\tharmless\tfor nothing\n")
    known = reports.read_known(known_file)
    new, listed, same, unused = reports.sort_findings(found, known)
    check([f["function"] for f, _ in listed] == ["function_1000"] and listed[0][1]["class"] == "console",
          "list: a row holds for its kind in its function of its file")
    check(sorted((f["kind"], f["where"].split(":")[1]) for f, _ in same) == [("float", "40")],
          "list: a float that fits 32 bits is the same on the console by its value",
          str([(f["kind"], f["where"]) for f, _ in same]))
    check(sorted((f["kind"], f["where"].split(":")[1] if ":" in f["where"] else "") for f in new) ==
          [("bool", "30"), ("bool", "31"), ("float", "41"), ("use-after-poison", "")],
          "list: a bool that holds neither 0 nor 1, odd or even, a float past 32 bits and a use of a free record "
          "are new", str([(f["kind"], f["where"]) for f in new]))
    check([(r["file"], r["function"]) for r in unused] == [("src/another.cpp", "function_1000"),
                                                             ("src/unknown_000000.cpp", "function_9000")],
          "list: a row nothing came for, and one for the same name in another file, are told apart")


def test_open_places(reports):
    """A place that is known and not mended: listed, named first, and no failure."""
    found = reports.findings(UNDEFINED_REPORT + ADDRESS_REPORT)
    known_file = OUT / "known_test.tsv"
    known_file.write_text("undefined\tbounds\tsrc/unknown_000000.cpp\tfunction_1000\tconsole\tthe test's reason\n"
                          "undefined\tbool\tsrc/unknown_000000.cpp\tfunction_2000\topen\tcopied, not only tested\n")
    lines, still_new = reports.summary_lines(found, reports.read_known(known_file), 1)
    check("2 of them open" in lines[0] and sum(1 for l in lines if l.startswith("  OPEN undefined bool")) == 2 and
          not any(f["kind"] == "bool" for f in still_new),
          "list: an open place is in the list, and the summary names it before the others", "\n".join(lines[:6]))


def test_table(reports):
    """Values at odd addresses and negative numbers shifted: by function, not in the list."""
    odd = reports.findings(ODD_REPORT)
    table = dict((r["function"], r) for r in reports.table_by_function(odd))
    check(sorted(table) == ["function_6000", "function_6100", "function_6200", "function_6300"],
          "table: the game's functions with a value at an odd address or a negative number shifted, each once",
          str(sorted(table)))
    six = table.get("function_6000", {})
    check((six.get("places"), six.get("value"), six.get("callee"), six.get("address"), six.get("stops")) ==
          (3, 2, 0, 1, "yes") and "const dword (4)" in six.get("types", {}),
          "table: a function that reads or writes a value at an odd address stops a processor that refuses it",
          str(six))
    check(table.get("function_6100", {}).get("stops") == "in the function called" and
          table.get("function_6100", {}).get("callee") == 1 and
          table.get("function_6200", {}).get("stops") == "no" and table.get("function_6300", {}).get("stops") == "no",
          "table: a member call stops in the function called; an address alone and a shift stop nothing",
          str([(k, v.get("stops")) for k, v in sorted(table.items())]))
    odd_new = reports.sort_findings(odd, [])[0]
    check([(f["kind"], f["file"]) for f in odd_new] == [("alignment", "port/runtime/files.c")],
          "table: the same finding in a file of the port's own is sorted as any other, and is new",
          str([(f["kind"], f.get("file")) for f in odd_new]))


def test_known(reports):
    """What a row of the list may be, and this folder's own: each of its rows is a place that is there."""
    known_file = OUT / "known_test.tsv"
    for bad, why in (("undefined\tbounds\tsrc/a.cpp\tf\tconsole\n", "a row without its reason"),
                     ("undefined\tbounds\tsrc/a.cpp\tf\tfine\tbecause\n", "a class that is none of the four")):
        known_file.write_text(bad)
        check(refuses(reports.read_known, known_file), "list: %s is refused" % why)
    rows = reports.read_known(reports.KNOWN)
    stale = []
    for row in rows:
        source = ROOT / row["file"]
        # (a race has two functions, and the file is that of either. A macro puts together the name of a test's stand-in for a
        # call of the host's: HOST_IOCTL_ANSWER in port/runtime/test_event.h, which is __wrap_ and the call's name)
        names = [name.split("::")[-1] for name in row["function"].split(" and ")]
        if any("ioctl" in name for name in names):
            names.append("HOST_IOCTL_ANSWER")
        if not source.is_file() or not any(name in source.read_text(errors="replace") for name in names):
            stale.append("%s %s" % (row["file"], row["function"]))
    check(not stale, "list: each of known.tsv's %d rows names a function that is in its file" % len(rows),
          ", ".join(stale))
    keys = [(r["checker"], r["kind"], r["file"], r["function"]) for r in rows]
    check(len(keys) == len(set(keys)), "list: no place is in known.tsv twice")


def names_gone(names):
    """Which of these names no function of the game's source has. A name is found when the head of a definition has its
    function, its class and each type in it. The compiler writes the types a function is given into its name, with T before a
    union, U before a struct and V before a class, so a type that is renamed gives the function another name."""
    wanted = {}
    for name in names:
        function, owner, rest = re.match(r"\?(\w+)@(?:(\w+)@)?@(.*)", name).groups()
        types = re.findall(r"[TUV]([a-z]\w+)@", rest) + ([owner] if owner else [])
        wanted.setdefault(function, []).append((name, types))
    head = re.compile(r"^[^\s/#][^;{}]*?\b(%s)\([^;{}]*\)[^;{}()]*\{" % "|".join(wanted), re.M)
    for source in source_tree.sources():
        for found in head.finditer((ROOT / source).read_text(errors="replace")):
            words = set(re.findall(r"\w+", found.group(0)))
            wanted[found.group(1)] = [(name, types) for name, types in wanted[found.group(1)] if not words.issuperset(types)]
    return [name for rest in wanted.values() for name, _ in rest]


def test_names(checks, states):
    """Each game function that this folder's stand in front of is in the game's source, and a made-up name is found missing.
    The linker says nothing when it is to put a function in front of one that is not there."""
    # (those without a question mark are the console's system calls)
    names = [name for name in list(states.NAMES) + checks.marked_names() if name.startswith("?")]
    wrong = "?main_time_advance_frame@@YIMPAUs_no_such_type@@@Z"
    gone = names_gone(names + [wrong])
    check(gone == [wrong],
          "names: each of the %d functions that this folder's stand in front of is in the game's source" % len(names),
          ", ".join(gone))


def test_menus(checks, log):
    """menus.py: a menu path's game gets the checkers through port/menus' runner, on both systems. The path in these commands
    is the one named "settings"."""
    p = run([sys.executable, CHECKS / "menus_runner.py", "settings", "--ready", "90", "--dry-run"], log, timeout=60)
    found = checks.settings(address=True, undefined=checks.UNDEFINED_DEFAULT)
    lacking = [word for word in found["link_args"] if "--link-arg=" + word not in p.stdout]
    logs = OUT.parent / "menus" / "settings" / "log"
    check(p.returncode == 0 and not lacking and p.stdout.count("log_path=%s" % logs) == len(found["run"]) == 2,
          "menus: a path's game is built with both checkers, and their reports have the path's folder",
          "exit %d, without %s: %s" % (p.returncode, lacking, (p.stdout + p.stderr)[-300:]))
    p = run([sys.executable, "-c", MENUS_RUNNER_WORDS % str(CHECKS)], log, env=dict.fromkeys(checks.DRAWING_THREADS, ""), timeout=60)
    check(p.stdout.split() == ["--play-arg=--env=RACES_LOG=%s" % (OUT.parent / "menus-threads" / "settings" / "log"),
                               *("--play-arg=--env=%s=4" % name for name in checks.DRAWING_THREADS)],
          "menus: with --threads the game has the race detector alone, and its reports a folder of their own",
          (p.stdout + p.stderr)[-300:])
    p = run([sys.executable, CHECKS / "menus_runner.py", "settings", "--windows", "--ready", "90", "--dry-run"], log, timeout=60)
    folder = OUT.parent / "menus-windows"
    check(p.returncode == 0 and "--port-out %s" % (folder / "programs") in p.stdout and "--out %s" % folder in p.stdout,
          "menus: with --windows a path is played on the checked Windows program, and its reports have a folder of their own",
          "exit %d: %s" % (p.returncode, (p.stdout + p.stderr)[-300:]))
    _, plain = checks.windows_link()
    options, threads = checks.windows_link(threads=True)
    check("-fsanitize=thread" in threads[checks.OVERRIDE_SETTING] and "-fsanitize=thread" not in plain[checks.OVERRIDE_SETTING] and
          checks.MINIMAL_DEFINE not in options, "menus: a Windows program has the race detector or the other checker, not both")
    p = run([sys.executable, CHECKS / "menus.py", "--list"], log, timeout=60)
    check(p.returncode == 0 and re.search(r"\d+ paths in \d+ groups", p.stdout) and "checks:" not in p.stdout,
          "menus: the set's own words reach it", p.stdout[-300:])


def test_menus_image():
    """The checked Windows program is laid where port/menus' runner looks for its own, with what makes it take that one."""
    import menus_runner
    folder = OUT / "menus-windows"
    folder.mkdir(parents=True, exist_ok=True)
    made = [folder / "linked.exe", folder / "linked.map"]
    for path in made:
        path.write_text(path.suffix)
    with mock.patch.object(menus_runner.image, "build_image", return_value=1) as linked:
        menus_runner.lay_windows(folder, made)
        problem = menus_runner.menus_windows.build_windows_image(str(folder / "programs"))
        with open(menus_runner.windows_files(folder)[1]) as f:
            laid = f.read()
    check(problem is None and not linked.called and laid == ".map",
          "menus: port/menus' runner takes the checked Windows program for the image it asked for", str(problem))


# a stand-in for port/menus' suite: it writes one report, says that a path is played and waits to be ended
PLAYING_SUITE = """import signal, sys, time
signal.signal(signal.SIGTERM, lambda number, frame: sys.exit(130))
with open(r"%s/a-path/log.1", "w") as log:
    log.write("src/unknown_000000.cpp:50:5: runtime error: shift exponent 40 is too large for 32-bit type 'long'\\n")
print("a path is played", flush=True)
time.sleep(20)
"""


# what menus_runner.py hands on of the checkers' own settings when menus.py was told --threads
MENUS_RUNNER_WORDS = """import sys
sys.path.insert(0, %r)
import menus, menus_runner
menus.play = lambda command: 0
menus.report = lambda folder: 0
menus.main(["--threads", "--list"])
print("\\n".join(word for word in menus_runner.linux_words("settings") if "=--env=" in word))
"""

# menus.py with PLAYING_SUITE in the suite's place, and slow to go on once it has started it, as on a loaded machine
MENUS_ON_SUITE = """import pathlib, subprocess, sys, time
sys.path.insert(0, %r)
import menus
start = subprocess.Popen
def start_slowly(*words, **options):
    started = start(*words, **options)
    time.sleep(0.5)
    return started
subprocess.Popen = start_slowly
menus.FOLDER = pathlib.Path(%r)
menus.SUITE = menus.FOLDER / "suite.py"
sys.exit(menus.main(["a-path"]))
"""


def test_menus_ended(log):
    """menus.py asked to end in the moment in which a stand-in for port/menus' suite begins to play."""
    folder = OUT / "menus"
    (folder / "a-path").mkdir(parents=True, exist_ok=True)
    (folder / "suite.py").write_text(PLAYING_SUITE % folder)
    playing = subprocess.Popen([sys.executable, "-c", MENUS_ON_SUITE % (str(CHECKS), str(folder))], cwd=ROOT,
                               stdout=subprocess.PIPE, text=True)
    playing.stdout.readline()       # (the suite's word that it plays)
    playing.send_signal(signal.SIGTERM)
    said = playing.communicate(timeout=60)[0]
    log.write(said)
    check(playing.returncode == 1 and "1 new" in said, "menus: asked to end early, it ends the suite and sorts what has come",
          "exit %d: %s" % (playing.returncode, said[-300:]))


# menus.py with a shell's command in the place of port/menus' suite, and the test's own folders for the reports
MENUS_ON_SHELL = """import pathlib, sys
sys.path.insert(0, %r)
import menus
folder, play, words = pathlib.Path(%r), menus.play, sys.argv[2:]
menus.THREADS, menus.WINDOWS_THREADS, menus.FOLDER = folder / "linux", folder / "windows", folder / "others"
menus.play = lambda command: play(["sh", "-c", sys.argv[1]])
sys.exit(menus.main(words))
"""


def test_menus_nobody_checked(log):
    """The exit status of paths whose programs did not have the race detector in them. On Linux such a program writes no log. On
    Windows its standard error is there all the same, and the detector's first line is not in it. The other checkers write
    nothing either when they find nothing."""
    folder, status, said = OUT / "menus-nobody", {}, {}
    for system in ("linux", "windows", "others"):
        (folder / system / "a-path").mkdir(parents=True, exist_ok=True)
    a_log, errors = folder / "linux" / "a-path" / "log.1", folder / "windows" / "a-path" / "stderr.txt"
    for name, play, words in (
            ("no log", "true", ["--threads"]), ("no log, and it failed", "exit 7", ["--threads"]),
            ("a log", "echo races of a-program > %s" % a_log, ["--threads"]),
            ("a log of before", "true", ["--threads", "--resume"]),
            ("Windows, not in it", "echo the game begins > %s" % errors, ["--threads", "--windows"]),
            ("Windows, in it", "echo races of a-program > %s" % errors, ["--threads", "--windows"]),
            ("nothing is played", "true", ["--threads", "--list"]), ("no findings", "true", [])):
        p = run([sys.executable, "-c", MENUS_ON_SHELL % (str(CHECKS), str(folder)), play, *words, "a-path"], log, timeout=60)
        status[name], said[name] = p.returncode, "nothing was looked at" in p.stdout
    wanted = {"no log": 1, "no log, and it failed": 7, "a log": 0, "a log of before": 0, "Windows, not in it": 1,
              "Windows, in it": 0, "nothing is played": 0, "no findings": 0}
    check(status == wanted and all(said[name] == bool(wanted[name]) for name in said),
          "menus: paths with --threads whose programs have no race detector in them do not pass for clean ones",
          "%s %s" % (status, said))


def test_ended_early(checks, log):
    """run.py on port/play/run.py, whose own status is 0 however the game ended: a game that ended before its seconds were over,
    or for which the race detector had no room, is no clean one. One sentence says how far it came. A game with no limit may
    be quit at any time."""
    too_many, *others = lines_without_room(checks)
    wrong = []
    for what, words, seconds, ends, says, wanted in (
            ("the detector ends it", ["--threads"], 300, "15.2 3", A_LOG + too_many, "15.2 of the 300 seconds"),
            *(("no room", ["--threads"], 300, "300 limit", A_LOG + line, "all of the 300 seconds") for line in others),
            ("it crashes", ["--threads"], 300, "15.2 -11", A_LOG, "15.2 of the 300 seconds"),
            ("it crashes under another checker", ["--address"], 300, "15.2 3", "", "15.2 of the 300 seconds"),
            ("it is quit", ["--threads"], 300, "15.2 0", A_LOG, "15.2 of the 300 seconds"),
            ("it crashes, with no limit", ["--threads"], 0, "15.2 3", A_LOG, "15.2 seconds"),
            ("it is quit, with no limit", ["--threads"], 0, "15.2 0", A_LOG, None),
            ("its window is closed, with no limit", ["--threads"], 0, "15.2 -2", A_LOG, None),
            ("a signal stops it", ["--threads"], 300, "15.2 -2", A_LOG, "15.2 of the 300 seconds"),
            ("it ends at its limit", ["--threads"], 300, "300 limit", A_LOG, None)):
        p = play_nothing("run", [*words, "--name", "command"], seconds, ends, says, log)
        said = [line for line in p.stdout.splitlines() if "no clean run" in line]
        right = len(said) == 1 and "played for %s" % wanted in said[0] and "has no findings" in said[0] if wanted else not said
        if says.count("\n") > 1:       # (the detector's own reason, whole)
            right = right and says.splitlines()[1].partition("race: ")[2] in said[0]
        if not right or p.returncode != bool(wanted):
            wrong.append("%s: exit %d, %s" % (what, p.returncode, said or p.stdout[-300:] + p.stderr[-300:]))
    check(len(others) == 3 and "the program ends here" in too_many and not wrong,
          "command: a game that ended before its time, or for which the race detector had no room, does not pass for a clean one",
          "; ".join(wrong))


def test_other_command_without_room(checks, log):
    """The same for the programs of another command (--command), and for logs that are there (--sort)."""
    line, name, got = lines_without_room(checks)[0], "test/no-room", []
    writes = "printf '%s' > $RACES_LOG.1" % (A_LOG + line).replace("\n", "\\n")
    a_log = OUT.parent / name / "log.1"
    another = ["--threads", "--command", "--", "sh", "-c"]
    for words in ([*another, writes], [*another, writes + "; exit 7"], ["--sort", a_log]):
        p = run([sys.executable, CHECKS / "run.py", "--name", name, *words], log, timeout=100)
        got.append((p.returncode, p.stdout.count("this is no clean run")))
    check(got == [(1, 1), (checks.COMMAND_FAILED, 1), (1, 1)],
          "command: nor does another command or a log where the race detector had no room", str(got))


def test_menus_without_room(checks, log):
    """The same for the paths of menus.py, on either system. The sentence names the paths."""
    folder, got = OUT / "menus-no-room", []
    logs = {"another": A_LOG, "a-path": A_LOG + lines_without_room(checks)[0]}
    for system, play, file, words in (("linux", "%s", "log.1", []), ("windows", "menus-%s", "stderr.txt", ["--windows"])):
        plays = []
        for path, text in logs.items():
            place = folder / system / (play % path)
            place.mkdir(parents=True, exist_ok=True)
            plays.append("printf '%s' > %s" % (text.replace("\n", "\\n"), place / file))
        for end in ("exit 0", "exit 7"):
            p = run([sys.executable, "-c", MENUS_ON_SHELL % (str(CHECKS), str(folder)), "; ".join([*plays, end]), "--threads",
                     *words, *logs], log, timeout=60)
            got.append((p.returncode, "how far the games of a-path came" in p.stdout))
    check(got == [(1, True), (7, True)] * 2, "menus: nor does a path in whose game the race detector had no room", str(got))


def test_drawing_threads(checks):
    """A play with the race detector draws with few threads, since the detector has numbers for 32 in all: with the port's own
    drawing and with Mesa's driver for the processor. A number that the environment has for one of the two stays, unless it is
    empty, and one after the -- comes last. Without the detector nothing is said of it."""
    def told(environ, **options):
        """The numbers that the play gets in the end, for both settings."""
        cmd = checks.play_command(checks.command_line().parse_args([]), checks.settings(**options), OUT, rest, environ)
        found = dict(environ, **dict(word.partition("=")[::2] for word in cmd if word.partition("=")[0] in names))
        return [found.get(name) for name in names]
    names, rest = ("HALO2_PORT_RASTER_THREADS", "LP_NUM_THREADS"), []
    got = [told({}, threads=True), told(dict.fromkeys(names, ""), threads=True), told({names[0]: "8"}, threads=True),
           told({names[1]: "8"}, threads=True), told({}, address=True)]
    rest = ["--env", names[1] + "=9"]
    got.append(told({names[1]: "8"}, threads=True))
    room = int(re.search(r"RACES_THREADS = (\d+)", checks.RACES.read_text())[1])
    check(got == [["4", "4"], ["4", "4"], ["8", "4"], ["4", "8"], [None, None], ["4", "9"]] and 4 <= room // 2 and
          all(name in checks.command_line().format_help() for name in names),
          "threads: a play with the race detector draws with four threads, the port's or Mesa's, unless a number is asked for",
          "%s, room for %d" % (got, room))


# menus_runner.py as port/menus calls it for the game of a path on Windows: it says what it would hand to port/winplay
WINPLAY_WORDS = """import os, sys
sys.path.insert(0, %r)
import menus_runner
os.execv = lambda program, words: print(*words)
menus_runner.main()
"""


def test_drawing_threads_elsewhere(checks, windows, log):
    """The same numbers for the Windows program of states.py --threads, and for a menu path's game on both systems. port/winplay
    keeps the port's settings in its own environment from the game, so there port/menus asks menus_runner.py for each game."""
    names = ("HALO2_PORT_RASTER_THREADS", "LP_NUM_THREADS")

    def told_states(number, **told):
        environ = {} if number is None else dict.fromkeys(names, number)
        with mock.patch.object(windows.wine, "wine_environment", return_value={}):     # (this test's own may have a number)
            found = windows.environment("PREFIX", told, environ)
        return [found.get(name) for name in names]
    with_detector = {checks.RACES_SETTING: "LOG"}
    got = [told_states(None, **with_detector), told_states("", **with_detector), told_states("8", **with_detector),
           told_states(None), told_states("8")]
    check(got == [["4"] * 2, ["4"] * 2, ["8"] * 2, [None] * 2, ["8"] * 2],
          "threads: so does the Windows program of states.py --threads", str(got))

    def told_menus(number, *command):
        p = run([sys.executable, *command], log, env=dict(dict.fromkeys(names, number), PORT_CHECKS_MENUS_THREADS="1"), timeout=60)
        return [re.findall(r"--env[= ]" + name + r"=(\d*)", p.stdout) for name in names], p.stdout
    a_path = (CHECKS / "menus_runner.py", "settings", "--ready", "90", "--dry-run")
    linux = [told_menus(number, *a_path)[0] for number in ("", "8")]
    asked = told_menus("", *a_path, "--windows")[1]
    on_windows, started = zip(*(told_menus(number, "-c", WINPLAY_WORDS % str(CHECKS), "--script", "title") for number in ("", "8")))
    check([*linux] == [*on_windows] == [[["4"]] * 2, [["8"]] * 2] and "menus_runner.py --script" in asked and
          all("port/winplay/run.py --env=" in words for words in started),
          "threads: so does the game of a menu path on either system", "%s %s: %s" % (linux, on_windows, asked[-300:]))


MINIMAL_CASES = """int cases_table[4];
int cases_shift(int by) { return 1 << by; }
int cases_overflow(int more) { return 0x7fffffff + more; }
int cases_bounds(int row) { return cases_table[row]; }
int cases_bool(_Bool *is) { return *is; }
int cases_right(int by) { return (1 << by) + 7 / by + cases_table[by]; }
int main(int count, char **words) {
\tunsigned char two = 2;
\tunsigned sum = cases_right(count);
\tint i;
\tfor (i = 0; i < 3; i++) {
\t\tsum += cases_shift(count + 31);
\t\tsum += cases_overflow(count);
\t\tsum += cases_bounds(count + 4);
\t\tsum += cases_bool((_Bool *)&two);
\t}
\treturn count == 1 ? sum & 0 : words[0][0];
}
"""


def test_other_command(log):
    """run.py --command: a command that builds and runs a small program with a fault, one without, and one that does not
    build."""
    status = {}
    for name, at in (("right", "3"), ("wrong", "4"), ("unbuilt", "no_such_name")):
        source, program = OUT / ("other_%s.c" % name), OUT / ("other_%s" % name)
        source.write_text("#include <stdlib.h>\nint main(int count, char **words) { char *block = calloc(4, 1);\n"
                          "\treturn block[%s * count] || !words; }\n" % at)
        build = " ".join(str(w) for w in HOST_CC[:-1] + ["-no-pie", "-o", program, source])
        p = run([sys.executable, CHECKS / "run.py", "--address", "--command", "--name", "test/other-" + name, "--",
                 "sh", "-c", "%s && %s" % (build, program)], log, timeout=60)
        status[name] = (p.returncode, "NEW address heap-buffer-overflow" in p.stdout)
    check(status == {"right": (0, False), "wrong": (1, True), "unbuilt": (3, False)},
          "command: --command finds the fault in a program that another command builds and runs, and does not call one that "
          "was not built clean", str(status))


def test_minimal(checks, reports, log):
    """The checker of a Windows program: undefined.c's lines, and run.py's reading of them by the program's map. (The same
    file in a Linux program, whose functions nm lists; the reader gets them in the form of a Windows map. That
    map says that main is from this folder's undefined.c and every other function from the game's damage.cpp. No case
    divides by zero or uses a null pointer: the processor ends the program right after such a line.)"""
    source, program, lines = OUT / "minimal_cases.c", OUT / "minimal_cases", OUT / "minimal.lines"
    source.write_text(MINIMAL_CASES)
    must(HOST_CC[:-1] + checks.minimal_words() + ["-fno-inline", "-no-pie", "-D" + checks.MINIMAL_DEFINE, "-o", program,
                                                  source, CHECKS / "undefined.c"], log)
    lines.unlink(missing_ok=True)
    p = run([program], log, env=dict(os.environ, HALO2_PORT_CHECKS_REPORTS=str(lines)), timeout=60)
    text = lines.read_text() if lines.exists() else ""
    names = [line.split() for line in run(["nm", program], log).stdout.splitlines()]
    places = OUT / "minimal.map"
    rows = [(w[2], int(w[0], 16), "port__checks__undefined" if w[2] == "main" else "damage")
            for w in names if len(w) == 3 and w[1] in "Tt"]
    places.write_text(" Address         Publics by Value              Rva+Base               Lib:Object\n" + "".join(
        " 0001:00000000       _%s %016x     %s.obj\n" % row for row in rows))
    found = reports.minimal_findings(text, reports.map_functions(places))
    got = {(f["kind"], f["function"].lstrip("_"), f["count"]) for f in found}
    check(p.returncode == 0 and got == {("shift", "cases_shift", 1), ("overflow", "cases_overflow", 1),
                                        ("bounds", "cases_bounds", 1), ("bool", "cases_bool", 1)},
          "minimal: each fault is written once with its kind, and the map gives its function; what is right is not", text)
    check({f["file"] for f in found} == {source_tree.path_of("damage.cpp")} and
          {row[2] for row in reports.map_functions(places) if row[1].lstrip("_") == "main"} == {"port/checks/undefined.c"},
          "minimal: the object's name in the map gives the source file, the game's and the port's")
