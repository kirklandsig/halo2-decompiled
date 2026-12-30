"""port/checks/command_test.py: the tests of run.py, reports.py and the list known.tsv, and of menus.py. test.py runs them.

Begin with test_checkers: what run.py gives the compiler, the link and the run for each choice of checkers. The others:

- test_reports, test_function_names, test_list, test_open_places and test_table: how the checkers' reports are read, sorted
  against the list and, for values at odd addresses, put into a table by function;
- test_known: each row of the list names a function that is in the file it names;
- test_names: each game function that the linker puts one of this folder's in front of is in the game's source;
- test_menus and test_menus_image: menus.py hands the checkers on to the game of a menu path;
- test_menus_ended: menus.py, asked to end early, ends the suite and sorts what has come;
- test_other_command: a small program with a fault, built and run by another command (--command);
- test_minimal: a program with faults of four kinds in the smallest form of the checker, which a Windows program has
  (undefined.c): a line for each place once, and the function its map has there."""

import os
import contextlib
import io
import re
import signal
import subprocess
import sys
from unittest import mock

from testing import CHECKS, HOST_CC, OUT, ROOT, check, must, run, source_tree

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
    command = checks.command_environment(True, ["bounds", "bool"], OUT)
    check(all(word in command["CCC_OVERRIDE_OPTIONS"] for word in ("+-fsanitize=address,array-bounds ",
                                                               "+-asan-mapping-offset=")) and "--wrap=" not in command["CCC_OVERRIDE_OPTIONS"] and "log_path=%s/log" % OUT in command["ASAN_OPTIONS"],
          "command: --command gives another command the checkers, without the pools and the kinds the runtime answers itself")
    check(refuses(checks.undefined_words, "everything"), "command: a word --undefined does not know is refused")
    said = io.StringIO()
    with contextlib.redirect_stderr(said):
        try:
            checks.main(["--undefined=bool", "--command", "--", "true"])
        except SystemExit as end:
            said.write("exit %s" % end)
    check("--command needs a checker" in said.getvalue() and said.getvalue().endswith("exit 2"),
          "command: --command with none but the checks that it leaves out is refused", said.getvalue()[-300:])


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
    p = run([sys.executable, "-c", MENUS_RUNNER_WORDS % str(CHECKS)], log, timeout=60)
    check(p.stdout.split() == ["--play-arg=--env=RACES_LOG=%s" % (OUT.parent / "menus-threads" / "settings" / "log")],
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
