"""The command line of port/link.py: every option, and what is refused before anything is built."""

import argparse
import os
import sys

from .commands import GAME_OPT_FLAGS
from .common import APART_FLAG, APART_STATUS, LEFT_OUT_FLAG, LEFT_OUT_STATUS, MISSING_FLAG, MISSING_STATUS, SHORT_LINE
from .port_files import scratch_sources
from .run_endings import INTERRUPT_STATUS, STACK_WORDS
from .run_image import STACK_LIMIT_LEAST
from .run_settings import ONLINE_ADDRESS_SETTING, ONLINE_SETTINGS
from .samples import SAMPLE_MODULE_LOG, WATCH_ADDED_FILE, load_sample_module
from .scripts import script_body_list
from .stand_ins import STAND_INS_FILE, stand_in_elsewhere, stand_ins_offered
from .watches import WatchError, WatchFile, watch_parse
from .windows_places import WINDOWS_PLACES_FILE_SETTING
from .wine import WINDOWS_DESKTOP_SIZE, WINDOWS_DESKTOP_SIZE_RE

ON = dict(action="store_true")
LEVELS = ["1", "2", "3", "s"]


def add_build_options(ap):
    """What is built, with which compiler, and what of an earlier link is kept."""
    add = ap.add_argument
    add("--tag", default="link", help="the link's folder under build/port (default: link)")
    add("--jobs", type=int, default=8, help="files compiled at once (default: 8; 0: one for each processor)")
    add("--files", nargs="+", default=["src/*.cpp"],
        help="source files or globs, from the repository's root (default: src/*.cpp)")
    add("--compiler", choices=("gcc", "clang"), default="clang", help="game compiler (default: clang)")
    add("--target", choices=("msvc-elf", "linux"), default="msvc-elf",
        help="clang's target, as port/probe.py names it: the port's compiler (the default), or the PC's own names and calls")
    add("--game-build", help="define GAME_BUILD=1, which GCC's command does not by itself (clang's does): the source's "
        "drafts and the port's own lines", **ON)
    add("--no-game-build", help="clang: leave GAME_BUILD out, as the console's build does, to compare with it", **ON)
    add("--define", action="append", default=[], metavar="NAME[=VALUE]",
        help="a macro for the game's files and the port's own (repeatable)")
    add("--flag", action="append", default=[], metavar="FLAG",
        help="one more compiler flag for the game's files (repeatable; write --flag=-fno-rtti)")
    add("--port-flag", action="append", default=[], metavar="FLAG",
        help="one more compiler flag for the port's own C files in the Linux program (repeatable; write "
             "--port-flag=-fsanitize=undefined)")
    add("--game-opt", choices=LEVELS, metavar="LEVEL",
        help="build the game's files, and the port's C++ files, at -O<LEVEL>, with the flags that take away what the "
             "game's source does not keep to (%s); lists the loops too (--loops)" % " ".join(GAME_OPT_FLAGS["clang"]))
    add("--port-opt", choices=["0"] + LEVELS, metavar="LEVEL",
        help="build the port's own C files at -O<LEVEL> in place of the level their folder's command names")
    add("--host-fp", choices=["sse", "folder"], default="sse",
        help="the floating point of the port's own C files: 'sse' (the default) in SSE2 registers, unless a folder's "
             "command says otherwise; 'folder' as each folder's command has it")
    add("--online-native", default=True, help="system link and voice are real (port/online/README.md). This is the "
        "default. A run with no window stays off the network (%s=off) unless a setting of the network's (%s...) is "
        "given" % (ONLINE_ADDRESS_SETTING, ONLINE_SETTINGS), **ON)
    add("--no-online-native", dest="online_native", action="store_false",
        help="every networking, online and voice call is answered as a console with no network cable would answer it")
    add("--reuse", help="keep each object of an earlier link of this tag whose command, sources, headers and compilers "
        "are the same, and what was read of the unchanged source files", **ON)
    add("--relink", help="with --reuse --run: link the program again also when nothing has changed since the tag's last "
        "link, whose program otherwise starts at once", **ON)
    add("--source", action="append", default=[], metavar="PORTFILE=FILE",
        help="build FILE in the place of a port file in the Linux program: a scratch form, tried without changing the "
             "tree (repeatable; PORTFILE from the tree's root)")
    add("--stand-in", action="append", default=[], metavar="NAME",
        help="give a game global that nothing in the source sets a value before the game's main runs (%s offers: %s). Where "
             "the game's source fills the global itself, the stand-in is left out, and link.py says so"
             % (STAND_INS_FILE, ", ".join(stand_ins_offered()) or "none"))
    add("--no-join", help="leave a global that lies inside another object's record with memory of its own (to compare: "
        "the game reads zeros there)", **ON)
    add("--no-host-link", help="skip the link with the PC's libraries, and so the program that runs", **ON)
    add(LEFT_OUT_FLAG, help="go on without a port file that does not compile. Otherwise no program is made and link.py "
        "exits with %d" % LEFT_OUT_STATUS, **ON)
    add(MISSING_FLAG, help="go on when a program lacks a name it can come to, with a stand-in that ends the program there. "
        "Otherwise no program is made and link.py exits with %d (port/link/missing_known.tsv holds what may be missing)"
        % MISSING_STATUS, **ON)
    add(APART_FLAG, help="go on when a global that lies inside another object's record cannot be put there. Otherwise no "
        "program is made and link.py exits with %d" % APART_STATUS, **ON)


def add_list_options(ap):
    """What is listed beside the program."""
    add = ap.add_argument
    add("--check-tools", help="only list the tools the other options need, each with where it was found; exits with 1 when "
        "one is missing (every link looks first and stops there)", **ON)
    add("--short", help="for a player's start: no line longer than %d characters, and after a run one line that names the "
        "report in place of the whole" % SHORT_LINE, **ON)
    add("--compare", metavar="TAG", help="compare with an earlier link's folder: files that build now or no longer, names "
        "that are missing now or no longer, loops (compare.txt)")
    add("--loops", help="list the game's loops that only another thread's write, or nothing, can end (loops.tsv)", **ON)
    add("--no-loops", help="with --game-opt: leave that list out", **ON)
    add("--reach", help="clang: list the variables code reads or writes past the end of (reach.tsv), and the functions and "
        "globals the files do not agree on (signatures.tsv); half a minute more", **ON)


def add_run_options(ap):
    """The run of the Linux program."""
    add = ap.add_argument
    add("--run", nargs="?", type=float, const=30.0, default=None, metavar="SECONDS",
        help="run the program in the tag's run/ for SECONDS (default 30) and write where it stopped (run.txt, run.log). "
             "Ctrl+C ends it the same way, and link.py then exits with %d" % INTERRUPT_STATUS)
    add("--run-through", help="with --run: a stand-in for a missing function whose argument bytes its name gives says so once "
        "and returns zero, so the run lists the missing functions in the order the game comes to them (run-order.tsv)", **ON)
    add("--port-root", metavar="DIR", default=None,
        help="the folder the console's drives lie in for the run, or for both runs (default: a fresh one in the run's folder)")
    add("--keep-run-files", help="keep the drives and the picture a run made (deleted once run.txt has their numbers)", **ON)
    add("--press", action="append", default=[], metavar="BUTTON@SECONDS[/HOLD]",
        help="a scripted gamepad presses BUTTON (start-button, a-button, dpad-down, ...) SECONDS after the game's input "
             "starts, for HOLD seconds (default 0.5); repeatable, or a comma list")
    add("--pad-script", metavar="FILE",
        help="the scripted gamepad follows FILE instead (its form: port/runtime/gamepad_script.c)")
    add("--frame", nargs="?", type=int, const=0, default=None, metavar="N",
        help="write drawn picture N (without N the newest, at most one a second) to the run's folder; run.txt has its numbers")
    add("--trace-files", help="run under strace and list the files the program opens, by console drive (files.tsv)", **ON)
    add("--stack-words", type=int, default=STACK_WORDS, metavar="N",
        help="how many words of the stack a fault's report lists (default %d)" % STACK_WORDS)
    add("--stack-limit", type=int, default=None, metavar="KB",
        help="the main thread's stack limit for the run, at least %d KB" % STACK_LIMIT_LEAST)


def add_sample_options(ap):
    """What is read from the program while it runs."""
    add = ap.add_argument
    add("--sample", type=float, default=None, metavar="SECONDS",
        help="every SECONDS read each thread's place and callers, the game's scripts and clock, and the picture's numbers "
             "(samples.tsv, scripts.tsv); of a Windows run too, whose threads say their places where its start-up reads %s"
             % WINDOWS_PLACES_FILE_SETTING)
    add("--sample-module", default=None, metavar="'FILE [WORDS]'",
        help="call sample(view) of the Python file FILE after each sample of the Linux run, begin(view) before and "
             "end(view) after them, where it has them (port/link/README.md, \"A program of yours beside a run\"); what it "
             "says goes to %s" % SAMPLE_MODULE_LOG)
    add("--watch", action="append", default=[],
        metavar="[LABEL=]NAME[+OFFSET|-OFFSET|->OFFSET|+[INDEX&MASK]*SCALE...][:SIZE|:float[N]|:double]",
        help="read a value at each sample, from a global of the game on: +OFFSET adds, ->OFFSET follows the pointer there, "
             "+[INDEX&MASK]*SCALE adds an index, itself an earlier LABEL or an expression; 4 bytes unless :SIZE, :float or "
             ":double says otherwise (watch.tsv; repeatable)")
    add("--watch-file", default=None, metavar="FILE",
        help="more --watch values, one a line, which may be added while the run goes; %s answers each" % WATCH_ADDED_FILE)
    add("--script-body", action="append", default=[], metavar="N[,N...]|all",
        help="read the whole body of the scripts with these indexes in the level (script-bodies.txt; repeatable)")


def add_windows_options(ap):
    """The Windows program and its run under Wine."""
    add = ap.add_argument
    add("--windows", help="after the Linux link: the same sources as a Windows program too, once for each C library "
        "(windows/image-<library>.exe); with the port's compiler", **ON)
    add("--windows-library", action="append", default=[], metavar="NAME",
        help="the C library to link against: msvcrt or ucrtbase (repeatable; default: both)")
    add("--windows-dlls", metavar="DIR", default=None,
        help="the folder of 32-bit Windows DLLs whose export lists make the import libraries (default: Wine's)")
    add("--windows-source", action="append", default=[], metavar="PORTFILE=FILE",
        help="--source for the Windows program, whose start-up's files may be named too (repeatable)")
    add("--windows-run", nargs="?", type=float, const=30.0, default=None, metavar="SECONDS",
        help="run the first Windows program under Wine for SECONDS (default 30; windows/run.txt), before the Linux run")
    add("--windows-desktop", nargs="?", const=WINDOWS_DESKTOP_SIZE, default=None, metavar="WxH",
        help="with --windows-run: on a desktop of Wine's own that no display shows (default %s)" % WINDOWS_DESKTOP_SIZE)


def stop_unless(good, message):
    """Ends link.py with the message unless what the options ask for is good."""
    if not good:
        sys.exit(message)


def check_stand_ins(args):
    """--stand-in: each name once. One the file does not offer is refused here, unless the game's source fills its global in
    some build: that is decided once this link's build is known (stand_ins.py's choose)."""
    offered = stand_ins_offered()
    args.stand_in = list(dict.fromkeys(args.stand_in))
    unknown = [name for name in args.stand_in if name not in offered]
    answered = stand_in_elsewhere(unknown, True) if unknown else {}
    unknown = [name for name in unknown if name not in answered]
    stop_unless(not unknown, "--stand-in: %s not offered by %s (it offers: %s)" % (
        ", ".join(unknown), STAND_INS_FILE, ", ".join(offered) or "none"))


def check_watches(args):
    """--watch and --watch-file: a line that cannot be read is refused. One whose global the program lacks is listed after
    the run, and a line added to the file later is answered in WATCH_ADDED_FILE."""
    given = [("--watch", spec) for spec in args.watch]
    if args.watch_file is not None:
        stop_unless(args.sample, "--watch-file goes with --sample: its values are read at the samples")
        stop_unless(os.path.isfile(args.watch_file), "--watch-file: no such file: %s" % (args.watch_file or "none named"))
        args.watch_file = os.path.abspath(args.watch_file)
        known = set(spec.strip() for spec in args.watch)
        given += [("--watch-file %s:" % args.watch_file, spec) for spec in dict.fromkeys(WatchFile(args.watch_file).look(True))
                  if spec not in known]
    labels = {}
    for number, (option, spec) in enumerate(given):
        try:
            label, _, kind = watch_parse(spec, labels)
        except WatchError as e:
            sys.exit("%s %s: %s" % (option, spec, e))
        if label:
            labels[label] = (number, kind)


def check_samples(args):
    """What goes with --sample goes with it, and can be read."""
    if args.script_body:
        wrong = script_body_list(args.script_body)[1]
        stop_unless(not wrong, "--script-body: %s" % wrong)
        stop_unless(args.sample, "--script-body goes with --sample: the bodies are read at the samples")
    args.sample_module_loaded = None
    if args.sample_module is not None:
        stop_unless(args.sample and args.run is not None,
                    "--sample-module goes with --run and --sample: it is called after each sample")
        args.sample_module_loaded = load_sample_module(args.sample_module)


def check_runs(args):
    """The folder and the limits of a run."""
    root = args.port_root
    stop_unless(root is None or root and (os.path.isdir(root) or not os.path.exists(root)),
                "--port-root: %s (it names the folder the run's console drives map to)" % (
                    "%s is not a folder" % root if root else "no folder named"))
    if args.stack_limit is not None:
        stop_unless(args.run is not None, "--stack-limit goes with --run: it is the run's stack limit")
        stop_unless(args.stack_limit >= STACK_LIMIT_LEAST,
                    "--stack-limit %d: the least is %d KB" % (args.stack_limit, STACK_LIMIT_LEAST))
    if args.windows_desktop is not None:
        stop_unless(args.windows and args.windows_run is not None,
                    "--windows-desktop goes with --windows and --windows-run: it says where that run starts the image")
        stop_unless(WINDOWS_DESKTOP_SIZE_RE.match(args.windows_desktop),
                    "--windows-desktop %s: the desktop's size is WIDTHxHEIGHT in pixels, for example %s" % (
                        args.windows_desktop, WINDOWS_DESKTOP_SIZE))


def read_options(words=None):
    """The options as every step reads them, checked. Beside them: asked, each as it was given, and defaults, by which
    start_again.py knows a player's start; scratch_sources, --source's files; sample_module_loaded, --sample-module's."""
    ap = argparse.ArgumentParser(prog="port/link.py", description="The game and the port, compiled and linked into one program "
                                 "for Linux and, with --windows, for Windows. What each option and list is: "
                                 "port/link/README.md.")
    for title, add in (("what is built", add_build_options), ("lists", add_list_options), ("a run", add_run_options),
                       ("what a run is asked", add_sample_options), ("the Windows program", add_windows_options)):
        add(ap.add_argument_group(title))
    args = ap.parse_args(words)
    args.defaults = dict((action.dest, action.default) for action in ap._actions)
    check_stand_ins(args)
    args.scratch_sources, wrong = scratch_sources(args.source)
    stop_unless(not wrong, wrong)
    check_watches(args)
    check_samples(args)
    check_runs(args)
    stop_unless(not (args.loops and args.no_loops), "--loops and --no-loops exclude each other")
    stop_unless(not (args.game_build and args.no_game_build), "--game-build and --no-game-build exclude each other")
    args.asked = dict(vars(args))
    if args.jobs < 1:
        args.jobs = os.cpu_count() or 1
    return args
