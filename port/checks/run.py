#!/usr/bin/env python3
"""port/checks/run.py: the whole game built and played under the compiler's own
checkers, and what they find sorted against a list of what is known.

    python3 port/checks/run.py --address --undefined -- --script title --seconds 150 --data DIR
    python3 port/checks/run.py --address --build-only          # the program alone
    python3 port/checks/run.py --address --command -- python3 port/runtime/test.py
    python3 port/checks/run.py --sort LOG ...                  # sort reports that are there

Each checker is an option, and with none the program is the port's own, built
and run the same way. What follows "--" goes to port/play/run.py as it is (the
script, the seconds, the data, the player's executable).

--address    the address checker: a read or a write past the end of a block of
             the host's allocator, of a variable on the stack or of one of the
             port's own globals, a use after a free, a use of a function's
             variable after it returned; and the game's own pools, caches and
             heaps, marked by hand (MARKS below), so a use of a record that is
             free is a finding too.
--undefined  the undefined-behaviour checker: UNDEFINED_DEFAULT below, or the
             list after "=" (--undefined=bounds,shift). One of its words is
             no check of the compiler's: "promises" has the macro in
             port/compat/msvc.h ask each promise of the game's own source
             (__assume), and promises.c report one that is broken.
--threads    the race detector: memory that two threads use in no order.
             The compiler puts a call before each access of a 32-bit program
             too, but its library for them is for 64-bit ones: races.c has
             the calls, and races_left_out.txt what is not looked at. By
             itself, without the two others.

How the program is made. port/link.py builds it, with nothing changed there:
the compiler's driver reads its own setting for added options, which link.py
counts among what an object is made of, so each of its compiler calls, the link
among them, gets the checkers' options, and the link gets the checkers' library
and the names of the game's functions to put those of MARKS in front of. The
game's files get more by link.py's own option for that: the place of the
checker's map of the memory as the host's library has it (the game's files are
built for another system's name, whose place differs), no padding round the
game's globals (link.py joins and places them by their sizes), for the overflow
check sums that do not wrap silently, and the first optimisation level with
every function kept as a function of its own (CHECKED_GAME_FLAGS says why).

With --command what follows "--" is another command of the port's, such as
the test of one of its folders: each of its compiler calls gets the
checkers, and the reports of all its programs are sorted.

What a run leaves, in build/checks/NAME/: the checkers' own reports
(log.PID), findings.tsv with one row for each place, summary.txt, and
alignment.tsv where there is something for the table by function (reports.py).
The race detector on Linux also keeps the program of a log that has a report
(log-program.PID). The exit
status is 0 when every finding is in the list of known ones, 1 when one is
new, and port/play/run.py's own when that is not 0. With --command it is 3
when nothing is new and the command itself failed. It is not 0 either when
something was not looked at: the game ended before the seconds it was asked
for, or with --threads the race detector was in no program or had no room for
something. A line then says so. reports.py reads and sorts the reports; the
list is known.tsv.

Begin with settings, which turns a choice of checkers into what a build and a
run are given, and with main.
"""

import argparse
import collections
import json
import os
import re
import shlex
import signal
import subprocess
import sys
import zlib
from pathlib import Path

sys.dont_write_bytecode = True
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.append(str(Path(__file__).resolve().parent))
import reports  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
CHECKS = ROOT / "port" / "checks"
PLAY = ROOT / "port" / "play" / "run.py"
LINK = ROOT / "port" / "link.py"
OUT = ROOT / "build" / "checks"
PLAYED = ROOT / "build" / "play"    # where port/play/run.py leaves a folder for each run
# the files that mark the game's own memory for the address checker
MARKS = tuple(CHECKS / name for name in ("checks.c", "pools.c", "page_caches.c", "heaps.c", "level_data.c"))
THREAD_START = ("port/link/thread_start.c", "port/checks/host/thread_start.c")
COMMAND_CLOCK = CHECKS / "host" / "command_clock.c"

# --threads. The driver refuses the checker for a 32-bit program, so its words go past it to the compiler
RACES = CHECKS / "races.c"
RACES_SYSTEMS = {"linux": CHECKS / "races_linux.h", "windows": CHECKS / "races_windows.h"}
RACES_LEFT_OUT = CHECKS / "races_left_out.txt"
RACES_WORDS = ["-Xclang", "-fsanitize=thread", "-mllvm", "-tsan-distinguish-volatile=1",
               "-Xclang", "-fsanitize-ignorelist=%s" % RACES_LEFT_OUT,
               # (nothing reads this one: port/link.py makes an object again when a word of its command changes, and so it
               # does when the list has)
               "-DPORT_CHECKS_LEFT_OUT=%d" % zlib.crc32(RACES_LEFT_OUT.read_bytes())]
RACES_SETTING = "RACES_LOG"
# races.c has numbers for 32 threads (RACES_THREADS), and what draws on the processor goes by how many processors the PC has:
# on one with many a checked game would end at its start. The first setting is for the port's own drawing, which takes a thread
# for each, the second for Mesa's Vulkan driver that draws on the processor (llvmpipe), which takes two. The driver's threads
# have numbers as well, since they begin in the port's code (port/link/thread_start.c)
DRAWING_THREADS = ("HALO2_PORT_RASTER_THREADS", "LP_NUM_THREADS")
RACES_DRAWING_THREADS = "4"
NOT_LOOKED_AT = "checks: no program wrote that it has the race detector in it, so nothing was looked at"
RACES_GIVEN = "PORT_CHECKS_RACES_GIVEN"     # leaves races.c empty where --command has the object made already
WINDOWS_LINK_SETTING = "_LINK_"     # what the linker for Windows programs adds to its own words

# --undefined's words: clang's name for the check, and what it finds (that text is for the reader: no code uses it)
UNDEFINED = collections.OrderedDict([
    ("shift", ("shift-exponent", "a shift by a negative count, or by the type's width or more")),
    ("overflow", ("signed-integer-overflow", "a signed sum, product or negation that does not fit its type")),
    ("divide", ("integer-divide-by-zero", "a whole number divided by zero")),
    ("null", ("null", "a use of a null pointer")),
    ("bounds", ("array-bounds", "an index past the end of an array whose size the compiler knows")),
    ("float", ("float-cast-overflow", "a float turned into a whole number that cannot hold it")),
    ("bool", ("bool", "a bool that holds neither 0 nor 1")),
    # the compiler has no check for this one: port/compat/msvc.h asks each promise, port/checks/promises.c reports it
    ("promises", (None, "a promise of the game's own source (__assume) that is not kept")),
    # the three that are not in the default set, each for its reason
    ("return", ("return", "a function that ends without a value: the checker ends the program there, as no code "
                          "follows that place")),
    ("alignment", ("alignment", "a value read at an address its type does not allow: every x86 reads it all the "
                                "same, so on the console and here alike")),
    ("shift-base", ("shift-base", "a negative number shifted left: the compiler makes the processor's own shift of "
                                  "it, as the console's did")),
])
UNDEFINED_DEFAULT = ("shift", "overflow", "divide", "null", "bounds", "float", "bool", "promises")
PROMISES_DEFINE = "PORT_CHECKS_PROMISES"

# The checker's smallest form, for a Windows program (states.py --checked --windows; undefined.c has its functions). It
# tells a finding's kind and address and nothing else, so a float without its value cannot be told from the many that
# fit 32 bits, and the promises are asked on Linux, where the same source is played.
MINIMAL = ("shift", "overflow", "divide", "null", "bounds", "bool")
MINIMAL_DEFINE = "PORT_CHECKS_MINIMAL"

# the place of the checker's map of the memory in the host's library, for
# the game's files (built for a system whose map lies elsewhere), and no
# padding round the game's own globals
ADDRESS_GAME_FLAGS = ["-mllvm", "-asan-mapping-offset=0x20000000", "-mllvm", "-asan-globals=0"]
# How a checked program's game files are built unless --game-opt says
# otherwise: at the first optimisation level, where the checks cost half of
# what they cost without one, and with no function put into its callers, so
# that a report names the function the place is in. (Unoptimised, the files
# with the vector code written in the processor's own instructions lose
# those functions under the address checker; at the first level without
# this flag one inline-only function is lost to a stand-in.)
CHECKED_GAME_OPT = "1"
CHECKED_GAME_FLAGS = ["-fno-inline"]
# Stops the linker from dropping globals that it takes for unused under the
# address checker. Without this flag it would keep one of two class tables wrong.
ADDRESS_DRIVER_WORDS = ["-fno-sanitize-address-globals-dead-stripping"]
OVERRIDE_SETTING = "CCC_OVERRIDE_OPTIONS"
# --command: what a test needs beside the checkers
COMMAND_WORDS = [
    # the checkers make frames larger, and not every test has the function that a frame of more than 4 KB calls
    "-mstack-probe-size=8000000",
    # the port's runtime and the checkers' library have some functions of the same name
    "-Wl,--allow-multiple-definition",
    # the driver exports every function of a checked program, and the linker would keep a game file's unused ones for it,
    # with all that they ask for; only what a library loaded by the program takes from it is exported
    "-Wl,--no-export-dynamic", *("-Wl,--export-dynamic-symbol=__%s_*" % name for name in ("asan", "ubsan", "sanitizer")),
    "-Wno-unused-command-line-argument"]
# the runtime answers these three kinds itself, and its reports would not be the checker's
COMMAND_LEAVES_OUT = ("float", "bool", "promises")
# The exit status when nothing is new and the command itself failed. A checker takes address space and moves what a test
# may look for, so this is no finding; but a test that did not build ends so too, and nothing in it was looked at.
COMMAND_FAILED = 3
# Added to the checkers' own settings under --command: they leave these signals to the program. Some tests have a program
# stopped by a signal, and look at what the port makes of it.
COMMAND_RUN = ":handle_segv=0:handle_sigbus=0:handle_sigfpe=0:handle_sigill=0"

# the checkers' own settings for every run with them; settings adds the log's
# place. checks.c has a copy for a program that is started by hand, with two
# options more for the address checker: change both places
ADDRESS_RUN = "halt_on_error=0:detect_leaks=0:use_sigaltstack=0:detect_stack_use_after_return=1:" \
    "max_uar_stack_size_log=17:quarantine_size_mb=32:malloc_context_size=8:detect_odr_violation=0"
UNDEFINED_RUN = "halt_on_error=0:print_stacktrace=1"


def marked_names():
    """The game's functions that the files of MARKS stand in front of, as they name them."""
    return [name for path in MARKS for name in re.findall(r'^#define NAME_[A-Z_]+ "([^"]+)"', path.read_text(), re.M)]


def host_calls():
    """The host's calls that the linker is to bring to races_linux.h."""
    return re.findall(r"^RACES_HOST\([^,]+, (\w+),", RACES_SYSTEMS["linux"].read_text(), re.M)


def link_name(name):
    """A name as port/link.py's copies of the objects have it for the linker."""
    return name.replace("@", "~")


def undefined_words(text):
    """--undefined's value as its words: None when it is not given, the default set for a bare option."""
    if text is None:
        return None
    words = [w for w in re.split(r"[,\s]+", text) if w] or list(UNDEFINED_DEFAULT)
    unknown = [w for w in words if w not in UNDEFINED]
    if unknown:
        raise ValueError("--undefined: %s is none of %s" % (", ".join(unknown), ", ".join(UNDEFINED)))
    return [w for w in UNDEFINED if w in words]


def minimal_words():
    """The compiler's words for the checker's smallest form, whose functions undefined.c has."""
    return ["-fsanitize=" + ",".join(UNDEFINED[kind][0] for kind in MINIMAL), "-fsanitize-minimal-runtime",
            "-fsanitize-recover=all", "-fno-sanitize-link-runtime"]


def windows_link(threads=False):
    """port/link.py's words for a Windows program with the checker's smallest form (minimal_words), or with the race detector,
    and the environment that goes with them."""
    if threads:
        found = settings(threads=True)
        return found["link_args"], dict(os.environ, **{OVERRIDE_SETTING: found["override"]})
    words = minimal_words() + ["-Wno-unused-command-line-argument"]
    options = ["--game-opt", CHECKED_GAME_OPT, "--define", MINIMAL_DEFINE]
    options += ["--flag=" + flag for flag in CHECKED_GAME_FLAGS + ["-fno-wrapv"]]
    return options, dict(os.environ, **{OVERRIDE_SETTING: "# " + " ".join("+" + w for w in words)})


def settings(address=False, undefined=None, pools=True, game_opt=None, threads=False):
    """What a build and a run with these checkers are given:
    {"override": the driver's setting or None, "link_args": port/link.py's,
     "run": {the checkers' own settings for the run, each with LOG where the
     reports go}, "tag": the folder's ending}. The ending has "t" for the race
     detector, "a" for the address checker, "p" for the game's pools marked,
     "u" for the undefined-behavior checker, with its words after it when they
     are not the default set. With no checker the ending is "plain" and the
     rest is empty, but for a --game-opt that was asked for."""
    checks = (["address"] if address else []) + [UNDEFINED[w][0] for w in undefined or () if UNDEFINED[w][0]]
    found = {"override": None, "link_args": ["--game-opt", game_opt] if game_opt else [], "run": {}, "tag": "plain"}
    if not checks and not undefined and not threads:
        return found
    words = ["-fsanitize=" + ",".join(checks), "-fsanitize-recover=all"] if checks else []
    link_args = ["--game-opt", game_opt or CHECKED_GAME_OPT] + ["--flag=" + f for f in CHECKED_GAME_FLAGS]
    if address:
        words += ADDRESS_DRIVER_WORDS
        if pools:
            words += ["-Wl,--wrap=" + link_name(n) for n in marked_names()]
            words.append("-Wno-unused-command-line-argument")
        link_args += ["--flag=" + f for f in ADDRESS_GAME_FLAGS]
        link_args += ["--source", "%s=%s" % THREAD_START]
        found["run"]["ASAN_OPTIONS"] = ADDRESS_RUN + ":log_path=LOG"
    if threads:
        words += RACES_WORDS + ["-Wl,--wrap=" + name for name in host_calls()] + ["-Wno-unused-command-line-argument"]
        found["run"][RACES_SETTING] = "LOG"
    if undefined:
        if "overflow" in undefined:
            link_args.append("--flag=-fno-wrapv")
        if "promises" in undefined:
            link_args += ["--define", PROMISES_DEFINE]
        found["run"]["UBSAN_OPTIONS"] = UNDEFINED_RUN + ":log_path=LOG"
    # "+" adds the word behind it to each of the driver's calls. "#" first: the driver does not say each word again at every call
    found["override"] = "# " + " ".join("+" + w for w in words) if words else None
    found["link_args"] = link_args
    found["tag"] = ("t" if threads else "") + ("a" if address else "") + ("p" if address and pools else "") + \
        ("" if not undefined else "u" if tuple(undefined) == UNDEFINED_DEFAULT else "u-" + "-".join(undefined))
    return found


# -------------------------------------------------------------------- the run

def clear_reports(folder, names="log*"):
    """Deletes what the checkers left in a folder at the last run: the logs, and the programs that races.c kept beside them."""
    for old in folder.glob(names):
        old.unlink()


def run_settings(found, folder):
    """The checkers' own settings for a run whose reports go into the folder, each as NAME=VALUE."""
    return ["%s=%s" % (name, value.replace("LOG", str(folder / "log"))) for name, value in sorted(found["run"].items())]


def drawing_threads(environ=os.environ):
    """{setting: number}: how many threads draw in a play with the race detector. A number that environ has for one stays."""
    return {name: environ.get(name) or RACES_DRAWING_THREADS for name in DRAWING_THREADS}


def build_tag(args, found):
    """The name of the build's folder under build/port: --tag, else checks- and the checkers' letters."""
    return args.tag or "checks-" + found["tag"]


def play_command(args, found, folder, rest, environ=os.environ):
    """port/play/run.py's command for this run. environ: the settings that the play will find."""
    tag = build_tag(args, found)
    cmd = [sys.executable, str(PLAY), "--tag", tag, "--name", args.name or tag, "--jobs", str(args.jobs)]
    for a in found["link_args"]:
        cmd.append("--link-arg=" + a)
    for setting in run_settings(found, folder):
        cmd += ["--env", setting]
    if RACES_SETTING in found["run"]:
        for setting in drawing_threads(environ).items():
            cmd += ["--env", "%s=%s" % setting]     # (one after the -- comes later and wins)
    return cmd + list(rest)


def play(cmd, env, ends_itself=False):
    """Runs port/play/run.py's command. Returns its exit status and what how_it_ended says of the game."""
    asked = argparse.ArgumentParser(add_help=False)     # (its --name and --out alone; a later one wins, as there)
    asked.add_argument("--name")
    asked.add_argument("--out", default=str(PLAYED))
    asked = asked.parse_known_args(cmd)[0]
    report = ROOT / asked.out / asked.name / "report.json"
    report.unlink(missing_ok=True)      # (the last run's: a play that is stopped writes none)
    status = subprocess.run(cmd, cwd=ROOT, env=env).returncode
    return (status, *how_it_ended(report, ends_itself))


def how_far(came, asked):
    """How many of the seconds that it was asked for a game was played, in words. asked: 0 for no limit."""
    if not asked:
        return "the game was played for %.1f seconds" % came
    return "the game was played for %s of the %g seconds it was asked for" % ("all" if came >= asked else "%.1f" % came, asked)


def how_it_ended(report, ends_itself):
    """What port/play/run.py's report says of a game: (how far it came, how it ended before its time), both in words. The second
    is None for a game that did not. The play's exit status is 0 for both. ends_itself: this play has an end before its
    seconds are over, at which the game ends itself with status 0. So does one with no limit, which somebody quits: that one
    also ends by the signal of Ctrl+C, as which the port takes a click that closes its window."""
    if not report.exists():
        return "the play left no report of how far the game came", None
    told = json.loads(report.read_text())
    asked, summary = told["settings"]["seconds"], told["summary"]
    end = summary["stop"].get("ended", {})
    if end.get("kind") == "time limit":
        return how_far(asked, asked), None
    words = end.get("words") or "the report does not say how it ended"
    ends = [r"\bexit 0\b"] * (ends_itself or not asked) + [r"\bby signal %d\b" % signal.SIGINT] * (not asked)
    at_its_end = any(re.search(end, words) for end in ends)
    return how_far(summary.get("reached", {}).get("seconds", 0), asked), None if at_its_end else words


def say_not_clean(logs, came, ended=None):
    """Says it, in one sentence, when something of a run was not looked at: the race detector ended a program or had no room for
    something, by these logs, or the game ended before its time. came and ended: the two answers of how_it_ended. Returns
    whether it was so: such a run is no clean one, whatever was found."""
    why = [ended] if ended else []
    why += ["the race detector: " + limit for limit in reports.race_limits(reports.read_logs(logs)[0])]
    if why:
        print("checks: this is no clean run: %s, and what did not run, or found no room, has no findings (%s)" % (
            came, "; ".join(why)))
    return bool(why)


def command_environment(address, undefined, folder, threads=False, dry_run=False):
    """The environment that puts the checkers into every compiler call of a command, and their reports into the folder. The
    caller sees to it that a checker is left when those of COMMAND_LEAVES_OUT are taken away. What the command's links need
    beside the checkers' library (command_clock.c, races.c) is compiled into the folder here unless this is a dry run."""
    kinds = [w for w in undefined or () if w not in COMMAND_LEAVES_OUT]
    found = settings(address, kinds, pools=False, threads=threads)
    added = ADDRESS_GAME_FLAGS + clock_for_command(folder, dry_run) if address else []
    added += (races_for_command(folder, dry_run) if threads else []) + COMMAND_WORDS
    env = dict(os.environ, **{OVERRIDE_SETTING: " ".join([found["override"]] + ["+" + word for word in added])})
    if threads:
        env[WINDOWS_LINK_SETTING] = "%s /MAP" % (folder / "races.obj")  # (the map has the names for the reports)
    for setting, value in (line.split("=", 1) for line in run_settings(found, folder)):
        env[setting] = value + (COMMAND_RUN if setting != RACES_SETTING else "")
    return env


def clock_for_command(folder, dry_run):
    """host/command_clock.c made ready for the programs of a command, and the word by which each link takes it in."""
    made = folder / "command_clock.o"
    if not dry_run:
        folder.mkdir(parents=True, exist_ok=True)
        subprocess.run(["clang", "--target=i686-linux-gnu", "-O2", "-fPIC", "-c", str(COMMAND_CLOCK), "-o", str(made)], check=True)
    return ["-Wl,%s" % made]


def races_for_command(folder, dry_run):
    """races.c made ready for the programs of a command, which do not have the port's files, and the words by which each link
    takes it in: the linker's own, which a call that only compiles leaves alone. A library that such a program loads gets it
    too, and uses the program's (races_linux.h), but for dlsym: what that finds depends on who asks. A Windows program's link
    is told by WINDOWS_LINK_SETTING."""
    made = folder / "races.o"
    if not dry_run:
        folder.mkdir(parents=True, exist_ok=True)
        common = ["-O2", "-w", *RACES_WORDS, "-c", str(RACES), "-o"]
        linux = ["clang", "--target=i686-linux-gnu", "-fPIC", "-ftls-model=initial-exec", "-mstackrealign", *common, str(made)]
        windows = ["clang", "--target=i686-pc-windows-msvc", *common, str(made.with_suffix(".obj"))]
        for command, compiling in [(command, subprocess.Popen(command)) for command in (linux, windows)]:
            if compiling.wait():
                raise subprocess.CalledProcessError(compiling.returncode, command)
    shared = ["__tsan_*"] + ["__wrap_" + name for name in host_calls() if name != "dlsym"]
    return ["-D" + RACES_GIVEN, "-Wl,%s" % made, *("-Wl,--export-dynamic-symbol=" + name for name in shared), "-ldl", "-lpthread"]


def link_command(args, found):
    return [sys.executable, str(LINK), "--compiler", "clang", "--tag", build_tag(args, found), "--jobs", str(args.jobs),
            "--reuse", "--port-opt", "3"] + found["link_args"]


def command_line():
    """The options and what each says of itself."""
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 epilog="What follows -- goes to port/play/run.py.")
    ap.add_argument("--address", action="store_true", help="the address checker, and the game's pools marked for it")
    ap.add_argument("--undefined", nargs="?", const="", default=None, metavar="LIST",
                    help="the undefined-behaviour checker: %s; or a list of %s" % (
                        ", ".join(UNDEFINED_DEFAULT), ", ".join(UNDEFINED)))
    ap.add_argument("--threads", action="store_true", help="the race detector, without the two others: memory that two "
                    "threads use in no order; the play draws with %s threads unless %s says otherwise, for the port's own "
                    "drawing and for Mesa's" % (RACES_DRAWING_THREADS, " or ".join(DRAWING_THREADS)))
    ap.add_argument("--no-pools", action="store_true", help="with --address: the game's own pools stay unmarked")
    ap.add_argument("--game-opt", choices=["1", "2", "3", "s"],
                    help="port/link.py's --game-opt (unset: %s with a checker, none without)" % CHECKED_GAME_OPT)
    ap.add_argument("--tag", help="port/link.py's folder under build/port (unset: checks- and the checkers' letters)")
    ap.add_argument("--name", help="the run's folder under build/checks and build/play (unset: the tag)")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled at once (6)")
    ap.add_argument("--known", default=str(reports.KNOWN), help="the list of known findings (port/checks/known.tsv)")
    ap.add_argument("--command", action="store_true", help="what follows -- is another command of the port's, such as a "
                    "folder's own test, and runs with the checkers in each of its compiler calls")
    ap.add_argument("--build-only", action="store_true", help="build the program with port/link.py and run nothing")
    ap.add_argument("--sort", nargs="+", metavar="LOG", help="sort the reports in these files and do nothing else")
    ap.add_argument("--dry-run", action="store_true", help="say the commands and the settings; build and run nothing")
    return ap


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    end = argv.index("--") if "--" in argv else len(argv)
    ap, rest = command_line(), argv[end + 1:]
    args = ap.parse_args(argv[:end])
    if args.sort:
        folder = OUT / (args.name or "sorted")
        try:
            if args.dry_run:
                reports.read_logs(args.sort)
                print("Sort %s against %s into %s" % (shlex.join(args.sort), args.known, folder))
                return 0
            new = reports.report(folder, args.sort, args.known)
            return 1 if say_not_clean(args.sort, "the logs do not say how far their programs came") or new else 0
        except OSError as error:
            print("checks: %s" % error, file=sys.stderr)
            return 1
    try:
        undefined = undefined_words(args.undefined)
    except ValueError as e:
        ap.error(str(e))
    if args.threads and (args.address or undefined):
        ap.error("--threads goes by itself: it has not been made to work beside another checker")
    if args.command and not (rest and (args.address or args.threads or set(undefined or ()) - set(COMMAND_LEAVES_OUT))):
        ap.error("--command needs a checker, and the command after --; of --undefined's checks it leaves out " +
                 ", ".join(COMMAND_LEAVES_OUT))
    found = settings(args.address, undefined, not args.no_pools, args.game_opt, args.threads)
    env = dict(os.environ)
    if found["override"]:
        env[OVERRIDE_SETTING] = found["override"]
    if args.command:
        folder, cmd = OUT / (args.name or "command"), rest
        env = command_environment(args.address, undefined, folder, args.threads, args.dry_run)
    else:
        folder = OUT / (args.name or build_tag(args, found))
        cmd = link_command(args, found) if args.build_only else play_command(args, found, folder, rest)
    if args.dry_run:
        print("%s=%s" % (OVERRIDE_SETTING, env.get(OVERRIDE_SETTING, "(unset)")))
        print(" ".join(shlex.quote(c) for c in cmd))
        return 0
    folder.mkdir(parents=True, exist_ok=True)
    clear_reports(folder)
    if args.build_only or not found["run"]:
        return subprocess.run(cmd, cwd=ROOT, env=env).returncode
    if args.command:
        status = subprocess.run(cmd, cwd=ROOT, env=env).returncode
        came, ended = "the command's own words say how far it came", None
    else:
        status, came, ended = play(cmd, env)
    logs = sorted(folder.glob("log.*"))
    new = reports.report(folder, logs, args.known)
    if args.threads and not logs:
        print(NOT_LOOKED_AT)
        return status or 1
    not_clean = say_not_clean(logs, came, ended)
    if args.command and status:
        print("checks: the command ended with status %d, which may be the checker's doing; read above how far it came: what did "
              "not run has no findings either" % status)
        status = 0 if new else COMMAND_FAILED
    return status or (1 if new or not_clean else 0)


if __name__ == "__main__":
    sys.exit(main())
