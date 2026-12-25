#!/usr/bin/env python3
"""The port's first link: compile, link and list what the image lacks.

For every game source file (src/*.cpp by default) that the port's probe
accepts, compile it to an object with the probe's own command (-c -o in
place of -fsyntax-only), link every object into one 32-bit image with
unresolved symbols allowed, and write under build/port/<tag>/:

  obj/<file>.o, obj/<file>.log  one object and one log per source file
  results.json                  every file's status and first error
  source-index.json             what was read in each source file's text, for
                                the next link with --reuse
  start.json                    what the run image was made of (the command,
                                the tools and every file, by size and time),
                                for the next start with nothing changed
  codegen-fail.txt              files the probe accepts that do not compile
                                to an object, with the first error
  undefined.tsv                 every symbol the image still lacks, the
                                objects that reference it, its group, and
                                whether game objects name it or only the
                                port's own code does
  duplicates.tsv                every symbol two or more objects define
                                (strongly, or weak data of two sizes, or
                                weak data a strong definition of another
                                size overrides), and what the image kept
  type-clashes.tsv              globals whose objects disagree on the type:
                                one symbol on Linux, two in the console
                                build, whose names carry the type. With gcc
                                from debug information (a second, -g pass);
                                with a clang msvc target from the
                                Microsoft names themselves, which also show
                                functions that differ only in calling
                                convention or return type (--ms-native)
  type-clashes-text.tsv         the same question from the source text, for
                                every file whether it compiles or not
                                (unverified; #if GAME_BUILD and #if 0 kept
                                apart)
  platform-todo.tsv             platform-layer names by how many objects
                                reference them, and whether the game's
                                objects name each or only the port's own
                                code does (a question for the port's own
                                files, not a call the game needs)
  probe-platform-names.tsv      platform-layer names in the failing files'
                                probe logs, by how many files name them
                                (what the declarations step needs first)
  image.elf, link.log           the image (objects only, every missing name
                                left unresolved) and the linker's output;
                                Microsoft names are linked with GNU ld from
                                copies of the objects whose names have '@'
                                replaced (link-objects/), as both linkers
                                read '@' as a symbol version (GNU ld would
                                merge every class's parameterless member of
                                one name into one symbol)
  image-host.elf, host-link.log the same objects linked a second time through
                                the compiler driver with the host's start-up
                                code and 32-bit libraries, -no-pie
  host-check.tsv                where that link disagrees with the groups: a
                                name grouped runtime or compiler-helper that
                                it leaves missing, or one grouped otherwise
                                that it resolves (empty when they agree)
  port-resolved.tsv             names the game objects need that the port's
                                own code (every port/<folder>/*.c and
                                *.cpp: the compiler layer, the platform
                                layer, the runtimes and devices,
                                port/online, port/link; tests left out)
                                defines; those objects join every link
  port-left-out.tsv             every port file a link of this run leaves
                                out, the failing ones first: a file that
                                does not compile (for the Linux link, or
                                with --windows for Windows), with the place
                                and text of the compiler's first error and
                                its log; and the files left out by rule (a
                                test by its name, a file a folder deeper,
                                and in a Windows link the runtime's files
                                that are not in its Windows list)
  inside.tsv                    every global whose retail address lies inside
                                another object: joined to it where that is
                                one record, and why, or why not
                                (port/link/inside.py, inside_known.tsv)
  past.tsv                      every place the objects name before a variable
                                or past its declared end (port/link/past.py;
                                not with --game-opt); no file when there is
                                none
  shadows.tsv                   names a game object or the port's own code
                                defines that the host's runtime also defines
                                (in an executable an object's definition
                                takes the name for every caller, the
                                library's own included: so the port's
                                runtime keeps its Microsoft print forms in a
                                Windows link too)
  linux-names.tsv, linux-names/ a Linux-named link only (GCC, clang's
                                linux target): the bridge, a jump from each
                                plain or Itanium name the game calls to the
                                port's definition of it under its Microsoft
                                name (_Name@N, @Name@N, ?Name@@...), each
                                checked first against the declaration a
                                calling game file sees (convention and
                                argument bytes, with the link's compiler);
                                and from a constructor's or destructor's
                                complete-object variant to its base-object
                                one (or back) where only one is emitted (the
                                same function with no virtual base, and no
                                class in the game's source has one). The
                                port's C files are built with the host's
                                member call, so their members are bridged
                                too; a datum takes the Linux name in every
                                link copy, and a class's table of virtual
                                functions the port writes gets the Itanium
                                table the game's objects name, one jump a
                                slot. Every candidate, with why it was or
                                was not bridged; --no-linux-names leaves
                                the bridge out (and builds the port's C
                                files with Microsoft's member call)
  doubled.tsv                   every name the port's own code and the game's
                                source both define, which of the two both
                                programs hold, why, and what
                                port/link/doubled_known.tsv says of it
                                (port/link/whole.py has the rule)
  missing.tsv                   every function and variable a program lacks,
                                for Linux and with --windows for Windows:
                                whether the program can come to it, by which
                                functions, and what port/link/
                                missing_known.tsv says of it
  replaced.tsv                  a Linux-named link only: the game objects
                                a port object takes the place of
                                (port/link/member_tables.cpp: objects whose
                                tables of virtual functions the game source
                                builds by hand from standard-call functions,
                                which only Microsoft's member call reaches;
                                the port's forward a host member call
                                through the game's own table). The port
                                object marks each name; the game file's own
                                definition is made weak in the link's copy
                                of its object, and the last columns say what
                                the image kept; --no-member-tables leaves
                                them out
  runtime-calls.tsv             the C runtime functions the game's objects
                                call that no game object defines (memset,
                                sqrt, strncpy, ...): for each, where its
                                definition for the game comes from (a port
                                file that defines port_game_<name>, to
                                which the link's copies of the game's
                                objects are pointed: port/link/
                                game_runtime.c; otherwise the host's
                                library), the game and port objects that
                                name it, and with --count-calls --run how
                                often the game called it in the run and
                                when first; then the runtime and helper
                                names only the port's own code calls
  count/                        --count-calls: the counting entries, one in
                                front of each of those calls of the game's
  work-call/                    a counting entry in front of the game's sound
                                work call (in every ELF link whose game
                                objects call it), which the run reads
                                beside the devices' counters (progress.tsv's
                                "sound work calls"): the game's own sound
                                update, which the mixer's frame no longer
                                shows alone once the sound device renders
                                on a clock of its own
  keep/, keep.tsv               the generated units that keep out-of-line
                                copies of inline functions other files call
                                (each includes its game file whole; its
                                object replaces the file's), and every such
                                name with what became of it
  stand-ins.s, image-run.elf    the run image: the host link with the
                                port's start-up (port/link/start.cpp) and a
                                stand-in for every function still missing,
                                which reports the name and its caller and
                                ends the run, and a zero-filled stand-in
                                for every missing global; with --run,
                                run.log and run.txt say where a run stopped
  image-run.elf.debug           the run image's debug information (the port's
                                own C files are built with it), which a
                                debugger finds beside the image
  files.tsv, files-trace.txt    with --run --trace-files: the run goes under
                                strace, which records every file it opens by
                                name (paths, flags and results; nothing a
                                file holds), and files.tsv lists the ones in
                                a console drive's folder (its root's or one a
                                HALO2_PORT_DRIVE_<LETTER> names): opens,
                                failed opens, opens for writing, size
  loops.tsv                     with --loops or --game-opt: the loops of the
                                game's objects, with no call in them, that
                                only another thread's write can end (wait)
                                or nothing at all (endless), from
                                port/link/loops.py; --compare says which
                                waits of the earlier run are endless here
                                (the optimiser folded their read) and which
                                endless loops are gone
  reach.tsv                     with --reach: the locals, by-value parameters
                                and globals that code reads or writes past
                                the end of through their address, in this
                                file or in a function another file defines,
                                from port/link/reach.py; for a global, what
                                the image keeps in the bytes after it; and
                                each row held to port/link/reach_known.tsv,
                                the variables read through and explained
                                (new, reached farther, or listed and why)
  signatures.tsv                with --reach: the functions a caller passes
                                or is answered another way than the
                                definition says (a structure two files
                                define differently under one name, which a
                                Microsoft name does not show), and the
                                globals a file declares larger than they are
                                defined; each row held to
                                port/link/names_known.tsv
  bodies.tsv                    the port's compiler, unoptimised: the inline
                                functions and class tables two or more
                                objects define, of which the linker keeps
                                the first without a word, whose definitions
                                do not hold the same; which one the link
                                keeps; each row held to
                                port/link/names_known.tsv
  globals.tsv, globals/         the missing globals: each one's size (the
                                compiler's sizeof in a unit that includes a
                                game file using it), how it was sized, and
                                the declaration that game file sees
  summary.txt                   what is printed at the end

Groups of undefined symbols, decided by where each one is or is not
defined, never by a list of library names:

  game-not-compiled     a game or Havok function or global whose source is
                        in a file that does not compile yet
  game-other-signature  the same qualified name is defined by a built
                        object under another signature or type (a
                        declaration question for the game source)
  game-not-emitted      the definition is in a built file but its object
                        does not define it (preprocessor, static, or an
                        inline function no generated unit could keep)
  game-no-source        a game or Havok name with no definition in src/
  platform              declared under port/platform or port/compat, a
                        library function in config/functions.csv, declared
                        only locally by game source files and defined
                        nowhere (for a member: its class or namespace),
                        or declared by no game source file
  runtime               defined by the host's 32-bit C or C++ runtime
                        (nm -D on its shared libraries)
  compiler-helper       defined by the compiler's static support libraries
                        or start-up objects, or by the linker itself

It needs Python 3 with its standard library, the compiler (g++, or
clang++ with --compiler clang) and the C compilers the port's folders
name (clang, gcc), g++ with the host's 32-bit C and C++ libraries (which
it finds), GNU ld (ld.bfd) for Microsoft names or ld.lld (or ld)
otherwise, nm, readelf, objcopy and c++filt, and with Microsoft names
llvm-undname (the keep units below are found by the demangled names);
--windows also lld-link, llvm-readobj, llvm-dlltool, llvm-nm (or nm)
and a folder of 32-bit Windows DLLs. The gcc type check uses
llvm-dwarfdump when it is installed. No Wine is needed (but for
--windows-run). Before it builds anything link.py checks that what the
options need is installed, and stops with one line for each missing tool
(and its Debian and Ubuntu package) instead of a long error;
--check-tools lists every tool it would use and stops
(port/link/README.md, "Building and running the port", has a player's
steps).

The probe's command comes from port/probe.py when the worktree has it: its
command() builder when it has one (with the probe's own defaults for the
C++ standard and the default calling convention, --std and --cc to change
them), otherwise its GCC_FLAGS, INCLUDES, CLANG_COMMON and CLANG_TARGETS;
without port/probe.py, from the copy below. With clang the default target
is the port's compiler, msvc-elf, when port/probe.py defines it. Examples:

  python3 port/link.py --tag link-gcc
  python3 port/link.py --tag link-clang --compiler clang
  python3 port/link.py --tag linux --compiler clang --target linux
  python3 port/link.py --tag one --files src/actors.cpp src/ai.cpp
  python3 port/link.py --tag run --compiler clang --run    # and run the image
  python3 port/link.py --compiler clang --windows --check-tools   # what it needs

The run: the host's start-up code runs every file's static constructors
and calls main (port/link/start.cpp), which calls the game's own main
function; the run stops at the first function the image still lacks (or,
with --run-through, goes through each one whose argument bytes its name
gives), or at a fault, and run.txt says which and where (its "ended" row
names the kind in one word or two, whatever it is: fault, missing
function, signal, time limit, interrupt or exit, beside the note's own
words). A missing global
reads as zero (--no-global-stand-ins leaves it at address 0, where its
first use faults). A fault at a low address is named from the processor's
error code: a read, a write, or a call through a null pointer (plus the
field's offset), and a missing global only when some are left at 0; a fault
with no address is named from the faulting instruction: a general
protection fault at an SSE instruction that needs an aligned operand, or
the compiler's trap for code it treats as unreachable (ud2). At the
time limit run.txt lists every thread: what it was waiting in and the
image's code on its stack, read from /proc before the signal; after the
signal's report the run ends through exit (port/link/time_limit.c), so the
exit-time functions registered after main started run (the sound device's
output among them), and run.txt says how it ended (exit 5, or killed when it
was still going 10 s later; a fault in an exit-time function is reported, as
time_limit.c's thread lets its own faults' signals in). Every
thread the port's code starts gets the port runtime's alternate signal stack
(port/link/thread_start.c and the linker's wrap of the thread start),
so a stack overflow there is reported as on the main thread; so does
every thread a host library starts inside itself (the same file's own
definition of the thread start, which the dynamic loader gives the
libraries); the run counts both kinds with the devices' counters
(progress.tsv). That beginning also lets the fault signals in
(the host Vulkan device starts its threads with three of them blocked, and
a fault signal a thread blocks ends the process with no handler run), and at
the time limit run.txt says thread by thread whose each is, whether it has
the alternate stack and which fault signals it blocks (the threads' table
the beginning writes, read with /proc: thread_census; a thread with no row
was started past the image's thread start, as the C library's own are).
A player's start (--reuse --run, and no option that looks into the run)
that finds nothing changed since the tag's last link (start.json) starts the
image at once and goes through its own steps beside it; --relink links again
all the same. Ctrl+C during the run ends it the same way (the
run itself ignores the terminal's interrupt, which only link.py takes): the
report of where it was, run.txt and run.log, the run's folder emptied, then
the link's lists and summary, and link.py exits with status 130; a second
Ctrl+C while the run ends kills it. From the run's start until run.txt is
written the interrupt is noted, never raised (InterruptNotes), so one that
comes as the run ends by itself, or while its report is written, changes
nothing in the report: the run's own end is reported, and link.py still
exits with 130. A run image started by anything else (a player's terminal)
takes Ctrl+C, a termination request and a hang-up itself
(port/link/time_limit.c): it ends through exit, then by the same signal.
The run's console drives are a fresh run/root/ under
the tag's folder (the platform runtime's HALO2_PORT_ROOT; --port-root names
another, for the Windows run too), so the start-up's files
stay out of the user's data folder;
run.txt ends with what the run left in each drive, and then the drive
folders the run made (its cache partitions, saved games and preferences,
about 1.5 GB nominal) and the frame file are deleted, unless
--keep-run-files. --press plugs in a scripted gamepad (the port runtime's
own, from a script file link.py writes, or port/link/pad.c where the
runtime has none) that presses the game's buttons at the times given, so a
run goes past a screen that waits for one (the title screen's start
button); --frame has the graphics device write a presented frame, whose
numbers run.txt gives. --sample stops the run for a moment every few
seconds and reads each thread's call chain (the frame pointer chain, with
the frames of code that keeps no frame pointer found by their calls, below
the chain and between its links), the game's script threads and
game time, and the frame's picture (samples.tsv, scripts.tsv; a script
thread's expression to --script-depth levels of calls); with --watch, values
reached through pointers, offsets and indexes read from other watched
values or from expressions of their own, as whole numbers, floats or
doubles (watch.tsv), and with --watch-file those a file names,
one a line, which may grow while the run goes; with --sample-command,
a program of the caller's called after each sample, the run
going on again, with the run's process id, the sample's seconds and number
and the game time; with --sample-module, a Python file of the
caller's whose sample(view) is called then with what the sample read (the
watched values, the script threads, each thread's place) and the lines the
run's two streams wrote since the last call, and which can add watches;
the run stands still only while it is copied, and the call chains are
worked out once it goes on, those --sample-chains asks for. A
fault's report also follows the frame pointer chain from the faulting frame, so
the callers above a function with a large frame are named (run.txt's
frame rows). The fault handler runs on a thread's alternate signal stack
where the thread has one (the port runtime gives its threads one), and a
stack overflow's report reads the stack's words from the page past the
missing one, so a stack overflow is reported whole. The port
runtime's own line for a stack overflow, which comes first, goes to
run.txt's overflow rows, and names the report's fault a stack overflow
even below the stack pointer (a large frame's probe); --stack-limit KB
sets the run's stack limit, to see it in a game run.
--stand-in NAME gives a game global that nothing in the
source sets a value before the game's main runs (port/link/stand_ins.cpp,
one block a name; the names it offers are read from that file), so a run
passes the point where the game first uses it while the game source's
question stays open; the game's objects are the same with or without it.
A stand-in whose global the game source fills itself in the link (a
start-up registration that takes its address) is left out, and said, so
the game's own block is made. A name the file does not offer
is left out, and said, where the game source fills its global in either
build, and refused where it fills it in none.

--windows links the same sources as a Windows program too, after the
port's own link: the game's files and the keep units compiled for the
probe's msvc target, the port's own code built for Windows, the port's
Windows start-up, import libraries made from a folder of DLLs' export
lists, and lld-link, once for each C library DLL; windows/ under the tag's
folder lists what each image lacks. The recipe is port/README.md's ("What
a Windows build of the port needs"), and its pieces are read from
port/probe.py and port/runtime/test.py, not kept here (windows_link below).
The game's objects of the two programs are then held against each other
(port/link/two_programs_test.py): a function that asks the C library for one
thing on Linux and another on Windows is named, and results.json has it
("two_programs").
--windows-run runs that image under Wine with stand-ins, in a prefix that
needs no update; with --windows-desktop on a desktop of Wine's own with no
display driver, where its windows open and nothing reaches a display. The
Windows step comes before the Linux run (--run), so a long run does not hold
the Windows image back; Ctrl+C during the Windows run lets the program end
by itself (it gets the interrupt too; Wine is never stopped from here), and
the Linux run is then left out. With --sample the Windows run is sampled
too, read from its Wine process while it goes, never stopped: the game
time, the script threads, the --watch values (by the image's map) and the
picture, in windows/; and each thread's place and call chain where the
start-up answers a request for them (each
sample makes the file HALO2_PORT_WINDOWS_PLACES_FILE names, and the
start-up writes every thread's place, each held still in turn for its own
read, and removes the file; a start-up that reads no such setting answers
nothing, and the samples read no thread's place). A crash's
report names the thread that crashed first among the threads' places the
start-up then writes. The Windows program's streams
are kept whole in its run folder (windows/run/stdout.txt, stderr.txt);
windows/run.log keeps the last RUN_LOG_KEEP characters of each, and
its first line and run.txt's log row name each stream it cut with its whole
file.

--reuse keeps an object (and with --windows a Windows object) whose
command, the object's own path left out, is this run's and which is newer
than its source, the source files it includes by name, and every header:
so a new tag can start from a copy of another tag's obj/ (and windows/obj/,
windows/keep/, windows/port/). The port's own objects (obj/port/) are kept
by the same rule. The
port's own code joins every link: each port/<folder>/*.c and *.cpp (tests
left out); a file one folder deeper (port/<folder>/<sub>/) stays out of the
image.

A port file that does not compile is left out of its link, and an image
without it may link with no name missing (a file that only registers a
start-up step is called by no one). So link.py names every such file, with
the place and text of the compiler's first error (the summary and
port-left-out.tsv), and fails the step: the run image is not linked or run
(the Linux link's lists are still written), with --windows the Windows
image is not linked, and link.py exits with status 3 after its lists.
--allow-left-out lets a link go on without the file, still named. The
compiler layer's file and the runtime's own are needed by every Windows
image, whatever the flag. Files left out by rule are listed too and fail
nothing. A Windows image that lacks a name one of the port's own files
refers to fails its step too: each such name on a line of its
own, no Windows run, link.py's status 4; --allow-missing lets it go on.
And no program is made, for Linux or Windows, that lacks a function or a
variable the game can come to (port/link/whole.py): the last line names
each one, with the same status and the same option. missing.tsv lists
what a program lacks and never comes to, and port/link/missing_known.tsv
what it may lack.

--source PORTFILE=FILE builds FILE in PORTFILE's place in the Linux link
and its run (--windows-source does the same for the Windows image, the
start-up's files among them): a scratch form of a port
file, linked and run without changing the tree.
FILE takes PORTFILE's command and object name, with PORTFILE's folder on
the include path so its folder's headers stay in reach; the summary, the
log and results.json say which file was built. PORTFILE must be a file the
Linux link takes (no test, in a folder of port/). What link.py reads as
text (the stand-ins offered in port/link/stand_ins.cpp) it still reads
from the tree's own file.
"""

import argparse
import bisect
import collections
import concurrent.futures
import csv
import errno
import functools
import glob
import hashlib
import importlib.util
import io
import json
import os
import re
import shlex
import signal
import shutil
import struct
import subprocess
import sys
import threading
import time
import zlib
from pathlib import Path

# port/probe.py and port/runtime/test.py are loaded as modules: no compiled
# copy of them is left in a cache folder beside them
sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parent.parent

# The probe's command, used when this worktree has no port/probe.py that
# exposes it: a copy of port/probe.py's.
FALLBACK_GCC_FLAGS = ["-m32", "-msse", "-msse2", "-std=gnu++98", "-fsyntax-only",
                      "-fms-extensions", "-fshort-wchar", "-malign-double",
                      "-fpermissive", "-w", "-fmax-errors=50"]
FALLBACK_INCLUDES = ["-include", "port/compat/msvc.h", "-Iport/compat",
                     "-Iport/platform", "-Iinclude", "-Ibuild/port/shim"]
FALLBACK_SHIM_HEADERS = ("xtl.h", "xonline.h", "xhv.h")

# Code generation flags of the port's compiler (port/README.md's table) that
# the GCC probe command lacks; --port-flags adds them. A new-expression tests
# the allocation for null before it constructs, as the console's code does;
# no exceptions and no run-time type information, as the console build.
PORT_CODEGEN_FLAGS = ["-fcheck-new", "-fno-rtti", "-fno-exceptions"]

# What a GCC link adds to the probe's command when it builds the game's
# objects (and the port's C++ files, which are built as a game file is):
# the port's code generation flags above, which the clang
# targets' command already has (port/probe.py's CLANG_COMMON), and no stack
# protector, which the host's GCC may turn on by default and the console's
# compiler never had. The game uses no exception, no run-time type
# information and no stack check, so they change the object code, not what
# compiles; the probe's own command (what "the probe accepts" means) stays
# as it is. Without them the GCC objects name the host's exception and
# type-information support and its stack check's failure call, and each
# class with a table of virtual functions gets a type-information record
# that names its base classes' records. --gcc-probe-flags builds with the
# probe's command alone.
GCC_OBJECT_FLAGS = PORT_CODEGEN_FLAGS + ["-fno-stack-protector"]

# --game-opt LEVEL: the game's files at -O<LEVEL>, with each of these taking
# away something an optimising compiler assumes and the console's compiler
# did not, which the game's source does not keep to (port/link/README.md,
# "An optimised game build"): memory read through a pointer of another type;
# signed numbers that wrap round; a null pointer read or offset before it is
# tested; a function that ends without its result; an endless loop written
# on purpose; and a loop that waits for another thread by reading plain
# memory again, whose read clang's optimiser otherwise folds on a path with
# no call. -fno-strict-float-cast-overflow is left out on purpose: it turns
# a number too large for its type into the type's largest, and the console's
# conversion keeps the number's low bits. None of the GCC
# flags tried keeps that read (port/link/README.md), so a GCC build has the
# game's one such wait endless, and --loops shows it; GCC is not the port's
# compiler. The last flag is not the source's: it keeps a frame
# pointer in every function, as the unoptimised build does, so a fault
# report's frame pointer chain and the port runtime's callers (a stack
# overflow's line, the SSE fix-up's) name the callers in an optimised run
# too; without it -O2 uses that register for other things and the chain
# ends at once.
GAME_OPT_FLAGS = {
    "clang": ["-fno-strict-aliasing", "-fwrapv", "-fno-delete-null-pointer-checks", "-fno-strict-return",
              "-fno-finite-loops",
              "-mllvm", "-enable-load-in-loop-pre=false", "-fno-omit-frame-pointer"],
    "gcc": ["-fno-strict-aliasing", "-fwrapv", "-fno-delete-null-pointer-checks", "-fno-finite-loops",
            "-fno-omit-frame-pointer"],
}

STRONG_TYPES = set("TDBRGSCui")      # nm: defined, global, not weak
WEAK_TYPES = set("WV")               # nm: defined weak (inline, templates)
UNDEF_TYPES = set("Uwv")             # nm: undefined (w, v: weak undefined)

GROUPS = ("game-not-compiled", "game-other-signature", "game-not-emitted",
          "game-no-source", "platform", "runtime", "compiler-helper")

# undefined.tsv's last column: who names a missing name, the game's
# objects (which the port has to answer for the game), the port's own code
# only (which calls its host library as any host program does), or both
NAMED_BY_GAME, NAMED_BY_BOTH, NAMED_BY_PORT = "game", "game, port", "port"
# undefined.tsv's words for a function of the port's that one of its files
# calls through a weak reference and no file gives. Nothing fails, and what
# the function is for does not happen in the program
OPTIONAL_WHERE = "called by the port's own code only where there is one (a weak reference)"


def optional_line(rows):
    """The summary's line for the functions of undefined.tsv's rows that the
    port's own code would call and that no file of it gives, or None."""
    found = ["%s (called by %s)" % (r[1], r[4]) for r in rows if r[5] == OPTIONAL_WHERE]
    return found and "not in the program, and nothing fails for it: %s. A file of the port calls %s only where there is one, and " \
        "none gives %s" % ("; ".join(found), *(("it", "it") if len(found) == 1 else ("each", "them"))) or None


def named_by(objects, port_objs):
    """NAMED_BY_GAME, NAMED_BY_BOTH or NAMED_BY_PORT for the objects that
    reference a name."""
    if not objects - port_objs:
        return NAMED_BY_PORT
    return NAMED_BY_BOTH if objects & port_objs else NAMED_BY_GAME


def platform_work(rows):
    """The platform layer's work list from undefined.tsv's rows, by how many
    objects reference each name. A name only the port's own code asks for,
    and weakly, is not on it: the port calls that function only where there
    is one, so nothing waits for it."""
    return sorted((r for r in rows if r[0] == "platform" and not (r[6] and r[7] == NAMED_BY_PORT)),
                  key=lambda r: (-r[3], r[1]))

KINDS = ("platform layer", "C library", "SSE", "keyword", "inline assembly",
         "jump past an initialisation", "Microsoft language rule", "layout",
         "other")

ENV = dict(os.environ, LC_ALL="C", LANG="C")


SHORT_LINE = 118
SAID_MOST = [None]             # --short: the most characters of a line said while the link goes


def said(text, most):
    """A line as say prints it: whole, or its first MOST characters."""
    return text if most is None or len(text) <= most else text[:most - 4].rstrip() + " ..."


def say(*a):
    if SAID_MOST[0] != 0:       # 0: the program runs already, and its player has no use for the link's steps
        print(said(" ".join(str(x) for x in a), SAID_MOST[0]), flush=True)


# ---------------------------------------------------------------- commands

def load_probe():
    """port/probe.py as a module, when this worktree has one."""
    path = ROOT / "port" / "probe.py"
    if not path.exists():
        return None
    try:
        spec = importlib.util.spec_from_file_location("port_probe", path)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        return mod
    except Exception as e:  # a broken probe must not stop the link
        say("note: port/probe.py did not load (%s); using the copied flags" % e)
        return None


@functools.lru_cache(maxsize=None)
def load_inside():
    """port/link/inside.py as a module (the names inside another object)."""
    path = ROOT / "port" / "link" / "inside.py"
    spec = importlib.util.spec_from_file_location("port_link_inside", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def load_whole():
    """port/link/whole.py as a module: what a program can come to and lacks,
    and which of two definitions it takes."""
    path = ROOT / "port" / "link" / "whole.py"
    spec = importlib.util.spec_from_file_location("port_link_whole", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def load_version_resource():
    """port/link/version_resource.py as a module (a Windows program's details)."""
    path = ROOT / "port" / "link" / "version_resource.py"
    spec = importlib.util.spec_from_file_location("port_link_version_resource", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def load_past():
    """port/link/past.py as a module (the places past a variable's end)."""
    path = ROOT / "port" / "link" / "past.py"
    # Its readers run in processes of their own. From Python 3.14 on those begin with nothing of this
    # program but its search path, and find the module there by its file's name.
    spec = importlib.util.spec_from_file_location(path.stem, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    sys.path.insert(0, str(path.parent))
    spec.loader.exec_module(mod)
    return mod


def load_two_programs():
    """port/link/two_programs_test.py as a module (the objects of the Linux and
    the Windows program held against each other)."""
    path = ROOT / "port" / "link" / "two_programs_test.py"
    spec = importlib.util.spec_from_file_location(path.stem, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = mod
    sys.path.append(str(path.parent))            # its readers' processes find it there (load_past)
    spec.loader.exec_module(mod)
    return mod


def probe_attr(probe, name, default):
    return getattr(probe, name, default) if probe is not None else default


def probe_namespace(args, probe):
    """The settings port/probe.py's command() reads, with the defaults its
    own main() gives them (C++ standard and default calling convention by
    compiler, no host headers, the compiler layer in port/compat)."""
    ns = argparse.Namespace(**vars(args))
    if ns.std is None and ns.compiler == "clang":
        ns.std = "gnu++11"
    if ns.cc is None:
        ns.cc = "fastcall" if ns.compiler == "clang" else "cdecl"
    ns.compat = "port/compat"
    ns.strip_asm = False
    ns.objects = False
    ns.host_dirs = []
    if ns.compiler == "clang" and args.host_headers and hasattr(probe, "host_include_dirs"):
        ns.host_dirs = probe.host_include_dirs()
    return ns


def base_command(args, probe):
    """The probe's syntax-only command for this compiler, without the file,
    and where its flags came from."""
    gcc_flags = list(probe_attr(probe, "GCC_FLAGS", FALLBACK_GCC_FLAGS))
    includes = list(probe_attr(probe, "INCLUDES", FALLBACK_INCLUDES))
    source = "port/probe.py" if probe is not None and hasattr(probe, "GCC_FLAGS") \
        else "copied from port/probe.py at 604ef0e15"
    targets = probe_attr(probe, "CLANG_TARGETS", {})
    if probe is not None and hasattr(probe, "command") and \
            (args.compiler == "gcc" or args.target in targets):
        # the probe's own command builder: its flags, standard, calling
        # convention default and include path, exactly as the probe runs
        ns = probe_namespace(args, probe)
        if ns.cc == "fastcall" and ns.compiler != "clang":
            sys.exit("--cc fastcall needs --compiler clang (GCC has no fastcall default)")
        marker = "@FILE@"
        cmd = list(probe.command(ns, marker, ROOT / "build" / "port"))
        if cmd and cmd[-1] == marker:
            cmd.pop()
        cmd = [c for c in cmd if c != marker]
        source = "port/probe.py command()" + (
            "" if args.compiler == "gcc" else ", clang target %s" % args.target) + \
            (", %s" % ns.std if ns.std else "") + ", %s default" % ns.cc
        if "-fsyntax-only" not in cmd:
            cmd.insert(1, "-fsyntax-only")
        return cmd, source
    if args.compiler == "gcc":
        cmd = ["g++"] + gcc_flags + includes
    else:
        if args.target in targets and hasattr(probe, "CLANG_COMMON"):
            extra = []
            if args.target.startswith("msvc") and hasattr(probe, "host_include_dirs"):
                for d in probe.host_include_dirs():
                    extra += ["-idirafter", d]
            cmd = ["clang++"] + list(targets[args.target]) + list(probe.CLANG_COMMON) + includes + extra
            source = "port/probe.py clang target %s" % args.target
        else:
            cmd = ["clang++", "--target=" + args.target] + \
                  [f for f in gcc_flags if f != "-m32"] + ["-fno-color-diagnostics"] + includes
            source += ", run with clang++ --target=" + args.target
            if "msvc" in args.target:
                # as port/probe.py's msvc targets at 604ef0e15: Microsoft's
                # compiler version and the host's C and C++ headers last
                cmd[2:2] = ["-fms-compatibility", "-fms-compatibility-version=13.10"]
                for d in host_include_dirs():
                    if "/lib/gcc/" not in d:
                        cmd += ["-idirafter", d]
    if "-fsyntax-only" not in cmd:
        cmd.insert(1, "-fsyntax-only")
    return cmd, source


def ensure_shims(probe):
    if probe is not None and hasattr(probe, "ensure_shims"):
        probe.ensure_shims()
        return
    shim = ROOT / "build" / "port" / "shim"
    shim.mkdir(parents=True, exist_ok=True)
    for h in probe_attr(probe, "SHIM_HEADERS", FALLBACK_SHIM_HEADERS):
        if not (shim / h).exists():
            (shim / h).write_text("")


# Every folder of port/ (one level) is the port's own code: the compiler
# layer, the platform layer, its runtimes and devices (port/runtime,
# port/graphics, ...), port/online and port/link's start-up. A new folder
# joins the link without a change here; tests are left out (is_port_test).
PORT_SOURCE_GLOBS = ("port/*/*.c", "port/*/*.cpp")

# The macro that turns on the online folder's native families (its README:
# every file there, both sides). A link defines it: system link is part of the
# game. --no-online-native leaves it out, and every call is answered as a
# console with no network cable answers it.
ONLINE_NATIVE_DEFINE = "-DPORT_ONLINE_NATIVE"
# the settings of that code begin so; the first says which address it takes
ONLINE_SETTINGS, ONLINE_ADDRESS_SETTING = "PORT_ONLINE_", "PORT_ONLINE_ADDRESS"
WINDOW_SETTING = "HALO2_PORT_WINDOW"


def off_the_network(env):
    """What a run adds to its environment env: the network off for one with no
    window, unless a setting of the network's is given. Such a run is a test's
    or a measurement's: several go side by side, and each would take the
    game's ports from the others, and none has a reason to send anything into
    the network it happens to be in. A game in a window is somebody's, and
    has its network."""
    if env.get(WINDOW_SETTING) == "1" or any(name.startswith(ONLINE_SETTINGS) for name in env):
        return {}
    return {ONLINE_ADDRESS_SETTING: "off"}


# --stand-in NAME: the stand-ins a run may ask for, one block of
# port/link/stand_ins.cpp each, turned on by its macro (the prefix and the
# name). The names are read from the file, so a new block needs no change
# here; with none asked the file compiles to an empty object.
STAND_INS_FILE = "port/link/stand_ins.cpp"
STAND_IN_PREFIX = "PORT_LINK_STAND_IN_"
STAND_IN_RE = re.compile(r"^\s*#\s*if(?:def\s+|\s+defined\s*\(?\s*)" + STAND_IN_PREFIX + r"(\w+)", re.M)
STAND_IN_LINE_RE = re.compile(r"^port link: stand-in: (.*)$", re.M)


def stand_ins_offered(root=None):
    """The names port/link/stand_ins.cpp offers (its PORT_LINK_STAND_IN_
    blocks), in the file's order; none when the file is missing."""
    path = (root or ROOT) / STAND_INS_FILE
    try:
        text = path.read_text(errors="replace")
    except OSError:
        return []
    names = []
    for n in STAND_IN_RE.findall(text):
        if n not in names:
            names.append(n)
    return names


def stand_in_defines(args, src):
    """The macros --stand-in adds to the stand-ins' own file (and to no
    other file, so the game's objects are the same with or without it)."""
    if src != STAND_INS_FILE:
        return []
    return ["-D" + STAND_IN_PREFIX + n for n in getattr(args, "stand_in", None) or ()]


# The game source's own answer to a stand-in's question
# (port/window/demo.py's own_answers is the same rule): a start-up
# registration whose record holds the global's address, the kind
# src/havok_service_registration.cpp's GAME_BUILD block links into the physics
# library's list of services (a create function, the next record, the
# global the made object is kept in). The registration makes its object
# only into an empty global, and a stand-in fills the global before the
# game's main runs, so with both the game's start-up makes no object of its
# own: the menus run on the stand-in's, until the game tears its services
# down and makes them again, at the first level's load (havok_registered_services_release
# sets each global back to zero).
# Found by the global's address taken in a game file (src/*.cpp,
# include/*.h): not in a comment or a string, not a logical and, not a
# field's address through it (&g->field), not a longer name; and only in
# code this link compiles (not inside '#if 0', nor inside '#if GAME_BUILD'
# in a link without it, nor inside '#if !GAME_BUILD' in one with it), in a
# source file of this link or in any header. link.py leaves such a
# stand-in out of the link and says so, before it builds, in the run's
# notes and in run.txt (stand_in_choice).
# A name the file does not offer (a retired stand-in) is not refused where
# the game source fills its global itself in either build (scripts
# that pass --stand-in g_484b38 by default link on): it is left
# out, in a link where the game does not fill it too (a GCC link has no
# GAME_BUILD), with words that say so; one the game fills in no build is
# refused before anything is built.
OWN_ANSWER_SOURCES = (("src", "*.cpp"), ("include", "*.h"))
SOURCE_TOKENS_RE = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/', re.S)


def code_only(text):
    """text with its comments and its string and character literals
    blanked (each newline kept, so line numbers stay)."""
    return SOURCE_TOKENS_RE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def stand_in_own_answers(names, game_build, files=None, root=None):
    """{name: "file:line" of the first place a game file takes the global's
    address} for the names (of --stand-in) the game source fills itself in
    this link (OWN_ANSWER_SOURCES): game_build, whether the link defines
    GAME_BUILD; files, the link's source files (relative to the root; a
    src/ file outside them is not linked), None for every one."""
    root = root or ROOT
    names = list(names)
    if not names:
        return {}
    pattern = re.compile(r"(?<![&\w])&\s*(?:::\s*)?(%s)\b(?!\s*(?:->|\.|\[|\())" % "|".join(map(re.escape, names)))
    linked = None if files is None else set(os.path.normpath(f) for f in files)
    found = {}
    for folder, pat in OWN_ANSWER_SOURCES:
        for path in sorted((root / folder).glob(pat)):
            rel = "%s/%s" % (folder, path.name)
            if folder == "src" and linked is not None and rel not in linked:
                continue
            try:
                data = path.read_bytes()
            except OSError:
                continue
            if not any(n.encode() in data for n in names):
                continue
            raw = data.decode("latin-1")
            text = code_only(raw)
            index = None
            for m in pattern.finditer(text):
                if m.group(1) in found:
                    continue
                line = text.count("\n", 0, m.start()) + 1
                if index is None:
                    index = SourceIndex()
                    index.conditions(rel, raw)
                branch = index.branch_at(rel, line)
                if branch == "never" or (branch == 1 and not game_build) or (branch == 0 and game_build):
                    continue
                found[m.group(1)] = "%s:%d" % (rel, line)
    return found


def game_build_defined(cmd):
    """Whether a compile command defines GAME_BUILD (to anything but 0)."""
    on = False
    for c in cmd:
        m = re.fullmatch(r"-([DU])\s*GAME_BUILD(?:=(.*))?", c)
        if m:
            on = m.group(1) == "D" and (m.group(2) or "1").strip() != "0"
    return on


def build_words(game_build):
    return "GAME_BUILD=1" if game_build else "without GAME_BUILD"


def stand_in_own_lines(own, game_build, offered=(), elsewhere=None):
    """The words for each stand-in asked that the link leaves out
    (stand_in_choice): own, {name: place} of those whose global the game
    source fills itself in this link; elsewhere, {name: place} of those
    port/link/stand_ins.cpp (offered: its names) has no stand-in for whose
    global the game source fills only in the other build or in a file this
    link does not build."""
    lines = []
    for n in sorted(set(own) | set(elsewhere or ())):
        if n in own:
            lines.append("--stand-in %s: left out: the game source fills %s itself in this link (%s), through a "
                         "start-up registration that takes its address (%s); a stand-in would fill it before the "
                         "game's main runs, so the game's start-up would make no block of its own (it would make its own "
                         "only when it makes its services again, at the first level's load)%s" % (
                             n, n, build_words(game_build), own[n],
                             "" if n in offered else " (%s has no stand-in for it: retired)" % STAND_INS_FILE))
        else:
            lines.append("--stand-in %s: left out: %s has no stand-in for it (retired), and the game source fills "
                         "%s itself only in another build or another file (%s), not in this link (%s), so nothing "
                         "fills it in this run" % (n, STAND_INS_FILE, n, elsewhere[n], build_words(game_build)))
    return lines


def stand_in_choice(asked, offered, own, elsewhere=None):
    """--stand-in's names sorted for this link: (kept, left out, refused),
    each in the order asked, each name once. A name whose global the game
    source fills itself in this link (own: stand_in_own_answers') is left
    out; one port/link/stand_ins.cpp offers (offered) is kept; one it does
    not offer whose global the game source fills only in the other build or
    in a file this link does not build (elsewhere) is left out too (the
    stand-in is retired; other lanes' scripts still pass its name); any
    other is refused."""
    kept, left, refused = [], [], []
    for n in asked:
        if n in kept or n in left or n in refused:
            continue
        (left if n in own else kept if n in offered else left if n in (elsewhere or ()) else refused).append(n)
    return kept, left, refused


def stand_in_elsewhere(names, game_build, root=None):
    """{name: "file:line (build)"} for the names whose global the game
    source fills itself in some file of either build (any source file):
    the place stand_in_own_lines gives a retired stand-in the link leaves
    out though the game does not fill its global in this link."""
    found = {}
    for gb in (game_build, not game_build):
        rest = [n for n in names if n not in found]
        for n, where in stand_in_own_answers(rest, gb, root=root).items():
            found[n] = "%s, %s" % (where, build_words(gb))
    return found


# The game objects whose tables of virtual functions the game source builds
# by hand (port/link/member_tables.cpp): compiled with this macro in a link
# whose member call is not Microsoft's (a Linux-named one), empty otherwise.
# A port object marks each game name it replaces with a constant named
# REPLACES_PREFIX + the name; the marks are read from the objects.
# The C runtime calls the game's own objects make (port/link/game_runtime.c):
# a port object that defines GAME_RUNTIME_PREFIX + name is the game's own
# definition of name, and the link's copies of the game's objects call it
# (game_runtime_plan, rename_objects); the port's own code keeps the host's.
# --count-calls puts a counting entry (COUNT_PREFIX + name) in front of
# every such call, its counters in COUNT_TABLE, which the run reads.
GAME_RUNTIME_PREFIX = "port_game_"
COUNT_PREFIX = "port_count_"
COUNT_TABLE = "port_count_calls"
# The file's part for a Linux-named link (operator new and delete, the C++
# ABI's start-up and guard calls, the 64-bit division helpers, floorf: the
# host names such a link's game objects call), compiled in only there, so
# the port compiler's link names none of their host functions.
GAME_RUNTIME_FILE = "port/link/game_runtime.c"
GAME_RUNTIME_LINUX_DEFINE = "-DPORT_GAME_RUNTIME_LINUX_NAMES"

MEMBER_TABLES_FILE = "port/link/member_tables.cpp"
MEMBER_TABLES_DEFINE = "-DPORT_LINK_MEMBER_TABLES"
REPLACES_PREFIX = "port_link_replaces_"


def microsoft_names(args):
    """Whether the link's objects carry Microsoft names (and its member
    call is Microsoft's): clang with one of its msvc targets."""
    return args.compiler == "clang" and "msvc" in (args.target or "")


# The port's C files write the members they define and call (a class the
# game declares: port/library's page allocator, port/graphics' device) with
# __thiscall, Microsoft's member call. A Linux-named link's game objects
# make the host's member call (the object first on the stack, the caller
# takes the arguments off), which in C is a C call whose first parameter is
# the object: so in such a link __thiscall is read as that, and the bridge
# below can jump to those members (linux_names).
HOST_MEMBER_CALL_DEFINE = "-D__thiscall=__attribute__((cdecl))"


def host_member_call(args):
    """Whether the port's C files are built with the host's member call:
    a Linux-named link whose bridge is on."""
    return not microsoft_names(args) and not getattr(args, "no_linux_names", False)


def game_runtime_defines(args, src):
    """The macro that turns port/link/game_runtime.c's part for the game
    objects of a Linux-named link on: in any link whose objects do not
    carry Microsoft names (GCC, clang's linux target)."""
    if src != GAME_RUNTIME_FILE or microsoft_names(args):
        return []
    return [GAME_RUNTIME_LINUX_DEFINE]


def member_tables_defines(args, src):
    """The macro that turns port/link/member_tables.cpp on: in a
    Linux-named link, unless --no-member-tables."""
    if src != MEMBER_TABLES_FILE or microsoft_names(args) or getattr(args, "no_member_tables", False):
        return []
    return [MEMBER_TABLES_DEFINE]


def is_port_test(rel):
    """A test file of the port's own code, left out of the link: *_test.*
    and its helpers, *_test_*.* (a test's host side)."""
    base = os.path.basename(rel)
    return "_test." in base or "_test_" in base

# C flags for the port's host code when its folder does not name its own:
# the host's 32-bit ABI (as port/probe.py builds the runtime), the stack
# realigned on entry (the game's code keeps it 4-byte aligned, as
# Microsoft's ABI does; the host's code may assume 16 bytes), and the
# platform layer's headers, which a runtime file includes to check each
# call against the declaration the game is compiled with.
PORT_C_FLAGS = ["-std=c99", "-O1", "-w", "-mstackrealign", "-Iport/platform"]

# The Linux image is linked at a fixed address (-no-pie). A compiler for a
# Linux host builds code that may lie anywhere unless it is told not to: it
# reaches a variable through a table and keeps a register for that, one of
# the seven a 32-bit program has.
NO_PIC_FLAG = "-fno-pic"
PIC_WORD = re.compile(r"-f(no-)?(pic|PIC|pie|PIE)")


def with_no_pic(cmd):
    """A port C command for the Linux image with NO_PIC_FLAG at its end,
    unless it says itself which kind of code it wants."""
    return list(cmd) if any(PIC_WORD.fullmatch(f) for f in cmd) else list(cmd) + [NO_PIC_FLAG]


@functools.lru_cache(maxsize=None)
def folder_c_words(folder):
    """folder_c_command's words, read once a folder (a tuple, or None)."""
    import ast
    for py in sorted(glob.glob(str(ROOT / folder / "*.py"))):
        try:
            text = Path(py).read_text(errors="replace")
            # most of these files are long and name no such list
            tree = ast.parse(text) if "RUNTIME_CC" in text else None
        except (OSError, SyntaxError, ValueError):
            continue
        for node in tree.body if tree is not None else ():
            if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "RUNTIME_CC"
                                                    for t in node.targets):
                try:
                    flags = ast.literal_eval(node.value)
                except ValueError:
                    continue
                if not (isinstance(flags, list) and flags and all(isinstance(f, str) for f in flags)):
                    continue
                if flags[0] not in ("clang", "gcc"):
                    return None
                head = [flags[0]] + [f for f in flags[1:] if f.startswith(("--target", "-m32"))]
                if len(head) == 1:
                    head.append("-m32")
                return tuple(head + [f for f in flags[1:] if not f.startswith(("--target", "-m32", "-W"))] + ["-w"])
    return None


def folder_c_command(folder):
    """The C command a port folder gives its own host code, read (not run)
    from a RUNTIME_CC list in one of the folder's Python files (port/runtime's
    test names the compiler and flags its runtime is built
    with): its compiler (gcc or clang) and target, its flags without
    warnings; None when the folder names none. The folder's own compiler is
    kept whatever --compiler says, since its code may use what only that
    compiler reads (clang reads __stdcall in C on any x86 target, GCC only
    on Windows targets)."""
    words = folder_c_words(folder)
    return None if words is None else list(words)


def with_port_opt(cmd, level):
    """A port C command with its optimisation level replaced by -O<level>
    (--port-opt): every -O flag it names left out, the rest in order, the
    new level last. With no level, the command as it is."""
    if not level:
        return list(cmd)
    return [f for f in cmd if not re.fullmatch(r"-O[0-3sz]?", f)] + ["-O" + level]


# The port's own C files do their floating point in SSE2 registers, on Linux
# and on Windows (port/link/README.md, "The port's C files in SSE2"): -msse2
# -mfpmath=sse
# is added to each command unless the command names an -mfpmath of its own
# or turns SSE off (the owner's choice is kept). clang's i686 targets, the
# Windows one too, pick a processor with no SSE, so without these a port C
# file's float and double arithmetic is x87's. On Windows the probe's
# WINDOWS_PORT_CC names -msse2 (its files compile to the same instructions
# either way); the runtime's WINDOWS_CC, the start-up's command and the
# compiler layer's get the flags here where they lack them
# (windows_port_c_commands). The game's files keep the probe's command.
# --host-fp folder builds each port C file with its owner's command as it is.
HOST_FP_FLAGS = ["-msse2", "-mfpmath=sse"]


def with_host_fp(cmd, mode):
    """A port C command, Linux's or Windows', with the port's floating point
    (--host-fp): for 'sse' (the default) the flags of HOST_FP_FLAGS it does
    not name yet, added at its end, unless it names an -mfpmath of its own
    or an -mno-sse flag; for 'folder' the command as it is. (Linux code
    that the game's code calls needs -mstackrealign with SSE2: every
    folder's command and PORT_C_FLAGS have it. That realigns the frame but
    not the arguments, which clang still takes for 16-byte aligned: a
    function the game calls with 16 bytes of arguments or more reads them
    one by one, as port/link/game_runtime.c's PORT_GAME_READ does.
    Windows code needs nothing: clang realigns the stack for
    the Microsoft ABI's 4-byte alignment.)"""
    if mode == "folder" or any(f.startswith(("-mfpmath=", "-mno-sse")) for f in cmd):
        return list(cmd)
    return list(cmd) + [f for f in HOST_FP_FLAGS if f not in cmd]


def port_c_note(args):
    """The summary's words on the port's C commands: their optimisation
    level when --port-opt names one, and their floating point when it is
    not SSE2's (--host-fp folder)."""
    note = ", C files at -O" + args.port_opt if getattr(args, "port_opt", None) else ""
    if getattr(args, "port_flag", None):
        note += ", C files with " + " ".join(args.port_flag)
    if getattr(args, "host_fp", "sse") == "folder":
        note += ", C files with their folder's floating point (--host-fp folder)"
    return note


LOOPS_KEPT_FILE = "loops-kept.json"          # port/link/loops.py --kept: each object's rows by its bytes


def loop_rows(objects, out, jobs, reuse=False):
    """port/link/loops.py over the game's objects [(file, object path)]:
    ([(kind, file, function, address, instructions, listing)], the loops it
    gave up on), or (None, why not). With reuse only the objects that are
    not what they were at the last link are read."""
    by_path = dict((obj, src) for src, obj in objects)
    (out / "loops.rsp").write_text("".join(o + "\n" for _, o in objects))
    if not reuse:
        (out / LOOPS_KEPT_FILE).unlink(missing_ok=True)
    p = run([sys.executable, "port/link/loops.py", "--jobs", str(jobs), "--kept",
             os.path.relpath(out / LOOPS_KEPT_FILE, ROOT), "--list", os.path.relpath(out / "loops.rsp", ROOT)])
    (out / "loops.rsp").unlink()
    if p.returncode:
        return None, p.stderr.strip()[-300:] or "exit %d" % p.returncode
    rows = []
    for line in p.stdout.splitlines()[1:]:
        kind, obj, function, at, n, text = line.split("\t", 5)
        rows.append((kind, by_path.get(obj, obj), function, at, n, text))
    m = re.search(r"(\d+) loops grow", p.stderr)
    return sorted(rows), int(m.group(1)) if m else 0


def reach_commands(built, compile_cmd, port_built):
    """[(source, the command that builds it, with no -c, -o or source)] of
    the game's files and the port's own, the latter as built (or from
    their logs)."""
    out = [(r["file"], list(compile_cmd)) for r in built]
    for r in port_built:
        if r.get("command"):
            # a file built from its --source form: the form is what is read
            out.append((r.get("built_from") or r["file"], list(r["command"])))
            continue
        log = ROOT / (r["object"][:-2] + ".log")
        line = log.read_text(errors="replace").split("\n", 1)[0] if log.exists() else ""
        if " -c -o " in line and line.endswith(" " + r["file"]):
            out.append((r["file"], line.split(" -c -o ", 1)[0].split()))
    return out


NAMES_FOUND_FILE = "names-found.txt"         # port/link/reach.py --names, until signature_report reads it


def reach_rows(commands, out, jobs):
    """port/link/reach.py over [(source, command)]: ([(kind, access, file,
    function, variable, size, reached, at, calls)], its count line), or
    (None, why not). The names the files disagree about are left in out's
    NAMES_FOUND_FILE, for signature_report."""
    listed = out / "reach.cmds"
    listed.write_text("".join(json.dumps([s, c]) + "\n" for s, c in commands))
    (out / NAMES_FOUND_FILE).unlink(missing_ok=True)
    p = run([sys.executable, "port/link/reach.py", "--jobs", str(jobs), "--names",
             os.path.relpath(out / NAMES_FOUND_FILE, ROOT), os.path.relpath(listed, ROOT)])
    listed.unlink()
    lines = p.stdout.splitlines()
    if not lines or not lines[0].startswith("kind\t"):
        return None, p.stderr.strip()[-300:] or "exit %d" % p.returncode
    rows = [tuple(r[:5]) + (int(r[5]), int(r[6])) + tuple(r[7:9]) for r in (l.split("\t") for l in lines[1:])]
    return rows, "; ".join(p.stderr.strip().splitlines())


def game_address(name):
    """(a global's plain name, where the console's image has it) from its
    name in an object, or None (inside.py, address_said)."""
    m = re.match(r"\?(g_\w+)@@", name)
    said = load_inside().address_said(m.group(1)) if m else None
    return (m.group(1), said[1]) if said and not said[0] else None


def after_global(dsyms, name, size, reached):
    """What an image keeps in the bytes past a global that code reaches:
    (True, text) when each variable there is as far from it as the game's
    own addresses (config/globals.csv, g_<address>) put them, (False, text) when one is not or
    when nothing has a place there. dsyms: data_symbols with object names."""
    here = [a for a, _, n in dsyms if n == name]
    own = game_address(name)
    if not here:
        return False, "not in the image"
    start, end = (reached, 0) if reached < 0 else (size, reached)
    same, seen = True, []
    for a, n_size, n in dsyms:
        off = a - here[0]
        if n == name or off >= end or off + max(n_size, 1) <= start:
            continue
        m = game_address(n)
        kept = bool(m and own and m[1] - own[1] == off)
        same = same and kept
        seen.append("%s at %+d%s" % (name_parts(n, n)[0] if not m else m[0], off,
                                     "" if kept else " (not its place in the game)"))
    if not seen:
        return False, "nothing of the program's"
    return same, "; ".join(seen[:6]) + ("; %d more" % (len(seen) - 6) if len(seen) > 6 else "")


def reach_demangled(rows):
    """reach_rows' rows with the functions', the globals' and the calls'
    names demangled."""
    mangled = re.compile(r"\?[^\s()]+")
    dem = demangle_all(set(n for r in rows for n in [r[3], r[4]] + mangled.findall(r[8])))
    return [tuple(r[:3]) + (dem.get(r[3], r[3]), dem.get(r[4], r[4])) + tuple(r[5:8]) +
            (mangled.sub(lambda m: dem.get(m.group(0), m.group(0)), r[8]),) for r in rows]


# The variables --reach listed when its list was last read through, each with
# why it is or is not a fault (port/link/README.md, "Variables shorter than
# their use"). reach.tsv marks every row against it, and
# port/link/link_test.py's default run fails on a variable of the game's
# files that it lacks, or one reached farther than it says.
REACH_KNOWN_FILE = "port/link/reach_known.tsv"


def bare_name(text):
    """A demangled function's or variable's name alone, without its type,
    calling convention or parameters ('void __fastcall unit_begin_wandering(long)'
    -> 'unit_begin_wandering', 'unsigned char *g_online_presence_name_cache' -> 'g_online_presence_name_cache', a member
    with its class); the text itself when no name can be told."""
    t = text.strip()
    for tail in (" const", " volatile"):
        while t.endswith(tail):
            t = t[:-len(tail)].rstrip()
    if t.endswith(")"):
        depth, i = 0, len(t) - 1
        for i in range(len(t) - 1, -1, -1):
            depth += {")": 1, "(": -1}.get(t[i], 0)
            if depth == 0:
                break
        t = t[:i].rstrip()
        if t.endswith(")"):             # a pointer to a function: its name is in the first group
            t = t[t.rfind("(") + 1:-1]
    m = re.search(r"((?:[A-Za-z_]\w*(?:<[^<>]*>)?::)*~?[A-Za-z_][\w.]*)$", t)
    return m.group(1) if m else text


def reach_key(kind, file, function, variable):
    """A demangled reach row's variable as REACH_KNOWN_FILE names it: (kind,
    file, function, variable), the function's name bare; a global by its
    bare name, with '-' for the function, since every function that reaches
    past a global reaches the one variable."""
    if kind == "global":
        return (kind, file, "-", bare_name(variable))
    return (kind, file, bare_name(function), variable)


def read_reach_known(path=None):
    """REACH_KNOWN_FILE: {reach_key: (size, reached, why)}, or None when the
    tree has no list."""
    p = ROOT / (path or REACH_KNOWN_FILE)
    if not p.exists():
        return None
    lines = [l for l in p.read_text().splitlines() if l.strip() and not l.startswith("#")]
    known = {}
    for line in lines[1:]:
        c = line.split("\t")
        known[tuple(c[:4])] = (int(c[4]), int(c[5]), c[6] if len(c) > 6 else "")
    return known


def reach_against_known(drows, known, files=None):
    """Each demangled reach row held to the known list: ([each row's word],
    {key: state}), the state 'new' (the list lacks the variable), 'farther'
    (a byte reached past what the list says), 'resized' (another size, reached
    no farther) or 'gone' (listed, and no row now; only a variable of one of
    the files read, when files names them)."""
    words, state = [], {}
    rank = {"farther": 2, "resized": 1}
    seen = set()
    for r in drows:
        key = reach_key(r[0], r[2], r[3], r[4])
        seen.add(key)
        if key not in known:
            words.append("new: not in " + REACH_KNOWN_FILE)
            state[key] = "new"
            continue
        size, reached, why = known[key]
        if (r[6] >= 0 and r[6] > max(reached, size)) or (r[6] < 0 and r[6] < min(reached, 0)):
            word, what = "farther than listed (%d of %d there)" % (reached, size), "farther"
        elif r[5] != size:
            word, what = "listed with size %d (%s)" % (size, why), "resized"
        else:
            word, what = "listed (%s)" % why, None
        words.append(word)
        if what and rank[what] > rank.get(state.get(key), 0):
            state[key] = what
    for key in known:
        if key not in seen and (files is None or key[1] in files):
            state[key] = "gone"
    return words, state


def reach_known_note(state, known):
    """One line on a reach list held to the known list (reach_against_known's
    states)."""
    by = collections.defaultdict(list)
    for key, what in sorted(state.items()):
        by[what].append(key[3] + ("" if key[2] == "-" else " in " + key[2]))
    return "held to %s (%d variables): %d new%s, %d reached farther%s, %d gone%s, %d resized" % (
        REACH_KNOWN_FILE, len(known), len(by["new"]), " (" + ", ".join(by["new"]) + ")" if by["new"] else "",
        len(by["farther"]), " (" + ", ".join(by["farther"]) + ")" if by["farther"] else "",
        len(by["gone"]), " (" + ", ".join(by["gone"]) + ")" if by["gone"] else "", len(by["resized"]))


def reach_report(args, built, compile_cmd, port_built, out, image, unlink):
    """Writes reach.tsv; returns its summary line."""
    rows, note = reach_rows(reach_commands(built, compile_cmd, port_built), out, args.jobs) \
        if args.compiler == "clang" else (None, "it reads clang's text form")
    if rows is None:
        return "variables reached past their end: not looked for (%s)" % note
    drows = reach_demangled(rows)
    known = read_reach_known()
    # (the port's files count too, under the name reach.py
    # was given: a listed variable of one that no row names any more is said
    # to be gone, as a game file's is)
    words, state = reach_against_known(drows, known, set(r["file"] for r in built) | set(
        r.get("built_from") or r["file"] for r in port_built)) \
        if known is not None else (["" for r in rows], {})
    dsyms = [(a, n, unlink.get(s, s)) for a, n, s in data_symbols(image)] if image.exists() else []
    moved, seen = 0, collections.Counter()
    with open(out / "reach.tsv", "w") as f:
        f.write("kind\taccess\tfile\tfunction\tvariable\tsize\treached\tat\tcalls\tafter it in the image\t"
                "in the known list\n")
        for r, d, word in zip(rows, drows, words):
            same, after = after_global(dsyms, r[4], r[5], r[6]) if r[0] == "global" else (True, "")
            moved += not same
            seen[(r[0] == "global", r[1])] += 1
            f.write("\t".join(d[:5] + (str(d[5]), str(d[6])) + d[7:9] +
                              (("as in the game: " if same and after else "") + after, word)) + "\n")
    return "variables reached past their end through their address: locals and by-value parameters %d written, " \
        "%d read; globals %d written, %d read, %d of these %d with other variables after them than in the game " \
        "(reach.tsv; %s); %s" % (seen[(False, "write")], seen[(False, "read")], seen[(True, "write")],
                                 seen[(True, "read")], moved, seen[(True, "write")] + seen[(True, "read")], note,
                                 reach_known_note(state, known) if known is not None
                                 else "no known list (%s) in this tree" % REACH_KNOWN_FILE)


def compare_loops(old_file, rows):
    """What became of an earlier run's waits and endless loops (its
    loops.tsv): one summary line and its details, by file and function."""
    try:
        old_rows = list(csv.reader(open(old_file), delimiter="\t", quoting=csv.QUOTE_NONE))[1:]
    except OSError:
        return None, []
    def kinds_of(rs, f, s):
        out = collections.defaultdict(set)
        for r in rs:
            out[(r[f], r[s])].add(r[0])
        return out
    # loops.tsv: kind, file, function, name, ...; rows: kind, file, name, ...
    was, now = kinds_of(old_rows, 1, 3), kinds_of(rows, 1, 2)
    folded = sorted(k for k in now if "endless" in now[k] and "endless" not in was.get(k, ()) and "wait" in was.get(k, ()))
    dropped = sorted(k for k in was if "endless" in was[k] and k not in now)
    dem = demangle_all(set(n for _, n in folded + dropped))
    line = "against the earlier run: functions whose wait is now endless (its read folded): %d; whose endless loop " \
        "is gone: %d" % (len(folded), len(dropped))
    return line, ["%s\t%s\t%s" % (what, f, dem.get(n, n)) for what, ks in
                  (("wait now endless", folded), ("endless loop gone", dropped)) for f, n in ks]


def whole_game(built):
    """Whether a link has every game file."""
    return set(expand_files(["src/*.cpp"])) <= set(r["file"] for r in built)


def port_link_files(root=None):
    """The port's own files the Linux link takes, in the order it builds
    them: every PORT_SOURCE_GLOBS file that is no test. root: the tree
    (default the repository's)."""
    root = Path(root) if root is not None else ROOT
    files = []
    for pat in PORT_SOURCE_GLOBS:
        for h in sorted(glob.glob(str(root / pat))):
            rel = os.path.relpath(h, root)
            if not is_port_test(rel) and rel not in files:
                files.append(rel)
    return files


def port_object_stem(src):
    """the name of a port file's objects, without their ending"""
    return src.replace("/", "__").rsplit(".", 1)[0]


def one_object_twice(files):
    """What stops the link before it builds anything: two of the port's own
    files whose objects would have one name (in.c and in.cpp in one folder),
    so that one would be lost without a word. A sentence, or None."""
    by_name = {}
    for src in files:
        by_name.setdefault(port_object_stem(src).lower(), []).append(src)
    twice = [" and ".join(those) for those in by_name.values() if len(those) > 1]
    return None if not twice else "%s: files of one name in one folder are built into one object, so one of them would not " \
        "be in the program. Give each a name of its own, whatever its ending" % "; ".join(twice)


def one_name_in_two(tables):
    """What stops the link before the linker runs: a function or global that
    two of the port's own files define, of which the linker would keep the
    first without a word. tables: [(file, its object's symbols)]. A
    sentence, or None. (A port file's name that the game has too is meant:
    the port's is kept, and duplicates.tsv lists it.)"""
    found = {}
    for src, symbols in tables:
        for name in {n for n, kind, _ in symbols if kind in STRONG_TYPES}:
            found.setdefault(name, []).append(src)
    twice = sorted((name, those) for name, those in found.items() if len(those) > 1)
    return None if not twice else "%s%s. The program would have the first one only: make one of them static, or give it " \
        "another name" % ("; ".join("%s is defined in %s" % (name, " and in ".join(those)) for name, those in twice[:5]),
                          "; and %d more names" % (len(twice) - 5) if len(twice) > 5 else "")


SOURCE_FLAG = "--source"


def scratch_sources(pairs, root=None, cwd=None):
    """--source PORTFILE=FILE, checked: ({port file: the file built in its
    place}, None), or (None, what is wrong with the first pair that is).
    PORTFILE is named from the tree's root and must be a file the Linux
    link takes; FILE is named from where link.py was started (or by its
    whole path), must exist, and is kept from the tree's root when it lies
    inside the tree (the compilers run there), else by its whole path."""
    root = Path(root) if root is not None else ROOT
    taken = port_link_files(root)
    found = {}
    for pair in pairs:
        port_file, sep, other = pair.partition("=")
        port_file = os.path.normpath(port_file) if port_file else port_file
        if not sep or not port_file or not other:
            return None, "%s %s: it wants PORTFILE=FILE" % (SOURCE_FLAG, pair)
        if port_file not in taken:
            why = "is a test, which no link takes" if is_port_test(port_file) and (root / port_file).is_file() \
                else "is no file of the port the Linux link takes (a C or C++ file in a folder of port/, named " \
                     "from the tree's root)"
            return None, "%s %s: %s %s" % (SOURCE_FLAG, pair, port_file, why)
        whole = os.path.abspath(os.path.join(cwd or os.getcwd(), other))
        if not os.path.isfile(whole):
            return None, "%s %s: no file %s" % (SOURCE_FLAG, pair, other)
        if port_file in found:
            return None, "%s %s: %s is given twice" % (SOURCE_FLAG, pair, port_file)
        if port_file.rsplit(".", 1)[-1] != whole.rsplit(".", 1)[-1]:
            return None, "%s %s: %s is built by its ending (%s), which FILE's must be too" % (
                SOURCE_FLAG, pair, port_file, "." + port_file.rsplit(".", 1)[-1])
        inside = os.path.relpath(whole, root)
        found[port_file] = whole if inside.startswith("..") else inside
    return found, None


def source_built(port_file, scratch):
    """What a compile of port_file ends with: the file to build (its
    --source form when it has one) after the flags that keep port_file's
    own folder's headers in reach of a form that lies elsewhere: in reach
    of its quoted includes only (-iquote), which is where the compiler
    looks for the file itself. A plain include path would put the folder
    in front of the host's headers too, and a form of the compiler layer's
    own C file (port/compat, whose headers are named as the C library's)
    would read those in the host's place and not compile."""
    other = scratch.get(port_file)
    if other is None:
        return [], port_file
    return ["-iquote", os.path.dirname(port_file) or "."], other


def build_port_sources(args, compile_cmd, objdir, compiles=None):
    """The port's own code (its C runtime, the platform layer's
    implementations, the start-up), compiled into objects that join the
    link, so the names they define are no longer missing. C files are built
    for the host's own 32-bit ABI, as port/probe.py builds the runtime, with
    the command their folder names (folder_c_command) or PORT_C_FLAGS; C++
    files as a game file is. Tests (*_test.*, *_test_*.*) are left out.
    The online folder's files get its native macro (--no-online-native leaves it out);
    in a Linux-named link port/link/member_tables.cpp gets its own
    (member_tables_defines), port/link/game_runtime.c its part for that
    link's game objects (game_runtime_defines), and the C files read
    __thiscall as the host's member call (host_member_call). A file with a
    --source form (args.scratch_sources) is built from that form, under its
    own command and object name; its result names the form
    ("built_from"). They are compiled args.jobs at once; with --reuse an
    object is kept by the Windows objects' rule (reusable, by the record
    beside it), and its result says so ("reused"). compiles: the Compiles
    of the link, shared with the game's files; the largest files go first
    (two of the graphics device's take 5 to 10 s each)."""
    files = port_link_files()
    scratch = getattr(args, "scratch_sources", None) or {}
    pdir = objdir / "port"
    if files:
        pdir.mkdir(parents=True, exist_ok=True)
    plan = []
    c_flags = {}
    for src in files:
        obj = pdir / (port_object_stem(src) + ".o")
        if src.endswith(".c"):
            folder = os.path.dirname(src)
            if folder not in c_flags:
                c_flags[folder] = folder_c_command(folder) or (
                    (["gcc", "-m32"] if args.compiler == "gcc" else
                     ["clang", "--target=i686-linux-gnu"]) + PORT_C_FLAGS)
            # --port-opt: every port C file at one optimisation level in
            # place of the one its command names (the pixel stage takes
            # nearly all of a data run's time; the game's files keep the
            # probe's command)
            cmd = with_port_opt(c_flags[folder], getattr(args, "port_opt", None))
            # --host-fp: SSE2 arithmetic unless the folder names its own
            cmd = with_no_pic(with_host_fp(cmd, getattr(args, "host_fp", "sse")))
            if host_member_call(args):
                cmd = cmd + [HOST_MEMBER_CALL_DEFINE]
            cmd = cmd + game_runtime_defines(args, src) + list(getattr(args, "port_flag", None) or ())
        else:
            cmd = list(compile_cmd) + stand_in_defines(args, src) + member_tables_defines(args, src)
        if src.endswith(".c"):
            # --define reaches the port's C files as well as its C++ files (a
            # switch such as port/online's native one must be on in both)
            cmd += ["-D" + d for d in getattr(args, "define", ())]
        if getattr(args, "online_native", False) and src.startswith("port/online/"):
            cmd.append(ONLINE_NATIVE_DEFINE)
        reach, built_file = source_built(src, scratch)
        cmd += reach + ["-c", "-o", os.path.relpath(obj, ROOT), built_file]
        plan.append((src, obj, cmd, built_file))
    reuse = bool(getattr(args, "reuse", False))
    if plan:
        tools_state(), headers_state()            # read before the first compile, on one thread

    def result(job):
        src, obj, cmd, built_file = job
        # the command as a list too: an argument may hold spaces (a
        # --define's value), which the log's line cannot keep apart
        res = {"file": src, "status": "built", "object": os.path.relpath(obj, ROOT), "command": cmd[:-4]}
        if built_file != src:
            res["built_from"] = built_file
        return res

    def keep(job):
        src, obj, cmd, built_file = job
        if reuse and reusable(obj, [(cmd, "")], made_of(built_file), objdir) is not None:
            return dict(result(job), reused=True)
        return None

    def build(job):
        src, obj, cmd, built_file = job
        record, log = obj.with_suffix(".cmd"), pdir / (obj.stem + ".log")
        res = result(job)
        # an object of an earlier build never outlives a compile that fails
        for old in (record, obj):
            if old.exists():
                old.unlink()
        made = made_of(built_file)
        p = run(cmd)
        log.write_text(" ".join(cmd) + "\n" + p.stderr)
        if p.returncode == 0:
            write_record(record, reuse_record(cmd, objdir, made=made), built_file)
            return res
        f, ln, msg = first_error(p.stderr)
        del res["object"], res["command"]
        return dict(res, status="failed", error=msg, where="%s:%d" % (f, ln) if f else "",
                    log=os.path.relpath(log, ROOT))

    return list(kept_or_built(plan, keep, build, getattr(args, "jobs", 0) or 1, compiles,
                              lambda job: file_size(job[3])))


def file_size(path):
    try:
        return (ROOT / path).stat().st_size
    except OSError:
        return 0


def scratch_lines(port_results):
    """One summary line for each port file built from its --source form."""
    return ["  %s %s %s in its place (%s)" % (r["file"], "built from" if r["status"] == "built" else
                                              "NOT built: its form does not compile:", r["built_from"], SOURCE_FLAG)
            for r in port_results if r.get("built_from")]


# ------------------------------------------------- port files left out of a link

LEFT_OUT_COLUMNS = ("link", "file", "left out because", "fails the link", "where",
                    "the compiler's first error", "log")
LEFT_OUT_TEST = "a test, by its name (*_test.*, *_test_*.*)"
LEFT_OUT_FOLDER = "outside the link's folders (port/<folder>/ only, not deeper)"
LEFT_OUT_COMPILE = "does not compile"
LEFT_OUT_HEADER = "reads a header of the game's that GCC does not take"
LEFT_OUT_LINKS = {"linux": "Linux", "windows": "Windows"}     # a row's link, as the summary writes it


def port_files_by_rule(used=(), root=None):
    """The port's C and C++ files that a link leaves out by rule, whatever
    they hold: [(file, why)]: a test (is_port_test, its name) or a file
    outside PORT_SOURCE_GLOBS (not in a folder of port/, or deeper). used:
    files of those the link takes anyway (the Windows start-up's parts).
    root: the tree (default the repository's)."""
    root = Path(root) if root is not None else ROOT
    inside = set()
    for pat in PORT_SOURCE_GLOBS:
        inside.update(os.path.relpath(h, root) for h in glob.glob(str(root / pat)))
    rows = []
    for h in sorted(glob.glob(str(root / "port" / "**" / "*.c"), recursive=True) +
                    glob.glob(str(root / "port" / "**" / "*.cpp"), recursive=True)):
        rel = os.path.relpath(h, root)
        if rel in used:
            continue
        if is_port_test(rel):
            rows.append((rel, LEFT_OUT_TEST))
        elif rel not in inside:
            rows.append((rel, LEFT_OUT_FOLDER))
    return rows


def left_out_unbuilt(result, compiler):
    """The row of a port file that did not compile for Linux. It fails the
    link, but for one that GCC refuses in a header of the game's (inline
    assembly): GCC leaves out the game's own files for that too."""
    where = result.get("where", "")
    theirs = compiler == "gcc" and where.startswith("include/")
    return ("linux", result["file"], LEFT_OUT_HEADER if theirs else LEFT_OUT_COMPILE, "no" if theirs else "yes", where,
            result["error"], result.get("log", ""))


def left_out_failing(rows, link=None):
    """Of port-left-out.tsv's rows, the ones that fail a link (a file that
    does not compile), of one link or of every link."""
    return [r for r in rows if r[3] == "yes" and (link is None or r[0] == link)]


def left_out_named(rows):
    """The failing rows in words: each file with the place and text of the
    compiler's first error."""
    return "; ".join("%s (%s%s)" % (r[1], r[4] + ": " if r[4] else "", (r[5] or "?")[:200]) for r in rows)


def left_out_rules(rows, link):
    """A link's files left out by rule, counted by rule, in words."""
    rules = collections.Counter(r[2] for r in rows if r[0] == link and r[3] != "yes")
    return "; ".join("%d %s" % (n, why) for why, n in sorted(rules.items())) or "none"


def left_out_line(rows, link, allowed):
    """One summary line for a link's rows: the files that do not compile, by
    name with the first error, and the files left out by rule, counted by
    rule (port-left-out.tsv names each)."""
    failing = left_out_failing(rows, link)
    by_rule = left_out_rules(rows, link)
    if not failing:
        return "port files left out of the %s link: none that fails it; by rule: %s (port-left-out.tsv)" % (
            LEFT_OUT_LINKS[link], by_rule)
    return "port files left out of the %s link: %d DO NOT COMPILE: %s; %s; by rule: %s (port-left-out.tsv)" % (
        LEFT_OUT_LINKS[link], len(failing), left_out_named(failing),
        "%s lets the link go on without them" % LEFT_OUT_FLAG if allowed else
        "the link FAILS (%s lets it go on without them)" % LEFT_OUT_FLAG, by_rule)


def write_left_out(path, rows):
    """port-left-out.tsv: every port file a link of this run leaves out, the
    failing ones first."""
    with open(path, "w") as f:
        f.write("\t".join(LEFT_OUT_COLUMNS) + "\n")
        for r in sorted(rows, key=lambda r: (r[3] != "yes", r[0], r[1])):
            f.write("\t".join(str(x).replace("\t", " ").replace("\n", " ") for x in r) + "\n")


UNRESOLVED_RE = re.compile(r"undefined references? to `(.+?)'(?: follow)?$", re.M)


def host_unresolved(log):
    """The names a link with the host's libraries still leaves undefined,
    from GNU ld's --warn-unresolved-symbols lines (with --no-demangle, so
    the names are the objects' own). An executable keeps no trace of a name
    --unresolved-symbols=ignore-all dropped, so the log is the record."""
    return set(UNRESOLVED_RE.findall(log))


def expand_files(patterns):
    files = []
    for pat in patterns:
        hits = sorted(glob.glob(pat if os.path.isabs(pat) else str(ROOT / pat)))
        for h in hits:
            rel = os.path.relpath(h, ROOT)
            if rel not in files:
                files.append(rel)
    return files


def stem_of(src):
    rel = os.path.relpath(src, "src")
    if rel.startswith("..") or os.sep in rel:
        rel = src
    return os.path.splitext(rel)[0].replace(os.sep, "__")


def run(cmd, **kw):
    return subprocess.run(cmd, cwd=ROOT, env=ENV, capture_output=True, text=True,
                          errors="replace", **kw)


# ------------------------------------------------------------------ --reuse

# the headers any compile may read; port/compat's headers without a suffix
# (the C++ library's names it stands in for) are added by headers_state
REUSE_HEADER_GLOBS = ("include/**/*.h", "port/**/*.h", "src/**/*.h")
INCLUDE_NAMED_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"\n]+)"', re.M)
REUSE_TAG_WORD = "<tag>"            # the tag's folder in a command as --reuse compares it


class Compiles:
    """The compiles of one link, at most JOBS at once whichever pool asks
    for them: the port's files are compiled beside the game's.
    First come, first served: with a plain semaphore the thread that ends a
    compile takes the room again before one that waits for it wakes, and
    the second pool waited for the end of the first. As a context: once it
    is left by an exception (Ctrl+C), none starts any more, so that a pool
    still going ends with the compiles it has out."""

    def __init__(self, jobs):
        self.room, self.stopped = max(1, jobs), False
        self.line, self.changed = collections.deque(), threading.Condition()

    def __enter__(self):
        return self

    def __exit__(self, kind, value, trace):
        self.stopped = kind is not None

    def run(self, build, item):
        me = object()
        with self.changed:
            self.line.append(me)
            while not self.room or self.line[0] is not me:
                self.changed.wait()
            self.line.popleft()
            self.room -= 1
            self.changed.notify_all()
        try:
            if self.stopped:
                raise concurrent.futures.CancelledError("the link was stopped")
            return build(item)
        finally:
            with self.changed:
                self.room += 1
                self.changed.notify_all()


def kept_or_built(items, keep, build, jobs, compiles=None, size=None):
    """The results of items, in their order: keep(item), what an earlier
    build left for it, or, where that is None, build(item). The keep
    questions are asked first and on the calling thread alone; only what
    has to be built goes to the pool of jobs threads. (Asked in the pool
    they take many times as long: each is a few reads and a comparison, and
    the interpreter runs one thread at a time, so after every read a thread
    waits for its turn again.) compiles: the Compiles these share their
    room with. size: size(item) says how long an item may take, and the
    longest are begun first, so the pool does not end on one of them."""
    items = list(items)
    got = [keep(x) for x in items]
    left = [i for i, g in enumerate(got) if g is None]
    if size is not None:
        left.sort(key=lambda i: -size(items[i]))
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex:
        out = dict((i, ex.submit(build, items[i]) if compiles is None else
                    ex.submit(compiles.run, build, items[i])) for i in left)
        try:
            for i, g in enumerate(got):
                yield out.pop(i).result() if g is None else g
        finally:
            for f in out.values():
                f.cancel()


# the last line of the log of a file its compiler refuses for what the source
# says, which --reuse then takes as the answer until the source, a header or
# the command changes
REFUSED_LINE = "# --reuse: refused for its source"
PROBE_LINE = "\n# the probe (syntax only)\n"
# the log's last line: what the object, or the refusal, was made of (made_of)
MADE_LINE = "# --reuse: made of "
# a line that says the compiler, not the source, was at fault (killed, out of
# memory or room, its own error), or that it stopped at a file it did not find
NOT_THE_SOURCE_RE = re.compile(r"^(?:\S*/)?(?:g\+\+|gcc|clang(?:\+\+)?(?:-\d+)?|cc1(?:plus)?|collect2|as)(?:\.\w+)?: |"
                               r"\bfatal error: |internal compiler error|PLEASE (?:submit|ATTACH)", re.M)


def refused_for_source(codes, logs, root=None):
    """Whether a file that did not compile will fail again until its source
    changes: both compiles (codes, logs: the object's and the probe's) ended
    as a compiler does that found errors (1), each names a place in a file of
    the tree, and no line says that the compiler itself was at fault or that
    a header is missing."""
    root = Path(root) if root is not None else ROOT
    for code, log in zip(codes, logs):
        m = ERROR_RE.search(log)
        if code != 1 or not m or NOT_THE_SOURCE_RE.search(log) or not (root / m.group("file")).is_file():
            return False
    return True


def made_before(text):
    """(a log without its last line that says what the object was made of,
    that digest or None)."""
    at = text.rfind(MADE_LINE)
    if at < 0 or (at and text[at - 1] != "\n") or not text.endswith("\n"):
        return text, None
    return text[:at], text[at + len(MADE_LINE):].strip()


def refused_before(text):
    """The probe's output in a log an earlier link left for a file its
    compiler refused (refused_for_source), or None."""
    if not text.endswith("\n" + REFUSED_LINE + "\n") or PROBE_LINE not in text:
        return None
    said = text[:-len(REFUSED_LINE) - 1].split(PROBE_LINE, 1)[1]
    return said.split("\n", 1)[1]


def game_compile(objdir, syntax_cmd, compile_cmd, reuse):
    """The two questions kept_or_built asks for a game file: (what an earlier
    link left for it, or None; its compile now). Each gives {"file", "status":
    built, codegen (the probe takes the file, the object's compile fails) or
    probe (the probe refuses it too)} with the object, or the errors. With
    reuse an object is kept while its command is the same and it was made of
    what is there now: the texts of its source and of every header, and the
    compilers (made_of). So is the log of a file refused for its source. The
    files' times say nothing here: a file put back from a copy, or unpacked
    from an archive, is older than the object made of its other text."""
    tools_state(), headers_state()                # read before the first compile, on one thread

    def places(src):
        obj = objdir / (stem_of(src) + ".o")
        return obj, objdir / (obj.stem + ".log"), compile_cmd + ["-c", "-o", os.path.relpath(obj, ROOT), src]

    def keep_one(src):
        obj, log, cmd = places(src)
        if reuse and log.exists():
            # the log's first line is the command that built the object; the
            # object's own path is left out of the comparison (command_key),
            # so a copy of another tag's obj/ counts. With no object, the log
            # is the answer when it says the source was refused (REFUSED_LINE)
            try:
                text, made = made_before(log.read_text(errors="replace"))
                same = command_key(text.split("\n", 1)[0].split(" ")) == command_key(" ".join(cmd).split(" "))
                refused = None if obj.exists() else refused_before(text)
                fresh = (refused is not None or obj.exists()) and made is not None and made == made_of(src)
            except OSError:
                same = fresh = False
            if same and fresh and refused is not None:
                return {"file": src, "status": "probe", "log": refused, "reused": True}
            if same and fresh:
                return {"file": src, "status": "built", "object": os.path.relpath(obj, ROOT), "reused": True}
        return None

    def build_one(src):
        obj, log, cmd = places(src)
        made = made_of(src)
        log.unlink(missing_ok=True)               # a compile that is cut off leaves no word on its object
        p = run(cmd)
        text = " ".join(cmd) + "\n" + p.stderr
        res = {"file": src}
        if p.returncode == 0:
            res.update(status="built", object=os.path.relpath(obj, ROOT))
        else:
            if obj.exists():
                obj.unlink()
            q = run(syntax_cmd + [src])
            text += PROBE_LINE + " ".join(syntax_cmd + [src]) + "\n" + q.stderr
            if q.returncode == 0:
                f, ln, msg = first_error(p.stderr)
                res.update(status="codegen", error=msg, where="%s:%d" % (f, ln) if f else "")
            else:
                res.update(status="probe", log=q.stderr)
                if refused_for_source((p.returncode, q.returncode), (p.stderr, q.stderr)):
                    text += ("" if text.endswith("\n") else "\n") + REFUSED_LINE + "\n"
        write_record(log, text + ("" if text.endswith("\n") else "\n") + MADE_LINE + str(made) + "\n", src)
        return res
    return keep_one, build_one


# what this link has read of the tree for --reuse: each file's mark, taken
# before its text was read; the digests; and the record of each object made
# here, with the files it was made of (changed_meanwhile)
_READ, _STATES, _WRITTEN = {}, {}, {}


def text_state(path):
    """(the digest of a file's text, the text)."""
    _READ.setdefault(str(path), file_mark(path))
    data = Path(path).read_bytes()
    return hashlib.sha1(data).hexdigest(), data.decode("utf-8", "replace")


def shown_path(path):
    """A file's path from the tree's root, or whole when it is outside."""
    rel = os.path.relpath(path, ROOT)
    return str(path) if rel.startswith("..") else rel


def headers_state(root=None):
    """--reuse: the digest of every header a compile may read
    (REUSE_HEADER_GLOBS, and port/compat's headers without a suffix), names
    and texts, and of the source files a header includes by name (six of
    include/'s headers include a game file, "../src/x.cpp"), followed as
    source_state follows them. root: the tree (default the repository's)."""
    root = Path(root) if root is not None else ROOT
    key = (str(root), "headers")
    if key in _STATES:
        return _STATES[key]
    paths = [p for pat in REUSE_HEADER_GLOBS for p in root.glob(pat)]
    compat = root / "port" / "compat"
    if compat.is_dir():
        paths += [p for p in compat.iterdir() if p.is_file() and not p.suffix]
    made = []
    for p in sorted(set(paths)):
        try:
            digest, text = text_state(p)
        except OSError:
            continue
        made.append("%s\t%s" % (os.path.relpath(p, root), digest))
        for m in INCLUDE_NAMED_RE.finditer(text):
            suffix = os.path.splitext(m.group(1))[1]
            q = p.parent / m.group(1)
            if suffix and suffix != ".h" and q.is_file():
                made.append("%s" % source_state(q))
    _STATES[key] = hashlib.sha1("\n".join(made).encode("utf-8", "surrogateescape")).hexdigest()
    return _STATES[key]


def source_files(path, own=True):
    """--reuse: [(a file, the digest of its text)] of a source file and of
    the source files it includes by name (#include "x.cpp", "x.c", "x.inl":
    a name with a suffix other than .h, found beside the file that includes
    it), followed through theirs; the headers are headers_state's.
    own=False leaves the file itself out (a generated unit, held to its text
    instead). None when one cannot be read."""
    path = Path(path)
    if not path.is_absolute():
        path = ROOT / path
    key = (str(path), own)
    if key in _STATES:
        return _STATES[key]
    found, seen, stack = [], set(), [(path, own)]
    while stack:
        p, counted = stack.pop()
        try:
            rp = p.resolve()
            if rp in seen:
                continue
            seen.add(rp)
            digest, text = text_state(rp)
        except OSError:
            found = None
            break
        if counted:
            found.append((str(rp), digest))
        for m in INCLUDE_NAMED_RE.finditer(text):
            suffix = os.path.splitext(m.group(1))[1]
            q = rp.parent / m.group(1)
            if suffix and suffix != ".h" and q.is_file():
                stack.append((q, True))
    _STATES[key] = found
    return found


def source_state(path, own=True):
    """source_files in one digest; None when a file cannot be read."""
    files = source_files(path, own)
    return None if files is None else hashlib.sha1("\n".join(
        "%s\t%s" % (shown_path(f), digest) for f, digest in files).encode("utf-8", "surrogateescape")).hexdigest()


def made_of(path, own=True):
    """--reuse: what an object of a source file is made of, in one digest:
    the compilers and the host's own files (tools_state), every header
    (headers_state) and the source (source_state). None when the source
    cannot be read: such an object is never kept."""
    source = source_state(path, own)
    return None if source is None else \
        hashlib.sha1("\n".join((tools_state(), headers_state(), source)).encode()).hexdigest()


def write_record(path, text, source, own=True):
    """Writes the record of an object made here, and notes what it was made
    of, so that it goes if a file changed while the link ran."""
    Path(path).write_text(text)
    _WRITTEN[str(path)] = set(f for f, digest in source_files(source, own) or ())


def changed_meanwhile():
    """The files that are no longer what they were when this link read them.
    The records of the objects made from them (from any, when a header
    changed) are deleted: a compiler may have read the file before or after
    the change, so the next link makes these objects again."""
    changed = set(p for p, mark in list(_READ.items()) if file_mark(p) != mark)
    if changed:
        sources = set(f for files in _WRITTEN.values() for f in files)
        for record, files in list(_WRITTEN.items()):
            if files & changed or changed - sources:
                Path(record).unlink(missing_ok=True)
    return sorted(shown_path(p) for p in changed)


def shared_libraries(program):
    """The files of the shared libraries a program of the host's loads (a
    compiler's own code is in them), as ldd lists them."""
    p = subprocess.run(["ldd", program], capture_output=True, text=True, env=ENV)
    return re.findall(r"^\s*(?:\S+ => )?(/\S+) \(0x", p.stdout, re.M) if p.returncode == 0 else []


HOST_COMPILERS = ("clang", "clang++", "gcc", "g++")
_TOOL_FILES = []


def tool_files():
    """The files outside the tree that an object or the program is made
    with: the compilers, what they load and run, and the host's 32-bit
    libraries and start-up objects, whose packages bring the headers too."""
    if not _TOOL_FILES:
        found = []
        for name in HOST_COMPILERS:
            path = shutil.which(name)
            if path:
                found += [path] + shared_libraries(path)
        if shutil.which("g++"):
            for name in ("cc1", "cc1plus", "as"):
                p = subprocess.run(["g++", "-m32", "-print-prog-name=" + name], capture_output=True, text=True, env=ENV)
                found.append(shutil.which(p.stdout.strip()) or "")
            found += [host_file(name) or "" for name in Host.SHARED + Host.STATIC + ("libstdc++.a", "libc.a")]
        _TOOL_FILES.extend(sorted(set(os.path.realpath(f) for f in found if f)))
    return list(_TOOL_FILES)


# what the compilers read of the environment beside their command
COMPILER_SETTINGS = ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "LIBRARY_PATH", "COMPILER_PATH", "GCC_EXEC_PREFIX",
                     "CCC_OVERRIDE_OPTIONS")


def tools_state():
    """The digest of tool_files, by name, size and times, and of the
    compilers' settings in the environment."""
    if "tools" not in _STATES:
        _STATES["tools"] = hashlib.sha1("\n".join(
            ["%s\t%s" % (f, _READ.setdefault(f, file_mark(f))) for f in tool_files()] +
            ["%s=%s" % (n, os.environ.get(n, "")) for n in COMPILER_SETTINGS]).encode("utf-8", "surrogateescape")).hexdigest()
    return _STATES["tools"]


def command_key(words, tag_dir=None):
    """--reuse: a compile command's words as it compares them: the object's
    path (the word after -o) left out, and a path under the tag's folder
    (tag_dir: a generated unit) written from the folder, so an object built
    under another tag's folder and copied here counts."""
    key, skip = [], False
    base = str(tag_dir) + os.sep if tag_dir is not None else None
    for w in words:
        w = str(w)
        if skip:
            skip = False
            continue
        if w == "-o":
            skip = True
        elif base and w.startswith(base):
            w = REUSE_TAG_WORD + os.sep + w[len(base):]
        key.append(w)
    return key


def reuse_record(cmd, tag_dir, kind="", digest="", made=None):
    """The record file's text beside an object (<object>.cmd): the
    command that built it (command_key), how it was built (the port files'
    kind), for a generated unit the hash of its text, and what it was made
    of (made_of)."""
    return json.dumps({"command": command_key(cmd, tag_dir), "kind": kind, "text": digest, "made": made}) + "\n"


def reusable(obj, candidates, made, tag_dir):
    """--reuse, for the Windows objects and the port's own: the record of
    obj (reuse_record) when obj exists, is made of what is there now
    (made: made_of's), and was built by one of candidates, [(command,
    digest)]; else None."""
    try:
        data = json.loads(obj.with_suffix(".cmd").read_text())
        if made is None or data.get("made") != made or not obj.exists():
            return None
    except (OSError, ValueError):
        return None
    for cmd, digest in candidates:
        if data.get("command") == command_key(cmd, tag_dir) and data.get("text", "") == digest:
            return data
    return None


# ----------------------------------------------------------- first errors

ERROR_RE = re.compile(r"^(?P<file>[^:\n]+?):(?P<line>\d+):(?:(?P<col>\d+):)? "
                      r"(?:fatal )?error: (?P<msg>.*)$", re.M)
DRIVER_ERROR_RE = re.compile(r"^(?:\S+: )?(?:fatal )?error: (?P<msg>.*)$", re.M)
JUMP_RE = re.compile(r"jump to (case )?label|crosses initiali[sz]ation|cannot jump from|"
                     r"jump bypasses|enters scope of|bypasses variable initiali")
HEADER_RE = re.compile(r"['\"]?([\w./]+)['\"]?(?:: No such file or directory| file not found)")
ASM_WORD_RE = re.compile(r"\b_?_asm\b(?!_)")
SSE_RE = re.compile(r"__m128|__m64|\bm128_|\bm64_|\b_mm_|\b_MM_|__builtin_ia32")
KEYWORD_RE = re.compile(r"__declspec|__forceinline|__inline\b|__int(8|16|32|64)\b|__w64|__based|"
                        r"__try|__except|__finally|__leave|__uuidof|__super|__if_(not_)?exists|"
                        r"__noop|__assume|_inheritance\b|__unaligned|invalid suffix|__alignof")
MS_RULE_RE = re.compile(r"cannot call constructor .* directly|explicit constructor call|"
                        r"ordered comparison (of|between) pointer|"
                        r"previously declared without calling convention")
LAYOUT_RE = re.compile(r"size '-1' of array|array with a negative size|static assertion failed|"
                       r"static_assert failed")
NAME_RES = [re.compile(p) for p in (
    r"'(\w+)' does not name a type", r"'(\w+)' was not declared in this scope",
    r"'(\w+)' has not been declared", r"'(\w+)' is not a type",
    r"there are no arguments to '(\w+)'", r"unknown type name '(\w+)'",
    r"use of undeclared identifier '(\w+)'", r"no type named '(\w+)'",
    r"'(\w+)' was not declared", r"no matching function for call to '(\w+)'",
    r"no member named '(\w+)' in the global namespace")]


def first_error(log):
    m = ERROR_RE.search(log)
    if m:
        return m.group("file"), int(m.group("line")), m.group("msg").strip()
    m = DRIVER_ERROR_RE.search(log)
    if m:
        return None, 0, m.group("msg").strip()
    lines = log.strip().splitlines()
    return None, 0, lines[-1] if lines else "(no message)"


def source_text(path, line, before=3):
    try:
        p = Path(path) if os.path.isabs(path) else ROOT / path
        lines = p.read_text(errors="replace").splitlines()
    except OSError:
        return ""
    return "\n".join(lines[max(0, line - 1 - before):line])


_ASM_LINES = {}


def asm_lines(path):
    """Line numbers of a file that are inside a Microsoft-style asm block or
    an asm line (their words are instructions, not names)."""
    if path in _ASM_LINES:
        return _ASM_LINES[path]
    lines = set()
    try:
        p = Path(path) if os.path.isabs(path) else ROOT / path
        text = p.read_text(errors="replace").split("\n")
    except OSError:
        text = []
    inside = False
    pending = False
    for no, line in enumerate(text, 1):
        if inside:
            lines.add(no)
            if "}" in line:
                inside = False
            continue
        if ASM_WORD_RE.search(line):
            lines.add(no)
            rest = line[ASM_WORD_RE.search(line).end():]
            if "{" in rest:
                inside = "}" not in rest
            elif not rest.strip():
                pending = True
            continue
        if pending:
            pending = False
            if line.strip().startswith("{"):
                lines.add(no)
                inside = "}" not in line
    _ASM_LINES[path] = lines
    return lines


class Classifier:
    """Kinds of a probe failure's first error. Names are judged by where
    they are declared: by the host's runtime, by the game, or by neither
    (the platform layer)."""

    def __init__(self, probe, index, host):
        self.probe = probe
        self.index = index
        self.host = host
        self.defined = None
        self.host_headers = None

    def header_kind(self, header):
        if self.host_headers is None:
            self.host_headers = set()
            for d in host_include_dirs():
                try:
                    self.host_headers.update(os.listdir(d))
                except OSError:
                    pass
        base = os.path.basename(header)
        stem = base[:-2] if base.endswith(".h") else base
        if "intrin" in base:
            return "SSE"
        if stem in self.host_headers or "c" + stem in self.host_headers:
            return "C library"
        return "platform layer"

    def name_kind(self, name):
        if SSE_RE.search(name):
            return "SSE"
        if KEYWORD_RE.search(name):
            return "keyword"
        if name in self.host.runtime_names:
            return "C library"
        if self.index.is_game_name(name):
            return None
        return "platform layer"

    def classify(self, log):
        if self.probe is not None and hasattr(self.probe, "classify") and \
                hasattr(self.probe, "game_definitions"):
            if self.defined is None:
                self.defined = self.probe.game_definitions()
            kind, name, msg, where = self.probe.classify(log, self.defined)
            return kind, name, msg, where
        path, line, msg = first_error(log)
        where = "%s:%d" % (path, line) if path else ""
        src = source_text(path, line) if path else ""
        if JUMP_RE.search(msg):
            return "jump past an initialisation", "", msg, where
        hm = HEADER_RE.search(msg)
        if hm:
            return self.header_kind(hm.group(1)), hm.group(1), msg, where
        if ASM_WORD_RE.search(src) or re.search(r"\basm\b|inline assembly", msg):
            return "inline assembly", "", msg, where
        if MS_RULE_RE.search(msg):
            return "Microsoft language rule", "", msg, where
        if LAYOUT_RE.search(msg):
            return "layout", "", msg, where
        if SSE_RE.search(msg):
            return "SSE", "", msg, where
        if KEYWORD_RE.search(msg):
            return "keyword", "", msg, where
        for rx in NAME_RES:
            nm = rx.search(msg)
            if nm:
                kind = self.name_kind(nm.group(1))
                if kind:
                    return kind, nm.group(1), msg, where
                break
        # an unknown type name reported as a parse error: the first name on
        # the line that neither the game nor the host declares
        if msg.startswith("expected ") and src:
            for ident in re.findall(r"\b[A-Za-z_]\w*\b", src.splitlines()[-1]):
                if re.search(r"[A-Z]", ident) and self.name_kind(ident) == "platform layer":
                    return "platform layer", ident, msg, where
        return "other", "", msg, where


# ------------------------------------------------------------- the tools

# The package that has each tool on Debian and Ubuntu, named in the message
# when one is missing (port/link/README.md, "Building and running the port",
# has the whole list and the steps).
TOOL_PACKAGES = {
    "clang": "clang", "clang++": "clang", "gcc": "gcc", "g++": "g++",
    "ld.bfd": "binutils", "ld.lld": "lld", "nm": "binutils", "readelf": "binutils",
    "objcopy": "binutils", "objdump": "binutils", "c++filt": "binutils",
    "lld-link": "lld", "llvm-readobj": "llvm", "llvm-dlltool": "llvm", "llvm-nm": "llvm",
    "llvm-objcopy": "llvm", "llvm-undname": "llvm", "llvm-dwarfdump": "llvm", "opt": "llvm", "strace": "strace",
    "wine": "wine",
}

# The host's 32-bit files a host link needs, looked for the way Host looks
# for its files (g++ -m32 -print-file-name): the C library's start-up
# object and the compiler's, and the C, math, C++ and compiler support
# libraries. On Debian and Ubuntu all of them come with g++-multilib.
HOST_LINK_FILES = ("crt1.o", "crtbegin.o", "libc.so.6", "libm.so.6", "libstdc++.so.6", "libgcc_s.so.1")
HOST_LINK_PACKAGE = "g++-multilib"


def own_library_flags():
    """The driver's words that keep the host's C++ library and the
    compiler's support library (libstdc++.so.6, libgcc_s.so.1) out of what
    the program asks a player's system for: both are linked into it. The
    port's compiler gives the game's C++ calls Microsoft's names, which the
    port's own files answer, so the player's program takes four divisions
    from them and nothing else. Where the host has no static C++ library
    (some systems have it in a package of its own) the shared one is asked
    for only by a program that names something in it."""
    return (["-static-libgcc"] if host_file("libgcc_eh.a") else []) + \
        (["-static-libstdc++"] if host_file("libstdc++.a") else ["-Wl,--as-needed"])


def asked_libraries(image):
    """The shared libraries a program asks the system for as it starts
    (readelf -d): [names], or None when they cannot be read."""
    p = subprocess.run(["readelf", "-d", "-W", str(image)], capture_output=True, text=True, env=ENV)
    return None if p.returncode else re.findall(r"\(NEEDED\)[^\[]*\[([^\]]+)\]", p.stdout)


def gnu_ld():
    """GNU ld, the linker Microsoft-named objects need (ld.lld reads their
    '@' as a symbol version: "Microsoft names and the linkers" in
    port/link/README.md): ld.bfd, or ld when it is not lld; None without."""
    ld = shutil.which("ld")
    return shutil.which("ld.bfd") or (ld if ld and not os.path.realpath(ld).endswith("lld") else None)


def port_c_compilers(args):
    """The compilers of the port's own C files, as build_port_sources
    picks their commands: {compiler: [the folders whose files it builds]}."""
    seen = {}
    for pat in PORT_SOURCE_GLOBS:
        for h in sorted(glob.glob(str(ROOT / pat))):
            rel = os.path.relpath(h, ROOT)
            if rel.endswith(".c") and not is_port_test(rel):
                folder = os.path.dirname(rel)
                if any(folder in folders for folders in seen.values()):
                    continue
                cc = (folder_c_command(folder) or ["gcc" if args.compiler == "gcc" else "clang"])[0]
                seen.setdefault(cc, []).append(folder)
    return seen


def link_tools(args, probe):
    """The tools this link uses, from its options: [(name, its path or
    None, what it does here, needed)]. A tool that is not needed only
    leaves something out (each such case says so where it happens, as
    before). A tool is looked for by the name link.py runs it by: LLVM's
    own (lld-link, llvm-*) also by their versioned names, as link.py and
    the probe find them (find_tool: llvm-nm-18 and so on); the compilers
    and binutils by their plain names only, which is how they are run."""
    rows = []

    def add(name, what, needed=True, path=None):
        if all(r[0] != name for r in rows):
            if path is None:
                path = find_tool(name) if name.startswith(("llvm-", "lld-link")) else shutil.which(name)
            rows.append((name, path, what, needed))

    game = "clang++" if args.compiler == "clang" else "g++"
    add(game, "compiles the game's files" + (" (the port's compiler)" if microsoft_names(args) else ""))
    add("g++", "finds the host's 32-bit libraries (g++ -m32)")
    for cc, folders in sorted(port_c_compilers(args).items()):
        add(cc, "compiles the port's C files (%s)" % ", ".join(folders[:4] + (["..."] if len(folders) > 4 else [])))
    add("gcc" if args.compiler == "gcc" else "clang", "assembles the run image's stand-ins")
    if microsoft_names(args):
        add("ld.bfd", "links the objects: GNU ld (ld itself when it is GNU ld), as the objects carry "
            "Microsoft names, which ld.lld cannot link", path=gnu_ld() or "")
    else:
        add("ld.lld", "links the objects (ld.lld, or ld)", path=shutil.which("ld.lld") or shutil.which("ld") or "")
    add("nm", "reads the objects' names")
    add("readelf", "reads the objects' groups and the image")
    add("objcopy", "makes the link's copies of the objects (names renamed)")
    add("c++filt", "writes the names in the lists readably")
    loops = bool(getattr(args, "loops", False) or getattr(args, "game_opt", None))
    add("objdump", "reads the objects' loops (--loops, --game-opt)" if loops else
        "names the instruction a run stopped at", needed=loops)
    if getattr(args, "reach", False):
        opt = ""
        if shutil.which(game):
            p = subprocess.run([game, "-print-prog-name=opt"], capture_output=True, text=True, env=ENV)
            opt = p.stdout.strip()
        add("opt", "LLVM's optimiser: --reach reads the objects' text form with it",
            path=(opt if os.path.isabs(opt) and os.path.exists(opt) else find_tool(opt or "opt")) or "")
    if getattr(args, "windows", False) or getattr(args, "windows_run", None) is not None:
        for name in ("lld-link", "llvm-readobj", "llvm-dlltool"):
            add(name, "the Windows link (--windows)")
        # the probe's own choice of the tool that reads COFF objects' names
        nm = probe_attr(probe, "nm_tool", None)
        nm = nm() if nm else find_tool("llvm-nm")
        add("llvm-nm", "the Windows link (--windows): reads the COFF objects' names (llvm-nm, or nm)",
            path=(shutil.which(nm) or nm if nm else "") or "")
        add("llvm-objcopy", "the Windows link (--windows): copies the game objects that call the sound work call, "
            "with the call pointed at its counting entry (without it the work call is not counted)", needed=False)
        dlls = probe_attr(probe, "windows_dll_dir", None)
        folder = dlls(args) if dlls else None
        rows.append(("Windows DLLs", folder or "", "a folder of 32-bit Windows DLLs, whose export lists make the "
                     "Windows link's import libraries (--windows-dlls DIR; the default is Wine's, which on "
                     "Debian and Ubuntu the package libwine:i386 has)", True))
    if getattr(args, "windows_run", None) is not None:
        add("wine", "runs the Windows image (--windows-run%s)" % (
            "; with --windows-desktop on a desktop of its own, through its explorer and cmd"
            if getattr(args, "windows_desktop", None) else ""))
    if getattr(args, "trace_files", False):
        add("strace", "records the files a run opens (--trace-files; without it the run goes untraced)",
            needed=False)
    if microsoft_names(args):
        # not only for the lists: keep_inline finds the inline-only
        # functions other files call by their demangled names, so without
        # it no keep unit is made, the image lacks every such function
        # (more than 60) and a run stops at the first
        add("llvm-undname", "reads the Microsoft names: the keep units of inline-only functions are found by "
            "them, and the lists write them readably")
    if args.compiler == "gcc" and not getattr(args, "no_types", False):
        add("llvm-dwarfdump", "the GCC link's type check (type-clashes.tsv)", needed=False)
    return rows


def host_link_files(args):
    """The host's 32-bit files a host link needs that g++ -m32 does not
    find: none when all are there, or when no host link is made (or g++
    itself is missing, which link_tools reports)."""
    if getattr(args, "no_host_link", False) or not shutil.which("g++"):
        return []
    return [name for name in HOST_LINK_FILES if not host_file(name)]


def tool_report(args, probe):
    """(every line of --check-tools, the lines of what is missing): one
    line a tool, with where it was found, then the host's 32-bit files."""
    rows = link_tools(args, probe)
    width = max(len(r[0]) for r in rows + [("32-bit libraries",)])
    lines, missing = [], []
    for name, path, what, needed in rows:
        lines.append("  %-*s  %s: %s%s" % (width, name, path or "MISSING", what, "" if needed else " (optional)"))
        if needed and not path:
            package = TOOL_PACKAGES.get(name)
            missing.append("  %s: %s%s" % (name, what, "; on Debian and Ubuntu the package %s" % package
                                           if package else ""))
    files = host_link_files(args)
    lines.append("  %-*s  %s" % (width, "32-bit libraries", "MISSING: g++ -m32 does not find " + ", ".join(files)
                                 if files else "found: " + ", ".join(HOST_LINK_FILES)))
    if files:
        missing.append("  the host's 32-bit C and C++ libraries: g++ -m32 does not find %s; on Debian and "
                       "Ubuntu the package %s" % (", ".join(files), HOST_LINK_PACKAGE))
    return lines, missing


def link_options_text(args):
    """This link's options as --check-tools names them."""
    text = "--compiler %s" % args.compiler
    if args.compiler == "clang":
        text += " --target %s" % args.target
    for flag in ("windows", "loops", "reach", "trace_files"):
        if getattr(args, flag, False):
            text += " --" + flag.replace("_", "-")
    if getattr(args, "game_opt", None):
        text += " --game-opt " + args.game_opt
    if getattr(args, "windows_run", None) is not None:
        text += " --windows-run"
    if getattr(args, "windows_desktop", None):
        text += " --windows-desktop"
    return text


# ------------------------------------------------------------ host side

_HOST_DIRS = None


def host_include_dirs():
    global _HOST_DIRS
    if _HOST_DIRS is None:
        p = subprocess.run(["g++", "-m32", "-x", "c++", "-E", "-v", "-"], input="",
                           capture_output=True, text=True, env=ENV)
        dirs, inside = [], False
        for line in p.stderr.splitlines():
            if line.startswith("#include <...> search starts here"):
                inside = True
            elif line.startswith("End of search list"):
                break
            elif inside:
                d = os.path.normpath(line.strip())
                if os.path.isdir(d):
                    dirs.append(d)
        _HOST_DIRS = dirs
    return _HOST_DIRS


def host_file(name):
    p = subprocess.run(["g++", "-m32", "-print-file-name=" + name], capture_output=True,
                       text=True, env=ENV)
    out = p.stdout.strip()
    return out if out and out != name and os.path.exists(out) else None


class Host:
    """Names the host's 32-bit runtime (shared libraries) and the
    compiler's support files (static libraries, start-up objects) define."""

    SHARED = ("libc.so.6", "libm.so.6", "libstdc++.so.6", "libgcc_s.so.1")
    STATIC = ("libgcc.a", "libgcc_eh.a", "libc_nonshared.a", "crt1.o", "crti.o",
              "crtn.o", "crtbegin.o", "crtend.o")

    def __init__(self):
        self.runtime = {}       # symbol -> library file name
        self.helper = {}        # symbol -> support file name
        self.code = set()       # the symbols of either that are code (functions)
        self.runtime_names = set()   # unversioned C names (for the probe's kinds)
        for name in self.SHARED:
            path = host_file(name)
            if not path:
                continue
            p = subprocess.run(["nm", "-D", "--defined-only", path], capture_output=True,
                               text=True, env=ENV)
            for line in p.stdout.splitlines():
                parts = line.split()
                if len(parts) >= 3:
                    sym = parts[2].split("@")[0]
                    self.runtime.setdefault(sym, name)
                    if parts[1] in "TWi":
                        self.code.add(sym)
        for name in self.STATIC:
            path = host_file(name)
            if not path:
                continue
            p = subprocess.run(["nm", "--defined-only", path], capture_output=True,
                               text=True, env=ENV)
            for line in p.stdout.splitlines():
                parts = line.split()
                if len(parts) >= 3 and parts[1] in "TDBRWVGSCiu":
                    self.helper.setdefault(parts[2], name)
                    if parts[1] in "TWi":
                        self.code.add(parts[2])
        self.runtime_names = set(s for s in self.runtime if not s.startswith("_Z"))


# ---------------------------------------------------------- game source

COMMENT_STRING_RE = re.compile(r"//[^\n]*|/\*.*?\*/|\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*'", re.S)
RETAIL_RE = re.compile(r"@retail\s+0x([0-9a-fA-F]+)")
DEFINE_RE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)", re.M)
ATTR_RE = re.compile(r"__declspec\s*\([^()]*(?:\([^()]*\)[^()]*)*\)|__attribute__\s*\(\(.*?\)\)", re.S)
FUNC_NAME_RE = re.compile(r"((?:~?[A-Za-z_]\w*(?:<[^<>]*>)?\s*::\s*)*"
                          r"(?:operator\s*(?:\(\s*\)|[^\s\w(][^\s(]*|[A-Za-z_][\w\s\*&]*?)|~?[A-Za-z_]\w*))\s*$")
TYPE_HEAD_RE = re.compile(r"^(?:typedef\s+)?(?:struct|class|union|enum)\b")
STORAGE_WORDS = ("extern", "static", "inline", "__inline", "__forceinline", "typedef",
                 "register", "auto", "virtual", "explicit", "friend", "mutable")


def blank(m):
    s = m.group(0)
    if s[0] in "\"'":
        return s[0] + re.sub(r"[^\n]", " ", s[1:-1]) + s[-1]
    return re.sub(r"[^\n]", " ", s)


def strip_source(text):
    """Comments and literal contents blanked, preprocessor lines blanked;
    every offset and line number is kept."""
    text = COMMENT_STRING_RE.sub(blank, text)
    out = []
    cont = False
    for line in text.split("\n"):
        if cont or line.lstrip().startswith("#"):
            cont = line.rstrip().endswith("\\")
            out.append(" " * len(line))
        else:
            out.append(line)
    return "\n".join(out)


def split_top(s, sep=","):
    """s split at sep outside brackets."""
    parts, depth, cur = [], 0, []
    for c in s:
        if c in "([{<":
            depth += 1
        elif c in ")]}>":
            depth = max(0, depth - 1)
        if c == sep and depth == 0:
            parts.append("".join(cur))
            cur = []
        else:
            cur.append(c)
    parts.append("".join(cur))
    return parts


def top_paren(s):
    """Index of the first '(' outside brackets, or -1."""
    depth = 0
    for i, c in enumerate(s):
        if c in "[{<":
            depth += 1
        elif c in "]}>":
            depth = max(0, depth - 1)
        elif c == "(" and depth == 0:
            return i
    return -1


def collapse_braces(s):
    """Every brace group at the outer level replaced by '{}'."""
    prev = None
    while prev != s:
        prev = s
        s = re.sub(r"\{[^{}]*\}", "\x01", s)
    return s.replace("\x01", "{}")


Def = collections.namedtuple("Def", "file line kind linkage type")
INCLUDE_ANY_RE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
SOURCE_RECORD = "source-index.json"      # in the tag's folder: what SourceIndex.scan read in each file


class SourceIndex:
    """What the game's source and the port's headers define and declare,
    read from the text (no compiler): good enough to say where a name is
    defined, with the file and line."""

    def __init__(self):
        self.defs = collections.defaultdict(list)       # qualified or plain name -> [Def]
        self.decls = collections.defaultdict(list)      # plain name -> [(file, line, what)]
        self.var_decls = collections.defaultdict(list)  # plain name -> [(file, line, type)]
        self.declared_game = set()                      # names src/ or include/ declare
        self.declared_port = {}                         # name -> "file:line" under port/
        self.retail = {}                                # function name -> retail address
        self.typedefs = {}                              # typedef name -> its type's text
        self.cond_ranges = {}                           # file -> [(first, last line, branch)]
        self.empty_macros = set()                       # macros defined as nothing
        self.includes = {}                              # file -> the names its #include "..." lines give
        self.kept_files = 0                             # how many files scan took from the record
        self._found = {}                                # file -> the files those names find (included_by)
        self._there = {}                                # a file's path -> whether there is one

    def scan(self, record=None, reuse=False):
        """Reads every file of the game's source and of the port's headers.
        What each file gave is written to the file record; with reuse
        (--reuse) a file whose text is the one an earlier link read takes
        it from there. The record is another link.py's as soon as a byte of
        this file differs, and is then not used."""
        files = []
        for pat in ("src/*.cpp", "src/**/*.cpp", "include/**/*.h", "include/*.h",
                    "src/*.h", "port/compat/**/*.h", "port/compat/*.h",
                    "port/platform/**/*.h", "port/platform/*.h"):
            for p in glob.glob(str(ROOT / pat), recursive=True):
                rel = os.path.relpath(p, ROOT)
                if rel not in files:
                    files.append(rel)
        by = hashlib.sha1(Path(__file__).read_bytes()).hexdigest()
        old = self.read_record(record, by) if record is not None and reuse else {}
        now = {}
        for rel in files:
            try:
                data = (ROOT / rel).read_bytes()
            except OSError:
                continue
            digest = hashlib.sha1(data).hexdigest()
            if old.get(rel, ("",))[0] == digest:
                now[rel] = old[rel]
                self.kept_files += 1
            else:
                one = SourceIndex()
                # (as read_text gives it: undecodable bytes replaced, one form of line end)
                one.scan_file(rel, io.TextIOWrapper(io.BytesIO(data), errors="replace").read())
                now[rel] = [digest, one.facts(rel)]
            self.add_facts(rel, now[rel][1])
        if record is not None and now != old:
            # in one step, so that a link stopped here leaves no half of it
            part = record.with_name(record.name + ".part")
            part.write_text(json.dumps({"link.py": by, "files": now}))
            os.replace(part, record)
        return self

    @staticmethod
    def scan_beside(record):
        """scan in a process of its own, which leaves the file record: the
        source is read while the compilers run (6 s of a first link in which
        nothing else went on). beside_done takes the process given here."""
        pid = os.fork()
        if pid:
            return pid
        status = 1
        try:
            SourceIndex().scan(record)
            status = 0
        finally:
            os._exit(status)

    @staticmethod
    def record_counts(record):
        """Whether this link.py wrote the record (its first words say who)."""
        try:
            with open(record) as f:
                return f.read(80).startswith('{"link.py": "%s"' % hashlib.sha1(Path(__file__).read_bytes()).hexdigest())
        except OSError:
            return False

    @staticmethod
    def beside_done(pid):
        """Waits for scan_beside's process: whether its record is there."""
        try:
            return os.waitpid(pid, 0)[1] == 0
        except OSError:
            return False

    @staticmethod
    def read_record(record, by):
        """The record's files, {file: [the text's hash, its facts]}: {} when
        there is none, it cannot be read, or another link.py wrote it."""
        try:
            got = json.loads(record.read_text())
            return got["files"] if got["link.py"] == by else {}
        except (OSError, ValueError, KeyError, TypeError):
            return {}

    def facts(self, rel):
        """What this index has, the index of the one file rel, in lists that
        JSON keeps; add_facts puts them into another index."""
        return {"defs": [[k, [list(d[1:]) for d in v]] for k, v in self.defs.items()],
                "decls": [[k, [x[1:] for x in v]] for k, v in self.decls.items()],
                "var_decls": [[k, [x[1:] for x in v]] for k, v in self.var_decls.items()],
                "retail": list(self.retail.items()),
                "typedefs": list(self.typedefs.items()), "cond_ranges": self.cond_ranges.get(rel, []),
                "empty_macros": sorted(self.empty_macros), "includes": self.includes.get(rel, [])}

    def add_facts(self, rel, facts):
        """Adds one file's facts, as scan_file would on this index."""
        for k, v in facts["defs"]:
            self.defs[k] += [Def(rel, *d) for d in v]
        for k, v in facts["decls"]:
            self.decls[k] += [(rel, line, what) for line, what in v]
            if rel.startswith("port/"):
                self.declared_port.setdefault(k, "%s:%d" % (rel, v[0][0]))
            else:
                self.declared_game.add(k)
        for k, v in facts["var_decls"]:
            self.var_decls[k] += [(rel, line, what) for line, what in v]
        for own, kept in ((self.retail, facts["retail"]), (self.typedefs, facts["typedefs"])):
            for k, v in kept:
                own.setdefault(k, v)
        if facts["cond_ranges"]:
            self.cond_ranges[rel] = [tuple(x) for x in facts["cond_ranges"]]
        self.empty_macros.update(facts["empty_macros"])
        self.includes[rel] = facts["includes"]

    def conditions(self, rel, raw):
        """Lines inside '#if GAME_BUILD' (branch 1), '#if !GAME_BUILD'
        (branch 0) and '#if 0' (never), with their '#else' parts."""
        stack, ranges = [], []
        for no, line in enumerate(raw.split("\n"), 1):
            m = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line)
            if not m:
                continue
            what, rest = m.group(1), re.sub(r"/[/*].*", "", m.group(2)).strip()
            if what in ("if", "ifdef", "ifndef"):
                val = None
                if what == "if":
                    if re.fullmatch(r"\(?\s*GAME_BUILD\s*\)?", rest):
                        val = 1
                    elif re.fullmatch(r"!\s*\(?\s*GAME_BUILD\s*\)?", rest):
                        val = 0
                    elif rest == "0":
                        val = "never"
                stack.append([val, no])
            elif what in ("else", "elif") and stack:
                val, start = stack[-1]
                if val is not None:
                    ranges.append((start, no, val))
                stack[-1] = [None if what == "elif" or val == "never" or val is None else 1 - val, no]
            elif what == "endif" and stack:
                val, start = stack.pop()
                if val is not None:
                    ranges.append((start, no, val))
        if ranges:
            self.cond_ranges[rel] = ranges

    def branch_at(self, rel, line):
        """'never', 1 (GAME_BUILD only), 0 (the checker's build only) or None."""
        best = None
        for lo, hi, val in self.cond_ranges.get(rel, ()):
            if lo <= line <= hi:
                if val == "never":
                    return "never"
                if best is None or lo > best[0]:
                    best = (lo, val)
        return best[1] if best else None

    def includes_of(self, rel, seen=None):
        """The game headers a file includes, directly or through others."""
        if seen is None:
            seen = set()
        for cand in self.included_by(rel):
            if cand not in seen:
                seen.add(cand)
                self.includes_of(cand, seen)
        return seen

    def included_by(self, rel):
        """The files a file's own #include "..." lines find, beside it or in
        include/, looked for once."""
        if rel not in self._found:
            if rel not in self.includes:         # a file scan does not read
                try:
                    self.includes[rel] = INCLUDE_ANY_RE.findall((ROOT / rel).read_text(errors="replace"))
                except OSError:
                    self.includes[rel] = []
            found = self._found[rel] = []
            for h in self.includes[rel]:
                for cand in (os.path.join(os.path.dirname(rel), h), os.path.join("include", h)):
                    cand = os.path.normpath(cand)
                    if cand not in self._there:
                        self._there[cand] = os.path.exists(os.path.join(ROOT, cand))
                    if self._there[cand]:
                        found.append(cand)
                        break
        return self._found[rel]

    def visible_decl(self, name, src, is_def):
        """(file, line) of the declaration of a global that a source file
        sees: its definition or extern declaration in the file itself, or
        else in a header it includes."""
        if not hasattr(self, "_inc"):
            self._inc = {}
        if src not in self._inc:
            self._inc[src] = self.includes_of(src)
        cands = self.var_decls.get(name, [])
        own = [c for c in cands if c[0] == src]
        if is_def:
            own = [d for d in self.defs.get(name, []) if d.file == src] or own
            if own:
                o = own[0]
                return (o.file, o.line) if isinstance(o, Def) else (o[0], o[1])
        if own:
            return own[0][0], own[0][1]
        hdr = [c for c in cands if c[0] in self._inc[src]]
        if hdr:
            return hdr[0][0], hdr[0][1]
        return src, 0

    def is_game_name(self, name):
        """The game's own name: defined in src/, declared by the game as a
        type, typedef, macro or variable, or named by a retail address. A
        name the game only declares as a function, and defines nowhere, is a
        library name the game declares for itself."""
        if any(not d.file.startswith("src/stubs/") and (d.kind != "function" or d.type == name)
               for d in self.defs.get(name, ())) or ADDR_NAME_RE.search(name):
            return True
        whats = set(w for f, l, w in self.decls.get(name, ())
                    if not f.startswith(("port/", "src/stubs/")))
        return bool(whats - {"function declaration"})

    def note_decl(self, rel, line, name, what):
        self.decls[name].append((rel, line, what))
        if rel.startswith("port/"):
            self.declared_port.setdefault(name, "%s:%d" % (rel, line))
        else:
            self.declared_game.add(name)

    def scan_file(self, rel, raw):
        self.includes[rel] = INCLUDE_ANY_RE.findall(raw)
        nl = [i for i, c in enumerate(raw) if c == "\n"]

        def line_of(pos):
            return bisect.bisect_right(nl, pos) + 1

        for m in DEFINE_RE.finditer(raw):
            self.note_decl(rel, line_of(m.start()), m.group(1), "macro")
            rest = raw[m.end():raw.find("\n", m.end()) if "\n" in raw[m.end():] else len(raw)]
            if not rest.strip() and not rel.startswith("port/"):
                self.empty_macros.add(m.group(1))
        retail_marks = [(m.start(), m.group(1).lower()) for m in RETAIL_RE.finditer(raw)]
        self.conditions(rel, raw)
        text = strip_source(raw)
        is_header = rel.endswith(".h")
        stack = []        # 't' transparent (extern "C", namespace) or 'b' body
        start = 0         # start of the current top-level item
        pending = None    # (header, is_function) for a body at depth 0
        for m in re.finditer(r"[{};]", text):
            c, pos = m.group(0), m.start()
            depth = stack.count("b")
            if c == "{":
                if depth == 0:
                    head = text[start:pos]
                    hs = head.strip()
                    if re.search(r"(?:^|\s)extern\s*\"\s*\"\s*$", hs) or \
                            re.search(r"(?:^|\s)namespace(?:\s+\w+)?\s*$", hs) or hs == "":
                        if hs == "" and not stack:
                            stack.append("b")
                            pending = (head, False, start)
                            continue
                        stack.append("t")
                        start = pos + 1
                        continue
                    pending = (head, self.is_function_head(hs), start)
                stack.append("b")
            elif c == "}":
                if not stack:
                    start = pos + 1
                    continue
                kind = stack.pop()
                if kind == "t":
                    start = pos + 1
                    continue
                if stack.count("b") == 0 and pending is not None:
                    head, is_func, hstart = pending
                    if is_func:
                        self.function_def(rel, line_of(hstart + len(head) - len(head.lstrip())),
                                          head, is_header, retail_marks, hstart + len(head))
                        start = pos + 1
                        pending = None
            elif c == ";" and depth == 0:
                stmt = text[start:pos]
                st = stmt.strip()
                if st:
                    lead = start + len(stmt) - len(stmt.lstrip())
                    self.statement(rel, line_of(lead), st, is_header)
                start = pos + 1
                pending = None

    @staticmethod
    def is_function_head(hs):
        h = ATTR_RE.sub(" ", hs)
        if TYPE_HEAD_RE.match(h) or h.startswith("template") or h.startswith("typedef"):
            return False
        i = top_paren(h)
        if i < 0:
            return False
        before = h[:i]
        if "=" in before.replace("operator=", "").replace("operator ==", ""):
            return False
        return bool(FUNC_NAME_RE.search(before))

    def function_def(self, rel, line, head, is_header, retail_marks, end):
        h = ATTR_RE.sub(" ", head).strip()
        i = top_paren(h)
        before = h[:i]
        m = FUNC_NAME_RE.search(before)
        if not m:
            return
        qual = re.sub(r"\s+", "", m.group(1))
        words = set(re.findall(r"\b\w+\b", before[:m.start()]))
        if "template" in words:
            return
        if "static" in words and "::" not in qual:
            linkage = "internal"                   # static, static inline: this file only
        elif words & {"inline", "__inline", "__forceinline"}:
            linkage = "weak"
        else:
            linkage = "external"
        if is_header and linkage == "external" and "::" not in qual:
            linkage = "header"
        ident = qual.split("::")[-1]
        d = Def(rel, line, "function", linkage, qual)     # a function's type field holds its name
        self.defs[qual].append(d)
        if ident != qual:
            self.defs[ident].append(d)
        self.note_decl(rel, line, ident, "function")
        # the nearest @retail mark before this definition's opening brace (at
        # end), unless a definition before this one has it
        k = bisect.bisect_right([p for p, _ in retail_marks], end) - 1
        if k >= 0 and not is_header:
            self.retail.setdefault(qual, retail_marks[k][1])
            del retail_marks[:k + 1]

    def statement(self, rel, line, st, is_header):
        s = collapse_braces(ATTR_RE.sub(" ", st))
        s = re.sub(r"\s+", " ", s).strip()
        if not s or s.startswith(("template", "using", "friend", "return", "#")):
            return
        if s.startswith("typedef"):
            m = re.search(r"\(\s*(?:__\w+\s*)?\*?\s*(\w+)\s*\)\s*\(", s) or \
                re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", s)
            if m:
                self.note_decl(rel, line, m.group(1), "typedef")
                if not rel.startswith("port/") and "(" in s:
                    self.typedefs.setdefault(m.group(1), "fn_" + fn_type_key(
                        s[len("typedef"):m.start(1)] + s[m.end(1):]))
                elif not rel.startswith("port/"):
                    target = s[len("typedef"):m.start()] + s[m.end():]
                    target = re.sub(r"\{\}", "", target).strip()
                    if re.fullmatch(r"(?:struct|class|union|enum)", target.split(" ")[0]) and \
                            len(target.split()) == 1:
                        target = m.group(1)
                    self.typedefs.setdefault(m.group(1), target)
            for t in re.findall(r"^typedef (?:struct|class|union|enum) (\w+)", s):
                self.note_decl(rel, line, t, "type")
            return
        tm = TYPE_HEAD_RE.match(s)
        if tm:
            m = re.match(r"(?:struct|class|union|enum)\s+(\w+)", s)
            if m:
                self.note_decl(rel, line, m.group(1), "type")
            if "{}" not in s:
                return        # a forward declaration
            rest = s.split("{}", 1)[1].strip()
            if not rest:
                return
            spec = s.split("{}", 1)[0] + "{}"
            self.declarators(rel, line, spec, rest, is_header, extern=False)
            return
        extern = bool(re.match(r"extern\b(?!\s*\"\s*\"\s*\{)", s))
        s2 = re.sub(r"^extern\s*(\"\s*\"\s*)?", "", s)
        # split the decl-specifiers from the first declarator: the first
        # declarator starts at the last identifier before the first '(',
        # '[', '=' or ',' that follows a type
        self.declarators(rel, line, None, s2, is_header, extern)

    def declarators(self, rel, line, spec, s, is_header, extern):
        parts = split_top(s)
        first = parts[0]
        # a function declaration: the first declarator's name is followed by '('
        i = top_paren(first)
        eq = first.find("=")
        if i >= 0 and (eq < 0 or i < eq):
            before = first[:i]
            if re.search(r"\(\s*\*", first[i:i + 4]):   # a pointer to a function: a variable
                m = re.search(r"\(\s*\*\s*(\w+)", first[i:])
                if m:
                    self.variable(rel, line, m.group(1), first, is_header, extern, first)
                return
            m = FUNC_NAME_RE.search(before)
            if m:
                ident = re.sub(r"\s+", "", m.group(1)).split("::")[-1]
                self.note_decl(rel, line, ident, "function declaration")
            return
        if spec is None:
            head = re.sub(r"=.*$", "", first).strip()
            m = re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", head)
            if not m:
                return
            spec = head[:m.start()].rstrip(" *&")
            raw = [first] + parts[1:]
            decls = [head[len(spec):]] + [re.sub(r"=.*$", "", p) for p in parts[1:]]
        else:
            raw = parts
            decls = [re.sub(r"=.*$", "", p) for p in parts]
        words = set(re.findall(r"\b\w+\b", spec))
        if not words - set(STORAGE_WORDS) - {"const", "volatile"}:
            return     # no type: not a declaration this scanner understands
        for d, r in zip(decls, raw):
            m = re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", d.strip())
            if not m or m.group(1) in ("const", "volatile"):
                continue
            name = m.group(1)
            dtext = d.strip()
            self.variable(rel, line, name, spec, is_header, extern or "extern" in words,
                          spec + " " + dtext, words, dtext, init="=" in r)

    def variable(self, rel, line, name, spec, is_header, extern, typetext, words=None, decl="",
                 init=False):
        words = words or set(re.findall(r"\b\w+\b", spec))
        self.note_decl(rel, line, name, "variable")
        if extern and init:
            d = Def(rel, line, "variable", "header" if is_header else "external",
                    re.sub(r"\s+", " ", typetext).strip())
            self.defs[name].append(d)
            self.var_decls[name].append((rel, line, d.type))
            return
        if extern:
            self.var_decls[name].append((rel, line, re.sub(r"\s+", " ", typetext).strip()))
            return
        if "static" in words:
            linkage = "internal"
        else:
            tail = decl.split("*")[-1] if "*" in decl else spec + " " + decl
            # a const global is the file's own unless it is also volatile
            linkage = "internal" if re.search(r"\bconst\b", tail) and \
                not re.search(r"\bvolatile\b", tail) else "external"
        if is_header and linkage == "external":
            linkage = "header"
        self.defs[name].append(Def(rel, line, "variable", linkage,
                                   re.sub(r"\s+", " ", typetext).strip()))
        self.var_decls[name].append((rel, line, re.sub(r"\s+", " ", typetext).strip()))


INT_WORDS = {"signed", "unsigned", "short", "long", "int", "char"}
TYPE_WORDS = INT_WORDS | {"const", "volatile", "float", "double", "void", "bool", "wchar_t"}


def fn_type_key(text):
    """A function type's text without parameter names, as one word."""
    i = text.rfind("(")
    head, params = (text[:i], text[i + 1:].rstrip(") ;")) if i >= 0 else (text, "")
    out = []
    for p in params.split(","):
        toks = re.findall(r"[A-Za-z_]\w*|\*|&", p)
        if len(toks) >= 2 and re.match(r"[A-Za-z_]", toks[-1]) and toks[-1] not in TYPE_WORDS:
            toks = toks[:-1]
        out.append("_".join(toks))
    head = "_".join(re.findall(r"[A-Za-z_]\w*|\*", head))
    return re.sub(r"\W", "_", head + "__" + "__".join(out))


def text_type_key(index, typetext, name):
    """A global's declared type, from the text, in a form two declarations
    of one type share: typedefs expanded, storage words and empty macros
    dropped, integer spellings unified, array bounds dropped."""
    t = re.sub(r"\b%s\b" % re.escape(name), " ", typetext, count=1)
    toks = re.findall(r"[A-Za-z_]\w*|\*|&|\[[^\]]*\]", t)
    drop = set(STORAGE_WORDS) | index.empty_macros | {"struct", "class", "union", "enum",
                                                       "__restrict", "PRIVATE"}
    toks = [x for x in toks if x not in drop]
    for _ in range(8):     # expand typedefs (a chain of them at most 8 deep)
        out, changed = [], False
        for x in toks:
            tgt = index.typedefs.get(x)
            if tgt and tgt != x:
                out += [y for y in re.findall(r"[A-Za-z_]\w*|\*|&|\[[^\]]*\]", tgt) if y not in drop]
                changed = True
            else:
                out.append(x)
        toks = out
        if not changed:
            break
    levels, cur = [], []
    for x in toks:
        if x in ("*", "&") or x.startswith("["):
            levels.append(cur)
            cur = ["[]" if x.startswith("[") else x]
        else:
            cur.append(x)
    levels.append(cur)
    norm = []
    for lv in levels:
        cv = sorted(w for w in lv if w in ("const", "volatile"))
        rest = [w for w in lv if w not in ("const", "volatile")]
        ints = [w for w in rest if w in INT_WORDS]
        if ints:
            words = set(ints)
            sign = "unsigned " if "unsigned" in words else ("signed " if "signed" in words and "char" in words else "")
            base = "char" if "char" in words else "short" if "short" in words else \
                "long long" if ints.count("long") > 1 else "long" if "long" in words else "int"
            rest = [w for w in rest if w not in INT_WORDS] + [sign + base]
        norm.append(" ".join(rest + cv))
    return " | ".join(norm)


def text_type_clashes(index):
    """Globals whose definitions and extern declarations in the source text
    disagree on the type: [(name, [(key, typetext, file, line, kind)])]."""
    out = []
    for name, entries in index.var_decls.items():
        defs = {(d.file, d.line) for d in index.defs.get(name, ()) if d.kind == "variable"}
        internal = {(d.file, d.line) for d in index.defs.get(name, ()) if d.linkage == "internal"}
        rows = []
        for f, ln, tt in entries:
            if f.startswith("port/") or (f, ln) in internal:
                continue
            branch = index.branch_at(f, ln)
            if branch == "never":
                continue
            kind = "definition" if (f, ln) in defs else "declaration"
            if f.startswith("src/stubs/"):
                kind += " (stub)"
            if branch is not None:
                kind += " (game build only)" if branch == 1 else " (checker build only)"
            rows.append((text_type_key(index, tt, name), tt, f, ln, kind, branch))
        # one build at a time: the checker's (GAME_BUILD 0) and the game's (1)
        clash = any(len(set(r[0] for r in rows if r[5] in (None, b))) > 1 for b in (0, 1))
        if clash:
            out.append((name, sorted(set(r[:5] for r in rows), key=lambda r: (r[0], r[2], r[3]))))
    return sorted(out)


# ---------------------------------------------------------- symbol names

def find_tool(name):
    """A tool by name, or its newest versioned LLVM name (name-18 and so on)."""
    return shutil.which(name) or next(
        (shutil.which("%s-%d" % (name, v)) for v in range(30, 10, -1)
         if shutil.which("%s-%d" % (name, v))), None)


def demangle_all(names):
    """mangled -> demangled, with c++filt, and llvm-undname for Microsoft
    names when it is installed."""
    out = {}
    names = list(names)
    if not names:
        return out
    gnu = [n for n in names if not n.startswith("?")]
    ms = [n for n in names if n.startswith("?")]
    if gnu:
        p = subprocess.run(["c++filt"], input="\n".join(gnu) + "\n", capture_output=True,
                           text=True, env=ENV)
        res = p.stdout.split("\n")
        for n, d in zip(gnu, res):
            out[n] = d or n
    if ms:
        tool = find_tool("llvm-undname")
        if tool:
            p = subprocess.run([tool], input="\n".join(ms) + "\n", capture_output=True,
                               text=True, env=ENV, errors="replace")
            lines = p.stdout.split("\n")
            i = 0
            while i + 1 < len(lines):      # each name: itself, its demangled form, a blank line
                if lines[i] in out or not lines[i].startswith("?"):
                    i += 1
                    continue
                out[lines[i]] = lines[i + 1] or lines[i]
                i += 3
    for n in names:
        out.setdefault(n, n)
    return out


SPECIAL_RE = re.compile(r"^(vtable for|typeinfo for|typeinfo name for|VTT for|construction vtable for|"
                        r"guard variable for|non-virtual thunk to|virtual thunk to|"
                        r"covariant return thunk to|reference temporary #\d+ for) (.*)$")


def strip_params(d):
    """'a::b(int, c*) const' -> 'a::b'; data names pass through."""
    d = d.strip()
    if d.endswith(" const"):
        d = d[:-6]
    if not d.endswith(")"):
        return d
    depth = 0
    for i in range(len(d) - 1, -1, -1):
        if d[i] == ")":
            depth += 1
        elif d[i] == "(":
            depth -= 1
            if depth == 0:
                base = d[:i]
                # a template function's demangled name starts with its return type
                if " " in base and "operator" not in base:
                    base = base.rsplit(" ", 1)[-1]
                return base
    return d


MS_DATA_RE = re.compile(r"^\?[A-Za-z_]\w*@(?:[A-Za-z_]\w*@)*@[0-3]")
MS_DATA_QUAL_RE = re.compile(r"^\?([A-Za-z_]\w*(?:@[A-Za-z_]\w*)*)@@[0-3]")


@functools.lru_cache(maxsize=None)
def ms_name_parts(d):
    """name_parts for llvm-undname's form of a Microsoft name."""
    m = re.search(r"([\w:<>]+)::`(?:vftable|vbtable|RTTI[^']*)'", d)
    if m:
        cls = m.group(1)
        return cls, cls.split("::")[-1], cls
    m = re.match(r"^[^(]*\(\s*__\w+\s*\*\s*([\w:]+)\s*\)\s*\(", d)
    op = re.search(r"[\w:]*\boperator\b", d)
    if m:
        q = m.group(1)
    elif op:
        base = strip_params(d) if d.rstrip().endswith((")", ") const")) else d
        i = base.find(op.group(0))
        q = base[i:].strip() if i >= 0 else op.group(0)
        return q, q.split("::")[-1], None
    else:
        q = strip_params(d)
        q = q.split()[-1] if q.split() else q
    q = re.sub(r"<.*>", "", q).lstrip("*&")
    return q, q.split("::")[-1], None


CC_RE = re.compile(r"\b__(?:cdecl|stdcall|fastcall|thiscall|vectorcall)\b\s*")


@functools.lru_cache(maxsize=None)
def linux_key(d):
    """What an Itanium (Linux) name keeps of a function's llvm-undname form:
    the qualified name, the parameters and a method's const, without the
    calling convention, the return type and the access words."""
    d = re.sub(r"^(?:\[thunk\]:)?\s*(?:public|private|protected): ", "", d)
    d = re.sub(r"\b(?:virtual|static) ", "", d)
    tail = ""
    if d.endswith(" const"):
        d, tail = d[:-6], " const"
    if not d.endswith(")"):
        return None
    depth = 0
    for i in range(len(d) - 1, -1, -1):
        if d[i] == ")":
            depth += 1
        elif d[i] == "(":
            depth -= 1
            if depth == 0:
                op = re.search(r"[\w:]*\boperator\b.*$", d[:i])
                q = op.group(0).strip() if op else ms_name_parts(d)[0]
                return q + CC_RE.sub("", d[i:]) + tail
    return None


C_DECORATED_RE = re.compile(r"^[_@]([A-Za-z_]\w*)@\d+$")


def c_name(name):
    """A C name without the Microsoft target's decoration: _name@N for a
    standard call, @name@N for a fast call (a plain C call has none)."""
    m = C_DECORATED_RE.match(name)
    return m.group(1) if m else name


def c_convention(name):
    """The calling convention a Microsoft-target C name records."""
    if C_DECORATED_RE.match(name):
        return "__fastcall" if name.startswith("@") else "__stdcall"
    return "__cdecl" if not name.startswith("?") else ""


@functools.lru_cache(maxsize=None)
def name_parts(demangled, mangled=None):
    """(qualified name, plain identifier, class for vtables and typeinfo)."""
    if mangled is not None and mangled.startswith("?"):
        m = MS_DATA_QUAL_RE.match(mangled)
        if m:
            # a global's Microsoft name spells its scopes innermost first:
            # ?name@class@space@@3... is space::class::name, whatever the
            # declarator form the demangler prints (arrays, pointers)
            q = "::".join(reversed(m.group(1).split("@")))
            return q, q.split("::")[-1], None
        return ms_name_parts(demangled)
    m = SPECIAL_RE.match(demangled)
    if m:
        what, rest = m.group(1), m.group(2)
        if what.startswith(("vtable", "typeinfo", "VTT", "construction")):
            cls = rest.strip()
            return cls, cls.split("::")[-1], cls
        demangled = rest
    q = strip_params(demangled)
    q = re.sub(r"<.*>", "", q) if "operator<" not in q else q
    ident = q.split("::")[-1]
    return q, ident, None


ADDR_NAME_RE = re.compile(r"_([0-9a-f]{5,8})$")


def load_functions_csv():
    """retail address -> (owner, source file, undecorated library name)."""
    path = ROOT / "config" / "functions.csv"
    by_va, by_name = {}, {}
    if not path.exists():
        return by_va, by_name
    with open(path, newline="") as f:
        for row in csv.DictReader(f):
            va = row.get("va", "").lower().zfill(8)
            by_va[va] = (row.get("owner", ""), row.get("source", ""))
            n = row.get("name", "")
            if n:
                plain = re.sub(r"@\d+$", "", n.lstrip("_?@"))
                plain = plain.split("@")[0]
                if plain:
                    by_name.setdefault(plain, row.get("owner", ""))
    return by_va, by_name


def game_owner(owner):
    return owner in ("game",) or owner.startswith("third:havok")


# ------------------------------------------------------------- objects

GROUP_RE = re.compile(r"^COMDAT group section \[\s*\d+\] `[^']*' \[([^\]]+)\]", re.M)


# nm's letter for a local symbol by its section's name, where it knows it
NM_SECTION_LETTERS = ((".bss", "b"), (".data", "d"), (".debug", "N"), (".rodata", "r"), (".text", "t"))


def section_letter(name, kind, flags):
    """nm's letter for a local symbol of a section: by the section's name
    where it is one nm knows, else by what the section holds."""
    for known, letter in NM_SECTION_LETTERS:
        if name.startswith(known) and name[len(known):len(known) + 1] in ("", *".$0123456789"):
            return letter
    if not flags & 2:                                                # not allocated
        return None
    if flags & 4:
        return "t"
    if kind == 8:
        return "b"
    return "d" if flags & 1 else "r"


def elf_symbols(data):
    """The symbols of a 32-bit little-endian ELF object (its bytes) as
    read_symbols gives them, or None for anything this does not read the
    way nm does (the tools then read it)."""
    if data[:7] != b"\x7fELF\x01\x01\x01":
        return None
    try:
        shoff, shentsize, shnum = struct.unpack_from("<I", data, 32) + struct.unpack_from("<HH", data, 46)
        shstrndx = struct.unpack_from("<H", data, 50)[0]
        if not shoff or shentsize != 40 or not shnum:
            return None
        heads = [struct.unpack_from("<10I", data, shoff + 40 * i) for i in range(shnum)]

        def text(base, off):
            at = heads[base][4] + off
            return data[at:data.index(b"\0", at)].decode("utf-8")
        tabs = [h for h in heads if h[1] == 2]                      # SHT_SYMTAB
        if len(tabs) != 1 or any(h[1] == 18 for h in heads):        # SHT_SYMTAB_SHNDX
            return None
        tab = tabs[0]
        letters = []
        for h in heads:
            name = text(shstrndx, h[0])
            letters.append(section_letter(name, h[1], h[2]))
        raw = data[tab[4]:tab[4] + tab[5]]
        names = data[heads[tab[6]][4]:heads[tab[6]][4] + heads[tab[6]][5]]
        entries = list(struct.iter_unpack("<IIIBBH", raw))

        def name_of(e):
            return names[e[0]:names.index(b"\0", e[0])].decode("utf-8")
        comdat = set()
        for h in heads:
            if h[1] == 17 and struct.unpack_from("<I", data, h[4])[0] & 1:       # SHT_GROUP, GRP_COMDAT
                comdat.add(h[7])
        comdat = set(name_of(entries[i]) for i in comdat)
        syms = []
        for e in entries[1:]:
            _, value, size, info, other, shndx = e
            bind, kind = info >> 4, info & 15
            if kind in (3, 4):                                       # a section's or a file's: nm leaves them out
                continue
            # 10: one in the whole program (GNU); 6: a thread's own
            if bind > 2 and bind != 10 or kind > 2 and kind != 6:
                return None
            name = name_of(e)
            if not name or " " in name:
                return None
            if shndx == 0:
                t = "U" if bind != 2 else "v" if kind == 1 else "w"
                syms.append((name, t, None))
                continue
            if shndx == 0xfff2:                                      # common
                t = "C"
            elif bind == 2:
                t = "V" if kind == 1 else "W"
            elif bind == 10:
                t = "u"
            else:
                t = "a" if shndx == 0xfff1 else letters[shndx] if shndx < shnum else None
                if t is None:
                    return None
                if bind == 1:
                    t = t.upper()
            if t in STRONG_TYPES and name in comdat:
                t = "W"
            syms.append((name, t, size or None))         # nm writes no size of 0
        return syms
    except (struct.error, ValueError, IndexError, UnicodeDecodeError):
        return None


class ObjectBodies:
    """What a 32-bit little-endian ELF object holds for the names it defines,
    in a form that two objects can be compared by: a definition's bytes with
    each reference taken out, and what each refers to (a name; a text or a
    constant by its bytes; the file's own function or read-only table by what
    it holds; the file's own variable as that file's, since each file has one
    of its own)."""

    def __init__(self, data, own):
        self.data, self.own = data, own
        shoff, = struct.unpack_from("<I", data, 32)
        shnum, shstrndx = struct.unpack_from("<HH", data, 48)
        self.heads = [struct.unpack_from("<10I", data, shoff + 40 * i) for i in range(shnum)]
        self.names = [self.text(shstrndx, h[0]) for h in self.heads]
        table = next(h for h in self.heads if h[1] == 2)
        self.symbols = [(self.text(table[6], e[0]) if e[0] else "", e[1], e[2], e[3] >> 4, e[3] & 15, e[5])
                        for e in struct.iter_unpack("<IIIBBH", data[table[4]:table[4] + table[5]])]
        self.relocs, self.placed = collections.defaultdict(list), collections.defaultdict(list)
        for h in self.heads:
            if h[1] == 9:                                            # SHT_REL
                self.relocs[h[7]] += [(at, info & 255, info >> 8) for at, info in struct.iter_unpack(
                    "<II", data[h[4]:h[4] + h[5]])]
        for v in self.relocs.values():
            v.sort()
        for name, value, size, bind, kind, shndx in self.symbols:
            if kind in (1, 2) and size and 0 < shndx < shnum:
                self.placed[shndx].append((value, size, name))

    def text(self, table, off):
        at = self.heads[table][4] + off
        return self.data[at:self.data.index(b"\0", at)].decode("utf-8", "replace")

    def bytes_at(self, shndx, at, size):
        h = self.heads[shndx]
        size = max(0, min(size, h[5] - at))
        return b"\0" * size if h[1] == 8 else self.data[h[4] + at:h[4] + at + size]

    def definition(self, name):
        """(code or data, its size, a digest of what it holds)."""
        for n, value, size, bind, kind, shndx in self.symbols:
            if n == name and 0 < shndx < len(self.heads) and kind not in (3, 4):
                size = size or self.heads[shndx][5] - value
                held = self.holds(shndx, value, size, ((shndx, value),))
                return ("code" if self.heads[shndx][2] & 4 else "data", size,
                        hashlib.sha1(repr(held).encode()).hexdigest())
        return None

    def code(self, name):
        """(a function's bytes, the places in them the linker fills in), or None when the object defines no function of
        that name."""
        for n, value, size, bind, kind, shndx in self.symbols:
            if n == name and kind == 2 and size and 0 < shndx < len(self.heads):
                return self.bytes_at(shndx, value, size), [
                    at - value for at, how, symbol in self.relocs.get(shndx, ()) if value <= at <= value + size - 4]
        return None

    def holds(self, shndx, at, size, way):
        raw, refs = bytearray(self.bytes_at(shndx, at, size)), []
        for place, kind, symbol in self.relocs.get(shndx, ()):
            i = place - at
            if 0 <= i <= len(raw) - 4:
                addend = struct.unpack_from("<i", raw, i)[0]
                raw[i:i + 4] = b"\0\0\0\0"
                refs.append((i, kind, self.refers(symbol, addend, kind, shndx, at, size, way)))
        if self.heads[shndx][2] & 4:
            # a call within the file's own code: the assembler wrote its distance,
            # which says where the two functions lie, not what is called
            starts = dict((start, length) for start, length, _ in self.placed[shndx])
            i = raw.find(b"\xe8")
            while 0 <= i <= len(raw) - 5:
                to = at + i + 5 + struct.unpack_from("<i", raw, i + 1)[0]
                if to in starts and not any(i < r[0] + 4 and r[0] < i + 5 for r in refs):
                    raw[i + 1:i + 5] = b"\0\0\0\0"
                    refs.append((i + 1, "own", self.local(shndx, to, 0, way)))
                i = raw.find(b"\xe8", i + 1)
        return bytes(raw), refs

    def local(self, shndx, start, off, way):
        """The file's own function or table at start, by what it holds; off is
        the place in it that is meant."""
        if (shndx, start) in way or len(way) > 4:
            return "again", off
        length = max(n for at, n, _ in self.placed[shndx] if at == start)
        return off, self.holds(shndx, start, length, way + ((shndx, start),))

    def refers(self, symbol, addend, how, shndx, at, size, way):
        name, value, _, bind, kind, target = self.symbols[symbol]
        if how == 10:                       # R_386_GOTPC: how far the offset table lies from this very place
            return "the offset table"
        if bind != 0 or not 0 < target < len(self.heads):
            return name, addend
        # (a call's distance counts from the end of its four bytes)
        to = value + addend + (4 if how in (2, 4) else 0)
        if target == shndx and at <= to < at + size:
            return "here", to - at
        flags, called = self.heads[target][2], self.names[target]
        if flags & 1:
            return "its own variable", self.own, called, to
        if called.startswith(".rodata.str"):
            text = self.bytes_at(target, to, 1 << 20)
            if called.startswith(".rodata.str2"):
                end = next((i for i in range(0, len(text), 2) if text[i:i + 2] == b"\0\0"), len(text))
                return "text", text[:end]
            return "text", text.split(b"\0", 1)[0]
        if called.startswith(".rodata.cst"):
            width = int(re.match(r"\d+", called[11:]).group(0))
            return "constant", to % width, self.bytes_at(target, to - to % width, width)
        for start, length, _ in self.placed[target]:
            if start <= to < start + length:
                return self.local(target, start, to - start, way)
        # a table with no name of its own (a switch's): its first words
        return called.split("?")[0], self.holds(target, to, 16, way + ((target, to),)) if len(way) <= 4 else ""


def body_rows(objects, tables, port_objects=()):
    """The names two or more objects define weakly (an inline function, a
    class table: the linker keeps the first and drops the others without a
    word) or one strongly beside them, whose definitions do not hold the same:
    ([(name, code or data, [(size, [objects])...], the object whose definition
    the link keeps)], how many names have two or more definitions). objects:
    [(key, path)] in the link's order. Not a weak definition only the port's
    own files have beside a strong one: that is a fallback, meant to be
    another. Nor one duplicates.tsv has: data of two sizes."""
    homes, strong = collections.defaultdict(list), {}
    for key, path in objects:
        for name, t, size in tables[key]:
            if t in WEAK_TYPES:
                homes[name].append(key)
            elif t in STRONG_TYPES:
                strong.setdefault(name, key)
    ask = collections.defaultdict(list)
    shared = 0
    for name, keys in homes.items():
        if name in strong and not set(keys) <= set(port_objects):
            keys = keys + [strong[name]]
        if len(keys) > 1:
            shared += 1
            for key in keys:
                ask[key].append(name)
    forms = collections.defaultdict(lambda: collections.OrderedDict())
    for key, path in objects:
        if key in ask:
            got = ObjectBodies(Path(path).read_bytes(), key)
            for name in ask[key]:
                d = got.definition(name)
                if d is not None:
                    forms[name].setdefault(d, []).append(key)
    rows = []
    for name, by in forms.items():
        kinds = set(d[0] for d in by)
        if len(by) > 1 and not (kinds == {"data"} and len(set(d[1] for d in by)) > 1):
            rows.append((name, "code" if "code" in kinds else "data", [(d[1], keys) for d, keys in by.items()],
                         strong.get(name) or homes[name][0]))
    return sorted(rows), shared


NAMES_KNOWN_FILE = "port/link/names_known.tsv"


def read_names_known(kinds, path=None):
    """NAMES_KNOWN_FILE's rows of these kinds: {(kind, name): (forms, why)},
    or None when the tree has no list."""
    p = ROOT / (path or NAMES_KNOWN_FILE)
    if not p.exists():
        return None
    lines = [l for l in p.read_text().splitlines() if l.strip() and not l.startswith("#")]
    cells = [l.split("\t") for l in lines[1:]]
    return dict(((c[0], c[1]), (int(c[2]), c[3])) for c in cells if c[0] in kinds)


def names_against_known(found, known, whole=True):
    """{(kind, name): how many forms} held to the known list: ({(kind, name):
    the row's word}, [the new names], [the listed names no longer found]). One
    with more forms than listed is new. whole: every file of the program was
    read (else a listed name may only be out of sight)."""
    if known is None:
        return {}, [], []
    words, new = {}, []
    for key, forms in sorted(found.items()):
        listed = known.get(key)
        if listed is None or forms > listed[0]:
            new.append(key)
            words[key] = "new: not in " + NAMES_KNOWN_FILE if listed is None else \
                "new: %d forms, %d listed (%s)" % (forms, listed[0], listed[1])
        else:
            words[key] = "listed (%s)" % listed[1]
    return words, new, [key for key in sorted(known) if key not in found] if whole else []


def names_known_note(known, new, gone, dem):
    """One line on a list held to the known list."""
    if known is None:
        return "no known list (%s) in this tree" % NAMES_KNOWN_FILE

    def said(keys):
        return "%d%s" % (len(keys), " (%s%s)" % ("; ".join(dem.get(n, n) for _, n in keys[:6]),
                                                "; ..." if len(keys) > 6 else "") if keys else "")
    return "held to %s (%d): %s new, %s gone" % (NAMES_KNOWN_FILE, len(known), said(new), said(gone))


def body_report(args, out, objects, tables, obj_src, port_objects, ms_names, whole):
    """Writes bodies.tsv; returns (its summary line, the new names)."""
    path = out / "bodies.tsv"
    head = "symbol\tmangled\tkind\tforms\teach form's size and files\tthe link keeps\tin the known list\n"
    why = "" if objects and all(is_elf(p) for _, p in objects[:20]) else "the objects are not ELF"
    if not why and not ms_names:
        why = "a Linux-named object reaches its own copy of a class table another way than another file's"
    if not why and args.game_opt:
        why = "an optimised file's copy depends on what else the file holds; the unoptimised link lists them"
    if why:
        path.write_text(head)
        return "one name, two bodies: not looked for (%s)" % why, []
    rows, shared = body_rows(objects, tables, port_objects)
    known = read_names_known(("body",))
    words, new, gone = names_against_known(dict((("body", r[0]), len(r[2])) for r in rows), known, whole)
    dem = demangle_all(sorted(set(r[0] for r in rows) | set(n for _, n in gone)))
    with open(path, "w") as f:
        f.write(head)
        for name, kind, forms, keeps in rows:
            f.write("\t".join((dem.get(name, name), name, kind, str(len(forms)), "; ".join(
                "%d bytes in %d: %s" % (size, len(keys), ", ".join(obj_src.get(k, k) for k in keys[:4]) +
                                        (" (+%d)" % (len(keys) - 4) if len(keys) > 4 else ""))
                for size, keys in forms), obj_src.get(keeps, keeps), words.get(("body", name), ""))) + "\n")
    return "one name, two bodies: of %d names two or more objects define for the linker to keep one, %d whose " \
        "definitions differ (bodies.tsv); %s" % (shared, len(rows), names_known_note(known, new, gone, dem)), \
        [n for _, n in new]


def signature_report(out, whole):
    """Writes signatures.tsv from what port/link/reach.py left (reach_rows);
    returns (its summary line, the new names), or ("", []) when it left
    nothing."""
    listed = out / NAMES_FOUND_FILE
    if not listed.exists():
        return "", []
    count, *lines = listed.read_text().splitlines()
    listed.unlink()
    rows = [l.split("\t") for l in lines]
    found = collections.Counter((r[0], r[1]) for r in rows)
    known = read_names_known(("signature", "global"))
    words, new, gone = names_against_known(dict((k, n + 1) for k, n in found.items()), known, whole)
    dem = demangle_all(sorted(set(r[1] for r in rows) | set(n for _, n in gone)))
    with open(out / "signatures.tsv", "w") as f:
        f.write("kind\tsymbol\tmangled\theld to\tit says\tothers say\tthose files\tin the known list\n")
        for r in rows:
            f.write("\t".join([r[0], dem.get(r[1], r[1])] + r[1:] + [words.get((r[0], r[1]), "")]) + "\n")
    return "one name, two signatures: %s; %d passed another way by a caller than by the definition, %d globals " \
        "declared larger than defined (signatures.tsv); %s" % (
            count, sum(1 for r in rows if r[0] == "signature"), sum(1 for r in rows if r[0] == "global"),
            names_known_note(known, new, gone, dem)), [n for _, n in new]


def read_symbols(obj):
    """[(name, nm type, size)] for one object. A name that signs a COMDAT
    group (the linker keeps one copy of it) counts as a weak definition.
    Read here (elf_symbols: a link reads its 1,900 objects two or three
    times, and nm and readelf for each are thousands of processes), and by
    nm and readelf where elf_symbols leaves it to them (a COFF object, a
    symbol of a rare kind, as GCC's name for a constructor's group)."""
    got = own_symbols(obj)
    return got if got is not None else tool_symbols(obj)


def own_symbols(obj):
    """read_symbols by elf_symbols alone: None where it is the tools' to read."""
    try:
        return elf_symbols(Path(obj).read_bytes())
    except OSError:
        return None


_OBJECT_SYMBOLS = {}         # {(an object's path, its change time, its size): its symbols}, for this link


def symbols_of(objs, jobs):
    """[read_symbols(object)] for objs: each object's own symbols read here
    on the calling thread (kept_or_built says why), those left to the tools
    jobs at once. An object read before in this link and not written since
    is not read again."""
    def key(obj):
        try:
            st = os.stat(obj)
        except OSError:
            return None
        return str(obj), st.st_mtime_ns, st.st_size

    def keep(job):
        obj, k = job
        got = _OBJECT_SYMBOLS.get(k)
        return got if got is not None else own_symbols(obj)
    objs = [(o, key(o)) for o in objs]
    rows = []
    for (obj, k), syms in zip(objs, kept_or_built(objs, keep, lambda job: tool_symbols(job[0]), jobs)):
        if k is not None:
            _OBJECT_SYMBOLS[k] = syms
        rows.append(list(syms))
    return rows


def tool_symbols(obj):
    """read_symbols by nm and readelf."""
    p = subprocess.run(["nm", "-P", "-S", "--no-sort", str(obj)], capture_output=True,
                       text=True, env=ENV)
    g = subprocess.run(["readelf", "-gW", str(obj)], capture_output=True, text=True, env=ENV)
    comdat = set(GROUP_RE.findall(g.stdout))
    syms = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) < 2:
            continue
        size = None
        if len(parts) >= 4:
            try:
                size = int(parts[3], 16)
            except ValueError:
                size = None
        t = parts[1]
        if t in STRONG_TYPES and parts[0] in comdat:
            t = "W"
        syms.append((parts[0], t, size))
    return syms


def is_elf(path):
    try:
        with open(path, "rb") as f:
            return f.read(4) == b"\x7fELF"
    except OSError:
        return False


# ------------------------------------------------------------ type check

DIE_RE = re.compile(r"^0x([0-9a-f]+):( +)(DW_TAG_\w+|NULL)")
ATTR_LINE_RE = re.compile(r"^\s+(DW_AT_\w+)\s+\((.*)\)\s*$")
REF_RE = re.compile(r"^0x([0-9a-f]+)(?: \"(.*)\")?$")


def dwarf_variables(dump):
    """From llvm-dwarfdump's text: every global variable's symbol, canonical
    type, byte size, file, line and whether it is a definition."""
    dies = {}
    order = []
    stack = []
    cur = None
    for line in dump.splitlines():
        m = DIE_RE.match(line)
        if m:
            off = int(m.group(1), 16)
            indent = len(m.group(2))
            tag = m.group(3)
            while stack and stack[-1][0] >= indent:
                stack.pop()
            if tag == "NULL":
                cur = None
                continue
            parent = stack[-1][1] if stack else None
            cur = {"tag": tag, "parent": parent, "children": []}
            dies[off] = cur
            if parent is not None and parent in dies:
                dies[parent]["children"].append(off)
            stack.append((indent, off))
            order.append(off)
            continue
        if cur is None:
            continue
        a = ATTR_LINE_RE.match(line)
        if a:
            cur[a.group(1)] = a.group(2)

    def ref(v):
        m = REF_RE.match(v or "")
        return int(m.group(1), 16) if m else None

    def unq(v):
        return v[1:-1] if v and len(v) >= 2 and v[0] == '"' else (v or "")

    memo = {}

    def canon(off, depth=0):
        if off is None:
            return "void"
        if off in memo:
            return memo[off]
        d = dies.get(off)
        if d is None or depth > 40:
            return "?"
        tag = d["tag"]
        t = ref(d.get("DW_AT_type"))
        if tag == "DW_TAG_base_type":
            r = unq(d.get("DW_AT_name"))
            if r == "wchar_t":
                r = "short unsigned int"     # the console's wchar_t is unsigned short
        elif tag == "DW_TAG_typedef":
            r = canon(t, depth + 1)
        elif tag in ("DW_TAG_pointer_type", "DW_TAG_reference_type", "DW_TAG_rvalue_reference_type"):
            r = canon(t, depth + 1) + ("*" if tag == "DW_TAG_pointer_type" else "&")
        elif tag == "DW_TAG_const_type":
            r = "const " + canon(t, depth + 1)
            r = re.sub(r"^const const ", "const ", r)   # a const array of const elements
        elif tag == "DW_TAG_volatile_type":
            r = "volatile " + canon(t, depth + 1)
            r = re.sub(r"^volatile volatile ", "volatile ", r)
        elif tag == "DW_TAG_array_type":
            dims = ""
            for c in d["children"]:
                cd = dies.get(c, {})
                if cd.get("tag") == "DW_TAG_subrange_type":
                    if "DW_AT_count" in cd:
                        dims += "[%d]" % int(cd["DW_AT_count"], 0)
                    elif "DW_AT_upper_bound" in cd:
                        dims += "[%d]" % (int(cd["DW_AT_upper_bound"], 0) + 1)
                    else:
                        dims += "[]"
            r = canon(t, depth + 1) + dims
        elif tag in ("DW_TAG_structure_type", "DW_TAG_class_type", "DW_TAG_union_type",
                     "DW_TAG_enumeration_type"):
            name = unq(d.get("DW_AT_name"))
            kw = {"DW_TAG_union_type": "union", "DW_TAG_enumeration_type": "enum"}.get(tag, "struct")
            if not name:
                name = "(unnamed at %s:%s)" % (os.path.basename(unq(d.get("DW_AT_decl_file"))),
                                               d.get("DW_AT_decl_line", "?"))
            r = kw + " " + name
        elif tag == "DW_TAG_subroutine_type":
            r = "function"
        elif tag == "DW_TAG_ptr_to_member_type":
            r = "member pointer"
        else:
            r = tag
        memo[off] = r
        return r

    def size_of(off, depth=0):
        d = dies.get(off)
        if d is None or depth > 40:
            return None
        if "DW_AT_byte_size" in d:
            try:
                return int(d["DW_AT_byte_size"], 0)
            except ValueError:
                return None
        tag = d["tag"]
        t = ref(d.get("DW_AT_type"))
        if tag in ("DW_TAG_typedef", "DW_TAG_const_type", "DW_TAG_volatile_type"):
            return size_of(t, depth + 1)
        if tag == "DW_TAG_array_type":
            n = 1
            for c in d["children"]:
                cd = dies.get(c, {})
                if "DW_AT_count" in cd:
                    n *= int(cd["DW_AT_count"], 0)
                elif "DW_AT_upper_bound" in cd:
                    n *= int(cd["DW_AT_upper_bound"], 0) + 1
                else:
                    return None
            e = size_of(t, depth + 1)
            return None if e is None else n * e
        return None

    out = []
    for off in order:
        d = dies[off]
        if d["tag"] != "DW_TAG_variable":
            continue
        spec = ref(d.get("DW_AT_specification"))
        base = dies.get(spec) if spec is not None else d
        if base is None:
            continue
        parent = dies.get(d["parent"]) if d["parent"] is not None else None
        if parent is not None and parent["tag"] in ("DW_TAG_subprogram", "DW_TAG_lexical_block",
                                                    "DW_TAG_inlined_subroutine"):
            continue        # a function's own variable
        if base.get("DW_AT_external") != "true" and d.get("DW_AT_external") != "true":
            continue
        sym = unq(base.get("DW_AT_linkage_name") or base.get("DW_AT_MIPS_linkage_name")
                  or base.get("DW_AT_name"))
        if not sym:
            continue
        is_def = "DW_AT_location" in d and d.get("DW_AT_declaration") != "true"
        if spec is not None and not is_def:
            continue
        if spec is None and not is_def and d.get("DW_AT_declaration") != "true":
            continue
        t = ref(base.get("DW_AT_type"))
        f = unq(d.get("DW_AT_decl_file") or base.get("DW_AT_decl_file"))
        ln = d.get("DW_AT_decl_line") or base.get("DW_AT_decl_line") or "0"
        if f.startswith(str(ROOT) + os.sep):
            f = os.path.relpath(f, ROOT)
        try:
            ln = int(ln, 0)
        except ValueError:
            ln = 0
        out.append((sym, canon(t), size_of(t), f, ln, is_def))
    return out


def debug_types(files, compile_cmd, dbgdir, tag_dir, dwarfdump, jobs, reuse):
    """[(file, dwarf_variables' rows)]: each file compiled once more with its
    debug information, which is read and deleted. The rows stay in dbgdir
    beside a record of the command and of this file, which reads them (a
    changed link.py reads them anew), and with reuse they are taken from there
    by the objects' rule (reusable)."""
    reader = hashlib.sha1(Path(__file__).read_bytes()).hexdigest()
    tools_state(), headers_state()

    def places(src):
        o = dbgdir / (stem_of(src) + ".o")
        return o, o.with_suffix(".types"), compile_cmd + ["-g", "-c", "-o", os.path.relpath(o, ROOT), src]

    def keep(src):
        o, kept, cmd = places(src)
        if not reuse or reusable(kept, [(cmd, reader)], made_of(src), tag_dir) is None:
            return None
        try:
            return src, [tuple(v) for v in json.loads(kept.read_text())]
        except (OSError, ValueError):
            return None

    def build(src):
        o, kept, cmd = places(src)
        for old in (kept, kept.with_suffix(".cmd")):
            old.unlink(missing_ok=True)
        made = made_of(src)
        p = run(cmd)
        if p.returncode != 0:
            return src, []
        d = run([dwarfdump, "--debug-info", str(o)])
        o.unlink()
        found = dwarf_variables(d.stdout)
        if d.returncode == 0:
            kept.write_text(json.dumps(found))
            write_record(kept.with_suffix(".cmd"), reuse_record(cmd, tag_dir, "", reader, made), src)
        return src, found

    return kept_or_built(files, keep, build, jobs)


def outer_bound_free(t):
    """A type with its outermost array bound removed: a difference only
    there is the same symbol in the console build too."""
    return re.sub(r"\[(\d*)\]((?:\[\d*\])*)$", r"[]\2", t, count=1)


# ------------------------------------------------------ data alignment

# Every global keeps the alignment its object gives it: the compiler puts
# it at an offset in its section that is a multiple of its alignment, and
# the linker places each section at a multiple of the section's. A global
# the game reads with aligned SSE instructions needs 16 (the console build
# aligns some by declaration, `__declspec(align(16))`); one whose object
# gives it less (no alignment in its declaration) is at a multiple of 16 in
# the image only by chance.
# alignment.tsv lists every global at 16 bytes or more, and any the image
# does not keep (none, unless a link step breaks the sections' alignment).
SHN_UNDEF, SHN_ABS, SHN_COMMON, SHN_XINDEX, SHN_LORESERVE = 0, 0xfff1, 0xfff2, 0xffff, 0xff00


def object_alignments(path):
    """{name: (alignment, section name)} of the global and weak data symbols
    (STT_OBJECT) an ELF32 relocatable object defines: the largest power of
    two that divides the symbol's offset in its section, at most the
    section's own alignment (a common symbol: the alignment it records).
    Read directly from the file; {} for anything that is not ELF32."""
    try:
        data = open(path, "rb").read()
    except OSError:
        return {}
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        return {}
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x2e)
    if not shoff:
        return {}
    if shnum == 0:
        shnum = struct.unpack_from("<I", data, shoff + 20)[0]
    if shstrndx == SHN_XINDEX:
        shstrndx = struct.unpack_from("<I", data, shoff + 24)[0]
    secs = [struct.unpack_from("<10I", data, shoff + i * shentsize) for i in range(shnum)]
    names_off = secs[shstrndx][4]

    def cstr(off):
        return data[off:data.index(b"\0", off)].decode("latin-1")

    got = {}
    xindex = {}
    for sec in secs:
        if sec[1] == 18:                                 # SHT_SYMTAB_SHNDX
            xindex[sec[6]] = sec
    for k, sec in enumerate(secs):
        if sec[1] != 2:                                  # SHT_SYMTAB
            continue
        strtab = secs[sec[6]][4]
        shx = xindex.get(k)
        for i in range(sec[5] // 16):
            st_name, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", data, sec[4] + i * 16)
            if info & 0xf != 1 or info >> 4 not in (1, 2):   # STT_OBJECT, global or weak
                continue
            if shndx == SHN_XINDEX and shx is not None:
                shndx = struct.unpack_from("<I", data, shx[4] + i * 4)[0]
            name = cstr(strtab + st_name)
            if shndx == SHN_COMMON:
                got[name] = (max(1, value), "common")
                continue
            if shndx in (SHN_UNDEF, SHN_ABS) or SHN_LORESERVE <= shndx < SHN_XINDEX or shndx >= len(secs):
                continue
            salign = max(1, secs[shndx][8])
            align = salign if value == 0 else min(salign, value & -value)
            got[name] = (align, cstr(names_off + secs[shndx][0]))
    return got


def alignment_check(image, objs, unlink):
    """[(name, object, section, alignment in the object, image address or
    None, kept)] for every global of objs ([(object path, source)]) whose
    object gives it 16 bytes or more, or whose image address does not keep
    its object's alignment; and (globals checked, objects read). A global
    defined in two objects (weak, or COMDAT) is held to the smaller."""
    addrs = {}
    p = run([find_tool("nm") or "nm", "--defined-only", str(image)])
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] in "BbDdRrGgSsVv":
            try:
                addrs[unlink.get(parts[2], parts[2])] = int(parts[0], 16)
            except ValueError:
                pass
    want = {}
    for path, src in objs:
        for name, (align, sec) in object_alignments(path).items():
            if name not in want or align < want[name][0]:
                want[name] = (align, src, sec)
    rows = []
    for name, (align, src, sec) in sorted(want.items()):
        a = addrs.get(name)
        kept = a is None or a % align == 0
        if align >= 16 or not kept:
            rows.append((name, src, sec, align, a, kept))
    return rows, sum(1 for n in want if n in addrs), len(objs)


# ------------------------------------------------------ the run on the host

# The run image (image-run.elf) is the host link with one more object,
# generated here (stand-ins.s): a stand-in for every function the image
# still lacks, which prints the name, its group and the caller's address on
# standard error and ends the process, and a handler for faults (a null
# pointer, or a missing global left at address 0), which prints the
# faulting instruction's address, the address it touched and the
# processor's error code and trap number (fault_note reads them). Both talk to the host
# kernel directly (Linux i386 system calls 4: output to a file descriptor,
# 174: a signal's action, 252: end the process), so the stand-ins name no
# library function and work before the C library is ready. The handler is
# installed by the object's own entry in the start-up's constructor list,
# which comes first in the link. The one call it makes into C is at the
# time limit's signal (TIME_SIGNAL, after its report): port/link/
# time_limit.c's port_link_time_end, a weak name (zero in an image without
# that file), which hands the run's end to a thread that calls exit; the
# handler then returns, with the signal's action set to restart the system
# call it interrupted. Every other signal, or that one when the call says
# no, ends the process at once.
STOP_EXIT = 99
STACK_WORDS = 64                   # the interrupted stack's words a fault report lists
FRAME_LINKS = 64                   # the frame pointer chain's links a fault report follows at most
FRAME_SPAN = 0x100000              # how far above a frame the next link of that chain may lie
FAULT_SIGNALS = (11, 7, 4, 8, 6)   # segmentation, bus error, illegal instruction, arithmetic, abort
ABORT_SIGNAL = 6                   # the run stopped itself (abort): the port runtime's refusals, a
                                   # host library's own checks
TIME_SIGNAL = 15                   # sent at the run's time limit: the handler reports where it was
# Then the handler has port/link/time_limit.c's thread end
# the run through exit, so the exit-time functions registered after main
# started run (the sound device's output, the gamepad's motors), with this
# status, the one the port's Windows start-up gives its own time limit
# (WINDOWS_TIME_STATUS); a run that has not ended TIME_GRACE seconds after
# the signal is killed. The thread says so first (TIME_LINE_RE).
TIME_STATUS = 5
TIME_GRACE = 10
TIME_LINE_RE = re.compile(r"^port link: time limit: the run ends through exit, status (\d+)$", re.M)
# A signal from outside: the interrupt (Ctrl+C), a termination
# request or the terminal's hang-up, where its action is still the default
# when main starts, goes to time_limit.c's handler, whose thread says so
# (SIGNAL_END_LINE_RE) and ends the run through exit; start.cpp's end of a
# run then ends the process by the same signal. link.py's own runs ignore
# the interrupt (below) and the stand-ins take the termination request (the
# time limit's), so in them only a hang-up takes that way.
SIGNAL_END_LINE_RE = re.compile(r"^port link: signal (\d+) \(([^)]*)\): the run ends through exit, then by the "
                                r"same signal$", re.M)
# Ctrl+C: the run is started with the terminal's interrupt ignored, so only
# link.py takes it; it then ends the run as the time limit does (the same
# signal, the same report) and exits with this status at its end, the
# shell's for a program an interrupt ended. The Windows run's program gets
# the interrupt itself, and is waited for up to WINDOWS_INTERRUPT_WAIT
# seconds, never stopped from here.
INTERRUPT_STATUS = 130
WINDOWS_INTERRUPT_WAIT = 30
WINDOWS_WAIT_STEP = 0.5            # windows_wait looks for a noted Ctrl+C this often
RUN_WAIT_STEP = 0.25               # run_image_wait looks for the run's end and a noted Ctrl+C this often
# A port file that does not compile is left out of a link. link.py names it
# with the compiler's first error (port-left-out.tsv, the summary) and, unless
# --allow-left-out, fails the step: the Windows image is not linked, the run
# image is not linked or run, and link.py exits with this status after its
# lists (Ctrl+C's status comes first).
LEFT_OUT_STATUS = 3
LEFT_OUT_FLAG = "--allow-left-out"
# A Windows image that lacks a name one of the port's own files refers to
# links without a word and faults where it first uses the name. So each
# such name gets a line of its own under its image's line, and unless
# --allow-missing the Windows step fails: the Windows run is not made, and link.py exits with this status after its lists (Ctrl+C's and
# a left-out file's statuses come first). A name only game objects refer
# to fails the link when the program can come to it (port/link/whole.py), on
# Linux too, unless port/link/missing_known.tsv accepts it: no program is
# made. One the program never comes to fails nothing.
MISSING_STATUS = 4
MISSING_FLAG = "--allow-missing"
# A global whose retail address lies inside another object that the game uses
# as one record is made a place in that record (one file writes the record,
# another reads a part of it under a name of its own; port/link/inside.py).
# One that has to be joined and cannot be, or that an image does not have at its place, fails
# the step as a left-out file does, with this status (after the others'),
# unless --allow-apart.
APART_STATUS = 6
APART_FLAG = "--allow-apart"
PAGE_FAULT_TRAP = 14               # the processor's page fault; its error code says the access
PROTECTION_TRAP = 13               # a general protection fault: the processor gives no address
INVALID_OPCODE_TRAP = 6            # an instruction the processor does not run (ud2 among them)
LOW_ADDRESSES = 0x10000            # never mapped on the host: an address below is a null pointer's
# SSE moves that need their memory operand 16-byte aligned; any other SSE
# instruction with a memory operand (an arithmetic one reading memory
# directly) needs it too
ALIGNED_SSE = ("movaps", "movapd", "movdqa", "movntps", "movntpd", "movntdq")
SSE_MEMORY_OPERAND = re.compile(r"\b(?:add|sub|mul|div|min|max|and|andn|or|xor|cmp|sqrt|rsqrt|rcp|unpck[hl]|"
                                r"shuf)p[sd]\b|\bp[a-z]+\b.*%xmm")
FAULT_RE = re.compile(r"port link: signal 0x([0-9a-f]{8}) at 0x([0-9a-f]{8}), address 0x([0-9a-f]{8})"
                      r"(?:, error 0x([0-9a-f]{8}), trap 0x([0-9a-f]{8}))?")
# the interrupted context's general registers, as the handler writes them
# after the signal line, in this order (their offsets in the i386 context)
FAULT_REGISTERS = (("eax", 64), ("ecx", 60), ("edx", 56), ("ebx", 52), ("esp", 48), ("ebp", 44),
                   ("esi", 40), ("edi", 36))
REGISTERS_RE = re.compile(r"port link: registers " +
                          " ".join(r"%s 0x([0-9a-f]{8})" % r for r, _ in FAULT_REGISTERS))
# the port runtime's own stop (port/compat/msvc_runtime.c): a release it
# refuses, with the address it was given and the return address of the call
RUNTIME_STOP_RE = re.compile(r"port runtime: ([\w ]+?) of 0x([0-9A-Fa-f]{8}), called from 0x([0-9A-Fa-f]{8})")
# the port runtime's line for a stack overflow (port/runtime/sse_fixup.c):
# the thread, the faulting instruction, the address,
# the stack pointer, the thread's stack's ends as the runtime kept them (or
# that it kept none) and the callers by the frame pointer chain. It comes
# before the run image's own report, whose handler runs next on the same
# alternate signal stack
RUNTIME_OVERFLOW_RE = re.compile(
    r"port runtime: stack overflow on thread (\d+) \((the main thread|not the main thread)\): at 0x([0-9a-f]{8}), "
    r"address 0x([0-9a-f]{8}), stack pointer 0x([0-9a-f]{8}); (?:the thread's stack 0x([0-9a-f]{8}) to "
    r"0x([0-9a-f]{8}) \((\d+) KB\), the address (\d+) bytes (below|above) its bottom|the thread's stack not kept)"
    r"[^;\n]*(?:; callers((?: 0x[0-9a-f]{8})*)(?: \(none found\))?)?")
STACK_LIMIT_LEAST = 64              # KB: the least --stack-limit


def runtime_overflows(errs):
    """The port runtime's stack overflow lines in a run's standard error
    (RUNTIME_OVERFLOW_RE), each a dict: thread, main (bool), ip, address,
    esp, low and high (the thread's stack as the runtime kept it, or None),
    kb, below (bytes the address lies below the stack's bottom; negative
    above it) and callers (return addresses, innermost first)."""
    got = []
    for m in RUNTIME_OVERFLOW_RE.finditer(errs):
        low = int(m.group(6), 16) if m.group(6) else None
        got.append({"thread": int(m.group(1)), "main": m.group(2) == "the main thread",
                    "ip": int(m.group(3), 16), "address": int(m.group(4), 16), "esp": int(m.group(5), 16),
                    "low": low, "high": int(m.group(7), 16) if m.group(7) else None,
                    "kb": int(m.group(8)) if m.group(8) else None,
                    "below": None if low is None else int(m.group(9)) * (1 if m.group(10) == "below" else -1),
                    "callers": [int(w, 16) for w in (m.group(11) or "").split()]})
    return got


def runtime_overflow_words(o, where=None):
    """A runtime_overflows row in words: the thread, where (named with
    where, when given), the address against the stack pointer and the
    thread's stack."""
    at = where(o["ip"]) if where else "0x%08x" % o["ip"]
    side = "at or above" if o["address"] >= o["esp"] & ~0xfff else "%d bytes below" % (o["esp"] - o["address"])
    words = "thread %d (%s) at %s: address 0x%08x, %s the stack pointer 0x%08x" % (
        o["thread"], "the main thread" if o["main"] else "not the main thread", at, o["address"], side, o["esp"])
    if o["low"] is not None:
        words += "; the thread's stack 0x%08x to 0x%08x (%d KB), the address %d bytes %s its bottom" % (
            o["low"], o["high"], o["kb"], abs(o["below"]), "below" if o["below"] >= 0 else "above")
    else:
        words += "; the thread's stack not kept by the runtime"
    return words


def fault_access(sig, err, trap):
    """The access a fault report's error code gives: 'read', 'write',
    'call' (an instruction fetch: a jump or call to the address), or None
    when the report does not say (another signal, or no page fault). A page
    fault's error code: bit 1 a write, bit 4 an instruction fetch."""
    if sig not in (7, 11) or err is None or trap != PAGE_FAULT_TRAP:
        return None
    if err & 0x10:
        return "call"
    return "write" if err & 0x2 else "read"


def instruction_at(image, addr):
    """The instruction at addr in an image as objdump writes it (AT&T
    syntax, without its bytes or comments), or None."""
    tool = find_tool("objdump") or "objdump"
    try:
        p = subprocess.run([tool, "-d", "--no-show-raw-insn", "--start-address=0x%x" % addr,
                            "--stop-address=0x%x" % (addr + 16), str(image)], capture_output=True,
                           text=True, errors="replace", env=ENV)
    except OSError:
        return None
    for line in p.stdout.splitlines():
        m = re.match(r"\s*%x:\s+(.*)$" % addr, line)
        if m:
            return re.sub(r"\s+", " ", m.group(1).split("#")[0]).strip() or None
    return None


def has_memory_operand(insn):
    """Whether an AT&T instruction has an operand in memory: one that is not
    a register (%) or an immediate ($)."""
    parts = insn.split(None, 1)
    if len(parts) < 2:
        return False
    return any(o.strip() and not o.strip().startswith(("%", "$")) for o in split_top(parts[1]))


def stack_overflow_at(sig, addr, err, trap, esp):
    """Whether a fault report is a stack overflow's by the handler's own
    rule (STANDINS_HEAD) and one case more: a page fault (signal 11 or 7, trap 14)
    at a page that is not there (error bit 0 clear) whose address lies in
    the page of the word below the stack pointer (which a push or a call
    writes before the stack pointer moves) or above it, within FRAME_SPAN
    bytes. Such a report's stack words begin at the page past the fault's.
    (The case more: a push or a call with the stack pointer at a page's
    first byte. The handler then reads from the stack pointer, which is the
    same place.)"""
    if sig not in (7, 11) or trap != PAGE_FAULT_TRAP or err is None or err & 1 or addr is None or esp is None:
        return False
    page, sp = addr & ~0xfff, (esp - 4) & ~0xfff
    return sp <= page and page - sp <= FRAME_SPAN


def fault_note(sig, ip, addr, err=None, trap=None, at_zero=0, insn=None, operand=None, said=None, overflow=None,
               runtime=None):
    """How the run's report names the address a fault touched. An address
    in the host's lowest 64 KB, which is never mapped, is a null pointer
    (plus the offset of the field read) unless a missing global is left
    at 0: at_zero is how many are (none when every missing global has a
    stand-in, the default), so the note names missing globals only when
    there are some at 0. The error code says whether it was a read, a
    write, or a call or jump to the address. A general protection fault
    (trap 13) and an invalid instruction (trap 6) give no address: they
    are named from the faulting instruction, insn (instruction_at), when
    the report has it. operand: the memory operand's address named (from
    the registers the handler reports), for such a fault. A run that stops
    itself (abort, signal 6) touched no address: said is what it said
    before (the port runtime's refusal with its addresses named, or its
    last line). overflow: the stack pointer, for a stack overflow's fault
    (stack_overflow_at). runtime: the port runtime's line for this fault
    (a runtime_overflows row), when it wrote one: the
    fault is a stack overflow by the runtime's rule too (its address in the
    thread's stack or at most 64 KB below it), which also takes a fault
    below the stack pointer (a large frame's probe, page by page, before
    the stack pointer moves); its stack's ends are named."""
    if sig == ABORT_SIGNAL:
        return "the run stopped itself (abort, signal 6)%s" % (": " + said if said else "")
    if trap == PROTECTION_TRAP and sig in (7, 11):
        what = "a general protection fault (the processor gives no address)"
        if insn:
            op = insn.split()[0]
            if has_memory_operand(insn) and (op in ALIGNED_SSE or SSE_MEMORY_OPERAND.search(insn)):
                what += " at an SSE instruction that needs its memory operand 16-byte aligned, `%s`: " \
                        "most likely the address is not (a type or global the console build aligns, " \
                        "which this build does not)" % insn
            else:
                what += " at `%s`" % insn
        if operand:
            what += "; " + operand
        return what
    if sig == 4 and (trap == INVALID_OPCODE_TRAP or trap is None):
        if insn and insn.split()[0] == "ud2":
            return "the compiler's trap for code it treats as unreachable (`ud2`): reached, for example a " \
                   "switch's `__assume(0)` default with a value outside its cases, or the end of a " \
                   "function that returns no value"
        return "an instruction the processor does not run%s" % (" (`%s`)" % insn if insn else "")
    access = fault_access(sig, err, trap)
    touch = {"read": "a read of", "write": "a write to", "call": "a call or jump to"}.get(access, "an access to")
    if runtime is not None:
        ends = "the thread's stack 0x%x to 0x%x (%d KB), the address %d bytes %s its bottom" % (
            runtime["low"], runtime["high"], runtime["kb"], abs(runtime["below"]),
            "below" if runtime["below"] >= 0 else "above") if runtime["low"] is not None else \
            "the runtime kept no ends of the thread's stack"
        said = "the port runtime's line: %s on %s; %s" % (
            "stack overflow", "the main thread" if runtime["main"] else "thread %d, not the main thread" %
            runtime["thread"], ends)
    if overflow is not None:
        return "a stack overflow: %s address 0x%x, a missing page %s the stack pointer 0x%x (the " \
               "thread's stack is used up); the stack's words begin at the page past it, 0x%x%s" % (
                   touch, addr, "at or above" if addr >= overflow & ~0xfff else "just below", overflow,
                   (addr & ~0xfff) + 0x1000, "; " + said if runtime is not None else "")
    if runtime is not None:
        return "a stack overflow: %s address 0x%x, %s the stack pointer 0x%x%s; %s" % (
            touch, addr, "%d bytes below" % (runtime["esp"] - addr) if addr < runtime["esp"] else "above",
            runtime["esp"], " (a large frame's probe, a page at a time below the stack pointer, before the "
            "stack pointer moves; the stack's words from the stack pointer are there)" if addr < runtime["esp"]
            else "", said)
    if addr >= LOW_ADDRESSES:
        return "%s address 0x%x" % ({"read": "a read of", "write": "a write to",
                                     "call": "a call or jump to"}.get(access, ""), addr) \
            if access else "address 0x%x" % addr
    if access == "call":
        what = "a call or jump to address 0x%x (a null function pointer%s)" % (
            addr, "" if ip == addr else ", or a table slot read as zero")
    elif access:
        what = "a %s at address 0x%x (%s)" % (
            access, addr, "through a null pointer" if addr == 0 else
            "0x%x bytes past a null pointer: a field of a null object" % addr)
    else:
        what = "address 0x%x (a null pointer%s)" % (addr, "" if addr == 0 else " plus 0x%x" % addr)
    if at_zero:
        what += "; or a missing global: %d %s at address 0 (globals.tsv)" % (
            at_zero, "is" if at_zero == 1 else "are")
    else:
        what += "; no missing global is at address 0 in this image"
    return what


def fault_description(names, errs, f, at_zero=0):
    """(signal, instruction pointer, note) for the handler's report f (a
    FAULT_RE match in the run's standard error errs), named with names (a
    RunNames): fault_note's words, plus for a fault with no address at an
    instruction with a memory operand that operand's address (from the
    registers the handler reports), and for a run that stopped itself
    (abort) the port runtime's refusal with both its addresses named (the
    second is the return address in the function that released it), or
    else the last thing the run said before the signal."""
    sig, ip, addr, ferr, ftrap = (int(x, 16) if x else None for x in f.groups())
    rm = REGISTERS_RE.search(errs, f.end())
    regs = dict((r, int(v, 16)) for (r, _), v in zip(FAULT_REGISTERS, rm.groups())) if rm else {}
    # a low address: a null pointer, or (only when some are left at 0) a
    # missing global; the error code says read or write
    insn = instruction_at(names.image, ip) if sig not in (TIME_SIGNAL, ABORT_SIGNAL) and (
        ftrap in (PROTECTION_TRAP, INVALID_OPCODE_TRAP) or sig == 4) else None
    operand = None
    if insn and regs and ftrap == PROTECTION_TRAP and has_memory_operand(insn):
        ea = memory_operand_address(insn, regs)
        if ea is not None:
            operand = "the operand's address is %s%s" % (names.data_where(ea), (
                ", %d bytes past a 16-byte boundary" % (ea % 16)) if ea % 16 else ", a multiple of 16")
    said = None
    if sig == ABORT_SIGNAL:
        before = [l for l in errs[:f.start()].splitlines() if l.strip() and not l.startswith("port link: ")]
        rs = list(RUNTIME_STOP_RE.finditer(errs[:f.start()]))
        if rs:
            r = rs[-1]
            said = "the port runtime refused %s of %s, called from %s (the return address in the function " \
                   "that released it)" % (r.group(1), names.data_where(int(r.group(2), 16)),
                                          names.where(int(r.group(3), 16) - 1))
        elif before:
            said = "its last words before the signal: %r" % before[-1][:200]
    overflow = regs.get("esp") if stack_overflow_at(sig, addr, ferr, ftrap, regs.get("esp")) else None
    # the port runtime's line for this fault: the same
    # instruction and address, before the report
    runtime = None
    if sig in (7, 11) and addr is not None:
        runtime = next((o for o in reversed(runtime_overflows(errs[:f.start()]))
                        if o["ip"] == ip and o["address"] == addr), None)
    return sig, ip, fault_note(sig, ip, addr, ferr, ftrap, at_zero, insn, operand, said, overflow, runtime)


FRAME_RE = re.compile(r"port link: frame 0x([0-9a-f]{8})")


def frame_chain(names, errs):
    """The callers a fault report's frame pointer chain gives, innermost
    first: the handler follows the interrupted frame pointer link by link
    and writes each link's return address ("port link: frame"), and each is
    named with names (a RunNames) as the call that returns there. The game's
    code keeps a frame pointer in every function, so the chain reaches the
    callers that a function with a large frame hides from the stack's top
    words (the draw records' walk keeps about 61 KB of locals). It ends at
    the first address outside the image's code: the host's start-up code
    above main, or a register the port's optimised C used for something
    else."""
    chain = []
    for w in FRAME_RE.findall(errs):
        a = int(w, 16)
        name, off = symbol_at(names.syms, a - 1)
        if name is None or off >= 0x100000 or name.startswith("port_link_") or \
                not any(lo < a <= hi for lo, hi in names.ranges):
            break
        chain.append(names.where(a - 1))
    return chain


def short_place(place):
    """RunNames.where's "type convention name(parameters)+0xN (file)" as
    "name+0xN", for a line that lists many."""
    m = re.match(r"^(.*)\+0x([0-9a-f]+) \([^()]*\)$", place)
    if not m:
        return place
    head = m.group(1).split("(")[0].split()
    return "%s+0x%s" % (head[-1] if head else m.group(1), m.group(2))


STANDINS_HEAD = r"""# generated by port/link.py: stand-ins for the functions the image lacks
	.text
	.p2align 4
# %eax: a value, %edi: where the last of its eight hex digits goes
port_link_hex8:
	movl	$8, %ecx
1:	movl	%eax, %edx
	andl	$15, %edx
	movb	port_link_digits(%edx), %dl
	movb	%dl, (%edi)
	decl	%edi
	shrl	$4, %eax
	decl	%ecx
	jnz	1b
	ret
# a missing function was called: %ecx the message, %edx its length, (%esp) the caller
port_link_stop:
	movl	$4, %eax
	movl	$2, %ebx
	int	$0x80
	movl	(%esp), %eax
	movl	$port_link_from_digits + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_from, %ecx
	movl	$port_link_from_end - port_link_from, %edx
	int	$0x80
	jmp	port_link_end
# a missing function's first call, in a run that goes through: %ecx the
# message, %edx its length, 12(%esp) after the two saves the caller
port_link_note:
	pushl	%ebx
	pushl	%edi
	movl	$4, %eax
	movl	$2, %ebx
	int	$0x80
	movl	12(%esp), %eax
	movl	$port_link_from_digits + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_from, %ecx
	movl	$port_link_from_end - port_link_from, %edx
	int	$0x80
	popl	%edi
	popl	%ebx
	ret
# a fault: (signal, its information, the interrupted context), a C call;
# the time limit's signal caught by another thread goes on to the main one
port_link_fault:
	cmpl	$@TIMESIG@, 4(%esp)
	jne	port_link_fault_report
	pushl	%ebx
	movl	$224, %eax
	int	$0x80
	movl	%eax, %ecx
	movl	$20, %eax
	int	$0x80
	cmpl	%eax, %ecx
	je	1f
	movl	%eax, %ebx
	movl	%eax, %ecx
	movl	$@TIMESIG@, %edx
	movl	$270, %eax
	int	$0x80
	popl	%ebx
	ret
1:	popl	%ebx
port_link_fault_report:
	movl	4(%esp), %eax
	movl	$port_link_sig_n + 7, %edi
	call	port_link_hex8
	movl	12(%esp), %eax
	movl	76(%eax), %eax
	movl	$port_link_sig_ip + 7, %edi
	call	port_link_hex8
	movl	8(%esp), %eax
	movl	12(%eax), %eax
	movl	$port_link_sig_addr + 7, %edi
	call	port_link_hex8
# the processor's error code and trap number from the interrupted context
# (for a page fault, trap 14: whether the access was a read, a write or an
# instruction fetch)
	movl	12(%esp), %eax
	movl	72(%eax), %eax
	movl	$port_link_sig_err + 7, %edi
	call	port_link_hex8
	movl	12(%esp), %eax
	movl	68(%eax), %eax
	movl	$port_link_sig_trap + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_sig, %ecx
	movl	$port_link_sig_end - port_link_sig, %edx
	int	$0x80
# the interrupted context's general registers (an SSE fault with no address
# is named from them: the memory operand's address)
@REGS@	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_regs, %ecx
	movl	$port_link_regs_end - port_link_regs, %edx
	int	$0x80
# then the interrupted stack's top words, for the code addresses among them.
# A stack overflow: a page fault at
# a page that is not there (trap 14, error bit 0 clear) whose address lies
# in the stack pointer's page or above it, within @SPAN@ bytes: that page
# and the ones below it are missing, so reading from the stack pointer would
# fault again inside this handler (and end the run by the kernel, with no
# more lines); the words begin at the page past the fault's instead
	movl	12(%esp), %eax
	movl	48(%eax), %esi
	cmpl	$11, 4(%esp)
	je	5f
	cmpl	$7, 4(%esp)
	jne	4f
5:	cmpl	$14, 68(%eax)
	jne	4f
	testl	$1, 72(%eax)
	jnz	4f
	movl	8(%esp), %edx
	movl	12(%edx), %edx
	andl	$-4096, %edx
	movl	%esi, %ecx
	andl	$-4096, %ecx
	cmpl	%ecx, %edx
	jb	4f
	movl	%edx, %eax
	subl	%ecx, %eax
	cmpl	$@SPAN@, %eax
	ja	4f
	leal	4096(%edx), %esi
4:	movl	$@WORDS@, %ebp
2:	movl	(%esi), %eax
	movl	$port_link_word_digits + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_word, %ecx
	movl	$port_link_word_end - port_link_word, %edx
	int	$0x80
	addl	$4, %esi
	decl	%ebp
	jnz	2b
# then the frame pointer chain: the game's code keeps a frame pointer in every
# function, so each link names a caller whatever its frame's size (a function
# with a large frame hides its callers from the words above). A link must be
# 4-byte aligned and lie above the one before it (the stack pointer first),
# at most @SPAN@ bytes; the walk ends at the first that does not, or
# after @FRAMES@
	movl	12(%esp), %eax
	movl	44(%eax), %esi
	movl	48(%eax), %eax
	movl	$@FRAMES@, %ebp
3:	testl	$3, %esi
	jnz	port_link_report_end
	movl	%esi, %edx
	subl	%eax, %edx
	jb	port_link_report_end
	cmpl	$@SPAN@, %edx
	ja	port_link_report_end
	pushl	%esi
	movl	4(%esi), %eax
	movl	$port_link_frame_digits + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_frame, %ecx
	movl	$port_link_frame_end - port_link_frame, %edx
	int	$0x80
	popl	%eax
	movl	(%eax), %esi
	cmpl	%eax, %esi
	jbe	port_link_report_end
	decl	%ebp
	jnz	3b
# the report's end: the time limit's signal goes on to port_link_time_end
# (port/link/time_limit.c; a weak name, zero in an image without that file),
# a C call with the stack aligned as the C library's code expects, which has
# a thread of its own end the run through exit; when it says so (nonzero),
# the handler returns and the run goes on until then. Every other signal, or
# the time limit's when it says no, ends the run here
port_link_report_end:
	cmpl	$@TIMESIG@, 4(%esp)
	jne	port_link_end
	movl	$port_link_time_end, %eax
	testl	%eax, %eax
	jz	port_link_end
	subl	$12, %esp
	call	*%eax
	addl	$12, %esp
	testl	%eax, %eax
	jz	port_link_end
	ret
port_link_end:
	movl	$252, %eax
	movl	$@EXIT@, %ebx
	int	$0x80
	hlt
	.weak	port_link_time_end
# installs port_link_fault for the fault signals (run from the constructor list)
port_link_install:
	pushl	%ebx
	pushl	%esi
@INSTALL@	popl	%esi
	popl	%ebx
	ret
	.section .init_array,"aw",@init_array
	.p2align 2
	.long	port_link_install
	.data
# the faults' action: the handler with its information (4), on the thread's
# alternate signal stack where it has one (0x08000000: the port runtime
# gives each of its threads one, and a
# stack overflow leaves no room for the handler on the stack that overflowed;
# a thread with none runs the handler on its own stack)
port_link_action:
	.long	port_link_fault, 0x08000004, 0, 0, 0
# the time limit's: the same handler, information, and the interrupted system
# call restarted when the handler returns (0x10000000)
port_link_time_action:
	.long	port_link_fault, 0x10000004, 0, 0, 0
port_link_digits:
	.ascii	"0123456789abcdef"
port_link_from:
	.ascii	"port link: called from 0x"
port_link_from_digits:
	.ascii	"00000000\n"
port_link_from_end:
port_link_sig:
	.ascii	"port link: signal 0x"
port_link_sig_n:
	.ascii	"00000000 at 0x"
port_link_sig_ip:
	.ascii	"00000000, address 0x"
port_link_sig_addr:
	.ascii	"00000000, error 0x"
port_link_sig_err:
	.ascii	"00000000, trap 0x"
port_link_sig_trap:
	.ascii	"00000000\n"
port_link_sig_end:
@REGDATA@port_link_word:
	.ascii	"port link: stack 0x"
port_link_word_digits:
	.ascii	"00000000\n"
port_link_word_end:
port_link_frame:
	.ascii	"port link: frame 0x"
port_link_frame_digits:
	.ascii	"00000000\n"
port_link_frame_end:
"""


def registers_text():
    """(code, data) of the handler's registers line: each register of
    FAULT_REGISTERS read from the interrupted context (12(%esp) in the
    handler) and written as eight hex digits."""
    code, data = [], ['port_link_regs:\n\t.ascii\t"port link: registers %s 0x"\n' % FAULT_REGISTERS[0][0]]
    for i, (reg, off) in enumerate(FAULT_REGISTERS):
        code.append("\tmovl\t12(%%esp), %%eax\n\tmovl\t%d(%%eax), %%eax\n"
                    "\tmovl\t$port_link_regs_%s + 7, %%edi\n\tcall\tport_link_hex8\n" % (off, reg))
        tail = (" %s 0x" % FAULT_REGISTERS[i + 1][0]) if i + 1 < len(FAULT_REGISTERS) else "\\n"
        data.append('port_link_regs_%s:\n\t.ascii\t"00000000%s"\n' % (reg, tail))
    data.append("port_link_regs_end:\n")
    return "".join(code), "".join(data)


INSTALL_ONE = """	movl	$174, %eax
	movl	$@SIGNAL@, %ebx
	movl	$@ACTION@, %ecx
	xorl	%edx, %edx
	movl	$8, %esi
	int	$0x80
"""


# At the time limit, before its signal, the run's threads are read from
# /proc (the run is this process's child, so no debugger is needed): what
# each one waits in and its stack, of which this much from the stack
# pointer up, a page at a time (a thread waiting for the next frame has the
# host library's frames and the device's above the game's, deeper than the
# handler's STACK_WORDS reach).
THREAD_STACK_BYTES = 16384
SNAPSHOT_TRIES = 25
# the host's 32-bit system call numbers a waiting thread is in, in words
WAIT_WORDS = {240: "waiting (a futex)", 422: "waiting (a futex)", 267: "sleeping", 407: "sleeping",
              162: "sleeping", 168: "polling", 414: "polling", 309: "polling", 142: "waiting on files",
              308: "waiting on files", 413: "waiting on files", 3: "reading", 4: "writing",
              7: "waiting for a child", 114: "waiting for a child", 256: "waiting on events",
              29: "paused"}


def thread_snapshot(pid, nbytes=THREAD_STACK_BYTES):
    """Each thread of a running child process: [(thread id, is the main
    thread, system call number or None when it was running, stack pointer,
    instruction pointer, the stack's bytes from the stack pointer up)],
    from /proc/<pid>/task/<tid>/syscall and /proc/<pid>/mem. A thread that
    was running gives no registers ([] when /proc cannot be read). nbytes:
    how many of the stack's bytes, a number or a function of the thread's
    (is the main thread, stack pointer)."""
    snaps = []
    try:
        tids = sorted((int(t) for t in os.listdir("/proc/%d/task" % pid)))
    except (OSError, ValueError):
        return snaps
    try:
        mem = os.open("/proc/%d/mem" % pid, os.O_RDONLY)
    except OSError:
        mem = None
    for tid in tids:
        try:
            sc = open("/proc/%d/task/%d/syscall" % (pid, tid)).read().split()
        except OSError:
            continue
        if len(sc) < 3 or sc[0] == "running":
            snaps.append((tid, tid == pid, None, None, None, b""))
            continue
        try:
            nr, sp, pc = int(sc[0]), int(sc[-2], 16), int(sc[-1], 16)
        except ValueError:
            continue
        data = b""
        if mem is not None:
            try:
                # one read, which ends early at the first page not mapped
                data = os.pread(mem, nbytes(tid == pid, sp) if callable(nbytes) else nbytes, sp)
            except (OSError, ValueError, OverflowError):
                pass
        snaps.append((tid, tid == pid, nr, sp, pc, data))
    if mem is not None:
        os.close(mem)
    return snaps


# The run's memory map (/proc/<pid>/maps), read while it runs and at the
# time limit, so that an address outside the image's code (a fault or a
# thread's place in a host library, the system call entry, code made at run
# time) is named by what holds it. A run that ends by itself is gone before
# it can be read, so the last map read while it went is used.
MAPS_INTERVAL = 0.5
MAPS_RE = re.compile(r"^([0-9a-f]+)-([0-9a-f]+) (\S{4}) ([0-9a-f]+) \S+ \d+\s*(.*)$")


def read_maps(pid):
    """[(first, end, permissions, file offset, path or '')] of a running
    process's mappings, or [] when /proc cannot be read."""
    got = []
    try:
        with open("/proc/%d/maps" % pid) as f:
            for line in f:
                m = MAPS_RE.match(line.rstrip("\n"))
                if m:
                    got.append((int(m.group(1), 16), int(m.group(2), 16), m.group(3), int(m.group(4), 16),
                                m.group(5).strip()))
    except (OSError, ValueError):
        return []
    return got


_DYNAMIC_SYMBOLS = {}


def dynamic_symbols(path):
    """[(offset from the library's load address, name)] of a host library's
    exported functions, by offset (nm -D), cached."""
    if path not in _DYNAMIC_SYMBOLS:
        p = subprocess.run([find_tool("nm") or "nm", "-D", "-n", "--defined-only", path], capture_output=True,
                           text=True, errors="replace", env=ENV)
        rows = []
        for line in p.stdout.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1] in "TtWwIi":
                try:
                    rows.append((int(parts[0], 16), parts[2].split("@")[0]))
                except ValueError:
                    pass
        _DYNAMIC_SYMBOLS[path] = rows
        _DYNAMIC_OFFSETS[path] = [a for a, _ in rows]
    return _DYNAMIC_SYMBOLS[path]


_DYNAMIC_OFFSETS = {}


def dynamic_symbol_index(path, rel):
    """The index in dynamic_symbols(path) of the last exported function at
    or before the offset rel, or -1. The offsets are kept with the names,
    so a lookup is a search, not a new list: a large host library (a
    software Vulkan device's compiler exports some 56,000 names) is looked
    up once for each word of every thread's stack."""
    dynamic_symbols(path)
    return bisect.bisect_right(_DYNAMIC_OFFSETS[path], rel) - 1


def host_place(maps, addr, image=None):
    """What holds an address outside the image, from the run's memory map:
    a host library (its file name, the offset from its load address and the
    nearest exported function at or before it), the kernel's system call
    entry, code the run made at run time (an anonymous executable mapping,
    as a JIT compiler makes), a stack, the heap or other memory; None when
    no mapping holds it (or the map was never read). image: the image's
    own path, which is not a host library."""
    for lo, hi, perms, off, path in maps:
        if lo <= addr < hi:
            break
    else:
        return None
    if path == "[vdso]":
        return "the kernel's system call entry (the vdso)"
    if path in ("[stack]",) or path.startswith("[stack:"):
        return "the main thread's stack"
    if path == "[heap]":
        return "the heap"
    if path.startswith("/") and (image is None or os.path.realpath(path) != os.path.realpath(str(image))):
        base = min((l for l, h, pr, o, pa in maps if pa == path and o == 0), default=lo - off)
        rel = addr - base
        what = "the host library %s+0x%x" % (os.path.basename(path), rel)
        if "x" in perms:
            syms = dynamic_symbols(path)
            i = dynamic_symbol_index(path, rel)
            if i >= 0 and rel - syms[i][0] < 0x10000:
                what += " (after its exported %s+0x%x)" % (syms[i][1], rel - syms[i][0])
        return what
    if path.startswith("/"):
        return "the image's own mapping"
    if "x" in perms:
        return "code the run made at run time (an anonymous executable mapping, as a JIT compiler's)"
    return "anonymous memory (%s, a thread's stack or a large allocation)" % perms


def data_symbols(image):
    """[(address, size, name)] of the image's data symbols, by address."""
    p = run([find_tool("nm") or "nm", "-n", "-S", "--defined-only", str(image)])
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[2] in "BbDdRrGgSsVv":
            try:
                out.append((int(parts[0], 16), int(parts[1], 16), parts[3]))
            except ValueError:
                pass
    out.sort()
    return out


def data_at(dsyms, addr):
    """(name, offset) of the data symbol that holds addr, or (None, 0)."""
    i = bisect.bisect_right(sorted_keys(dsyms), addr) - 1
    for j in range(i, max(-1, i - 8), -1):
        a, size, name = dsyms[j]
        if a <= addr < a + max(size, 1):
            return name, addr - a
    return None, 0


def memory_operand_address(insn, regs):
    """The address an AT&T instruction's memory operand names, from the
    interrupted context's registers ({'eax': value, ...}), or None when it
    has no memory operand or one with a register the report lacks."""
    parts = insn.split(None, 1)
    if len(parts) < 2:
        return None
    for o in split_top(parts[1]):
        o = o.strip()
        if not o or o.startswith(("%", "$")) and ":" not in o.split("(")[0]:
            continue
        m = re.match(r"^(?:%[a-z]s:)?(-?0x[0-9a-f]+|-?\d+)?(?:\((%e[a-z]{2})?(?:,(%e[a-z]{2})(?:,([1248]))?)?\))?$", o)
        if not m or not (m.group(1) or m.group(2) or m.group(3)):
            continue
        disp = int(m.group(1), 0) if m.group(1) else 0
        total = disp
        for reg, scale in ((m.group(2), 1), (m.group(3), int(m.group(4) or 1))):
            if reg:
                r = regs.get(reg[1:])
                if r is None:
                    return None
                total += r * scale
        return total & 0xffffffff
    return None


class RunNames:
    """Names a run's addresses: code by the image's function and offset
    (and the object it came from: sym_obj {name: source}), data by the
    image's global, and anything outside the image by what the run's memory
    map (maps, read_maps) says holds it. unlink maps a renamed link's names
    back to the real ones."""

    def __init__(self, image, unlink=None, sym_obj=None, maps=None):
        self.image = image
        self.unlink = unlink or {}
        self.sym_obj = sym_obj or {}
        self.maps = maps if maps is not None else []
        self.syms = [(a, self.unlink.get(n, n)) for a, n in text_symbols(image)]
        self.sdem = demangle_all(sorted(set(n for _, n in self.syms)))
        self.ranges = exec_ranges(image)
        self.dsyms = None

    def in_code(self, addr):
        name, off = symbol_at(self.syms, addr)
        return name is not None and off < 0x100000

    def where(self, addr):
        """A code address: function+offset (its source), or outside the
        image's code with what holds it (a host library, the system call
        entry, code made at run time)."""
        name, off = symbol_at(self.syms, addr)
        if name is None or off >= 0x100000:
            host = host_place(self.maps, addr, self.image)
            return "0x%08x (outside the image's code%s)" % (addr, ": in " + host if host else "")
        return "%s+0x%x (%s)" % (self.sdem.get(name, name), off, self.sym_obj.get(name, "the host's code")
                                 if not name.startswith("port_link_") else "stand-ins.s")

    def data_where(self, addr):
        """A data address: the image's global that holds it (and offset),
        or what the run's memory map says holds it."""
        if self.dsyms is None:
            self.dsyms = [(a, size, self.unlink.get(n, n)) for a, size, n in data_symbols(self.image)]
        name, off = data_at(self.dsyms, addr)
        if name is not None:
            return "0x%08x, %s+0x%x (%s)" % (addr, demangle_all([name]).get(name, name), off,
                                            self.sym_obj.get(name, "the port's or the host's data"))
        host = host_place(self.maps, addr, self.image)
        return "0x%08x (not a global of the image: %s)" % (
            addr, host or "no mapping in the run's last memory map holds it")

    def host_frames(self, words, most=4):
        """The host library frames among a stack's words (return
        addresses, innermost first; some stale) up to the first word in
        the image's code."""
        got = []
        for a in words:
            if self.in_code(a - 1) and any(lo < a <= hi for lo, hi in self.ranges):
                break
            host = host_place(self.maps, a - 1, self.image)
            if host and host.startswith("the host library") and "(after its exported" in host:
                w = "0x%08x (%s)" % (a - 1, host)
                if w not in got:
                    got.append(w)
        return got[:most]


# what a run reached, read from the port's devices while it runs (--run):
# (label, folder, header, struct, field, the object the image names), each
# field's offset and size from a helper built with the folder's own C
# command, so it follows the layout the folder's code is compiled with
PROGRESS_FIELDS = (
    ("frames presented", "port/graphics", "graphics.h", "struct port_graphics_state", "swaps", "port_graphics"),
    ("clears", "port/graphics", "graphics.h", "struct port_graphics_state", "clears", "port_graphics"),
    ("immediate primitives", "port/graphics", "graphics.h", "struct port_graphics_state", "primitives_begun",
     "port_graphics"),
    ("draw calls", "port/graphics", "graphics.h", "struct port_graphics_state", "draws", "port_graphics"),
    ("mixer frame", "port/sound", "state.h", "struct IDirectSound", "frame", "sound_device"),
)
PROGRESS_INTERVAL = 0.1

# An alternate signal stack for every thread the port's code starts
# (port/link/thread_start.c): with the file's entry in the link, the host
# links (image-host.elf, image-run.elf) wrap the C library's thread start,
# so each such call goes through the entry, which asks the port runtime for
# the thread's alternate stack (port_host_fault_stack) before the thread's
# own routine runs: a stack overflow there is then reported, as on the main
# thread and the runtime's own threads, where it ended the process with
# nothing written before. An object's reference to the linker's name for
# the library's own start (THREAD_REAL) is counted as the start's own
# (undefined.tsv's runtime group). The entry counts the threads it started
# and those the runtime gave a stack; a run reads both with the devices'
# counters (progress.tsv, THREAD_LABELS). A link without the file wraps
# nothing.
#
# The threads a host library starts inside itself: the same
# file defines the thread start's own name too (THREAD_WRAP), and an
# image's definition of a name comes before every library's when the
# dynamic loader looks a library's reference up, so a library's thread
# start goes through the same beginning and gets the runtime's stack; the
# file counts those threads apart (THREAD_LIBRARY_COUNTERS). The host links
# ask the linker to keep the name among the image's exported ones
# (THREAD_EXPORT_FLAG) when an object of the link defines it
# (thread_library_on), and the host link's note says whether the image
# exports it (image_exports).
THREAD_WRAP = "pthread_create"
THREAD_ENTRY, THREAD_REAL = "__wrap_" + THREAD_WRAP, "__real_" + THREAD_WRAP
THREAD_COUNTERS = ("port_link_threads_started", "port_link_threads_given")
THREAD_LABELS = ("threads the port's code started", "of them given the runtime's alternate stack")
THREAD_LIBRARY_COUNTERS = ("port_link_library_threads_started", "port_link_library_threads_given")
THREAD_LIBRARY_LABELS = ("threads the host's libraries started", "of those given the runtime's alternate stack")
THREAD_EXPORT_FLAG = "-Wl,--export-dynamic-symbol=" + THREAD_WRAP


def thread_wrap_on(tables):
    """Whether an object of the link defines THREAD_ENTRY (tables: {object:
    read_symbols' rows}): the host links then wrap THREAD_WRAP."""
    return any(n == THREAD_ENTRY and t in STRONG_TYPES for syms in tables.values() for n, t, size in syms)


def thread_library_on(tables):
    """Whether an object of the link defines THREAD_WRAP itself (tables as
    thread_wrap_on's): the host links then keep it among the image's
    exported names, for the host libraries' thread starts."""
    return any(n == THREAD_WRAP and t in STRONG_TYPES for syms in tables.values() for n, t, size in syms)


def image_exports(image, name):
    """Whether an image's dynamic symbol table defines name (nm -D): the
    dynamic loader then gives a library's reference to it the image's
    definition."""
    p = subprocess.run([find_tool("nm") or "nm", "-D", "--defined-only", str(image)], capture_output=True,
                       text=True, errors="replace")
    return any(l.split()[-1].split("@")[0] == name for l in p.stdout.splitlines() if l.split())


# The threads' table: port/link/thread_start.c writes a row
# (THREAD_ROW: the thread's kernel id, then THREAD_BITS) for each thread
# its beginning starts, and port/link/start.cpp's main one for the main
# thread; THREAD_TABLE_TAKEN counts every row, also those past the table's
# end. At the time limit a run reads the table beside each thread's own
# state in /proc, its name and the fault signals it blocks (thread_census),
# so run.txt says thread by thread whose each one is, which have the
# runtime's alternate stack, and which block a fault signal (on such a
# thread the kernel ends the process with no handler run, stack or not).
# A thread with no row was started past the image's thread start: the C
# library's own threads (its timers' helpers, its asynchronous input and
# output's), started inside the C library by its inner name.
THREAD_TABLE, THREAD_TABLE_TAKEN = "port_link_thread_rows", "port_link_thread_rows_taken"
THREAD_ROW = struct.Struct("<iI")
THREAD_PORT, THREAD_LIBRARY, THREAD_MAIN, THREAD_GIVEN, THREAD_OPENED = 1, 2, 4, 8, 16
# then a bit each (32 << i) for the CENSUS_FAULT_SIGNALS a thread was
# started with blocked, in their order
THREAD_BLOCKED = 32
# a thread whose mask shows a fault signal blocked is read again, up to
# CENSUS_MASK_READS times in all, CENSUS_MASK_GAP seconds apart: a thread
# inside a handler of that signal (the port runtime's fix-up of an aligned
# move, on the game's main thread) has it blocked for the handler's time
# only, and counts as blocking it when every read shows it blocked
CENSUS_MASK_READS, CENSUS_MASK_GAP = 5, 0.01
# the fault signals, by number, as the census names them
CENSUS_FAULT_SIGNALS = ((int(signal.SIGSEGV), "a bad address"), (int(signal.SIGBUS), "a bus error"),
                 (int(signal.SIGILL), "an illegal instruction"), (int(signal.SIGFPE), "an arithmetic fault"))


def thread_table(image):
    """{"address", "rows", "taken"} of an image's threads' table (nm -S:
    the table's address and its row count by its size, the count's
    address), or None when the image has none."""
    p = subprocess.run([find_tool("nm") or "nm", "-S", str(image)], capture_output=True, text=True,
                       errors="replace")
    got = {}
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[3] in (THREAD_TABLE, THREAD_TABLE_TAKEN):
            got[parts[3]] = (int(parts[0], 16), int(parts[1], 16))
    if THREAD_TABLE not in got or THREAD_TABLE_TAKEN not in got:
        return None
    return {"address": got[THREAD_TABLE][0], "rows": got[THREAD_TABLE][1] // THREAD_ROW.size,
            "taken": got[THREAD_TABLE_TAKEN][0]}


def thread_census(pid, table=None):
    """Each thread of a running process, read from /proc: {"pid": the
    process (its main thread's id), "threads": {thread id: {"name",
    "blocked": the CENSUS_FAULT_SIGNALS numbers it blocks in every read of
    its mask (CENSUS_MASK_READS), "passing": those it blocked in some read
    only (a handler of the signal running then), "what": its row's
    THREAD_BITS from the threads' table, or None (no row)}}, "taken": the
    rows the image wrote (None without a table, or when it cannot be read),
    "read": the rows read}. A thread id with two rows (one reused after a
    thread's end) takes the later."""
    rows, taken = {}, None
    if table:
        try:
            with open("/proc/%d/mem" % pid, "rb") as mem:
                mem.seek(table["taken"])
                taken = struct.unpack("<I", mem.read(4))[0]
                n = min(taken, table["rows"])
                mem.seek(table["address"])
                data = mem.read(n * THREAD_ROW.size) if n else b""
            for i in range(len(data) // THREAD_ROW.size):
                tid, what = THREAD_ROW.unpack_from(data, i * THREAD_ROW.size)
                if tid > 0:
                    rows[tid] = what
        except (OSError, ValueError, OverflowError, struct.error):
            taken, rows = None, {}
    threads = {}
    try:
        tids = sorted(int(t) for t in os.listdir("/proc/%d/task" % pid))
    except (OSError, ValueError):
        tids = []
    def faults_blocked(tid):
        try:
            status = open("/proc/%d/task/%d/status" % (pid, tid)).read()
        except OSError:
            return None
        m = re.search(r"^SigBlk:\s*([0-9a-fA-F]+)", status, re.M)
        mask = int(m.group(1), 16) if m else 0
        return set(n for n, _ in CENSUS_FAULT_SIGNALS if mask >> (n - 1) & 1)

    for tid in tids:
        try:
            name = open("/proc/%d/task/%d/comm" % (pid, tid)).read().strip()
        except OSError:
            continue
        first = faults_blocked(tid)
        if first is None:
            continue
        threads[tid] = {"name": name, "blocked": first, "seen": set(first), "what": rows.get(tid)}
    for _ in range(CENSUS_MASK_READS - 1):
        again = [tid for tid, t in threads.items() if t["blocked"]]
        if not again:
            break
        time.sleep(CENSUS_MASK_GAP)
        for tid in again:
            got = faults_blocked(tid)
            if got is not None:
                threads[tid]["blocked"] &= got
                threads[tid]["seen"] |= got
    for t in threads.values():
        seen = t.pop("seen")
        t["passing"] = [n for n, _ in CENSUS_FAULT_SIGNALS if n in seen and n not in t["blocked"]]
        t["blocked"] = [n for n, _ in CENSUS_FAULT_SIGNALS if n in t["blocked"]]
    return {"pid": pid, "threads": threads, "taken": taken, "read": len(rows)}


def census_thread_words(census, tid):
    """One thread's words for run.txt's thread row (from thread_census's
    result): whose it is, its alternate stack, the fault signals it
    blocks; '' for a thread the census did not read."""
    t = (census or {}).get("threads", {}).get(tid)
    if t is None:
        return ""
    pid, what = census["pid"], t["what"]
    names = dict(CENSUS_FAULT_SIGNALS)
    blocked = "blocks %s" % ", ".join(names[n] for n in t["blocked"]) if t["blocked"] else \
        "lets the fault signals in"
    if t.get("passing"):
        blocked += " (%s blocked in a read of its mask but not in every one: a handler of it running then)" % \
            ", ".join(names[n] for n in t["passing"])
    if census.get("taken") is None:
        # no threads' table read: whose it is, and its stack, not known
        return "named %s; %s" % (t["name"] or "(none)", blocked)
    if what is None:
        whose = "the main thread, no row in the threads' table" if tid == pid else \
            "started past the image's thread start (no row in the threads' table)"
        stack = "its alternate stack not known"
    else:
        whose = "the main thread" if what & THREAD_MAIN else "a host library's" if what & THREAD_LIBRARY \
            else "the port's code's"
        stack = "the runtime's alternate stack" if what & THREAD_GIVEN else "no alternate stack"
    if what is not None and what & THREAD_OPENED:
        blocked += " (started blocking %s; its beginning let them in)" % ", ".join(
            w for i, (n, w) in enumerate(CENSUS_FAULT_SIGNALS) if what & THREAD_BLOCKED << i)
    return "%s, named %s; %s; %s" % (whose, t["name"] or "(none)", stack, blocked)


def census_summary(census):
    """run.txt's words for thread_census's result at the time limit: the
    threads by whose they are, how many of each have the alternate stack,
    and those that block a fault signal; '' without a census."""
    threads = census.get("threads") if census else None
    if not threads:
        return ""
    pid = census["pid"]
    if census.get("taken") is None:
        return "%d threads at the time limit, %d of them blocking a fault signal; no threads' table read (the " \
            "image has none, or it could not be read), so whose each is and which have the alternate stack are " \
            "not known" % (len(threads), sum(1 for t in threads.values() if t["blocked"]))
    kinds = collections.OrderedDict((k, [0, 0, 0]) for k in ("main", "port", "library", "past"))
    for tid, t in threads.items():
        what = t["what"]
        k = "main" if tid == pid else "past" if what is None else "library" if what & THREAD_LIBRARY else "port"
        kinds[k][0] += 1
        kinds[k][1] += bool(what is not None and what & THREAD_GIVEN)
        kinds[k][2] += bool(t["blocked"])
    words = {"main": "the main thread", "port": "of the port's code", "library": "of the host's libraries",
             "past": "started past the image's thread start (the C library's own, by its inner name)"}
    parts = []
    for k, (n, given, blocked) in kinds.items():
        if not n and k != "past":
            continue
        if k == "past":
            parts.append("%d %s%s" % (n, words[k], ", %d of them blocking a fault signal" % blocked if n else ""))
        elif k == "main":
            parts.append("%s %s%s" % (words[k], "with the runtime's alternate stack" if given else
                                     "with no alternate stack" if threads[pid]["what"] is not None
                                     else "(no row in the threads' table)", ", blocking a fault signal"
                                     if blocked else ""))
        else:
            parts.append("%d %s, %d with the runtime's alternate stack%s" % (
                n, words[k], given, ", %d blocking a fault signal" % blocked if blocked else ""))
    opened = [t["what"] for t in threads.values() if t["what"] is not None and t["what"] & THREAD_OPENED]
    shapes = collections.Counter(", ".join(w for i, (n, w) in enumerate(CENSUS_FAULT_SIGNALS)
                                           if what & THREAD_BLOCKED << i) for what in opened)
    taken = census.get("taken")
    passing = sum(1 for t in threads.values() if t.get("passing"))
    return "%d threads at the time limit: %s; %d started with a fault signal blocked and let in at their " \
        "beginning%s;%s the threads' table: %d rows written" % (
            len(threads), ", ".join(parts), len(opened), " (%s)" % "; ".join(
                "%d blocking %s" % (n, shape) for shape, n in shapes.most_common()) if opened else "",
            " %d with a fault signal blocked in some of %d reads of its mask but not all (a handler of it " \
            "running then);" % (passing, CENSUS_MASK_READS) if passing else "", taken)


def progress_fields(image, out):
    """[(label, address, struct format)] for the PROGRESS_FIELDS the run
    image has, and a note on any it cannot read."""
    p = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    objects = dict((l.split()[2], int(l.split()[0], 16)) for l in p.stdout.splitlines()
                   if len(l.split()) == 3 and l.split()[1] in "BbDdGgSs")
    got, missing = [], []
    hdir = out / "progress"
    for folder in sorted(set(f[1] for f in PROGRESS_FIELDS)):
        rows = [f for f in PROGRESS_FIELDS if f[1] == folder]
        if not all(r[5] in objects for r in rows) or not (ROOT / folder / rows[0][2]).exists():
            missing += [r[0] for r in rows]
            continue
        hdir.mkdir(parents=True, exist_ok=True)
        stem = os.path.basename(folder)
        src, exe = hdir / (stem + "-offsets.c"), hdir / (stem + "-offsets")
        src.write_text("/* generated by port/link.py: the offsets of the fields --run reads */\n"
                       "#include <stddef.h>\n#include <stdio.h>\n#include \"%s\"\nint main(void)\n{\n%s\treturn 0;\n}\n"
                       % (rows[0][2], "".join('\tprintf("%%u %%u\\n", (unsigned)offsetof(%s, %s), '
                                              '(unsigned)sizeof(((%s *)0)->%s));\n' % (r[3], r[4], r[3], r[4])
                                              for r in rows)))
        cmd = [f for f in (folder_c_command(folder) or (["clang", "--target=i686-linux-gnu"] + PORT_C_FLAGS))
               if f != "-c"]
        q = run(cmd + ["-I" + folder, "-o", os.path.relpath(exe, ROOT), os.path.relpath(src, ROOT)])
        r2 = subprocess.run([str(exe)], capture_output=True, text=True) if q.returncode == 0 else None
        vals = [l.split() for l in r2.stdout.splitlines()] if r2 is not None and r2.returncode == 0 else []
        if len(vals) != len(rows):
            missing += [r[0] for r in rows]
            continue
        for r, (off, size) in zip(rows, vals):
            fmt = {"4": "<I", "8": "<Q"}.get(size)
            if fmt:
                got.append((r[0], objects[r[5]] + int(off), fmt))
            else:
                missing.append(r[0])
    # the game's sound work calls, where the link counts them (work_call_plan)
    if WORK_COUNTER in objects:
        got.append((WORK_LABEL, objects[WORK_COUNTER], "<I"))
    # the threads the port's code started, where the link wraps their start
    if all(n in objects for n in THREAD_COUNTERS):
        got += [(label, objects[n], "<I") for label, n in zip(THREAD_LABELS, THREAD_COUNTERS)]
    # and those the host's libraries started, where the image takes their start
    if all(n in objects for n in THREAD_LIBRARY_COUNTERS):
        got += [(label, objects[n], "<I") for label, n in zip(THREAD_LIBRARY_LABELS, THREAD_LIBRARY_COUNTERS)]
    return got, ("not read: " + ", ".join(missing)) if missing else ""


class ProgressReader(threading.Thread):
    """Reads the progress fields from a running process's memory every
    PROGRESS_INTERVAL seconds until stopped: rows of (seconds, values) when
    the values changed. With a traced run the image is strace's child.
    maps: a list that holds the run's memory map as last read (read_maps,
    every MAPS_INTERVAL seconds), or None. sampler: a Sampler that takes
    its samples (--sample) when they are due, or None."""

    def __init__(self, proc, fields, traced, maps=None, sampler=None, t0=None, counters=None):
        threading.Thread.__init__(self, daemon=True)
        self.proc, self.fields, self.traced, self.maps = proc, fields, traced, maps
        self.rows, self.done, self.t0 = [], threading.Event(), t0 or time.monotonic()
        self.maps_read = 0.0
        self.sampler = sampler
        # --count-calls: {"address", "count"} of the counters; the reader
        # puts their last values ("counts") and the second each first left
        # zero ("first", by index) in the same dict
        self.counters = counters

    def image_pid(self):
        if not self.traced:
            return self.proc.pid
        try:
            kids = open("/proc/%d/task/%d/children" % (self.proc.pid, self.proc.pid)).read().split()
            return int(kids[0]) if kids else None
        except (OSError, ValueError):
            return None

    def run(self):
        last = None
        while not self.done.is_set() and self.proc.poll() is None:
            pid = self.image_pid()
            if pid and self.maps is not None and time.monotonic() - self.maps_read >= MAPS_INTERVAL:
                got = read_maps(pid)
                if got:
                    self.maps[:] = got
                self.maps_read = time.monotonic()
            if pid and self.fields:
                try:
                    with open("/proc/%d/mem" % pid, "rb") as mem:
                        vals = []
                        for label, addr, fmt in self.fields:
                            mem.seek(addr)
                            vals.append(struct.unpack(fmt, mem.read(struct.calcsize(fmt)))[0])
                except (OSError, ValueError, struct.error):
                    vals = None
                if vals is not None and vals != last:
                    self.rows.append((time.monotonic() - self.t0, vals))
                    last = vals
            if pid and self.counters:
                self.read_counters(pid)
            if pid and self.sampler is not None and self.sampler.due(time.monotonic()):
                self.sampler.take(pid, time.monotonic() - self.t0, not self.traced)
            self.done.wait(PROGRESS_INTERVAL)


    def read_counters(self, pid):
        c = self.counters
        try:
            with open("/proc/%d/mem" % pid, "rb") as mem:
                mem.seek(c["address"])
                data = mem.read(4 * c["count"])
            vals = struct.unpack("<%dI" % c["count"], data)
        except (OSError, ValueError, struct.error):
            return
        now = time.monotonic() - self.t0
        first = c.setdefault("first", {})
        for i, v in enumerate(vals):
            if v and i not in first:
                first[i] = now
        c["counts"] = vals


def progress_summary(fields, rows):
    """(one line, [(label, first nonzero seconds or None, last value)]) for
    run.txt: each counter's last value and when it first left zero; the
    mixer frame's first move after its first value; and the game's sound
    work calls (WORK_LABEL), when the link counts them: the game's own sound
    update, which the mixer's first move was taken for before the sound
    device rendered on a clock of its own (without the count it still is,
    with that said)."""
    parts, firsts = [], []
    counted = any(f[0] == WORK_LABEL for f in fields)
    for i, (label, addr, fmt) in enumerate(fields):
        first = next((t for t, v in rows if v[i]), None)
        lastv = rows[-1][1][i] if rows else 0
        if label == "mixer frame":
            start = next((v[i] for t, v in rows if v[i]), None)
            moved = next((t for t, v in rows if start is not None and v[i] != start and v[i]), None)
            firsts.append((label, moved, lastv))
            if counted:
                parts.append("the mixer %s" % ("first moved at %.2f s, %d frames by the end" % (moved, lastv)
                                               if moved is not None else "never moved"))
            else:
                parts.append("the mixer %s" % (
                    "first moved at %.2f s (the game's sound update, or the device's own clock where a host "
                    "output plays), %d frames by the end" % (moved, lastv) if moved is not None
                    else "never moved (no sound update)"))
        elif label == WORK_LABEL:
            firsts.append((label, first, lastv))
            parts.append("the game's sound update (its work call) %s" % (
                "first at %.2f s, %d calls by the end" % (first, lastv) if first is not None else "never called"))
        elif label in THREAD_LABELS:
            # the two thread counters (THREAD_COUNTERS) in one part
            firsts.append((label, first, lastv))
            if label == THREAD_LABELS[0]:
                given = next((rows[-1][1][k] for k, f in enumerate(fields) if f[0] == THREAD_LABELS[1]),
                             None) if rows else None
                # by the last read: a run that ends at once is read only
                # before main has started any
                parts.append("the port's code started %d thread%s %s%s" % (
                    lastv, "" if lastv == 1 else "s", "by the last read (%.2f s)" % rows[-1][0] if rows
                    else "(never read)", ", %d of them given the runtime's alternate stack" % given
                    if given is not None else ""))
        elif label in THREAD_LIBRARY_LABELS:
            # the host libraries' two (THREAD_LIBRARY_COUNTERS) in one part
            firsts.append((label, first, lastv))
            if label == THREAD_LIBRARY_LABELS[0]:
                given = next((rows[-1][1][k] for k, f in enumerate(fields) if f[0] == THREAD_LIBRARY_LABELS[1]),
                             None) if rows else None
                parts.append("the host's libraries started %d thread%s inside themselves%s" % (
                    lastv, "" if lastv == 1 else "s", ", %d of them given the runtime's alternate stack" % given
                    if given is not None else ""))
        else:
            firsts.append((label, first, lastv))
            parts.append("%s %d%s" % (label, lastv, " (first at %.2f s)" % first if first is not None else ""))
    return "; ".join(parts), firsts


def stand_still(pid, seconds=1.0):
    """Waits, up to seconds, until every thread of a process just sent
    SIGSTOP has stopped. The kernel tells the parent once the last one has
    (waitid, which leaves the news for the next look); for a process that
    is not this one's child each thread's state is read instead."""
    until = time.monotonic() + seconds
    try:
        while os.waitid(os.P_PID, pid, os.WSTOPPED | os.WNOWAIT | os.WNOHANG) is None:
            if time.monotonic() > until:
                return
            time.sleep(0.0005)
        return
    except OSError:
        pass
    while time.monotonic() < until:
        try:
            states = []
            for t in os.listdir("/proc/%d/task" % pid):
                with open("/proc/%d/task/%s/stat" % (pid, t)) as f:
                    st = f.read()
                states.append(st[st.rindex(")") + 2])
        except (OSError, ValueError):
            return
        if states and all(c in "Tt" for c in states):
            return
        time.sleep(0.002)


def stop_and_snapshot(pid, snap):
    """The rows of snap (thread_snapshot) whose thread was running, read
    again with the process stopped (SIGSTOP, then SIGCONT): a stopped
    thread gives its stack pointer and instruction pointer (system call
    number -1: it was running, not waiting). The others are kept."""
    try:
        os.kill(pid, signal.SIGSTOP)
    except OSError:
        return snap
    try:
        stand_still(pid)
        again = dict((t[0], t) for t in thread_snapshot(pid))
    finally:
        try:
            os.kill(pid, signal.SIGCONT)
        except OSError:
            pass
    return [again.get(t[0], t) if t[2] is None and again.get(t[0], (0, 0, None))[2] is not None else t
            for t in snap]


# --sample: while the run goes, every SECONDS link.py (the run's parent, so
# it needs no debugger and no permission to trace) stops the run for a
# moment (SIGSTOP), reads each thread's place and call chain, the game's
# script threads and its game time, and the frame file's picture, and lets
# it go on (SIGCONT). A traced run (--trace-files) is read without the
# stop: its tracer would take it, so a thread that is running then gives no
# place.
SAMPLE_STACK_BYTES = 8192
# The call chains are worked out once the run goes on again, from each thread's stack as it was copied while
# the run stood still: SAMPLE_STACK_BYTES, which are searched for the
# chain's start, and for a chain that goes on past them the rest of the
# stack, up to its mapping's end or SAMPLE_STACK_COPY bytes. --sample-chains
# says whose chains are wanted; a thread left out keeps its place alone,
# and its stack is not copied.
SAMPLE_STACK_COPY = 0x100000
SAMPLE_CHAINS = ("all", "main", "none")
# --sample-command: a program link.py
# calls after each Linux sample, once the run goes on again, with the run's
# process id, the sample's seconds, its number and the game time read (or
# '-') as its last four arguments; link.py waits for it (the next sample
# and the progress reads wait too) up to SAMPLE_COMMAND_SECONDS, then stops
# it. Its output goes to sample-command.log beside run.txt.
SAMPLE_COMMAND_SECONDS = 60
SAMPLE_COMMAND_LOG = "sample-command.log"
# --sample-module: a Python file of
# the caller's, loaded once before anything is built, whose sample(view)
# link.py calls after each Linux sample, once the run goes on again, on the
# thread that takes the samples (so the next sample and the progress reads
# wait for it). The view (SampleView) carries what the sample read: the
# --watch values, the game time and the script threads, each thread's
# place and call chain, the frame file's picture, and the lines the run's
# standard output and standard error have written since the last call.
# Where the file has them, begin(view) is called as the run starts and
# end(view) once it has ended, with the streams' last lines. A call that
# raises is written to sample-module.log beside run.txt (the first
# SAMPLE_MODULE_KEPT whole, then one in SAMPLE_MODULE_EVERY) and counted;
# the run goes on. A caller that loads link.py as a module and wraps
# Sampler.take and StreamLines.__init__ (as port/play's driver does) still
# works: both keep their arguments.
SAMPLE_MODULE_LOG = "sample-module.log"
SAMPLE_MODULE_NAME = "port_link_sample_module"
SAMPLE_MODULE_KEPT = 5
SAMPLE_MODULE_EVERY = 100
# the watches added while a run goes (WatchList.add_watches), each with the
# seconds and whether it can be read, written as they come
WATCH_ADDED_FILE = "watch-added.tsv"
SAMPLE_CHAIN_LINKS = 128
SAMPLE_STACK_SPAN = 0x400000      # how far above a frame its caller's frame may be


class ImageCode:
    """The run image's code: its executable load segments' bytes (read from
    the file), its code symbols, and the objects they came from (sym_obj),
    to name an address and to tell a return address (a call instruction
    ends just before it) from a stale code address on a stack."""

    def __init__(self, image, unlink=None, sym_obj=None):
        self.segs = []
        data = Path(image).read_bytes()
        phoff, phsize, phnum = struct.unpack_from("<I", data, 0x1c)[0], struct.unpack_from(
            "<H", data, 0x2a)[0], struct.unpack_from("<H", data, 0x2c)[0]
        for i in range(phnum):
            ptype, off, vaddr, _, filesz, _, flags = struct.unpack_from("<7I", data, phoff + i * phsize)
            if ptype == 1 and flags & 1:
                self.segs.append((vaddr, data[off:off + filesz]))
        unlink = unlink or {}
        syms = [(a, unlink.get(n, n)) for a, n in text_symbols(image)]
        self.addrs = [a for a, _ in syms]
        self.names = [n for _, n in syms]
        self.dem = demangle_all(sorted(set(self.names)))
        self.sym_obj = sym_obj or {}

    def read(self, addr, n):
        for v, b in self.segs:
            if v <= addr and addr + n <= v + len(b):
                return b[addr - v:addr - v + n]
        return None

    def function(self, addr):
        """(start, name, its source) of the image's function holding addr,
        or None outside the image's code (or past its last function)."""
        i = bisect.bisect_right(self.addrs, addr) - 1
        if i < 0 or addr - self.addrs[i] >= 0x100000 or self.read(addr, 1) is None:
            return None
        n = self.names[i]
        return self.addrs[i], self.dem.get(n, n), self.sym_obj.get(n, "")

    def call_before(self, ret):
        """What ends just before a return address: ('direct', target) for a
        call by displacement, ('indirect', None) for a call through a
        register or memory, or None (not a return address)."""
        b = self.read(ret - 7, 7) if ret >= 7 else None
        if b is None:
            return None
        if b[2] == 0xe8:
            target = (ret + struct.unpack_from("<i", b, 3)[0]) & 0xffffffff
            return ("direct", target) if self.read(target, 1) is not None else None

        def ff(i, ok):
            if b[i] != 0xff:
                return False
            m = b[i + 1]
            mod, reg, rm = m >> 6, (m >> 3) & 7, m & 7
            return reg == 2 and ok(mod, rm, b[i + 2] if i + 2 < 7 else None)
        if ff(5, lambda mod, rm, s: mod == 3 or (mod == 0 and rm not in (4, 5))) or \
                ff(4, lambda mod, rm, s: (mod == 1 and rm != 4) or (mod == 0 and rm == 4 and s & 7 != 5)) or \
                ff(3, lambda mod, rm, s: mod == 1 and rm == 4) or \
                ff(1, lambda mod, rm, s: (mod == 2 and rm != 4) or (mod == 0 and rm == 5)) or \
                ff(0, lambda mod, rm, s: (mod == 2 and rm == 4) or (mod == 0 and rm == 4 and s & 7 == 5)):
            return ("indirect", None)
        return None

    def call_chain(self, sp, pc, data, read_mem):
        """The calls that led to pc, innermost first: [(return address,
        how it was found)]. The game's code keeps a frame pointer (it is
        built without optimisation), so the frame pointer chain is followed
        from the lowest stack slot that starts one (a slot holding a higher
        stack address, the next a return address, for at least three
        links): 'frame'. Below that slot, where code built with optimisation
        (the port's own) keeps no frame pointer, the stack's return
        addresses are taken whose call goes to the function the frame
        before is in ('call'), or goes through a register or memory
        ('indirect', perhaps stale). Between two links of the chain the
        same is done for a direct call alone: a function built
        with optimisation that saves the frame pointer register beside its
        return address starts a link whose next link is the game function
        further out, and the frames between them (the port's functions it
        was called through, and the game function that called them) are
        the return addresses there whose call goes to the function the
        frame before is in ('call'). read_mem(address, n) gives a stack's
        bytes past data, as they were when data was read, or None."""
        words = struct.unpack_from("<%dI" % (len(data) // 4), data)
        start = None
        for i in range(len(words) - 1):
            p, q, ret = sp + 4 * i, words[i], words[i + 1]
            if not (p < q < p + SAMPLE_STACK_SPAN) or q & 3 or self.call_before(ret) is None:
                continue
            links, cur, nq = [(p, ret)], q, None
            while len(links) < SAMPLE_CHAIN_LINKS:
                off = cur - sp
                pair = data[off:off + 8] if 0 <= off and off + 8 <= len(data) else read_mem(cur, 8)
                if not pair or len(pair) < 8:
                    break
                nq, nret = struct.unpack("<II", pair)
                if self.call_before(nret) is None:
                    break
                links.append((cur, nret))
                if not (cur < nq < cur + SAMPLE_STACK_SPAN) or nq & 3:
                    break
                cur = nq
            if len(links) >= 3:
                start = links
                break
        got = []
        inner = self.function(pc) if pc is not None else None
        top = start[0][0] if start else sp + len(data)
        for i in range(0, min(len(words), (top - sp) // 4)):
            a = words[i]
            c = self.call_before(a)
            if c is None or self.function(a - 1) is None:
                continue
            if c[0] == "direct":
                # with pc outside the image's code (a host library) the
                # first call is taken unchecked
                t = self.function(c[1])
                if inner is None or (t is not None and t[0] == inner[0]):
                    got.append((a, "call" if inner is not None else "indirect"))
                    inner = self.function(a - 1)
            else:
                got.append((a, "indirect"))
                inner = self.function(a - 1)
        links = start or []
        for k, (slot, ret) in enumerate(links):
            got.append((ret, "frame"))
            inner = self.function(ret - 1)
            if k + 1 == len(links) or inner is None:
                continue
            # the words between this link and the next, of those read
            for i in range((slot + 8 - sp) // 4, min(len(words), (links[k + 1][0] - sp) // 4)):
                a = words[i]
                c = self.call_before(a)
                if c is None or c[0] != "direct" or self.function(a - 1) is None:
                    continue
                t = self.function(c[1])
                if t is not None and t[0] == inner[0]:
                    got.append((a, "call"))
                    inner = self.function(a - 1)
        return got


# the game's script runtime (include/hs_scheduler.h, include/data_array.h,
# include/globals.h, include/hs.h): the globals that hold it, as the game's
# source names them, and the offsets those headers give and assert
SCRIPT_GLOBALS = ("g_hs_threads", "g_hs_expression_nodes", "g_game_time_globals", "g_hs_functions_table")
POOL_SIZE, POOL_HIGH_WATER, POOL_DATA = 0x24, 0x38, 0x44       # s_record_pool's size, high_water_index, data
HS_THREAD_SIZE, HS_NODE_SIZE = 0x418, 0x14                     # s_hs_thread, s_hs_expression_node
HS_THREAD_STACK = 0x18                                         # s_hs_thread::stack, the bottom frame
HS_THREAD_KINDS = ("script", "global initialise", "runtime evaluate", "expression evaluate", "static script")
GAME_TIME_OFFSET = 8                                           # s_game_time_globals::game_time
HS_NODE_NEXT, HS_NODE_VALUE = 8, 0x10                          # s_hs_expression_node::next_node_index, value
# how much of an expression scripts.tsv shows: levels of calls, arguments of
# one call, and nodes in all (--script-depth N sets the levels, and the nodes
# to HS_TREE_NODES_LEVEL a level)
HS_TREE_DEPTH, HS_TREE_ARGUMENTS, HS_TREE_NODES_LEVEL = 8, 16, 32
HS_TREE_NODES = HS_TREE_DEPTH * HS_TREE_NODES_LEVEL
HS_TREE_MOST = 64
# --script-body: a script's whole body, read from the scenario's script
# block (include/hs_scheduler.h's s_hs_scenario and s_hs_script, which the
# runtime starts a script's thread from): the scenario's global (read when
# the image has it; the script threads do not need it), the script count
# and block's offsets in the scenario, a script's size and where its type,
# return type and root node are (the expression its thread evaluates
# first); and how much of a body is read: levels of calls, arguments of one
# call and nodes in all (the runtime's most nodes), and the most scripts a
# scenario is taken to have
SCENARIO_GLOBAL = "g_scenario"
HS_SCENARIO_SCRIPT_COUNT, HS_SCENARIO_SCRIPTS = 0x1b8, 0x1bc
HS_SCRIPT_SIZE, HS_SCRIPT_TYPE = 0x28, 0x20                    # s_hs_script; type, return_type, root at 0x20
HS_SCRIPT_NAME = 0x20                                          # s_hs_script::name, its first 32 bytes
HS_BODY_DEPTH, HS_BODY_ARGUMENTS, HS_BODY_NODES = 200, 4096, 0x9000
HS_SCRIPTS_MOST = 0x8000


def set_script_depth(depth):
    """--script-depth: the levels of calls scripts.tsv shows, and the nodes."""
    global HS_TREE_DEPTH, HS_TREE_NODES
    HS_TREE_DEPTH, HS_TREE_NODES = depth, depth * HS_TREE_NODES_LEVEL


def script_globals(image):
    """{name: address} of SCRIPT_GLOBALS in the image (a Microsoft name
    or a plain one), and of SCENARIO_GLOBAL when the image has it (for
    --script-body), or {} when it lacks any of SCRIPT_GLOBALS."""
    p = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    got = {}
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) != 3 or parts[1] not in "BbDdGgSs":
            continue
        m = re.match(r"^\??(g_\w+?)(?:$|@@|[^\w])", parts[2])
        if m and (m.group(1) in SCRIPT_GLOBALS or m.group(1) == SCENARIO_GLOBAL):
            got[m.group(1)] = int(parts[0], 16)
    return got if all(n in got for n in SCRIPT_GLOBALS) else {}


def hs_expression(node_at, evaluator, index, depth, budget, arguments=None):
    """The expression at node index as the runtime walks it (a call's
    value is its name node, whose next is the first argument, each
    argument's next the one after it): ('call', function index, evaluator
    address, [arguments]), ('script', index, [arguments]), ('global',
    index), ('value', type, value) or ('...',) where a limit (depth levels
    of calls, arguments of one call, default HS_TREE_ARGUMENTS, and the
    nodes left in budget[0]) or an unreadable node cuts it. node_at(index)
    gives a node's bytes or None; evaluator(function index) the address of
    the function's evaluator or None."""
    most = HS_TREE_ARGUMENTS if arguments is None else arguments
    nb = node_at(index) if budget[0] > 0 else None
    if nb is None:
        return ("...",)
    budget[0] -= 1
    fi, nflags = struct.unpack_from("<h", nb, 2)[0], nb[6]
    value = struct.unpack_from("<i", nb, HS_NODE_VALUE)[0]
    if nflags & 1:
        return ("global", value & 0xffff) if nflags & 4 else ("value", fi, value & 0xffffffff)
    args = []
    if depth > 0:
        name = node_at(value)
        nxt = struct.unpack_from("<i", name, HS_NODE_NEXT)[0] if name else -1
        seen = set()
        while nxt != -1 and nxt not in seen:
            if len(args) >= most:
                args.append(("...",))
                break
            seen.add(nxt)
            args.append(hs_expression(node_at, evaluator, nxt, depth - 1, budget, arguments))
            nb2 = node_at(nxt)
            nxt = struct.unpack_from("<i", nb2, HS_NODE_NEXT)[0] if nb2 else -1
    else:
        args.append(("...",))
    if nflags & 2:
        return ("script", fi, args)
    return ("call", fi, evaluator(fi), args)


def read_scripts(read_mem, addrs):
    """(game time, [(thread index, kind, script index, sleep_until, flags,
    [what each frame evaluates, innermost first: ('function', index,
    evaluator address), ('script', index) or ('value',)])]) of the game's
    script threads, read from the stopped run; (None, []) when the runtime
    is not set up yet (or not as the headers say)."""
    def u32(a):
        b = read_mem(a, 4)
        return struct.unpack("<I", b)[0] if b and len(b) == 4 else None

    def s32(a):
        v = u32(a)
        return v - (1 << 32) if v is not None and v >= 0x80000000 else v
    gt = u32(addrs["g_game_time_globals"])
    game_time = s32(gt + GAME_TIME_OFFSET) if gt else None
    pool, nodes = u32(addrs["g_hs_threads"]), u32(addrs["g_hs_expression_nodes"])
    if not pool or not nodes or u32(pool + POOL_SIZE) != HS_THREAD_SIZE or \
            u32(nodes + POOL_SIZE) != HS_NODE_SIZE:
        return game_time, []
    count, data = s32(pool + POOL_HIGH_WATER), u32(pool + POOL_DATA)
    ndata = u32(nodes + POOL_DATA)
    if not data or not ndata or count is None or not 0 <= count <= 0x140:
        return game_time, []
    raw = read_mem(data, count * HS_THREAD_SIZE) or b""
    threads = []

    def node_at(index):
        nb = read_mem(ndata + (index & 0xffff) * HS_NODE_SIZE, HS_NODE_SIZE) if index != -1 else None
        return nb if nb and len(nb) == HS_NODE_SIZE else None

    def evaluator(fi):
        entry = u32(addrs["g_hs_functions_table"] + 4 * fi) if 0 <= fi < 0x1000 else None
        return u32(entry + 4) if entry else None

    def tree(index, depth, budget):
        return hs_expression(node_at, evaluator, index, depth, budget)
    for i in range(len(raw) // HS_THREAD_SIZE):
        base = i * HS_THREAD_SIZE
        salt, kind, flags, script, sleep, _, frame = struct.unpack_from("<hBBiiiI", raw, base)
        if salt == 0:
            continue
        frames, seen = [], set()
        lo, hi = data + base + HS_THREAD_STACK, data + base + HS_THREAD_SIZE
        while frame and lo <= frame < hi and frame not in seen and len(frames) < 32:
            seen.add(frame)
            nxt, node = struct.unpack_from("<Ii", raw, frame - data)
            nb = read_mem(ndata + (node & 0xffff) * HS_NODE_SIZE, HS_NODE_SIZE) if node != -1 else None
            if nb and len(nb) == HS_NODE_SIZE:
                index, nflags = struct.unpack_from("<h", nb, 2)[0], nb[6]
                if nflags & 2:
                    frames.append(("script", index))
                elif nflags & 1:
                    frames.append(("value",))
                else:
                    entry = u32(addrs["g_hs_functions_table"] + 4 * index) if 0 <= index < 0x1000 else None
                    # the innermost frame also gets its expression (what a
                    # waiting thread tests each tick)
                    frames.append(("function", index, u32(entry + 4) if entry else None) +
                                  ((tree(node, HS_TREE_DEPTH, [HS_TREE_NODES]),) if not frames else ()))
            frame = nxt
        threads.append(((salt & 0xffff) << 16 | i, kind, script, sleep, flags, frames))
    return game_time, threads


def script_name(raw):
    """A script's name from its record's first HS_SCRIPT_NAME bytes
    (s_hs_script::name): up to the first zero byte, each byte outside
    printable ASCII (and a backslash or a double quote) written as \\xNN;
    "" for an empty name."""
    raw = raw[:HS_SCRIPT_NAME].split(b"\0", 1)[0]
    return "".join(chr(b) if 0x20 <= b < 0x7f and b not in (0x22, 0x5c) else "\\x%02x" % b for b in raw)


def read_script_bodies(read_mem, addrs, wanted, cache=None):
    """(the scenario's script count, {index: (type, return type, root
    node, nodes read, expression, name)}, the script block's key: its address,
    count and a checksum of its bytes) of the scripts wanted (a list of
    indexes, or None for every one), each read whole from the scenario's
    script block as the runtime walks it (hs_expression, to HS_BODY_DEPTH
    levels of calls, HS_BODY_ARGUMENTS arguments a call and HS_BODY_NODES
    nodes a body); an index at or past the count is left out. None when the
    image lacks the scenario's global, or the scenario or the runtime's
    nodes are not set up (or not as the headers say). The scenario's block
    and the nodes in use are each read at once; with a cache (a dict kept
    between reads) bodies whose blocks read the same as last time are not
    walked again."""
    def u32(a):
        b = read_mem(a, 4)
        return struct.unpack("<I", b)[0] if b and len(b) == 4 else None

    def s32(a):
        v = u32(a)
        return v - (1 << 32) if v is not None and v >= 0x80000000 else v
    if SCENARIO_GLOBAL not in addrs:
        return None
    scenario, nodes = u32(addrs[SCENARIO_GLOBAL]), u32(addrs["g_hs_expression_nodes"])
    if not scenario or not nodes or u32(nodes + POOL_SIZE) != HS_NODE_SIZE:
        return None
    count, block = s32(scenario + HS_SCENARIO_SCRIPT_COUNT), u32(scenario + HS_SCENARIO_SCRIPTS)
    high, ndata = s32(nodes + POOL_HIGH_WATER), u32(nodes + POOL_DATA)
    if count is None or not 0 <= count <= HS_SCRIPTS_MOST or (count and not block) or \
            not ndata or high is None or not 0 <= high <= HS_BODY_NODES:
        return None
    sraw = read_mem(block, count * HS_SCRIPT_SIZE) if count else b""
    nraw = read_mem(ndata, high * HS_NODE_SIZE) if high else b""
    if sraw is None or len(sraw) != count * HS_SCRIPT_SIZE or nraw is None:
        return None
    scripts_key = (block, count, zlib.crc32(sraw))
    key = scripts_key + (ndata, len(nraw), zlib.crc32(nraw))
    if cache is not None and cache.get("key") == key:
        return cache["got"]

    def node_at(index):
        i = index & 0xffff
        return nraw[i * HS_NODE_SIZE:(i + 1) * HS_NODE_SIZE] if index != -1 and \
            (i + 1) * HS_NODE_SIZE <= len(nraw) else None
    evaluators = {}

    def evaluator(fi):
        if fi not in evaluators:
            entry = u32(addrs["g_hs_functions_table"] + 4 * fi) if 0 <= fi < 0x1000 else None
            evaluators[fi] = u32(entry + 4) if entry else None
        return evaluators[fi]
    got = {}
    for i in (range(count) if wanted is None else wanted):
        if not 0 <= i < count:
            continue
        stype, rtype, root = struct.unpack_from("<hhi", sraw, i * HS_SCRIPT_SIZE + HS_SCRIPT_TYPE)
        budget = [HS_BODY_NODES]
        expr = hs_expression(node_at, evaluator, root, HS_BODY_DEPTH, budget, HS_BODY_ARGUMENTS)
        got[i] = (stype, rtype, root & 0xffffffff, HS_BODY_NODES - budget[0], expr,
                  script_name(sraw[i * HS_SCRIPT_SIZE:i * HS_SCRIPT_SIZE + HS_SCRIPT_NAME]))
    if cache is not None:
        cache["key"], cache["got"] = key, (count, got, scripts_key)
    return count, got, scripts_key


def hs_type_names():
    """The script value types' names by number, as the game's source names
    them (include/hs.h's e_hs_type, each without its _hs_type_ prefix), or
    {} when the header cannot be read so."""
    try:
        text = (ROOT / "include" / "hs.h").read_text(errors="replace")
    except OSError:
        return {}
    m = re.search(r"enum\s+e_hs_type\s*\{(.*?)\}", text, re.S)
    if not m:
        return {}
    names, n = {}, 0
    for item in re.sub(r"/\*.*?\*/|//[^\n]*", "", m.group(1), flags=re.S).split(","):
        item = item.strip()
        if not item:
            continue
        e = re.match(r"^_hs_type_(\w+)\s*(?:=\s*(0x[0-9a-fA-F]+|\d+))?$", item)
        if not e:
            return {}
        if e.group(2):
            n = int(e.group(2), 0)
        names[n] = e.group(1)
        n += 1
    return names


def hs_value_text(vtype, value, types):
    """A constant of a script as its type reads it (types: hs_type_names):
    a real as a float, a boolean, a short or long integer in decimal, any
    other value in hex, each after its type's name."""
    name = types.get(vtype, "type %d" % vtype)
    if name == "real":
        return "real %g" % struct.unpack("<f", struct.pack("<I", value & 0xffffffff))[0]
    if name == "boolean":
        return "boolean %s" % ("true" if value & 0xff else "false")
    if name == "short_integer":
        v = value & 0xffff
        return "short_integer %d" % (v - 0x10000 if v >= 0x8000 else v)
    if name == "long_integer":
        return "long_integer %d" % (value - (1 << 32) if value >= 0x80000000 else value)
    return "%s 0x%x" % (name, value)


def script_body_lines(expr, name_of, types, indent="  "):
    """A script's body (hs_expression's form) as lines, one a node, each
    call's arguments below it one step in: a call by its evaluator's name
    (name_of(address), or ?) and function index, a script call by its
    index, a global by its index, a constant by its type and value, '...'
    where a limit or an unreadable node cut it."""
    lines = []

    def walk(t, level):
        pad = indent * level
        if t[0] == "call":
            lines.append("%s%s (function %d)" % (pad, name_of(t[2]) if t[2] else "?", t[1]))
        elif t[0] == "script":
            lines.append("%sscript %d" % (pad, t[1]))
        elif t[0] == "global":
            lines.append("%sglobal 0x%x" % (pad, t[1]))
            return
        elif t[0] == "value":
            lines.append(pad + hs_value_text(t[1], t[2], types))
            return
        else:
            lines.append(pad + "...")
            return
        for a in t[-1]:
            walk(a, level + 1)
    walk(expr, 1)
    return lines


def script_body_list(texts):
    """--script-body's values read: (sorted indexes, or None for 'all';
    or an error in words). Each value is 'all' or a comma list of script
    indexes (decimal, or hex with 0x)."""
    got = set()
    for text in texts:
        for item in text.split(","):
            item = item.strip()
            if item == "all":
                return None, None
            try:
                n = int(item, 0)
            except ValueError:
                return None, "'%s' is not a script's index (a whole number, or all)" % item
            if not 0 <= n < HS_SCRIPTS_MOST:
                return None, "%d is not a script's index (0 to %d)" % (n, HS_SCRIPTS_MOST - 1)
            got.add(n)
    return sorted(got), None


def script_bodies(args):
    """A new ScriptBodies for a run when --script-body asks for one (its
    values read by script_body_list), else None."""
    texts = getattr(args, "script_body", None)
    if not texts:
        return None
    wanted, wrong = script_body_list(texts)
    return None if wrong else ScriptBodies(wanted)


class ScriptBodies:
    """--script-body at each sample: the bodies wanted (indexes, or None
    for all), read with read_script_bodies, and the rows kept (seconds,
    game time, script count, index, body) when a body is first read,
    differs from the last read of its index, or the scenario's script
    block reads otherwise than at the last read (another map: then every
    body is kept again, the same ones too, so each map's are all there); a
    sample whose read fails keeps nothing."""

    def __init__(self, wanted):
        self.wanted, self.rows, self.last, self.reads, self.counts = wanted, [], {}, 0, set()
        self.cache, self.block = {}, None

    def take(self, read_mem, addrs, seconds, game_time):
        got = read_script_bodies(read_mem, addrs, self.wanted, self.cache) if addrs else None
        if got is None:
            return
        self.reads += 1
        count, bodies, block = got
        self.counts.add(count)
        another = block != self.block
        self.block = block
        for i in sorted(bodies):
            if another or self.last.get(i) != bodies[i]:
                self.last[i] = bodies[i]
                self.rows.append((seconds, game_time, count, i, bodies[i]))


WATCH_NUMBER_RE = re.compile(r"0x[0-9a-fA-F]+|\d+")
WATCH_NAME_RE = re.compile(r"\w+")
WATCH_LABEL_RE = re.compile(r"(\w+)=")
WATCH_KIND_RE = re.compile(r":(?:(\d+)|(float)([1-4]?)|(double))$")
WATCH_INDEX_DEPTH = 4       # how deep an index's own expression may nest


class WatchError(ValueError):
    """A --watch spec that cannot be read, with the reason in words."""


def watch_parse(spec, labels):
    """One --watch spec read: (label or None, expression, kind), where an
    expression is (NAME, [step]) and a step is ("add", number), ("through",
    offset) or ("index", source, mask or None, scale), a source being
    ("watch", position of an earlier watch) or ("expression", expression).
    kind: ("number", bytes 1 to 8), ("float", count 1 to 4) or ("double",
    1). labels: {label: (position, kind)} of the watches before this one.
    WatchError says why a spec cannot be read.

    The grammar (spaces are not allowed):
      spec  := [LABEL '='] expr [':' (SIZE | 'float' [1-4] | 'double')]
      expr  := NAME step*
      step  := '+' NUMBER | '-' NUMBER | '->' NUMBER
             | '+[' (LABEL | expr) ['&' NUMBER] ']' ['*' NUMBER]"""
    text = spec.strip()
    label = None
    m = WATCH_LABEL_RE.match(text)
    if m:
        label = m.group(1)
        if label in labels:
            raise WatchError("the label %s is given twice" % label)
        text = text[m.end():]
    kind = ("number", 4)
    m = WATCH_KIND_RE.search(text)
    if m:
        if m.group(1):
            size = int(m.group(1))
            if not 1 <= size <= 8:
                raise WatchError("a size is 1 to 8 bytes")
            kind = ("number", size)
        elif m.group(2):
            kind = ("float", int(m.group(3) or 1))
        else:
            kind = ("double", 1)
        text = text[:m.start()]

    def number(pos):
        n = WATCH_NUMBER_RE.match(text, pos)
        if not n:
            raise WatchError("a number is missing at '%s'" % text[pos:pos + 12])
        return int(n.group(0), 0), n.end()

    def expression(pos, depth):
        n = WATCH_NAME_RE.match(text, pos)
        if not n:
            raise WatchError("a global's name is missing at '%s'" % text[pos:pos + 12])
        name, pos, steps = n.group(0), n.end(), []
        while pos < len(text):
            if text.startswith("->", pos):
                off, pos = number(pos + 2)
                steps.append(("through", off))
            elif text.startswith("+[", pos):
                if depth >= WATCH_INDEX_DEPTH:
                    raise WatchError("indexes nest at most %d deep" % WATCH_INDEX_DEPTH)
                pos += 2
                ref = WATCH_NAME_RE.match(text, pos)
                if ref and ref.group(0) in labels and text[ref.end():ref.end() + 1] in ("]", "&"):
                    at, rkind = labels[ref.group(0)]
                    if rkind[0] != "number":
                        raise WatchError("the index %s is a %s, not a whole number" % (ref.group(0), rkind[0]))
                    source, pos = ("watch", at), ref.end()
                else:
                    inner, pos = expression(pos, depth + 1)
                    source = ("expression", inner)
                mask = None
                if text.startswith("&", pos):
                    mask, pos = number(pos + 1)
                if not text.startswith("]", pos):
                    raise WatchError("']' is missing at '%s'" % text[pos:pos + 12])
                pos += 1
                scale = 1
                if text.startswith("*", pos):
                    scale, pos = number(pos + 1)
                steps.append(("index", source, mask, scale))
            elif text[pos] in "+-" and not text.startswith("+[", pos):
                off, after = number(pos + 1)
                steps.append(("add", off if text[pos] == "+" else -off))
                pos = after
            else:
                break
        return (name, steps), pos

    expr, pos = expression(0, 0)
    if pos != len(text):
        raise WatchError("'%s' cannot be read" % text[pos:pos + 12])
    return label, expr, kind


def watch_names(expr):
    """Every global's name an expression reads, its indexes' too."""
    name, steps = expr
    got = [name]
    for step in steps:
        if step[0] == "index" and step[1][0] == "expression":
            got += watch_names(step[1][1])
    return got


def watch_place(expr, addrs):
    """The expression with each NAME replaced by its address in the image
    (addrs: {name: address}); None when the image lacks one."""
    name, steps = expr
    if name not in addrs:
        return None
    placed = []
    for step in steps:
        if step[0] == "index" and step[1][0] == "expression":
            inner = watch_place(step[1][1], addrs)
            if inner is None:
                return None
            step = ("index", ("expression", inner), step[2], step[3])
        placed.append(step)
    return addrs[name], placed


def watch_moved(addr, steps, delta):
    """An expression's address and steps (watch_place's) with each
    global's address moved by delta, its indexes' too: the Windows run's
    globals where Wine put the image (its map's addresses are at
    WINDOWS_BASE). The steps' offsets and the pointers read stay as they
    are."""
    moved = []
    for step in steps:
        if step[0] == "index" and step[1][0] == "expression":
            inner = watch_moved(step[1][1][0], step[1][1][1], delta)
            step = ("index", ("expression", inner), step[2], step[3])
        moved.append(step)
    return (addr + delta) & 0xffffffff, moved


def image_names(image, want=None):
    """{plain name: address} of the image's data symbols (nm): every one's,
    or only those in want. The first of two symbols with one plain name is
    kept."""
    addrs = {}
    p = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) != 3 or parts[1] not in "BbDdGgSsRr":
            continue
        m = re.match(r"^\??(\w+?)(?:$|[^\w])", parts[2])
        if m and (want is None or m.group(1) in want):
            addrs.setdefault(m.group(1), int(parts[0], 16))
    return addrs


def watch_globals(image, specs, names=None, have=()):
    """--watch's specs resolved in the image: [(spec, address, steps,
    kind)] in the order given, the specs it cannot place, and {spec: why}.
    have: the watches (this function's own rows) these ones join at the end
    of the list, whose labels they may use as indexes (a list
    that grows while the run goes).
    The globals' addresses are the image's symbol table's (nm), or names'
    ({plain name: address}; the Windows run's, from its map) when given.
    A spec is an optional LABEL=, a global's NAME (its name in the game's
    source: a Microsoft name's or a plain one), steps, and an optional
    kind (watch_parse): +OFFSET or -OFFSET adds to the address; ->OFFSET
    reads the pointer at the address and adds OFFSET to it (so
    NAME->0x44->0x2c reads a field of the record a pool's data pointer
    points at); +[INDEX&MASK]*SCALE adds an index times SCALE, the index
    being an earlier watch's value by its LABEL, or an expression's 4-byte
    value read at each sample, with MASK applied (so a pool's record of the
    index another watch holds is OBJECTS->0x44->8+[unit&0xffff]*12->0x64,
    with unit=PLAYERS->0x44->0x2c given first). The kind: :SIZE in bytes
    (1 to 8, a whole number; 4 by default), :float (or :float2 to :float4,
    that many in a row) or :double."""
    got, bad, why, labels, parsed = [], [], {}, {}, []
    base = len(have)
    for i, w in enumerate(have):
        m = WATCH_LABEL_RE.match(w[0])
        if m:
            labels[m.group(1)] = (i, w[3])
    for spec in specs:
        try:
            label, expr, kind = watch_parse(spec, labels)
        except WatchError as e:
            bad.append(spec)
            why[spec] = str(e)
            continue
        parsed.append((spec, label, expr, kind))
        if label:
            labels[label] = (base + len(parsed) - 1, kind)
    if not parsed:
        return [], bad, why
    want = set(n for spec, label, expr, kind in parsed for n in watch_names(expr))
    addrs = dict((n, names[n]) for n in want if n in names) if names is not None else image_names(image, want)
    # an index by label names the position in parsed; the watches kept are
    # renumbered, and one whose index's watch was left out is left out too
    kept = dict((i, i) for i in range(base))

    def renumber(steps):
        """The steps with each index by label pointed at the kept watch's
        place; None when that watch was left out."""
        done = []
        for step in steps:
            if step[0] == "index" and step[1][0] == "watch":
                if step[1][1] not in kept:
                    return None
                step = ("index", ("watch", kept[step[1][1]]), step[2], step[3])
            elif step[0] == "index":
                inner = renumber(step[1][1][1])
                if inner is None:
                    return None
                step = ("index", ("expression", (step[1][1][0], inner)), step[2], step[3])
            done.append(step)
        return done
    for i, (spec, label, expr, kind) in enumerate(parsed, base):
        placed = watch_place(expr, addrs)
        steps = renumber(placed[1]) if placed is not None else None
        if steps is None:
            missing = [n for n in watch_names(expr) if n not in addrs]
            bad.append(spec)
            why[spec] = "not in the image: %s" % ", ".join(missing) if missing else \
                "the watch its index names was left out"
            continue
        kept[i] = base + len(got)
        got.append((spec.strip(), placed[0], steps, kind))
    return got, bad, why


def watch_size(kind):
    """The bytes a watch's kind reads."""
    return kind[1] if kind[0] == "number" else 4 * kind[1] if kind[0] == "float" else 8


def watch_index(value, mask, size):
    """An index's value with its mask, or None when it is missing or all
    ones under its mask (or in its size): the game's 'none'."""
    if value is None:
        return None
    if mask is not None:
        value &= mask
        none = mask
    else:
        none = (1 << (8 * size)) - 1
    return None if value == none else value


def watch_address(read_mem, addr, steps, vals, kinds):
    """The address an expression's steps reach from addr, or None (a null
    pointer, an unreadable one, or an index that is missing or 'none').
    vals and kinds: the earlier watches' values and kinds in this sample."""
    for step in steps:
        if step[0] == "add":
            addr = (addr + step[1]) & 0xffffffff
        elif step[0] == "through":
            b = read_mem(addr, 4)
            addr = struct.unpack("<I", b)[0] if b and len(b) == 4 else 0
            if not addr:
                return None
            addr = (addr + step[1]) & 0xffffffff
        else:
            source, mask, scale = step[1], step[2], step[3]
            if source[0] == "watch":
                v, size = vals[source[1]], watch_size(kinds[source[1]])
            else:
                iaddr, isteps = source[1]
                a = watch_address(read_mem, iaddr, isteps, vals, kinds)
                b = read_mem(a, 4) if a else None
                v, size = (struct.unpack("<I", b)[0] if b and len(b) == 4 else None), 4
            v = watch_index(v, mask, size)
            if v is None:
                return None
            addr = (addr + v * scale) & 0xffffffff
    return addr or None


def read_watches(read_mem, watches):
    """Each watch's value, in order, or None: an unsigned number
    (little-endian) for a whole-number kind, the bytes read for a float or
    double kind (watch_text writes them as numbers)."""
    vals, kinds = [], []
    for spec, addr, steps, kind in watches:
        a = watch_address(read_mem, addr, steps, vals, kinds)
        size = watch_size(kind)
        b = read_mem(a, size) if a else None
        if not b or len(b) != size:
            v = None
        elif kind[0] == "number":
            v = int.from_bytes(b, "little")
        else:
            v = bytes(b)
        vals.append(v)
        kinds.append(kind)
    return vals


def watched_row(read_mem, watches):
    """read_watches' values, or None when the run's process has ended under
    the sample: none of the watched names' own places can be read, which a
    living image's always can. Such a row would stand as the last values."""
    vals = read_watches(read_mem, watches)
    if all(v is None for v in vals) and not any(read_mem(addr, 1) for spec, addr, steps, kind in watches):
        return None
    return vals


def watch_text(value, kind):
    """A watched value as watch.tsv writes it: a whole number in hex, a
    float or double as a decimal number (several in a row with spaces)."""
    if value is None:
        return ""
    if kind[0] == "number":
        return "0x%x" % value
    if kind[0] == "float":
        return " ".join("%.7g" % x for x in struct.unpack("<%df" % kind[1], value))
    return "%.15g" % struct.unpack("<d", value)[0]


class WatchFile(object):
    """--watch-file: a file of
    watches, one a line in --watch's own form (what follows a # is a
    comment), read again before a sample when it has changed, so a line
    added while the run goes is watched from that sample on. A last line
    without its line end may be half written: it counts once a second look
    finds it the same. A line changed or taken out stops no watch."""

    def __init__(self, path):
        self.path, self.mark, self.tail = path, None, None

    def look(self, whole=False):
        """The file's specs, in order, when it has changed since the last
        look (or a last line without its end has not), else none. whole: the
        last line counts as it is."""
        try:
            st = os.stat(self.path)
            mark = (st.st_mtime_ns, st.st_size, st.st_ino)
            if mark == self.mark and self.tail is None:
                return []
            with open(self.path, encoding="utf-8", errors="replace") as f:
                lines = f.read().split("\n")
        except OSError:
            return []
        self.mark, last = mark, lines.pop()
        if last.strip() and (whole or last == self.tail):
            lines.append(last)
            last = ""
        self.tail = last if last.strip() else None
        return [spec for spec in (line.split("#", 1)[0].strip() for line in lines) if spec]


def watch_file_of(args):
    """A run's own reader of --watch-file's file, or None (each run reads
    the file from its start)."""
    path = getattr(args, "watch_file", None)
    return WatchFile(path) if path else None


class WatchList(object):
    """A sampler's watches (Sampler and WindowsSampler, whose samples read
    them): those the run starts with, and those added while it goes
    (add_watches: a --watch-file's new lines, a --sample-module file's
    view.watch, or a caller that has the sampler). The list only grows, and
    a watch keeps its place in it, so a sample's values stay in the order
    of the watches it knew."""
    watch_from, watch_addrs, watch_source, watch_log = None, None, None, None
    watch_shift = 0             # how far the run has the image from its own addresses (WindowsSampler.at)

    def start_watches(self, image, names, specs, source=None, log=None):
        """The watches the run starts with. image: the file the globals'
        addresses are read from, or names: {plain name: address}. source: a
        WatchFile, or None. log: WATCH_ADDED_FILE's path, taken away here
        and written when a watch is added."""
        self.watch_from, self.watch_addrs, self.watch_source, self.watch_log = image, names, source, log
        self.watches, self.watch_bad, self.watch_why = \
            watch_globals(image, specs, names) if specs else ([], [], {})
        self.watched, self.watch_lock = [], threading.Lock()
        if log is not None and Path(log).exists():
            os.unlink(log)

    def add_watches(self, specs, seconds=None):
        """More watches, read from the next sample on (each in --watch's
        form; its index may name the label of any watch before it). One that
        is watched already is passed over, so a caller can give its whole
        list again. Returns {spec: why} for those that cannot be read, empty
        when all can. seconds: the run's, for the log."""
        with self.watch_lock:
            have, new = set(w[0] for w in self.watches), []
            for spec in (s.strip() for s in specs):
                if spec and spec not in have:
                    have.add(spec)
                    new.append(spec)
            if not new:
                return {}
            if self.watch_addrs is None:
                self.watch_addrs = image_names(self.watch_from)      # once a run, not at each addition
            got, bad, why = watch_globals(self.watch_from, new, self.watch_addrs, self.watches)
            if self.watch_shift:
                got = [(w[0],) + watch_moved(w[1], w[2], self.watch_shift) + (w[3],) for w in got]
            # a new list, never the old one longer: a sample may be reading that one
            self.watches = self.watches + got
            taken, told = set(w[0] for w in got), dict(self.watch_why)
            self.watch_bad = [b for b in self.watch_bad if b not in taken and b not in why] + bad
            self.watch_why = dict((b, w) for b, w in list(self.watch_why.items()) + list(why.items())
                                  if b not in taken)
            if self.watch_log is not None:
                first = not Path(self.watch_log).exists()
                with open(self.watch_log, "a") as f:
                    if first:
                        f.write("seconds\twatch\tread\n")
                    for spec in new:
                        if spec in why and told.get(spec) == why[spec]:
                            continue                    # said when it first came
                        f.write("%s\t%s\t%s\n" % ("" if seconds is None else "%.2f" % seconds, spec,
                                                 "no: " + why[spec] if spec in why else "from the next sample"))
            return dict((b, why[b]) for b in bad)

    def look_for_watches(self, seconds):
        """--watch-file, looked at as a sample is due and before it is
        taken: its new lines' watches are in that sample."""
        if self.watch_source is not None:
            specs = self.watch_source.look()
            if specs:
                self.add_watches(specs, seconds)


def sleep_words(sleep, game_time):
    """A script thread's sleep_until in words."""
    if sleep == -1:
        return "finished"
    if sleep == -2:
        return "dormant (until another script wakes it)"
    if sleep == -3:
        return "until its command script resumes it"
    if sleep == 0:
        return "due"
    if game_time is not None:
        return "until tick %d (%+d)" % (sleep, sleep - game_time)
    return "until tick %d" % sleep


class SampleView(object):
    """What a --sample-module file's begin, sample and end get (see
    SAMPLE_MODULE_LOG): link (this file's names, for its helpers), words (the
    option's words after the file), folder (the tag's folder, where run.txt
    goes), sampler (the Sampler: sampler.code.function(address) names a
    code address), pid (the run's process; in begin and end of a run under
    --trace-files, its tracer's), seconds (of the run), number (the
    sample's, 1 up; 0 in begin and end), game_time (or None), scripts
    ((game time, script threads) as read_scripts gives them, or None),
    reads ({a --watch's text as given: its value}: a whole number, the
    bytes of a float or double kind, None when not read), texts (the same
    values as watch.tsv writes them), labels ({LABEL: value} for the watches
    given with one), threads (a row a thread of the run: thread id, is the
    main thread, system call number or None when running, stack pointer,
    instruction pointer, call chain), picture (the frame file's (checksum,
    pixels not black, distinct colours) or None), output and errors (the lines
    the run's standard output and standard error wrote since the last
    call, without their line ends), streams (the run's two StreamLines,
    output then error, whose chunks hold every line so far), say(text),
    which writes a line to the module's log, and watch(spec, ...), which
    adds watches in --watch's form from the next sample on and returns
    {spec: why} for those that cannot be read."""


class OwnNames(object):
    """This file's own names as attributes (a SampleView's link), however
    the file was started: run as a program, or loaded as a module under any
    name, listed among the loaded modules or not."""

    def __getattr__(self, name):
        try:
            return globals()[name]
        except KeyError:
            raise AttributeError(name)

    def __setattr__(self, name, value):
        globals()[name] = value


OWN_NAMES = OwnNames()


def load_sample_module(text):
    """--sample-module's value read: (the loaded module, its file's path,
    the words after it). SystemExit says what is wrong: no file named, no
    such file, a file Python cannot load, or one with no sample function."""
    try:
        words = shlex.split(text)
    except ValueError as e:
        sys.exit("--sample-module: %s" % e)
    if not words:
        sys.exit("--sample-module: no file named")
    path = Path(words[0]).resolve()
    if not path.is_file():
        sys.exit("--sample-module: no such file: %s" % words[0])
    import importlib.machinery
    import importlib.util
    try:
        # read as Python source whatever the file's name ends with
        loader = importlib.machinery.SourceFileLoader(SAMPLE_MODULE_NAME, str(path))
        spec = importlib.util.spec_from_loader(SAMPLE_MODULE_NAME, loader)
        mod = importlib.util.module_from_spec(spec)
        sys.modules[SAMPLE_MODULE_NAME] = mod
        spec.loader.exec_module(mod)
    except Exception as e:
        sys.modules.pop(SAMPLE_MODULE_NAME, None)
        sys.exit("--sample-module: %s does not load: %s: %s" % (words[0], type(e).__name__, e))
    if not callable(getattr(mod, "sample", None)):
        sys.exit("--sample-module: %s has no sample(view) function" % words[0])
    return mod, path, words[1:]


class Sampler(WatchList):
    """Takes --sample's samples of a run (see SAMPLE_STACK_BYTES): each
    (seconds, [(thread id, is the main thread, system call number or None,
    stack pointer, instruction pointer, call chain)], (game time, script
    threads) or None, the frame file's (picture checksum, pixels not black)
    or None). With bodies (a ScriptBodies, --script-body) each sample
    also reads the scripts' bodies asked for. chains (one of SAMPLE_CHAINS,
    --sample-chains) says whose call chains are worked out, the others'
    being empty; it may be set between samples. held has the seconds each
    sample held the run still."""

    def __init__(self, image, every, unlink=None, sym_obj=None, frame_file=None, watch=(), bodies=None,
                 command=None, log=None, module=None, module_log=None, watch_file=None, watch_log=None,
                 chains="all"):
        self.every, self.frame_file, self.chains, self.held = every, frame_file, chains, []
        self.kept = {}                  # chain_rows: each thread's place, stack and chain at the last sample
        self.ends, self.ends_of = [], None      # mapping_ends: the last read, and the threads it was read for
        self.code = ImageCode(image, unlink, sym_obj)
        self.script_addrs = script_globals(image)
        self.start_watches(image, None, watch, watch_file, watch_log)
        self.bodies = bodies
        self.samples, self.last, self.now, self.stops = [], 0.0, None, 0
        # --sample-command: the program (an argument list) and its log's
        # path, emptied for this run
        self.command, self.command_log, self.command_runs = command, log, []
        if command and log is not None:
            open(log, "w").close()
        # --sample-module: (the loaded file, its path, the option's words
        # after it) and its log's path, emptied for this run; the run's two
        # streams (run_image_wait's StreamLines, or None) and how many of
        # each one's lines the file's functions have been given
        self.module, self.module_log, self.module_runs = module, module_log, []
        self.streams, self.streams_seen, self.module_raised = None, [0, 0], 0
        self.module_lock = threading.Lock()     # one call at a time (the run's end may come during a sample's)
        if module and module_log is not None:
            open(module_log, "w").close()

    def due(self, now):
        """Whether a sample is due at now, by the caller's clock; take goes by the same one."""
        self.now = now
        return now - self.last >= self.every

    def take(self, pid, seconds, may_stop):
        self.last = time.monotonic() if self.now is None else self.now
        self.look_for_watches(seconds)
        chains = self.chains
        ends = self.mapping_ends(pid) if chains != "none" else []

        def stack_bytes(is_main, sp):
            if chains == "none" or chains == "main" and not is_main:
                return 0
            # the first mapping that ends above the stack pointer: its own
            # stack, or for a stack mapped since they were read one further
            # up (the copy then ends where the stack does, or runs past it)
            i = bisect.bisect_right(ends, sp)
            return min(ends[i] - sp, SAMPLE_STACK_COPY) if i < len(ends) else SAMPLE_STACK_BYTES
        stopped, t_stop = False, time.monotonic()
        if may_stop:
            try:
                os.kill(pid, signal.SIGSTOP)
                stopped = True
                stand_still(pid)
            except OSError:
                stopped = False
        try:
            try:
                mem = open("/proc/%d/mem" % pid, "rb")
            except OSError:
                mem = None

            def read_mem(addr, n):
                if mem is None or addr <= 0 or n <= 0:
                    return None
                try:
                    mem.seek(addr)
                    return mem.read(n)
                except (OSError, ValueError, OverflowError):
                    return None
            threads = thread_snapshot(pid, stack_bytes)
            scripts = read_scripts(read_mem, self.script_addrs) if self.script_addrs else None
            if self.bodies is not None:
                self.bodies.take(read_mem, self.script_addrs, seconds, scripts[0] if scripts else None)
            if self.watches:
                vals = watched_row(read_mem, self.watches)
                if vals is not None:
                    self.watched.append((seconds, vals))
            if mem is not None:
                mem.close()
        finally:
            if stopped:
                self.stops += 1
                try:
                    os.kill(pid, signal.SIGCONT)
                except OSError:
                    pass
                self.held.append(time.monotonic() - t_stop)
        rows = self.chain_rows(threads, chains)
        picture = None
        if self.frame_file is not None:
            try:
                raw = Path(self.frame_file).read_bytes()
                fn = frame_numbers(self.frame_file) if raw[:2] == b"BM" else None
                if fn:
                    picture = ("%08x" % (zlib.crc32(raw[54:]) & 0xffffffff), fn[2], fn[3])
            except OSError:
                pass
        self.samples.append((seconds, rows, scripts, picture))
        if self.command:
            self.run_command(pid, seconds, scripts)
        if self.module:
            self.run_module("sample", pid, seconds)

    def mapping_ends(self, pid):
        """Where the run's mappings end, in order, read before a sample's
        stop when its threads are not those of the last read: a stack's end
        stays where it is while its thread lives, and a game run's map is
        long (tens of ms to read on a loaded machine)."""
        try:
            tids = set(os.listdir("/proc/%d/task" % pid))
        except OSError:
            tids = None
        if tids is None or tids != self.ends_of:
            self.ends, self.ends_of = [m[1] for m in read_maps(pid)], tids
        return self.ends

    def chain_rows(self, threads, chains):
        """A sample's thread rows from thread_snapshot's: each thread's
        copied stack bytes become its call chain, for the threads chains
        asks for (the others' are empty). Nothing of the run is read: it
        goes on meanwhile, and its stacks have changed. A thread whose
        place and stack are the last sample's, as a waiting one's are, has
        that sample's chain."""
        copies = sorted((sp, data) for tid, is_main, nr, sp, pc, data in threads if data)
        starts = [c[0] for c in copies]

        def copied(addr, n):
            # call_chain's read of a stack past the bytes it searches
            i = bisect.bisect_right(starts, addr) - 1
            if i < 0:
                return None
            at = addr - starts[i]
            return copies[i][1][at:at + n] if at + n <= len(copies[i][1]) else None
        rows, kept = [], {}
        for tid, is_main, nr, sp, pc, data in threads:
            chain = []
            if sp is not None and (chains == "all" or chains == "main" and is_main):
                before = self.kept.get(tid)
                if before is not None and before[0] == (sp, pc, data):
                    chain = before[1]
                else:
                    chain = self.code.call_chain(sp, pc, data[:SAMPLE_STACK_BYTES], copied)
                kept[tid] = ((sp, pc, data), chain)
            rows.append((tid, is_main, nr, sp, pc, chain))
        self.kept = kept
        return rows

    def run_command(self, pid, seconds, scripts):
        """--sample-command: the program called once a sample is taken and
        the run goes on again, with the run's process id, the sample's
        seconds, its number (1 up) and the game time read ('-' when none)
        after its own arguments; waited for up to SAMPLE_COMMAND_SECONDS,
        then stopped. Its output and status go to its log; command_runs
        keeps (seconds, status, wall seconds), the status a number, or
        'stopped' or 'not started'."""
        game_time = scripts[0] if scripts and scripts[0] is not None else None
        argv = list(self.command) + [str(pid), "%.3f" % seconds, str(len(self.samples)),
                                     "-" if game_time is None else str(game_time)]
        t = time.monotonic()
        with open(self.command_log, "a") as log:
            log.write("== sample %d at %.3f s: %s\n" % (len(self.samples), seconds, " ".join(argv)))
            log.flush()
            try:
                status = subprocess.run(argv, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                        timeout=SAMPLE_COMMAND_SECONDS).returncode
            except subprocess.TimeoutExpired:
                status = "stopped"
            except OSError as e:
                status = "not started"
                log.write("not started: %s\n" % e)
            log.write("== status %s, %.2f s\n" % (status, time.monotonic() - t))
        self.command_runs.append((seconds, status, time.monotonic() - t))

    def module_view(self, pid, seconds, sample):
        """The SampleView a --sample-module function gets: the newest
        sample's reads when sample is true, or none of them (begin and
        end); the streams' lines since the last view either way."""
        view = SampleView()
        view.link = OWN_NAMES
        view.words = list(self.module[2])
        view.folder = Path(self.module_log).parent if self.module_log is not None else None
        view.sampler, view.pid, view.seconds = self, pid, seconds
        view.number = len(self.samples) if sample else 0
        view.say = self.module_say
        view.watch = lambda *specs: self.add_watches(specs, seconds)
        view.scripts, view.threads, view.picture = None, [], None
        view.reads, view.texts, view.labels = {}, {}, {}
        if sample and self.samples:
            row = self.samples[-1]
            view.threads, view.scripts, view.picture = list(row[1]), row[2], row[3]
            if self.watches and self.watched and self.watched[-1][0] == row[0]:
                for w, v in zip(self.watches, self.watched[-1][1]):
                    view.reads[w[0]] = v
                    view.texts[w[0]] = watch_text(v, w[3])
                    m = WATCH_LABEL_RE.match(w[0].strip())
                    if m:
                        view.labels[m.group(1)] = v
        view.game_time = view.scripts[0] if view.scripts else None
        lines = []
        for i in (0, 1):
            st = self.streams[i] if self.streams else None
            n = len(st.chunks) if st is not None else 0
            lines.append([c.decode("latin-1").rstrip("\n") for c in st.chunks[self.streams_seen[i]:n]] if n else [])
            self.streams_seen[i] = n
        view.output, view.errors = lines
        view.streams = tuple(self.streams) if self.streams else ()
        return view

    def module_say(self, text):
        """A line of a --sample-module file's own in its log."""
        if self.module_log is not None:
            with open(self.module_log, "a") as log:
                log.write(str(text).rstrip("\n") + "\n")

    def run_module(self, which, pid, seconds):
        """--sample-module: the file's function which ('begin', 'sample' or
        'end') called with a SampleView; a file without begin or end is not
        called for it. A call that raises is counted and written to the log
        (the first SAMPLE_MODULE_KEPT whole, then one in
        SAMPLE_MODULE_EVERY); module_runs keeps (which, seconds, None or
        the error's last line, wall seconds)."""
        call = getattr(self.module[0], which, None)
        if call is None:
            return
        with self.module_lock:
            t, error = time.monotonic(), None
            try:
                call(self.module_view(pid, seconds, which == "sample"))
            except Exception:
                import traceback
                text = traceback.format_exc()
                error = text.strip().splitlines()[-1]
                self.module_raised += 1
                if self.module_raised <= SAMPLE_MODULE_KEPT or self.module_raised % SAMPLE_MODULE_EVERY == 0:
                    self.module_say("== %s at %.3f s raised (%d so far):\n%s" % (
                        which, seconds, self.module_raised, text))
            self.module_runs.append((which, seconds, error, time.monotonic() - t))

    def module_words(self):
        """run.txt's words for --sample-module's calls."""
        runs = [r for r in self.module_runs if r[0] == "sample"]
        others = [r[0] for r in self.module_runs if r[0] != "sample"]
        bad = [r for r in self.module_runs if r[2] is not None]
        return "the sample module (%s) called %d time%s%s, %s, the longest %.2f s (%s)" % (
            " ".join([str(self.module[1])] + list(self.module[2])), len(runs), "" if len(runs) == 1 else "s",
            " and for its %s" % " and ".join(others) if others else "",
            "no call raised" if not bad else "%d raised (the first, %s at %.1f s: %s)" % (
                len(bad), bad[0][0], bad[0][1], bad[0][2][:160]),
            max([r[3] for r in self.module_runs] or [0.0]), SAMPLE_MODULE_LOG)

    def command_words(self):
        """run.txt's words for --sample-command's calls."""
        runs = self.command_runs
        bad = [r for r in runs if r[1] != 0]
        return "the sample command (%s) called %d time%s, %s, the longest %.2f s (%s)" % (
            " ".join(self.command), len(runs), "" if len(runs) == 1 else "s",
            "each with status 0" if not bad else "%d not with status 0 (the first at %.1f s: %s)" % (
                len(bad), bad[0][0], bad[0][1]),
            max([r[2] for r in runs] or [0.0]), SAMPLE_COMMAND_LOG)


def watch_additions(sampler):
    """The watches a sampler was given while its run went: [(the seconds of
    the first sample that read them, or None when none did, how many)] in
    the order they came. Those in the run's first sample are not among
    them."""
    first = sampler.samples[0][0] if sampler.samples else None
    counts, known = [], 0
    for seconds, vals in sampler.watched:
        if len(vals) > known:
            if seconds != first:
                counts.append((seconds, len(vals) - known))
            known = len(vals)
    if sampler.samples and len(sampler.watches) > known:
        counts.append((None, len(sampler.watches) - known))
    return counts


def write_script_bodies(out, bodies, code, addrs):
    """script-bodies.txt: each body --script-body read (a ScriptBodies'
    rows), with the sample it was read at, the script's count, type, return
    type and root node, then its nodes (script_body_lines); and the indexes
    asked for that no sample read. Returns run.txt's words for it."""
    types = hs_type_names()

    def name_of(addr):
        fn = code.function(addr)
        return fn[1].split("(")[0].split()[-1] if fn else "?"
    asked = "every script" if bodies.wanted is None else \
        "script%s %s" % ("" if len(bodies.wanted) == 1 else "s", ", ".join(str(i) for i in bodies.wanted))
    read = sorted(set(r[3] for r in bodies.rows))
    never = [] if bodies.wanted is None else [i for i in bodies.wanted if i not in read]
    counts = sorted(bodies.counts)
    had = "%d" % counts[0] if len(counts) == 1 else "%d to %d" % (counts[0], counts[-1]) if counts else ""
    if bodies.reads:
        why = "the scenario had %s scripts" % had
    elif SCENARIO_GLOBAL not in (addrs or {}):
        why = "the image lacks %s, the scenario's global, or the script runtime's" % SCENARIO_GLOBAL
    else:
        why = "no sample found the scenario's scripts and the runtime's nodes set up"
    with open(out / "script-bodies.txt", "w") as f:
        f.write("The scripts' bodies (--script-body: %s), read from the scenario's script block at each sample as "
                "the runtime walks them, each under its index and its name as its record holds it (none for an "
                "empty one; a byte outside printable ASCII as \\xNN). A body is written when first read, again "
                "whenever it or its name reads otherwise, and "
                "every body again when the script block does (another map). One node a line, a call's arguments one step in below it: a call by its "
                "evaluator's name and function index, a script call by its index, a global by its index, a "
                "constant by its type (include/hs.h) and value; '...' where a limit (%d levels of calls, %d "
                "arguments a call, %d nodes a body) or an unreadable node cut it.\n" % (
                    asked, HS_BODY_DEPTH, HS_BODY_ARGUMENTS, HS_BODY_NODES))
        for seconds, gt, count, i, (stype, rtype, root, n, expr, name) in bodies.rows:
            f.write("\n== script %d of %d%s, read at %.2f s (game time %s): type %d, returns %s, root node 0x%08x, "
                    "%d nodes\n" % (i, count, ' named "%s"' % name if name else "", seconds,
                                    "unknown" if gt is None else gt, stype,
                                    types.get(rtype, "type %d" % rtype), root, n))
            f.write("\n".join(script_body_lines(expr, name_of, types)) + "\n")
        if never:
            f.write("\nNever read: script%s %s (%s)\n" % ("" if len(never) == 1 else "s",
                                                     ", ".join(str(i) for i in never), why))
    return "the scripts' bodies (script-bodies.txt, %s asked): %d bodies written, of %d script%s, read at %d samples%s%s" % (
        asked, len(bodies.rows), len(read), "" if len(read) == 1 else "s", bodies.reads,
        "; %s" % why if bodies.reads or not bodies.rows else "",
        "; never read: %s" % ", ".join(str(i) for i in never) if never else "")


def write_samples(out, sampler, where, game_code):
    """samples.tsv (one row a thread a sample), scripts.tsv (each script
    thread's changes) and the run.txt lines (the main thread's functions by
    share of samples, the game time's run and its steps back, the script
    threads, the pictures); returns (note, [run.txt rows])."""
    code = sampler.code
    if not sampler.samples:
        return "no sample taken", []
    named = {}

    def where_fast(addr):
        if addr not in named:
            fn = code.function(addr)
            named[addr] = "%s+0x%x (%s)" % (fn[1], addr - fn[0], fn[2] or getattr(
                sampler, "unowned", "the host's code")) if fn else where(addr)
        return named[addr]
    main_counts, inner_counts, nmain, running = collections.Counter(), collections.Counter(), 0, 0
    # a sampler that reads no thread's place (WindowsSampler with no request
    # answered): a row a sample
    threads = getattr(sampler, "threads", True)
    # a Windows run's requests for the threads' places (WindowsPlaceRequests)
    requests = getattr(sampler, "requests", None)
    with open(out / "samples.tsv", "w") as f:
        if threads:
            f.write("seconds\tthread\tdoing\tat\tcalls (innermost first; ? a return address that may be "
                    "stale)\tgame time\tpicture\n")
        else:
            f.write("seconds\tgame time\tpicture\n")
        for seconds, rows, scripts, picture in sampler.samples:
            if not threads:
                f.write("%.2f\t%s\t%s\n" % (seconds, "" if not scripts or scripts[0] is None else scripts[0],
                                             "%s %d" % (picture[0], picture[1]) if picture else ""))
                continue
            gtime = "" if not scripts or scripts[0] is None else str(scripts[0])
            pic = "%s %d" % (picture[0], picture[1]) if picture else ""
            if not rows and requests is not None:
                # a sample whose request the start-up did not answer: its
                # game time and picture on a row with no thread
                f.write("%.2f\t\tno thread's place (no request made, or none answered)\t\t\t%s\t%s\n" % (
                    seconds, gtime, pic))
            for tid, is_main, nr, sp, pc, chain in rows:
                # a Windows sample's row has words in the system call's place
                doing = nr if isinstance(nr, str) else "running" if nr is None else \
                    "running (stopped)" if nr == -1 else WAIT_WORDS.get(nr, "in system call %d" % nr)
                names = [where_fast(a - 1) + ("?" if how == "indirect" else "") for a, how in chain]
                f.write("%.2f\t%s%s\t%s\t%s\t%s\t%s\t%s\n" % (
                    seconds, "0x%08x" % tid if requests is not None else "%d" % tid, " (main)" if is_main else "",
                    doing, where_fast(pc) if pc is not None else "", " <- ".join(names),
                    gtime if is_main else "", pic if is_main else ""))
                if not is_main or pc is None:
                    continue
                nmain += 1
                running += nr in (None, -1, WINDOWS_IN_IMAGE)
                funcs = []
                for a in [pc + 1] + [a for a, how in chain if how != "indirect"]:
                    fn = code.function(a - 1)
                    if fn and fn not in funcs:
                        funcs.append(fn)
                for fn in funcs:
                    main_counts[fn[1]] += 1
                inner = next((fn[1] for fn in funcs if game_code(fn)), None)
                if inner:
                    inner_counts[inner] += 1
    lines = []
    held = getattr(sampler, "held", [])
    whose = {"main": "; the main thread's call chains alone (--sample-chains main)",
             "none": "; no call chains (--sample-chains none)"}.get(getattr(sampler, "chains", "all"), "")
    if requests is not None:
        # a Windows run that asked its start-up for the threads' places
        note = "%d samples every %g s (samples.tsv), read while the run went (it is never stopped from here, so " \
            "one sample's values are read a moment apart); %s: %s" % (
                len(sampler.samples), sampler.every,
                "the threads' places by the start-up on request, each thread held still in turn for its own read"
                if threads else "no thread's place is read", requests.words() + (whose if threads else ""))
    else:
        note = "%d samples every %g s (samples.tsv), the run stopped %d times to read them%s%s" % (
            len(sampler.samples), sampler.every, sampler.stops,
            " (%.2f s in all, half of the stops under %.0f ms, the longest %.0f ms)" % (
                sum(held), 1000 * sorted(held)[len(held) // 2], 1000 * max(held)) if held else "", whose) \
            if threads else \
            "%d samples every %g s (samples.tsv), read while the run went (it is never stopped, so one sample's " \
            "values are read a moment apart; no thread's place is read)" % (len(sampler.samples), sampler.every)
    if getattr(sampler, "command", None):
        note += "; " + sampler.command_words()
    if getattr(sampler, "module", None):
        note += "; " + sampler.module_words()
    if nmain:
        top = ", ".join("%s %d%%" % (n, 100 * c // nmain) for n, c in main_counts.most_common(12))
        inner = ", ".join("%s %d%%" % (n, 100 * c // nmain) for n, c in inner_counts.most_common(8))
        note += "; the main thread %s in %d of %d, its calls by share of samples: %s; the innermost game " \
            "function: %s" % (getattr(sampler, "ran_words", "ran"), running, nmain, top, inner or "none")
        lines.append(("samples", "main thread", top, "samples.tsv", ""))
        lines.append(("samples", "innermost game function", inner, "samples.tsv", ""))
    # the game time: a step back is the game restarting a level or reverting
    times = [(s, sc[0]) for s, rows, sc, pic in sampler.samples if sc and sc[0] is not None]
    if times:
        backs = [(times[i][0], times[i - 1][1], times[i][1]) for i in range(1, len(times))
                 if times[i][1] < times[i - 1][1]]
        tnote = "the game time %d to %d ticks from %.0f s to %.0f s%s" % (
            times[0][1], times[-1][1], times[0][0], times[-1][0],
            ", %d steps back (%s)" % (len(backs), ", ".join("at %.1f s from %d to %d" % b for b in backs[:6]) +
                                     (", ..." if len(backs) > 6 else "")) if backs else ", never back")
        note += "; " + tnote
        lines.append(("samples", "game time", tnote, "samples.tsv", ""))
    # the script threads: one row when a thread first shows, changes or goes
    srows, last = [], {}

    def expression_text(t):
        if t[0] == "call":
            fn = code.function(t[2]) if t[2] else None
            head = "%s (function %d)" % (fn[1].split("(")[0].split()[-1] if fn else "?", t[1])
        elif t[0] == "script":
            head = "script %d" % t[1]
        elif t[0] == "global":
            return "global %d" % t[1]
        elif t[0] == "value":
            return "0x%x" % t[2]
        else:
            return "..."
        return head + "[" + ", ".join(expression_text(a) for a in t[-1]) + "]" if t[-1] else head
    for seconds, rows, sc, pic in sampler.samples:
        if not sc:
            continue
        gt, threads = sc
        now = {}
        for idx, kind, script, sleep, flags, frames in threads:
            expr = expression_text(frames[0][3]) if frames and len(frames[0]) > 3 else ""
            fr = []
            for x in frames:
                if x[0] == "function":
                    fn = code.function(x[2]) if x[2] else None
                    fr.append("%s (function %d)" % (fn[1] if fn else "?", x[1]))
                elif x[0] == "script":
                    fr.append("script %d" % x[1])
                else:
                    fr.append("a value")
            key = (kind, script, sleep if sleep < 0 else "time", tuple(fr), expr)
            now[idx] = key
            if last.get(idx) != key:
                srows.append(("%.2f" % seconds, gt, "0x%08x" % idx, HS_THREAD_KINDS[kind] if kind < len(HS_THREAD_KINDS)
                              else str(kind), script, sleep_words(sleep, gt), " <- ".join(fr), expr))
        for idx in last:
            if idx not in now:
                srows.append(("%.2f" % seconds, gt, "0x%08x" % idx, "", "", "gone", "", ""))
        last = now
    if sampler.script_addrs:
        with open(out / "scripts.tsv", "w") as f:
            f.write("seconds\tgame time\tthread\tkind\tscript\tsleep\tevaluating (innermost first)\t"
                    "the innermost frame's expression (calls by evaluator, [arguments])\n")
            for r in srows:
                f.write("\t".join(str(x) for x in r) + "\n")
        live = [x for x in last.values()]
        snote = "the script threads (scripts.tsv): %d rows of changes, %d threads at the last sample" % (
            len(srows), len(live))
        note += "; " + snote
        lines.append(("samples", "script threads", snote, "scripts.tsv", ""))
    bodies = getattr(sampler, "bodies", None)
    if bodies is not None:
        bnote = write_script_bodies(out, bodies, code, sampler.script_addrs)
        note += "; " + bnote
        lines.append(("samples", "script bodies", bnote, "script-bodies.txt", ""))
    if sampler.watches or sampler.watch_bad:
        # the watched values: a row each time one changes
        changes = [0] * len(sampler.watches)
        with open(out / "watch.tsv", "w") as f:
            f.write("seconds\tgame time\t" + "\t".join(w[0] for w in sampler.watches) + "\n")
            prev, gtimes = None, dict((round(s, 3), sc[0]) for s, rows, sc, pic in sampler.samples if sc)
            for seconds, vals in sampler.watched:
                if vals != prev:
                    if prev is not None:
                        for i, (a, b) in enumerate(zip(prev, vals)):
                            changes[i] += a != b
                    gt = gtimes.get(round(seconds, 3))
                    # a sample from before a watch was added has no value of it
                    f.write("%.2f\t%s\t%s\n" % (seconds, "" if gt is None else gt, "\t".join(
                        [watch_text(v, w[3]) for v, w in zip(vals, sampler.watches)] +
                        [""] * (len(sampler.watches) - len(vals)))))
                    prev = vals
        why = getattr(sampler, "watch_why", {})
        added = watch_additions(sampler)
        wnote = "the watched values (watch.tsv): %s%s%s" % (", ".join(
            "%s changed %d times" % (w[0], c) for w, c in zip(sampler.watches, changes)),
            "; added while the run went: %s" % ", ".join(
                "%d watch%s %s" % (n, "" if n == 1 else "es", "after the last sample, never read" if s is None
                                   else "read from %.1f s" % s) for s, n in added) if added else "",
            "; not read: " + ", ".join("%s (%s)" % (b, why[b]) if b in why else b for b in sampler.watch_bad)
            if sampler.watch_bad else "")
        note += "; " + wnote
        lines.append(("samples", "watched", wnote, "watch.tsv", ""))
    pics = [(s, pic[0]) for s, rows, sc, pic in sampler.samples if pic]
    if pics:
        first, again = {}, []
        for s, crc in pics:
            if crc in first and (not again or again[-1][1] != crc):
                again.append((s, crc, first[crc]))
            first.setdefault(crc, s)
        pnote = "the pictures sampled: %d, %d distinct%s" % (
            len(pics), len(first), ", a picture seen again %d times (first at %.1f s, as at %.1f s)" % (
                len(again), again[0][0], again[0][2]) if again else "")
        note += "; " + pnote
        lines.append(("samples", "pictures", pnote, "samples.tsv", ""))
    return note, lines


class StreamLines(threading.Thread):
    """Reads a run's output stream line by line as it comes: its bytes, and
    (seconds, line) for each line that keep (a compiled pattern) matches.
    each: set before the start, called with every line's bytes as it comes
    (say_data_line); no argument, since a caller that loads link.py may
    wrap __init__ as it is."""

    each = None

    def __init__(self, stream, t0, keep=None):
        threading.Thread.__init__(self, daemon=True)
        self.stream, self.t0, self.keep = stream, t0, keep
        self.chunks, self.stamps = [], []

    def run(self):
        for line in iter(self.stream.readline, b""):
            self.chunks.append(line)
            if self.each is not None:
                self.each(line)
            if self.keep is not None:
                text = line.decode("latin-1").rstrip("\n")
                if self.keep.match(text):
                    self.stamps.append((time.monotonic() - self.t0, text))
        self.stream.close()

    def text(self):
        return b"".join(self.chunks)


def stream_readers(proc, t0):
    """The started readers of a run's standard output and error."""
    streams = (StreamLines(proc.stdout, t0), StreamLines(proc.stderr, t0, STAMPED_LINE_RE))
    streams[1].each = say_data_line
    for s in streams:
        s.start()
    return streams


# ------------------------------------------- a start with nothing changed

# What the last link of a tag left for the next start: the key of
# everything the image was made of (start_key), the files outside the tree
# that went into it, the image's own mark, and the report's words on the
# links. A player's start (--reuse --run) that finds all of it the same
# starts the image at once, and link.py's own steps (the objects held to
# their sources, the names, the report) go on beside the game. --relink
# links again all the same.
START_RECORD = "start.json"
# a start with any option but these goes the long way: the others look into
# the run or shape the image in ways the key does not hold
START_OPTIONS = ("tag", "jobs", "compiler", "target", "game_opt", "port_opt", "online_native", "no_loops", "short", "reuse",
                 "run", "port_root", "keep_run_files", "relink")
START_SHAPE = ("compiler", "target", "game_opt", "port_opt", "online_native")      # of those, what the image depends on
START_TOOLS = ("clang", "clang++", "g++", "objcopy", "nm", "readelf", "c++filt")   # and gnu_ld, llvm-undname
START_TEXTS = (".md", ".txt", ".pyc")                              # words for people, and Python's own copies


def start_key(asked, defaults, compile_cmd, root=None):
    """The digest of what a run image is made of: the compile command, the
    options that shape it, which files the tools are and what they read of
    the environment, and the name and mark (file_mark) of every file under
    src/, include/ and port/ but the texts for people. None for a link whose
    options are not a player's start (asked and defaults: the options by
    name)."""
    if any(name in defaults and value != defaults[name] for name, value in asked.items()
           if name not in START_OPTIONS) or \
            not asked.get("reuse") or asked.get("run") is None:
        return None
    root = Path(root) if root is not None else ROOT
    made_of = [json.dumps([list(compile_cmd), [asked.get(name) for name in START_SHAPE],
                           [os.environ.get(name) for name in COMPILER_SETTINGS]])]
    for tool in [shutil.which(name) for name in START_TOOLS] + [gnu_ld(), find_tool("llvm-undname")]:
        path = os.path.realpath(shutil.which(tool) or tool) if tool else ""
        made_of.append("%s\t%s\t%s" % (tool, path, file_mark(path)))
    for top in ("src", "include", "port"):
        for folder, folders, names in os.walk(root / top):
            folders[:] = sorted(f for f in folders if f != "__pycache__")
            for name in sorted(names):
                if os.path.splitext(name)[1] not in START_TEXTS:
                    path = os.path.join(folder, name)
                    made_of.append("%s\t%s" % (os.path.relpath(path, root), file_mark(path)))
    return hashlib.sha256("\n".join(made_of).encode("utf-8", "surrogateescape")).hexdigest()


def file_mark(path):
    """[size, change time, and the time the system itself noted the last
    change] of a file, in ns; None when there is none. A program can set a
    file's change time back, and a copy or an archive does; the system's own
    note it cannot."""
    try:
        s = os.stat(path)
    except OSError:
        return None
    return [s.st_size, s.st_mtime_ns, s.st_ctime_ns]


def write_start_record(out, key, image, **notes):
    """Writes the start's record, last of all and in one step: the image is
    on the disk before it, so neither a link that is cut off nor a power cut
    leaves a record of another program."""
    tools_state()                                 # the tools' marks from before the first compile (_READ)
    with open(image, "rb") as f:
        os.fsync(f.fileno())
    part = out / (START_RECORD + ".part")
    with open(part, "w") as f:
        f.write(json.dumps(dict(notes, key=key, image=file_mark(image), outside=[[p, _READ[p]] for p in tool_files()])) +
                "\n")
        f.flush()
        os.fsync(f.fileno())
    os.replace(part, out / START_RECORD)


TAG_LOCK = "in-use"             # the file in a tag's folder that a link.py holds locked while it works there
_TAG_HELD = []                  # its descriptor, which the game gets too: one that outlives link.py still plays from there


def hold_tag(out):
    """The tag's folder for this link.py alone (the system's advisory lock on
    a file in it, let go when the last program that has it open ends): its
    descriptor; None when another link.py has it; -1 on a host without such
    a lock."""
    try:
        import fcntl
    except ImportError:
        return -1
    fd = os.open(str(out / TAG_LOCK), os.O_RDWR | os.O_CREAT, 0o644)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError as e:
        os.close(fd)
        return None if e.errno in (errno.EWOULDBLOCK, errno.EACCES) else -1
    return fd


class EarlyRun(object):
    """A run image started before link.py's own steps: its process, its
    start, its folder, its drives (run_root's answer), its interrupt notes,
    the readers of its streams, and the record of the link that made it."""

    def __init__(self, args, out, image, kept):
        self.kept = kept
        self.rdir = out / "run"
        if self.rdir.exists():
            shutil.rmtree(self.rdir)
        self.rdir.mkdir()
        self.root = run_root(args.port_root, self.rdir)
        self.notes = InterruptNotes()
        try:
            self.proc = started_image([str(image)], self.rdir, dict(off_the_network(os.environ), HALO2_PORT_ROOT=str(self.root[0])))
        except BaseException:
            self.notes.close()
            raise
        self.t0 = time.monotonic()
        self.streams = stream_readers(self.proc, self.t0)

    def end(self):
        """Ends the program when link.py stops before it: as at the time
        limit, through exit, and killed if that takes too long."""
        if self.proc.poll() is not None:
            return
        self.proc.send_signal(TIME_SIGNAL)
        try:
            self.proc.wait(TIME_GRACE)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()


EARLY = []                      # this link's EarlyRun, for the end of link.py


def early_start(args, out, key):
    """The EarlyRun of the image the tag's last link left, or None when
    that is not made of what is here now (or does not start)."""
    image = out / "image-run.elf"
    try:
        kept = json.loads((out / START_RECORD).read_text())
        if key is None or kept["key"] != key or kept["image"] != file_mark(image) or not (out / "image.elf").exists() or \
                not kept["outside"] or any(mark is None or file_mark(path) != mark for path, mark in kept["outside"]):
            return None
        say("  nothing has changed since the last start: the program starts now")
        EARLY.append(EarlyRun(args, out, image, kept))
    except (OSError, ValueError, KeyError, TypeError):
        return None
    return EARLY[-1]


def time_end_note(ended, errs, where=None):
    """How a run stopped at the time limit ended after the signal
    (run_image's ended, the run's standard error errs), in words: through
    port/link/time_limit.c's exit (its status, how long after the signal,
    and what the standard error got after the exit began: the exit-time
    functions' words, and any the game's threads wrote meanwhile), at the
    handler with no exit-time function, or killed; a fault after the exit
    began (the run image's report of it, and the runtime's stack overflow
    line before it, where: names an address), or a signal that ended the
    run then with nothing written; None when the run did not
    reach the time limit."""
    if not ended:
        return None
    tl = TIME_LINE_RE.search(errs)
    after = [l for l in errs[tl.end():].splitlines() if l.strip() and not l.startswith("port link: ")] \
        if tl else []
    status = ended.get("status")
    if ended.get("killed") and ended.get("again"):
        return "a second Ctrl+C killed it %.1f s after the signal (%s)" % (
            ended["seconds"], "its exit had begun" if tl else "no exit had begun")
    if ended.get("killed"):
        return "it was still going %d s after the signal and was killed (%s)" % (
            TIME_GRACE, "its exit had begun: an exit-time function did not finish" if tl else "no exit had begun")
    if tl and status == TIME_STATUS:
        return "then it ended through exit with the exit-time functions (exit %d, %.1f s after the signal; " \
            "%s)" % (status, ended["seconds"], "the standard error got %d line%s after the exit began, the last: "
                     "%r" % (len(after), "" if len(after) == 1 else "s", after[-1][:160])
                     if after else "nothing on the standard error after the exit began")
    name = where or (lambda a: "0x%08x" % a)
    later = list(FAULT_RE.finditer(errs, tl.end())) if tl else []
    if later:
        # the exit-time functions run on time_limit.c's thread, which lets
        # the signals of its own faults in
        g = later[0]
        over = runtime_overflows(errs[tl.end():g.start()])
        return "its exit began, then a fault ended it: the run image reported signal %d in %s (address 0x%s)%s, " \
            "and it ended with exit %s %.1f s after the time limit's signal (run.log)" % (
                int(g.group(1), 16), name(int(g.group(2), 16)), g.group(3),
                "; the port runtime's line first: %s" % runtime_overflow_words(over[-1], where) if over else "",
                status, ended["seconds"])
    if tl and status is not None and status < 0:
        return "its exit began, then signal %d ended it %.1f s after the time limit's signal with nothing " \
            "written: no handler ran (a fault on a thread that blocks the signal, or a stack overflow on a " \
            "thread with no alternate signal stack)" % (-status, ended["seconds"])
    if tl:
        return "its exit began, then it ended with exit %s %.1f s after the signal (run.log)" % (
            status, ended["seconds"])
    if status == STOP_EXIT:
        return "then the handler ended it at once, with no exit-time function (exit %d: the image has no " \
            "port/link/time_limit.c, or its thread had not started)" % status
    return "then it ended with exit %s, %.1f s after the signal (run.log)" % (status, ended["seconds"])


def run_image(image, cwd, seconds, extra=(), env=None, threads=None, trace=None, progress=None, maps=None,
              sampler=None, stamps=None, counters=None, ended=None, notes=None, stack_limit=None, census=None,
              early=None):
    """Run a run image: (exit status, or None at the time limit; standard
    output; standard error). At the time limit the run gets TIME_SIGNAL,
    which the stand-ins' handler reports as it does a fault (where the run
    was, and its stack); port/link/time_limit.c then ends it through exit,
    and it is killed if it is still going TIME_GRACE seconds later.
    env: variables added to the run's environment. threads: a list that
    gets thread_snapshot's rows, read at the time limit before the signal.
    trace: a file for the file calls the run makes (--trace-files): the
    run goes under strace, which writes every open of a file (its path,
    flags and result, nothing the file holds) there; the signal and the
    snapshot then go to the image, strace's child. progress: a list for
    progress_fields's fields: it gets ProgressReader's rows (read while the
    run goes, the last just before the signal). maps: a list that gets the
    run's memory map (read_maps) as last read while it went, or at the time
    limit. A thread still running after SNAPSHOT_TRIES reads is read once
    more with the run stopped (stop_and_snapshot; not in a traced run, whose
    tracer would take the stop). sampler: a Sampler that samples the run
    while it goes (--sample). stamps: a list that gets (seconds, line) for
    each line of the standard error that STAMPED_LINE_RE matches, with the
    time it came (the output is then read as it comes). counters: the
    --count-calls counters' {"address", "count"}, read while the run goes
    (ProgressReader.read_counters fills in "counts" and "first"). ended: a
    dict that gets, for a run stopped at the time limit, how it ended after
    the signal: "status" (its exit status, None when it was killed),
    "seconds" (from the signal to its end) and "killed" (still going
    TIME_GRACE seconds after the signal, or at a second Ctrl+C, which also
    sets "again").
    Ctrl+C: the run is started with the terminal's interrupt ignored (an
    ignored signal stays ignored in the program it starts), so only link.py
    takes it; the run then ends as at the time limit, and ended gets
    "interrupted", the seconds the run had gone. While the run goes the
    interrupt is noted, never raised (notes: the caller's InterruptNotes,
    or one of this call's own), so one that comes at the moment the run
    ends by itself cannot lose the run's status: the run's own end is
    returned, ended stays empty, and the interrupt is left in the caller's
    notes (notes.take) or, with no notes of the caller's, raised as
    KeyboardInterrupt once the run's end is collected. Any other way out
    of here while the run goes kills it first, so no run is left behind.
    stack_limit: the run's soft stack limit in bytes (--stack-limit), set
    in the started process before it runs the image (no higher than the
    hard limit), so the C library reads it at its start as it would read
    the shell's; None leaves link.py's own. census: a dict that gets
    thread_census's result at the time limit, read with the threads before
    the signal (its "table": thread_table's, or None). early: the EarlyRun
    that started the image already; the limit counts from its start."""
    cmd = [str(image)] + list(extra)
    limit = None
    if stack_limit is not None:
        import resource
        hard = resource.getrlimit(resource.RLIMIT_STACK)[1]
        limit = (stack_limit if hard == resource.RLIM_INFINITY else min(stack_limit, hard), hard)

        def limit_stack():
            resource.setrlimit(resource.RLIMIT_STACK, limit)
    if trace:
        cmd = [find_tool("strace") or "strace", "-f", "-qq", "-e", "trace=" + ",".join(TRACE_CALLS),
               "-e", "signal=none", "-s", "4096", "-o", str(trace)] + cmd
    own = notes is None
    if own:
        notes = InterruptNotes()
    passed_on = False
    try:
        try:
            proc = early.proc if early is not None else \
                started_image(cmd, cwd, env, limit_stack if limit else None)
        except OSError as e:
            return None, "", str(e)
        finished = False
        try:
            result = run_image_wait(proc, seconds, threads, trace, progress, maps, sampler, stamps, counters,
                                    ended, notes, census, early)
            finished = True
        finally:
            if not finished and proc.poll() is None:
                kill_run(proc, trace)
                try:
                    proc.wait(5)
                except subprocess.TimeoutExpired:
                    pass
        # a Ctrl+C noted as the run ended by itself: the caller's to read
        # (notes.take), or, with no notes of the caller's, passed on below
        passed_on = own and bool(notes.take())
        return result
    finally:
        if own:
            notes.close()
            if passed_on:
                raise KeyboardInterrupt


def started_image(cmd, cwd, env, first=None):
    """The started process of a run image, which ignores the terminal's
    interrupt (run_image) and ends when link.py is gone (ends_with_link);
    first: called in it before the image."""
    held = hold_interrupt()
    env = dict(ENV, **(env or {}))
    try:
        return subprocess.Popen(cmd, cwd=str(cwd), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                env=env, stdin=subprocess.DEVNULL, preexec_fn=ends_with_link(env, first),
                                pass_fds=tuple(_TAG_HELD))
    finally:
        release_interrupt(held)


# prctl's option that names the signal a process gets when its parent ends
PR_SET_PDEATHSIG = 1


def ends_with_link(env, first):
    """What a run's program does before it starts (Popen's preexec_fn): it
    asks the system for TIME_SIGNAL, which ends it as its time limit does,
    for the moment link.py is gone; then FIRST. A link.py that is killed, by
    a test's own limit or by hand, would else leave a game behind that
    nobody sees and that runs for ever. A game in a window is left alone:
    there a closed terminal ends link.py and the game with one signal each,
    and a second one would stop the game before its save is written."""
    if env.get("HALO2_PORT_WINDOW", "0") not in ("", "0"):
        return first
    try:
        import ctypes
        prctl = ctypes.CDLL(None).prctl
    except (ImportError, OSError, AttributeError):
        return first
    link = os.getpid()

    def begin():
        prctl(PR_SET_PDEATHSIG, TIME_SIGNAL, 0, 0, 0)
        if os.getppid() != link:         # gone already
            os.kill(os.getpid(), signal.SIGKILL)
        if first:
            first()
    return begin


class InterruptNotes(object):
    """Ctrl+C noted, not raised, from here to close(): the terminal's
    interrupt only adds its time to .times. Python's own handler raises
    KeyboardInterrupt wherever the main thread is; raised just after a wait
    had collected a program's end, it loses the program's status (Python
    then reads 0), so a wait that must keep the status polls .times
    instead. Only Python's own handler is replaced, and only on the main
    thread (.noting says whether); any other handler, or an ignored
    interrupt, stays as it is."""

    def __init__(self):
        self.times = []
        self.taken = 0
        main = threading.current_thread() is threading.main_thread()
        self.before = signal.getsignal(signal.SIGINT) if main else None
        self.noting = self.before is signal.default_int_handler
        if self.noting:
            signal.signal(signal.SIGINT, self.note)

    def note(self, signum, frame):
        self.times.append(time.monotonic())

    def take(self):
        """The times of the interrupts noted since the last take."""
        new = self.times[self.taken:]
        self.taken += len(new)
        return new

    def close(self):
        if self.noting:
            self.noting = False
            signal.signal(signal.SIGINT, self.before)


def hold_interrupt():
    """Ctrl+C ignored until release_interrupt (only the main thread can
    change it): what release_interrupt needs, None when unchanged."""
    if threading.current_thread() is not threading.main_thread():
        return None
    before = signal.signal(signal.SIGINT, signal.SIG_IGN)
    return before if before is not None else signal.SIG_DFL


def release_interrupt(held):
    if held is not None:
        signal.signal(signal.SIGINT, held)


DEBUG_FILE_SUFFIX = ".debug"


def debug_bytes(image):
    """The bytes of an ELF file's debug information sections (.debug_*)."""
    p = run([find_tool("readelf") or "readelf", "-SW", os.path.relpath(image, ROOT)])
    return sum(int(m.group(1), 16) for m in re.finditer(
        r"^\s*\[\s*\d+\]\s+\.debug_\S+\s+\S+\s+[0-9a-f]+\s+[0-9a-f]+\s+([0-9a-f]+)", p.stdout, re.M))


def split_debug(image):
    """Move an image's debug information to a file of its own beside it
    (image-run.elf.debug), which the image names (a debug link), so a
    debugger started on the image finds it by itself. The port folders
    build their C files with -g, and that information was more than a
    quarter of the program (port/link/README.md, "The program's size and
    its start"). What is loaded, the symbol names and the build ID stay as
    they are. Returns the summary's words; an image without debug
    information, or one objcopy cannot split, stays as it was linked."""
    aside = image.with_name(image.name + DEBUG_FILE_SUFFIX)
    slim = image.with_name(image.name + ".slim")
    for old in (aside, slim):
        if old.exists():
            old.unlink()
    size = debug_bytes(image)
    if not size:
        return "no debug information"
    tool = find_tool("objcopy")
    if not tool:
        return "its debug information (%d bytes) stays in it: objcopy is not installed" % size
    name = lambda f: os.path.relpath(f, ROOT)
    for cmd in ([tool, "--only-keep-debug", name(image), name(aside)],
                [tool, "--strip-debug", "--add-gnu-debuglink=" + name(aside), name(image), name(slim)]):
        p = run(cmd)
        if p.returncode != 0:
            for f in (aside, slim):
                if f.exists():
                    f.unlink()
            return "its debug information (%d bytes) stays in it: objcopy: %s" % (
                size, (p.stderr.strip().splitlines() or ["exit %d" % p.returncode])[-1][-200:])
    before = image.stat().st_size
    slim.replace(image)
    return "%d bytes without its debug information, which is in %s (%d bytes less)" % (
        image.stat().st_size, aside.name, before - image.stat().st_size)


def run_children(pid):
    """The processes pid started (its main thread's children)."""
    try:
        return [int(k) for k in open("/proc/%d/task/%d/children" % (pid, pid)).read().split()]
    except (OSError, ValueError):
        return []


def kill_run(proc, traced):
    """Kill a run; under strace the image strace started first (the
    tracer's death would leave it running)."""
    if traced:
        for kid in run_children(proc.pid):
            try:
                os.kill(kid, signal.SIGKILL)
            except OSError:
                pass
    try:
        proc.kill()
    except OSError:
        pass


def run_image_wait(proc, seconds, threads, trace, progress, maps, sampler, stamps, counters, ended, notes=None,
                   census=None, early=None):
    """run_image's wait for its started run, and its end at the time limit
    or at Ctrl+C. The wait goes in steps of RUN_WAIT_STEP and reads notes
    (InterruptNotes) between them, so no interrupt is raised inside a wait:
    at the run's own end its status and output are whole whatever came at
    that moment, and a Ctrl+C noted then stays in notes for the caller.
    early: the EarlyRun, whose start the times count from and whose streams
    are read already."""
    t0 = early.t0 if early is not None else time.monotonic()
    if sampler is not None:
        sampler.last = t0           # the first sample one interval after the start
    streams = early.streams if early is not None else None
    if stamps is not None and streams is None:
        streams = stream_readers(proc, t0)
    if sampler is not None and getattr(sampler, "module", None):
        # --sample-module: the file sees the streams as they come, and its
        # begin is called before the reader that takes the samples starts
        sampler.streams = streams
        sampler.run_module("begin", proc.pid, 0.0)
    reader = None
    if (progress is not None and progress[0]) or maps is not None or sampler is not None or counters:
        reader = ProgressReader(proc, progress[0] if progress is not None else (), bool(trace), maps, sampler, t0,
                                counters)
        reader.start()

    def communicate(timeout):
        if streams is None:
            return proc.communicate(timeout=timeout)
        proc.wait(timeout=timeout)
        for s in streams:
            s.join(5)
        return streams[0].text(), streams[1].text()
    pressed = []                    # the times of the Ctrl+C that ended the last wait

    def wait(limit):
        """The run's output at its end; None at the limit (seconds; None:
        no limit) or at a noted Ctrl+C, whose times pressed then holds. The
        run's end comes first: a step that collects it returns it."""
        del pressed[:]
        until = None if limit is None else time.monotonic() + limit
        try:
            while True:
                step = RUN_WAIT_STEP if until is None else min(RUN_WAIT_STEP, until - time.monotonic())
                if step <= 0:
                    return None
                try:
                    return communicate(step)
                except subprocess.TimeoutExpired:
                    pass
                if notes is not None:
                    pressed.extend(notes.take())
                if pressed:
                    return None
        except KeyboardInterrupt:
            # a handler that is not the notes' raised it (the caller's own)
            pressed.append(time.monotonic())
            return None
    got = wait(seconds if early is None or seconds is None else max(RUN_WAIT_STEP, seconds - (time.monotonic() - t0)))
    timed_out = got is None
    if timed_out:
        if pressed and ended is not None:
            # Ctrl+C: the run (which ignores it) ends as at the time limit
            ended["interrupted"] = max(0.0, pressed[0] - t0)
        # a second Ctrl+C waits while the run is read and signalled
        held = hold_interrupt()
        try:
            if reader is not None:
                reader.done.set()
                reader.join(5)
            pid = proc.pid
            if trace:
                kids = run_children(pid)
                pid = kids[0] if kids else pid
            if threads is not None:
                # a thread that is running gives no registers: a main thread
                # caught between two waits is read again, up to SNAPSHOT_TRIES
                # times 20 ms apart, so a paced loop shows where it waits
                snap = []
                for _ in range(SNAPSHOT_TRIES):
                    snap = thread_snapshot(pid)
                    if not any(t[1] and t[2] is None for t in snap):
                        break
                    time.sleep(0.02)
                if not trace and any(t[2] is None for t in snap):
                    snap = stop_and_snapshot(pid, snap)
                threads.extend(snap)
            if census is not None:
                census.update(thread_census(pid, census.get("table")))
            if maps is not None:
                got_maps = read_maps(pid)
                if got_maps:
                    maps[:] = got_maps
            if pid != proc.pid:
                try:
                    os.kill(pid, TIME_SIGNAL)
                except OSError:
                    pass
            else:
                proc.send_signal(TIME_SIGNAL)
        finally:
            release_interrupt(held)
        t_signal = time.monotonic()
        got = wait(TIME_GRACE)
        if got is not None:
            if ended is not None:
                ended.update(status=proc.returncode, seconds=time.monotonic() - t_signal, killed=False)
        else:
            # still going TIME_GRACE seconds after the signal, or a second Ctrl+C
            again = bool(pressed)
            kill_run(proc, trace)
            got = communicate(None)
            if ended is not None:
                ended.update(status=None, seconds=time.monotonic() - t_signal, killed=True, again=again)
    outs, errs = got
    if reader is not None:
        reader.done.set()
        reader.join(5)
        if progress is not None:
            progress[1].extend(reader.rows)
    if streams is not None:
        stamps.extend(streams[1].stamps)
    if sampler is not None and getattr(sampler, "module", None):
        sampler.run_module("end", proc.pid, time.monotonic() - t0)
    return (None if timed_out else proc.returncode), outs.decode("latin-1"), errs.decode("latin-1")


# the system calls --trace-files records: the ones that open a file by name
TRACE_CALLS = ("open", "openat", "openat2", "creat")
TRACE_RE = re.compile(r'^(\d+)\s+(open|openat|openat2|creat)\((?:AT_FDCWD|-?\d+), "((?:[^"\\]|\\.)*)"'
                      r'(?:, ([A-Z_|0-9]+))?.*?\)\s+=\s+(-?\d+)(?: (E[A-Z]+))?')
TRACE_UNFINISHED_RE = re.compile(r'^(\d+)\s+(.*) <unfinished \.\.\.>$')
TRACE_RESUMED_RE = re.compile(r'^(\d+)\s+<\.\.\. \w+ resumed>(.*)$')


def drive_folders(proot):
    """{letter: host folder} for the run's console drives: the folder a
    HALO2_PORT_DRIVE_<LETTER> names, else <root>/<letter> (the platform
    runtime's paths)."""
    got = {}
    for i in range(26):
        letter = chr(ord("a") + i)
        named = os.environ.get("HALO2_PORT_DRIVE_" + letter.upper())
        got[letter] = os.path.realpath(named) if named else os.path.join(os.path.realpath(str(proot)), letter)
    return got


def traced_files(trace, proot):
    """The files a traced run opened (--trace-files), from strace's record
    of every open by name: [(drive, path in the drive's folder, opens,
    failed opens, opens for writing, first failure, bytes now, file,
    folder or missing)], in the
    order the run first opened each, for the paths in a console drive's
    folder (drive_folders); and the number of other host paths it opened
    (its libraries, /proc, devices). Only names, flags and results are
    read: nothing the files hold."""
    folders = sorted(drive_folders(proot).items(), key=lambda kv: -len(kv[1]))
    rows, order, other = {}, [], set()
    pending = {}
    try:
        lines = open(trace, errors="replace").read().splitlines()
    except OSError:
        return [], 0
    for line in lines:
        u = TRACE_UNFINISHED_RE.match(line)
        if u:
            pending[u.group(1)] = u.group(1) + " " + u.group(2)
            continue
        r = TRACE_RESUMED_RE.match(line)
        if r and r.group(1) in pending:
            line = pending.pop(r.group(1)) + r.group(2)
        m = TRACE_RE.match(line)
        if not m:
            continue
        path = m.group(3).encode("latin-1", "replace").decode("unicode_escape", "replace") \
            if "\\" in m.group(3) else m.group(3)
        full = os.path.normpath(os.path.join(ROOT, path)) if not path.startswith("/") else os.path.normpath(path)
        flags = m.group(4) or ""
        failed = int(m.group(5)) < 0
        drive = next((d for d, f in folders if full == f or full.startswith(f + os.sep)), None)
        if drive is None:
            other.add(full)
            continue
        rel = os.path.relpath(full, dict(folders)[drive])
        key = (drive, rel)
        if key not in rows:
            rows[key] = [0, 0, 0, ""]
            order.append(key)
        row = rows[key]
        row[0] += 1
        if failed:
            row[1] += 1
            row[3] = row[3] or (m.group(6) or "")
        if m.group(2) == "creat" or any(f in flags for f in ("O_WRONLY", "O_RDWR", "O_CREAT")):
            row[2] += 1
    got = []
    for key in order:
        drive, rel = key
        host = os.path.join(dict(folders)[drive], rel)
        try:
            size = os.stat(host).st_size
            kind = "folder" if os.path.isdir(host) else "file"
        except OSError:
            size, kind = -1, "missing"
        got.append((drive, rel) + tuple(rows[key]) + (size, kind))
    return got, len(other)


def files_summary(rows):
    """One line for run.txt from traced_files's rows: by drive, the files
    opened (and their bytes), the ones that failed to open, the ones opened
    for writing. A drive the user's own folder stands in for
    (HALO2_PORT_DRIVE_<LETTER>: the game's data) gets no byte total, so no
    summary or report quotes the sizes of the game's files."""
    by = collections.OrderedDict()
    for drive, rel, opens, failed, writes, why, size, kind in rows:
        b = by.setdefault(drive, [0, 0, 0, 0, 0])
        if failed < opens and kind == "folder":
            b[4] += 1
        elif failed < opens:
            b[0] += 1
            b[1] += max(size, 0)
        if failed:
            b[2] += 1
        if writes:
            b[3] += 1
    parts = []
    for drive, (n, size, failed, writes, folders) in by.items():
        parts.append("%s: %d file%s opened%s%s%s%s" % (
            drive, n, "" if n == 1 else "s",
            "" if os.environ.get("HALO2_PORT_DRIVE_" + drive.upper()) else
            " (%.1f KB)" % (size / 1e3) if size < 1e6 else " (%.1f MB)" % (size / 1e6) if size < 1e9
            else " (%.2f GB)" % (size / 1e9),
            ", %d folder%s listed" % (folders, "" if folders == 1 else "s") if folders else "",
            ", %d not found or refused" % failed if failed else "",
            ", %d for writing" % writes if writes else ""))
    return ", ".join(parts)


def drive_summary(proot):
    """What a run left in each console drive's folder under its root (the
    platform runtime's HALO2_PORT_ROOT/<letter>): files and nominal bytes,
    'empty' for a drive the game made but found nothing in (the game's own
    files, its maps on d:, are not part of the port), and a drive another
    folder stands in for (HALO2_PORT_DRIVE_<LETTER>) named as such."""
    parts = []
    try:
        letters = sorted(e.name for e in os.scandir(proot) if e.is_dir() and len(e.name) == 1)
    except OSError:
        return ""
    for letter in letters:
        if os.environ.get("HALO2_PORT_DRIVE_" + letter.upper()):
            parts.append("%s: HALO2_PORT_DRIVE_%s" % (letter, letter.upper()))
            continue
        count = size = 0
        for top, dirs, names in os.walk(os.path.join(proot, letter)):
            for n in names:
                try:
                    size += os.lstat(os.path.join(top, n)).st_size
                except OSError:
                    pass
                count += 1
        parts.append("%s: %s" % (letter, "empty" if not count else "%d file%s, %s nominal" % (
            count, "" if count == 1 else "s", "%.1f MB" % (size / 1e6) if size < 1e9 else "%.2f GB" % (size / 1e9))))
    return ", ".join(parts)


# The Windows run's streams as its run folder keeps them whole (windows/run/),
# each with its words in windows_log_cut's note
WINDOWS_RUN_STREAMS = (("the program's standard output", "run/stdout.txt"),
                       ("the program's standard error", "run/stderr.txt"),
                       ("Wine's own standard error", "run/wine-stderr.txt"))


def windows_log_cut(outs, errs, wine_errs=None):
    """windows/run.log's words for the streams longer than it keeps (the
    start-up's line for the main thread at its time limit may be in the
    part cut): each stream cut, its length, and the file in the run folder
    that keeps it whole; "" when every stream fits. windows/run.log's
    first line and run.txt's "log" row say it; the log's headings stay as
    they are (a harness reads the whole streams by them)."""
    cut = ["%s (%d characters, %d lines; the whole of it in windows/%s)" % (label, len(text), text.count("\n"), name)
           for (label, name), text in zip(WINDOWS_RUN_STREAMS, (outs, errs, wine_errs))
           if text is not None and len(text) > RUN_LOG_KEEP]
    return ("run.log keeps the last %d characters of each stream, so only the end of %s" % (
        RUN_LOG_KEEP, " and of ".join(cut))) if cut else ""


def windows_run_log(outs, errs, wine_errs=None):
    """windows/run.log's text after the run's line: the last RUN_LOG_KEEP
    characters of the program's standard output and standard error (and of
    Wine's own standard error after a desktop start) under plain '--- '
    headings, the form a harness reads the run folder's whole streams by
    (windows/run/stdout.txt, stderr.txt, wine-stderr.txt: the program's
    bytes as it wrote them, carriage returns kept). No stream is written a
    second time beside run.log."""
    tail = "\n--- Wine's own standard error\n%s\n" % log_tail(wine_errs) if wine_errs is not None else ""
    return "--- standard output\n%s\n--- standard error\n%s\n%s" % (log_tail(outs), log_tail(errs), tail)


def run_root(port_root, rdir):
    """The folder a run's console drives map to (the platform runtime's
    HALO2_PORT_ROOT): port_root (--port-root) or a fresh root/ in the run's
    own folder, made when it is not there; the names it held before the
    run (run_made_folders leaves those alone); and how the run's report
    names it (a --port-root folder outside the tree by the option alone).
    The Linux run and the Windows run both take it from here."""
    root = Path(port_root).resolve() if port_root else rdir / "root"
    root.mkdir(parents=True, exist_ok=True)
    shown = os.path.relpath(root, ROOT) if str(root).startswith(str(ROOT) + os.sep) else "--port-root"
    return root, set(os.listdir(root)), shown


def run_made_folders(proot, before):
    """The console drives' folders under a run's root that the run made
    (one letter, not there before it started, and not stood in for by a
    HALO2_PORT_DRIVE_<LETTER> folder): what --keep-run-files keeps and a
    run otherwise deletes once run.txt has their numbers. A folder that was
    there before (a --port-root the user named) is never touched."""
    try:
        now = sorted(e.name for e in os.scandir(proot) if e.is_dir() and len(e.name) == 1)
    except OSError:
        return []
    return [n for n in now if n not in before and not os.environ.get("HALO2_PORT_DRIVE_" + n.upper())]


def companion_file(frame_file):
    """The file the drawing layer writes its counts to beside the frame
    file: the same name with ".txt" added."""
    return Path(str(frame_file) + ".txt")


RUN_LOG_KEEP = 20000              # characters of each stream run.log keeps (the last ones)


def log_tail(text):
    """The part of a stream run.log keeps: its last RUN_LOG_KEEP characters,
    without the end of a character of several bytes that was cut in two (a
    stream here has one character a byte)."""
    if len(text) <= RUN_LOG_KEEP:
        return text
    at = len(text) - RUN_LOG_KEEP
    while at < len(text) - RUN_LOG_KEEP + 3 and "\x80" <= text[at] <= "\xbf":
        at += 1
    return text[at:]


def write_log(path, head, rest):
    """Writes a run's log: head, link.py's own words, in UTF-8 (a folder
    --port-root names may have letters of any alphabet), then rest, whose streams have one character a
    byte, as the bytes the run wrote."""
    Path(path).write_bytes(head.encode("utf-8", "surrogateescape") + rest.encode("latin-1", "backslashreplace"))


def write_run_log(out, head, outs, errs):
    """Writes run.log: head (a line saying what ran, where and how it
    ended), then the last RUN_LOG_KEEP characters of the run's standard
    output and of its standard error. A stream longer than that is also
    written whole, as run-stdout.txt or run-stderr.txt (the prints a scratch
    root adds to the game's code, a long trace), each byte as the run wrote
    it; one an earlier run of the tag left is deleted. Returns a note for
    the summary ("" when both streams fit in run.log)."""
    parts, note = keep_streams(out, (("standard output", "run-stdout.txt", outs),
                                     ("standard error", "run-stderr.txt", errs)))
    write_log(out / "run.log", head + "\n", "\n".join("# %s\n%s" % part for part in parts))
    return note


def keep_streams(out, streams):
    """A run's streams for its run.log (streams: [(label, the name of its
    whole file, text)]): [(heading, the part run.log keeps)] and a note for
    the summary ("" when every stream fits). A stream longer than
    RUN_LOG_KEEP is written whole beside run.log as out/NAME, each
    character as one byte (latin-1, as run.log), and run.log keeps its last
    RUN_LOG_KEEP characters under a heading that names the file ("its last
    N characters; the whole of it in NAME", the words a harness looks for);
    a shorter stream stays whole in run.log, and the file an earlier run
    left under its name is deleted. The Linux run's rule (write_run_log);
    the Windows run keeps its streams whole in its run folder instead
    (windows_run_log)."""
    whole, parts = [], []
    for label, name, text in streams:
        path = out / name
        if len(text) > RUN_LOG_KEEP:
            path.write_text(text, encoding="latin-1")
            whole.append("%s (%d lines)" % (name, text.count("\n")))
            parts.append(("%s (its last %d characters; the whole of it in %s)" % (label, RUN_LOG_KEEP, name),
                          log_tail(text)))
        else:
            if path.exists():
                path.unlink()
            parts.append((label, text))
    return parts, ("the whole of a stream longer than run.log keeps: " + ", ".join(whole)) if whole else ""


def remove_run_files(proot, before, extra=()):
    """Deletes what run_made_folders names and the files in extra (the
    frame file and its counts file): the cache partitions, saved games and
    preferences a run's start-up makes are about 1.5 GB nominal each run.
    Returns a note."""
    gone = []
    for n in run_made_folders(proot, before):
        shutil.rmtree(os.path.join(proot, n), ignore_errors=True)
        gone.append(n + ":")
    files = 0
    for p in extra:
        try:
            os.unlink(p)
            files += 1
        except OSError:
            pass
    if not gone and not files:
        return ""
    return "deleted after reading: %s%s" % (
        "the drive folder%s %s" % ("" if len(gone) == 1 else "s", ", ".join(gone)) if gone else "",
        "%sthe frame file" % (" and " if gone else "") if files else "")


PAD_LINE_RE = re.compile(r"^port link: pad: (.*)$", re.M)
# port/link/start.cpp's line at the end of a run: the port
# runtime's SSE fix-up's moves in the whole run and the places it made them
FIXUP_END_RE = re.compile(r"^port link: sse fix-up: (\d+) moves made unaligned in the run, at (\d+) places?$", re.M)
# port/link/data_folder.c's lines at the start: what is wrong
# with the folder of the game's data
DATA_LINE_RE = re.compile(r"^port link: game data: (.*)$", re.M)
DATA_LINE_START = b"port link: game data: "
# the port runtime's scripted gamepad (port/runtime/gamepad_script.c,
# HALO2_PORT_GAMEPAD_SCRIPT): each step it makes, as it writes it
RUNTIME_PAD_RE = re.compile(r"^port runtime: gamepad script: (.*)$", re.M)
# the lines of a run's standard error that run.txt gives with the second of
# the run they came in (the presses: what the game was given and when)
STAMPED_LINE_RE = re.compile(r"^port (?:link: pad|runtime: gamepad script): ")


def data_words(text):
    """What a run's program said of the game's data (port/link/data_folder.c),
    from its standard error (one character a byte: a folder's or a file's
    name is read as UTF-8 here): (the "data" rows of run.txt, the
    summary's words), ([], "") when it had nothing to say."""
    lines = [x.encode("latin-1", "replace").decode("utf-8", "replace") for x in DATA_LINE_RE.findall(text)]
    return [("data", "", x, "", "") for x in lines], \
        "the game's data: %s" % " ".join(lines) if lines else ""


def say_data_line(line):
    """A line of a run's standard error, its bytes: when it is one of the
    program's own on the game's data (port/link/data_folder.c), it is
    printed at once, as the program wrote it. The program writes them
    before the game starts, and the run's streams are only shown at its
    end: a player with a file missing would look at a black picture, with
    the reason in a log, until then."""
    if not line.startswith(DATA_LINE_START):
        return
    text = line.decode("utf-8", "replace").rstrip("\r\n")
    try:
        print(text)
    except UnicodeEncodeError:
        # a terminal without the letters of a folder's name
        print(text.encode("ascii", "backslashreplace").decode("ascii"))
    sys.stdout.flush()


class FileLines(object):
    """Calls each with every whole line's bytes that a file has got since
    the last call: a Windows run's standard error goes to a file, which
    windows_wait then reads as it grows. A last line without its end waits
    for it."""

    def __init__(self, path, each):
        self.path, self.each = path, each
        self.place, self.rest = 0, b""

    def __call__(self):
        try:
            with open(self.path, "rb") as f:
                f.seek(self.place)
                new = f.read()
        except OSError:
            return
        self.place += len(new)
        lines = (self.rest + new).split(b"\n")
        self.rest = lines.pop()
        for line in lines:
            self.each(line)


def pad_script(presses):
    """--press values (each BUTTON@SECONDS[/HOLD], or a comma list of them)
    as the scripted gamepad's script (port/link/pad.c reads it from
    HALO2_PORT_LINK_PAD)."""
    return ",".join(p.strip() for v in presses for p in v.split(",") if p.strip())


def runtime_pad_script(script):
    """pad_script's entries as a script for the port runtime's scripted
    gamepad (HALO2_PORT_GAMEPAD_SCRIPT): a line 'SECONDS press BUTTON HOLD'
    each; an entry it cannot read is passed on as written, for the runtime
    to report and leave out."""
    lines = ["# generated by port/link.py from --press (seconds after the game's input start-up)"]
    for e in script.split(","):
        m = re.match(r"^([\w-]+)@([0-9.]+)(?:/([0-9.]+))?$", e)
        lines.append("%s press %s %s" % (m.group(2), m.group(1), m.group(3) or "0.5") if m else e)
    return "\n".join(lines) + "\n"


def frame_numbers(path):
    """A frame file's numbers (the graphics device's 32-bit bitmap: a
    54-byte header, then the rows from the bottom up, four bytes a pixel in
    the frame buffer's order): (width, height, pixels not black, distinct
    colours), or None when there is no such picture."""
    try:
        data = Path(path).read_bytes()
    except OSError:
        return None
    if len(data) < 54 or data[:2] != b"BM":
        return None
    off, width, height, bits = struct.unpack_from("<I", data, 10)[0], struct.unpack_from(
        "<i", data, 18)[0], struct.unpack_from("<i", data, 22)[0], struct.unpack_from("<H", data, 28)[0]
    height = abs(height)
    if bits != 32 or width <= 0 or len(data) < off + width * height * 4:
        return None
    px = struct.unpack_from("<%dI" % (width * height), data, off)
    colours = set(p & 0xffffff for p in px)
    lit = sum(1 for p in px if p & 0xffffff)
    return width, height, lit, len(colours)


def asm_string(s):
    return s.replace("\\", "\\\\").replace('"', '\\"')


# The note every object of the link carries: its code needs no executable
# stack. GNU ld gives a program an executable stack when one object lacks
# the note, so the generated stand-ins carry it too.
STACK_NOTE = '\t.section\t.note.GNU-stack,"",@progbits\n'


def standins_text(functions, through=False, globals_=(), fills=None, names=None, words=STACK_WORDS):
    """stand-ins.s for [(mangled, demangled, group, bytes the callee pops or
    None, returns a float)]. A stand-in stops the run; in a run that goes
    through (--run-through), one whose argument bytes are known reports
    only its first call and returns zero (and 0.0 on the x87 stack for a
    float result), popping its arguments as its convention does. globals_
    [(mangled, bytes)] are the missing globals' zero-filled stand-ins;
    fills {mangled: argument places} the stand-in objects a returning
    stand-in stores through its pointer-to-pointer arguments
    (--fake-objects). names {mangled: link name} gives the labels of a
    renamed link (link_name_map); the messages keep the real names. words:
    how many of the interrupted stack's words a fault report lists."""
    fills = fills or {}
    names = names or {}
    regs_code, regs_data = registers_text()
    text = STANDINS_HEAD.replace("@EXIT@", str(STOP_EXIT)).replace("@WORDS@", str(int(words))).replace(
        "@FRAMES@", str(FRAME_LINKS)).replace("@SPAN@", str(FRAME_SPAN)).replace(
        "@REGS@", regs_code).replace("@REGDATA@", regs_data).replace(
        "@TIMESIG@", str(TIME_SIGNAL)).replace(
        "@INSTALL@", "".join(INSTALL_ONE.replace("@SIGNAL@", str(s)).replace(
            "@ACTION@", "port_link_time_action" if s == TIME_SIGNAL else "port_link_action")
            for s in FAULT_SIGNALS + (TIME_SIGNAL,)))
    body, data, flags = [], [], []
    for k, (n, d, g, pop, fret) in enumerate(functions):
        msg = "port link: missing %s: %s [%s]\n" % (g, d, n)
        ln = names.get(n, n)
        body.append('\t.globl\t"%s"\n\t.type\t"%s", @function\n"%s":\n' % (ln, ln, ln))
        if through and pop is not None and fills.get(n):
            body.append(fake_fill_text(fills[n]))
        body.append("\tmovl\t$.Lport_link_m%d, %%ecx\n\tmovl\t$%d, %%edx\n" % (k, len(msg.encode())))
        if through and pop is not None:
            body.append("\tcmpb\t$0, .Lport_link_f%d\n\tjne\t1f\n\tmovb\t$1, .Lport_link_f%d\n"
                        "\tcall\tport_link_note\n1:\txorl\t%%eax, %%eax\n\txorl\t%%edx, %%edx\n%s"
                        "\tret%s\n" % (k, k, "\tfldz\n" if fret else "", "\t$%d" % pop if pop else ""))
            flags.append(".Lport_link_f%d:\n\t.byte\t0\n" % k)
        else:
            body.append("\tjmp\tport_link_stop\n")
        data.append('.Lport_link_m%d:\n\t.ascii\t"%s\\n"\n' % (k, asm_string(msg[:-1])))
    return text + "\t.text\n" + "".join(body) + "\t.section .rodata\n" + "".join(data) + \
        ("\t.data\n" + "".join(flags) if flags else "") + \
        global_standins_text([(names.get(n, n), b) for n, b in globals_]) + \
        (FAKE_HEAD if through and any(fills.get(f[0]) and f[3] is not None for f in functions) else "") + \
        STACK_NOTE


ARG4_TYPES = {"bool", "char", "signed char", "unsigned char", "short", "unsigned short", "int",
              "unsigned int", "long", "unsigned long", "float", "wchar_t", "__wchar_t"}
ARG8_TYPES = {"double", "long double", "__int64", "unsigned __int64", "long long", "unsigned long long"}


def callee_pops(mangled, demangled, ms_names, cdecl_default):
    """(bytes a function's own return pops off the stack, whether it returns
    a float) for a missing function, from its name; (None, False) when the
    name does not tell (an argument or result passed by value whose size it
    does not give, or a Linux name under the fastcall default, which records
    no convention). Microsoft names record the convention; with a C call
    default (GCC: the probe defines the conventions away) every Linux name
    is a C call."""
    m = C_DECORATED_RE.match(mangled) if ms_names else None
    if m:
        n = int(mangled.rsplit("@", 1)[1])
        # a fast call's first two dword arguments travel in registers
        return (n if mangled.startswith("_") else max(0, n - 8)), False
    if not ms_names:
        return (0 if cdecl_default else None), False
    if not mangled.startswith("?"):
        return 0, False                     # an undecorated Microsoft C name is a C call
    sig = split_signature(demangled)
    if sig is None:
        return None, False
    head, params, const = sig
    conv = (re.findall(r"\b__(\w+call)\b", head) or ["cdecl"])[-1]
    ret = re.sub(r"^\s*(?:(?:public|private|protected):\s*)?(?:(?:virtual|static)\s+)?", "", head)
    ret = re.split(r"\s+__\w+call\b", ret)[0].strip()
    fret = ret in ("float", "double", "long double")
    if re.match(r"(struct|union|class)\s", ret) and "*" not in ret and "&" not in ret:
        return None, False                  # a result by value: its size decides how it returns
    if conv == "cdecl":
        return 0, fret
    sizes = []
    for a in ([] if params.strip() in ("", "void") else split_top(params)):
        a = a.strip()
        if "*" in a or "&" in a:
            sizes.append((4, False))
        elif re.sub(r"\bconst\b|\bvolatile\b", "", a).strip() in ARG4_TYPES or a.startswith("enum "):
            sizes.append((4, re.sub(r"\bconst\b", "", a).strip() == "float"))
        elif re.sub(r"\bconst\b", "", a).strip() in ARG8_TYPES:
            sizes.append((8, True))
        else:
            return None, fret               # a structure by value
    # a member function's object: in ECX for __thiscall, the first argument
    # for the others (on the stack for __stdcall, ECX for __fastcall)
    member = bool(re.match(r"\s*(public|private|protected):", head)) and \
        not re.search(r"\bstatic\b", head)
    if member and conv in ("stdcall", "fastcall"):
        sizes.insert(0, (4, False))
    if conv == "fastcall":
        regs, total = 0, 0
        for size, not_reg in sizes:
            if size == 4 and not not_reg and regs < 2:
                regs += 1
            else:
                total += size
        return total, fret
    return sum(sz for sz, _ in sizes), fret


_CONVENTIONS_KEPT = {}


def conventions_kept(compile_cmd):
    """Whether a compile command keeps Microsoft's calling conventions
    (clang reads the keywords, or the compiler layer maps them to the
    compiler's attributes) rather than defining them away, asked of the
    preprocessor with the command's own forced includes."""
    key = tuple(compile_cmd)
    if key not in _CONVENTIONS_KEPT:
        p = run(list(compile_cmd) + ["-E", "-P", "-x", "c++", "-"],
                input="port_link_conv __stdcall __fastcall port_link_conv\n")
        m = re.findall(r"port_link_conv(.*?)port_link_conv", p.stdout)
        _CONVENTIONS_KEPT[key] = p.returncode != 0 or not m or m[-1].strip() != ""
    return _CONVENTIONS_KEPT[key]


def cdecl_default_of(compile_cmd):
    """Whether every function a Linux name stands for is a C call: no
    other default convention, and the explicit ones defined away (a Linux
    name records no convention, so with them kept a name does not tell how
    its function returns)."""
    return not any("default-calling-conv" in c or c == "-mrtd" for c in compile_cmd) and \
        not conventions_kept(compile_cmd)


def called_names(objs, names):
    """The names among `names` that some object calls directly (a
    PC-relative relocation), read from the objects' relocations."""
    names = set(names)
    hit = set()
    for o in sorted(objs):
        p = run(["readelf", "-rW", str(o)])
        for line in p.stdout.splitlines():
            parts = line.split()
            if len(parts) >= 5 and parts[2] in ("R_386_PC32", "R_386_PLT32") and parts[4] in names:
                hit.add(parts[4])
    return hit


def exec_ranges(image):
    """[(first, end)] of the image's executable load segments."""
    p = run(["readelf", "-lW", str(image)])
    out = []
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 7 and parts[0] == "LOAD" and "E" in "".join(parts[6:-1]):
            try:
                out.append((int(parts[2], 16), int(parts[2], 16) + int(parts[5], 16)))
            except ValueError:
                pass
    return out


def text_symbols(image):
    """[(address, name)] of the image's code symbols (in an executable
    segment), by address."""
    p = run(["nm", "-n", "--defined-only", str(image)])
    ranges = exec_ranges(image)
    out = []
    for line in p.stdout.splitlines():
        parts = line.split(None, 2)
        if len(parts) == 3 and parts[1] in "TtWw":
            try:
                a = int(parts[0], 16)
            except ValueError:
                continue
            if not ranges or any(lo <= a < hi for lo, hi in ranges):
                out.append((a, parts[2]))
    return out


_SORTED_KEYS = {}


def sorted_keys(rows):
    """The first items of a list of rows sorted by them (symbols by
    address), made once for each list and kept with it: a run's thread
    snapshots and samples look up every word of every thread's stack, and a
    new list for each lookup made a run with many threads (a software
    Vulkan device's) take minutes to read."""
    hit = _SORTED_KEYS.get(id(rows))
    if hit is None or hit[0] is not rows or hit[1] != len(rows):
        hit = (rows, len(rows), [r[0] for r in rows])
        _SORTED_KEYS[id(rows)] = hit
    return hit[2]


def symbol_at(syms, addr):
    i = bisect.bisect_right(sorted_keys(syms), addr) - 1
    return (syms[i][1], addr - syms[i][0]) if i >= 0 else (None, 0)


# ------------------------------------------------- missing globals

# A global the image lacks gets a zero-filled stand-in in the run image, so
# a run that goes through reads zero where it would fault at address 0.
# Its size comes from its declaration: the compiler's sizeof, in a unit
# that includes a game file that uses it. An array declared without a
# bound gives only its element's size; then the stand-in covers the
# highest constant offset the objects use, and at least GLOBAL_FLOOR bytes.

GLOBAL_FLOOR = 4096
GLOBAL_ALIGN = 16

GLOBAL_UNIT_HEAD = """// generated by port/link.py: the sizes of the globals the image lacks,
// as %s declares them (the game file itself unchanged)
#include "%s"

"""


def data_offsets(objs, names):
    """{name: the largest constant offset an object adds to it}: a data
    reference's addend, read from the bytes an R_386_32 or R_386_GOTOFF
    relocation patches (REL sections) or from the entry (RELA), in 32-bit
    ELF objects. A reference through the global offset table, or with a
    computed index, gives no offset."""
    import struct
    names = set(names)
    best = {}
    for o in sorted(set(objs)):
        try:
            data = Path(o).read_bytes()
        except OSError:
            continue
        if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
            continue
        shoff = struct.unpack_from("<I", data, 0x20)[0]
        shentsize, shnum = struct.unpack_from("<HH", data, 0x2e)
        secs = [struct.unpack_from("<10I", data, shoff + i * shentsize) for i in range(shnum)]
        symnames = {}
        for s in secs:
            if s[1] not in (4, 9) or s[6] >= len(secs) or s[7] >= len(secs):
                continue                                    # SHT_RELA, SHT_REL
            symtab, target = secs[s[6]], secs[s[7]]
            if target[1] == 8 or symtab[6] >= len(secs):
                continue                                    # NOBITS: nothing to read
            strtab = secs[symtab[6]]
            esize = 12 if s[1] == 4 else 8
            for k in range(s[5] // esize):
                off, info = struct.unpack_from("<II", data, s[4] + esize * k)
                if info & 0xff not in (1, 9):
                    continue
                si = info >> 8
                key = (s[6], si)
                if key not in symnames:
                    st_name = struct.unpack_from("<I", data, symtab[4] + 16 * si)[0]
                    start = strtab[4] + st_name
                    symnames[key] = data[start:data.index(b"\0", start)].decode("latin-1")
                if symnames[key] not in names:
                    continue
                if s[1] == 4:
                    add = struct.unpack_from("<i", data, s[4] + esize * k + 8)[0]
                elif off + 4 <= target[5]:
                    add = struct.unpack_from("<i", data, target[4] + off)[0]
                else:
                    continue
                if 0 <= add < (1 << 24):
                    best[symnames[key]] = max(best.get(symnames[key], 0), add)
    return best


GLOBAL_TRIES = 4        # game files tried for one global's size, in order


def global_sizes(compile_cmd, out, items, jobs):
    """{mangled: (bytes, how, game file)} for [(mangled, qualified name,
    [game files that use it, best first])]: one unit per game file, which
    includes the file and declares a char array of sizeof each name (access
    checks off, so a private static member is measured too). A name sizeof
    refuses (an array declared without a bound) is measured by its element
    (sizeof(name[0])): how is 'element'. A name neither form measures in
    its first file (its type incomplete there) is tried in the next file
    that uses it, up to GLOBAL_TRIES files; one no file measures is left
    out. Units are globals/<file>.cpp (and .log, every attempt's errors)."""
    udir = out / "globals"
    if udir.exists():
        shutil.rmtree(udir)
    udir.mkdir(parents=True)
    quals = dict((m, q) for m, q, srcs in items)
    cands = dict((m, list(srcs)[:GLOBAL_TRIES]) for m, q, srcs in items)

    def one(job):
        src, names, k = job
        stem = stem_of(src) + ("" if k == 0 else ".%d" % (k + 1))
        unit = udir / (stem + ".cpp")
        obj = udir / (stem + ".o")
        forms = dict((m, "whole") for m in names)
        logs = []                                   # every attempt's errors (a later one may pass)
        for attempt in range(3):
            lines, at = [], {}
            head = GLOBAL_UNIT_HEAD % (src, str(ROOT / src))
            base = head.count("\n") + 1
            live = [m for m in names if forms[m]]
            for k, m in enumerate(live):
                expr = "(::%s)" % quals[m] if forms[m] == "whole" else "((::%s)[0])" % quals[m]
                lines.append('extern "C" { char port_link_size_%d[sizeof(%s)]; }  // %s' % (k, expr, m))
                at[base + k] = m
            if not live:
                break
            unit.write_text(head + "\n".join(lines) + "\n")
            p = run(compile_cmd + ["-fno-access-control", "-c", "-o", os.path.relpath(obj, ROOT),
                                   os.path.relpath(unit, ROOT)])
            logs.append("# attempt %d: %s\n%s" % (attempt + 1, "passed" if p.returncode == 0 else "failed",
                                                     p.stderr))
            (udir / (stem + ".log")).write_text("\n".join(logs))
            if p.returncode == 0:
                sizes = {}
                for name, t, size in read_symbols(obj):
                    if name.startswith("port_link_size_") and size:
                        m = live[int(name[len("port_link_size_"):])]
                        sizes[m] = (size, forms[m], src)
                return sizes
            bad = set()
            for e in ERROR_RE.finditer(p.stderr):
                if os.path.basename(e.group("file")) == unit.name and int(e.group("line")) in at:
                    bad.add(at[int(e.group("line"))])
            if not bad:
                break                               # an error outside the generated lines
            for m in bad:
                forms[m] = "element" if forms[m] == "whole" else None
        return {}

    sizes = {}
    for k in range(GLOBAL_TRIES):
        # each round, every name not yet measured goes to its next file (the
        # units of round k > 0 are globals/<file>.<k+1>.cpp)
        by_file = collections.defaultdict(list)
        for m in sorted(cands):
            if m not in sizes and len(cands[m]) > k:
                by_file[cands[m][k]].append(m)
        if not by_file:
            break
        with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex:
            for got in ex.map(one, [(f, ms, k) for f, ms in sorted(by_file.items())]):
                sizes.update(got)
    return sizes


# ------------------------------------------------- stand-in objects

# With --fake-objects, a stand-in that returns also stores, through each
# argument its declaration gives as a pointer to a writable pointer (T **,
# the way a creating call hands back its object), the address of a fresh
# zero-filled block of FAKE_BLOCK bytes from a FAKE_AREA area (the last
# block again once the area is used up). A caller that checks for the
# object then goes on, so the run reaches the calls that use it. The
# declaration is the one the game is compiled with (a port header first,
# then the game's own), never a list of library names.

FAKE_BLOCK = 4096
FAKE_AREA = 32 << 20

FAKE_HEAD = """# stand-in objects (--fake-objects): %%eax the argument, a pointer to the
# pointer that receives a fresh zero-filled block (nothing when it is null)
	.text
port_link_fake:
	testl	%%eax, %%eax
	jz	1f
	pushl	%%ecx
	movl	port_link_fake_next, %%ecx
	cmpl	$port_link_fake_end, %%ecx
	jb	2f
	movl	$port_link_fake_end - %d, %%ecx
	jmp	3f
2:	addl	$%d, port_link_fake_next
3:	movl	%%ecx, (%%eax)
	popl	%%ecx
1:	ret
	.data
	.p2align 2
port_link_fake_next:
	.long	port_link_fake_area
	.bss
	.p2align 12
port_link_fake_area:
	.zero	%d
port_link_fake_end:
""" % (FAKE_BLOCK, FAKE_BLOCK, FAKE_AREA)

_PORT_TYPEDEFS = None
TYPEDEF_LINE_RE = re.compile(r"\btypedef\s+([^;{}()]*?[\s*])(\w+)\s*;")
TYPEDEF_BODY_RE = re.compile(r"\btypedef\s+(enum|struct|union|class)\b[^;{}()]*\{[^{}]*(?:\{[^{}]*\}[^{}]*)*\}"
                             r"\s*(\w+)\s*;")
PARAM_SKIP_WORDS = {"const", "volatile", "struct", "class", "union", "enum", "register"}


def all_typedefs(index):
    """Plain typedefs of the game and the port's headers: name -> type text
    (the game's from the source index, the port's read here)."""
    global _PORT_TYPEDEFS
    if _PORT_TYPEDEFS is None:
        _PORT_TYPEDEFS = {}
        for pat in ("port/platform/*.h", "port/compat/*.h", "port/online/*.h", "port/runtime/*.h"):
            for h in sorted(glob.glob(str(ROOT / pat))):
                try:
                    text = strip_source(Path(h).read_text(errors="replace"))
                except OSError:
                    continue
                for m in TYPEDEF_LINE_RE.finditer(text):
                    _PORT_TYPEDEFS.setdefault(m.group(2), m.group(1).strip())
                for m in TYPEDEF_BODY_RE.finditer(text):
                    _PORT_TYPEDEFS.setdefault(m.group(2), m.group(1))
    merged = dict(_PORT_TYPEDEFS)
    if index is not None:
        merged.update((k, v) for k, v in index.typedefs.items() if not v.startswith("fn_"))
    return merged


def declared_params(index, ident):
    """The parameters (texts) of a function's first declaration, a port
    header's before the game's own; None when none is found."""
    sites = [(f, l) for f, l, w in index.decls.get(ident, ()) if w == "function declaration"]
    sites.sort(key=lambda s: (not s[0].startswith("port/"), s[0], s[1]))
    for f, l in sites:
        try:
            text = strip_source((ROOT / f).read_text(errors="replace"))
        except OSError:
            continue
        lines = text.split("\n")
        start = sum(len(x) + 1 for x in lines[:max(0, l - 1)])
        m = re.compile(r"\b%s\s*\(" % re.escape(ident)).search(text, start)
        if not m or text.count("\n", start, m.start()) > 3:
            continue
        depth, i = 0, m.end() - 1
        for j in range(i, min(len(text), i + 4000)):
            if text[j] == "(":
                depth += 1
            elif text[j] == ")":
                depth -= 1
                if depth == 0:
                    inner = text[i + 1:j].strip()
                    return [] if inner in ("", "void") else [p.strip() for p in split_top(inner)]
    return None


def param_shape(p, typedefs):
    """(bytes on the stack or None, can go in a register for a fast call,
    is a pointer to a writable pointer) for one parameter's text, its
    typedefs followed (at most 8 deep)."""
    if "(" in p:
        return 4, True, False                      # a pointer to a function
    p = re.sub(r"=.*$", "", p).strip()
    if p == "...":
        return None, False, False
    words = re.findall(r"[A-Za-z_]\w*|\*|&", p)
    idents = [w for w in words if w not in ("*", "&")]
    # the parameter's own name: a last identifier after the type
    if len(idents) >= 2 and words[-1] == idents[-1] and idents[-1] not in PARAM_SKIP_WORDS | \
            INT_WORDS | TYPE_WORDS:
        words = words[:-1]
    ref = "&" in words
    stars = words.count("*")
    base = [w for w in words if w not in ("*", "&") and w not in PARAM_SKIP_WORDS]
    struct_word = any(w in ("struct", "class", "union") for w in words)
    enum_word = "enum" in words
    for _ in range(8):
        if len(base) != 1 or base[0] in INT_WORDS or base[0] in TYPE_WORDS:
            break
        t = typedefs.get(base[0])
        if t is None:
            break
        tw = re.findall(r"[A-Za-z_]\w*|\*|&", t)
        stars += tw.count("*")
        ref = ref or "&" in tw
        struct_word = struct_word or any(w in ("struct", "class", "union") for w in tw)
        enum_word = enum_word or "enum" in tw
        base = [w for w in tw if w not in ("*", "&") and w not in PARAM_SKIP_WORDS]
    if stars or ref:
        return 4, True, stars >= 2 and not ref and not re.search(r"\*\s*const\s*\*", p)
    if enum_word and not struct_word:
        return 4, True, False
    if base == ["float"]:
        return 4, False, False
    if base in (["double"], ["long", "double"]) or (base and base[0] in ("__int64", "int64")) or \
            (base and all(w in INT_WORDS for w in base) and base.count("long") >= 2):
        return 8, False, False
    if base and all(w in INT_WORDS | {"bool", "wchar_t", "__wchar_t"} for w in base):
        return 4, True, False
    return None, False, False                      # by value, of a size not known here


def fake_object_slots(mangled, demangled, ms_names, index, typedefs, cdecl_default=False):
    """Where a missing function's pointer-to-writable-pointer arguments are
    at its entry: 'ecx', 'edx', or a stack offset (the return address at
    0); [] when it has none or their places are not certain. A Linux name
    records no convention: with a C call default (cdecl_default) it is a C
    call, but a class's function is left out (the name does not say
    whether it is static, so whether its object comes first)."""
    conv, member, params = None, False, None
    m = C_DECORATED_RE.match(mangled) if ms_names else None
    if mangled.startswith(("?", "_Z")):
        sig = split_signature(demangled)
        if sig is None:
            return []
        head, ptext, const = sig
        conv = (re.findall(r"\b__(\w+call)\b", head) or [None])[-1]
        if conv is None:
            if ms_names:
                conv = "cdecl"
            elif cdecl_default and "::" not in head:
                conv = "cdecl"
            else:
                return []
        member = bool(re.match(r"\s*(public|private|protected):", head)) and \
            not re.search(r"\bstatic\b", head)
        params = [] if ptext.strip() in ("", "void") else [p.strip() for p in split_top(ptext)]
        total = None
    else:
        ident = c_name(mangled)
        params = declared_params(index, ident)
        if params is None:
            return []
        if m:
            conv = "fastcall" if mangled.startswith("@") else "stdcall"
            total = int(mangled.rsplit("@", 1)[1])
        else:
            conv, total = "cdecl", None
    shapes = [param_shape(p, typedefs) for p in params]
    if member:
        shapes.insert(0, (4, True, False))
    if conv == "thiscall" and member:
        shapes[0] = ("ecx", True, False)
    off, regs, allbytes, certain = 4, (["ecx", "edx"] if conv == "fastcall" else []), 0, True
    out = []
    for size, reg_ok, writable in shapes:
        if size == "ecx":
            loc = "ecx"
        elif size is None:
            certain = False
            break                                  # later places are not certain
        elif regs and size == 4 and reg_ok:
            loc = regs.pop(0)
            allbytes += 4
        else:
            loc, off = off, off + size
            allbytes += size
        if writable:
            out.append(loc)
    if certain and total is not None and allbytes != total:
        return []                                  # the declaration and the name disagree
    return out


def fake_fill_text(slots):
    """The stand-in's stores for its pointer-to-pointer arguments."""
    body = []
    for loc in slots:
        body.append("\tmovl\t%s, %%eax\n\tcall\tport_link_fake\n" % (
            "%" + loc if isinstance(loc, str) else "%d(%%esp)" % loc))
    return "".join(body)


def text_declaration(rel, ident):
    """(line, text) of the first line of a file that declares ident as a
    variable (type words, the name, then ';', '[' or '='): a class's static
    member, which the source index does not record; (0, '') when none."""
    try:
        text = strip_source((ROOT / rel).read_text(errors="replace"))
    except OSError:
        return 0, ""
    m = re.compile(r"^[ \t]*(?:[A-Za-z_][\w:<>]*[\s*&]+)+%s\s*(?:\[[^\]]*\]\s*)*[;=]" %
                   re.escape(ident), re.M).search(text)
    if not m:
        return 0, ""
    return text.count("\n", 0, m.start()) + 1, re.sub(r"\s+", " ", m.group(0)).strip().rstrip(";=").strip()


LINK_NAME_CHARS = ".~#"


def link_name_map(tables):
    """({name: link name}, {link name: name}) for every name with '@' in
    the objects' symbol tables: '@' replaced by the first of
    LINK_NAME_CHARS that no name uses ({} when every one is used)."""
    names = set(n for syms in tables.values() for n, t, s in syms)
    ch = next((c for c in LINK_NAME_CHARS if not any(c in n for n in names)), None)
    if ch is None:
        return {}, {}
    fwd = dict((n, n.replace("@", ch)) for n in names if "@" in n)
    return fwd, dict((v, k) for k, v in fwd.items())


def rename_objects(objs, keys, tables, mapping, outdir, jobs, weaken=None, own_maps=None, aside=None, reuse=False):
    """Copies of the objects in outdir with their symbols renamed by
    mapping (objcopy --redefine-syms, one map per object), and with the
    definitions weaken names for an object made weak ({key: names}, objcopy
    --weaken-symbol: the game's definition of a name a port object replaces,
    port_replacements): ([paths], note). The tool is given such a name as it
    is after mapping and as it was before: one call renames and weakens, GNU's
    tool renames first and LLVM's last, and either ignores a name it does not
    find. own_maps ({key: {name:
    new name}}) renames names in that object only, after mapping: the game
    objects' C runtime calls (game_runtime_plan). aside ({key: names})
    makes an object's definitions of those names local to it (objcopy
    --localize-symbol, by both names for the same reason): a Microsoft-named definition
    that steps aside in a Linux-named link (linux_names). An object
    objcopy cannot copy is linked as it is. reuse (--reuse): a copy an
    earlier link left is kept when it was made from the same object (its
    path and time) with the same names; the others are deleted."""
    tool = find_tool("objcopy") or "objcopy"
    weaken = weaken or {}
    own_maps = own_maps or {}
    aside = aside or {}
    if outdir.exists() and not reuse:
        shutil.rmtree(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    kept = []

    def plan(k):
        # (the copy's path or None, its map's text, the names made weak and
        # local, its record's text)
        src, key = objs[k], keys[k]
        names = set(n for n, t, s in tables.get(key, ()))
        each = dict((n, mapping[n]) for n in names if n in mapping)
        each.update((n, v) for n, v in own_maps.get(key, {}).items() if n in names)
        own = sorted(each)
        weak = sorted(set(n for m in weaken.get(key, ()) for n in (m, each.get(m, m))))
        local = sorted(set(n for m in aside.get(key, ()) for n in (m, each.get(m, m))))
        if not own and not weak and not local:
            return None, "", weak, local, ""
        renames = "".join("%s %s\n" % (n, each[n]) for n in own)
        return (outdir / ("%05d_%s" % (k, Path(src).name)), renames, weak, local,
                json.dumps([str(src), Path(src).stat().st_mtime_ns, renames, weak, local]))

    plans = [plan(k) for k in range(len(objs))]

    def keep(k):
        dst, renames, weak, local, made_by = plans[k]
        if dst is None:
            return objs[k], True
        try:
            if reuse and dst.exists() and (outdir / ("%05d.cmd" % k)).read_text() == made_by:
                kept.append(k)
                return dst, True
        except OSError:
            pass
        return None

    def copy(k):
        src = objs[k]
        dst, renames, weak, local, made_by = plans[k]
        record = outdir / ("%05d.cmd" % k)
        for old in (record, dst):
            old.unlink(missing_ok=True)
        cmd = [tool]
        if renames:
            mp = outdir / ("%05d.map" % k)
            mp.write_text(renames)
            cmd.append("--redefine-syms=" + os.path.relpath(mp, ROOT))
        cmd += ["--weaken-symbol=" + n for n in weak]
        cmd += ["--localize-symbol=" + n for n in local]
        p = run(cmd + [os.path.relpath(src, ROOT), os.path.relpath(dst, ROOT)])
        if p.returncode == 0 and dst.exists():
            record.write_text(made_by)
            return dst, True
        return src, False

    got = list(kept_or_built(range(len(objs)), keep, copy, jobs))
    if reuse:
        # what an earlier link of other objects left
        ours = set("%05d" % k for k, (g, ok) in enumerate(got) if ok and g != objs[k])
        for f in outdir.iterdir():
            if f.is_file() and re.split(r"[_.]", f.name, maxsplit=1)[0] not in ours:
                f.unlink()
    failed = sum(1 for _, ok in got if not ok)
    nweak = sum(len(v) for v in weaken.values())
    nown = len(set(n for m in own_maps.values() for n in m))
    naside = sum(len(v) for v in aside.values())
    return [g for g, _ in got], "%d names with '@' renamed%s%s%s in %d objects (link-objects/)%s%s" % (
        len(mapping), ", %d definitions a port object replaces made weak" % nweak if nweak else "",
        ", %d Microsoft-named definitions that step aside made local" % naside if naside else "",
        ", %d C runtime names renamed in the game's objects (runtime-calls.tsv)" % nown
        if nown else "",
        sum(1 for (g, ok), o in zip(got, objs) if ok and g != o),
        ", %d of them kept from an earlier build (--reuse)" % len(kept) if kept else "",
        "; %d objects objcopy could not copy, linked as they are" % failed if failed else "")


def global_standins_text(globals_):
    """The zero-filled stand-ins for [(mangled, bytes)], in .bss."""
    if not globals_:
        return ""
    body = ["\t.bss\n"]
    for n, size in globals_:
        body.append('\t.p2align\t%d\n\t.globl\t"%s"\n\t.type\t"%s", @object\n\t.size\t"%s", %d\n'
                    '"%s":\n\t.zero\t%d\n' % (GLOBAL_ALIGN.bit_length() - 1, n, n, n, size, n, size))
    return "".join(body)


# ------------------------------------------------- inline-only functions

# A function written inline in its own file (inline, __inline,
# __forceinline, or an earlier inline declaration) and called from other
# files has no out-of-line copy: no compiler emits an inline function its
# own file does not call, and the other files only declare it. The console
# build has the same gap (tools/game_build.py's second pass). The port
# leaves the game source as it is and compiles such a file through a
# generated unit instead: the file itself, included whole, and one
# function that takes the address of each name the link lacks, so the
# compiler emits a copy (shared, as every inline function's copy is) in
# that file's object. clang's -femit-all-decls emits most of them too, but
# not __forceinline ones, and it emits every header's inline functions in
# every object (measured in the README).

KEEP_HEAD = """// generated by port/link.py: %s compiled with out-of-line copies of
// the inline functions other files call (the game file itself unchanged)
%s#include "%s"

// the function that uses the inline functions, and the templates it passes
// their addresses to, are compiled unoptimised (and the function kept), so
// at any optimisation level the address-takes and calls stay real (no pass
// drops an argument the template does not read) and the compiler emits
// each function they name
#if defined(__clang__)
#define PORT_LINK_KEEP_RECEIVER __attribute__((__optnone__, __noinline__))
#define PORT_LINK_KEEP_FUNCTION __attribute__((__optnone__, __noinline__, __used__))
#elif defined(__GNUC__)
#define PORT_LINK_KEEP_RECEIVER __attribute__((__optimize__("O0"), __noinline__))
#define PORT_LINK_KEEP_FUNCTION __attribute__((__optimize__("O0"), __noinline__, __used__))
#else
#define PORT_LINK_KEEP_RECEIVER
#define PORT_LINK_KEEP_FUNCTION
#endif

template <class T> static PORT_LINK_KEEP_RECEIVER void port_link_keep_take(T) {}
struct port_link_keep_any
{
	template <class T> operator T &() const { return *(T *)0; }
};
"""

# The third form's first lines: a __forceinline function is inlined even
# at -O0 (clang keeps Microsoft's meaning), so a call never makes a copy;
# in this unit it is an ordinary inline function, which means the same.
KEEP_PLAIN_INLINE = "#undef __forceinline\n#define __forceinline inline\n"


def split_signature(d):
    """(head, parameters, trailing ' const') of a demangled function name,
    or None for data."""
    d = d.strip()
    tail = ""
    if d.endswith(" const"):
        d, tail = d[:-6], " const"
    if not d.endswith(")"):
        return None
    depth = 0
    for i in range(len(d) - 1, -1, -1):
        if d[i] == ")":
            depth += 1
        elif d[i] == "(":
            depth -= 1
            if depth == 0:
                return d[:i].rstrip(), d[i + 1:-1], tail
    return None


def keep_statement(k, mangled, demangled, q, form):
    """(template lines, statement) that make the compiler emit name q, or
    (None, why not). The forms: "plain" takes &q; "typed" (for an
    overloaded name) passes &q to a template whose parameter spells the
    parameters and the calling convention, so only the matching overload
    deduces its return type; "call" calls q directly with placeholder
    arguments (a virtual function's address in Microsoft's ABI is a thunk
    that calls through the table, so only a qualified call names the
    function itself) or, for a constructor, runs a new-expression. The
    statements are in a function nothing calls."""
    ident = q.split("::")[-1]
    scope = q.rsplit("::", 1)[0] if "::" in q else ""
    sig = split_signature(demangled)
    params = sig[1].strip() if sig else ""
    nparams = 0 if params in ("", "void") else len(split_top(params))
    if scope and ident == scope.split("::")[-1]:
        # a constructor: its address cannot be taken; a new-expression calls it
        if nparams:
            return None, "a constructor with parameters"
        return "", "(void)new %s;" % scope
    if scope and ident.startswith("~"):
        return "", "{ %s *port_link_keep_p = 0; port_link_keep_p->%s::%s(); }" % (scope, scope, ident)
    if form == "plain":
        return "", "port_link_keep_take(&%s);" % q
    if form == "call":
        args_text = ", ".join(["port_link_keep_any()"] * nparams)
        if scope and mangled.startswith("?") and re.match(r"\s*(public|private|protected):", sig[0] if sig else "") \
                and not re.search(r"\bstatic\b", sig[0]):
            return "", "((%s *)0)->%s(%s);" % (scope, q, args_text)
        return "", "%s(%s);" % (q, args_text)
    if not sig:
        return None, "not a function"
    head, params, const = sig
    head = head[:len(head) - len(q)] if head.endswith(q) else head
    conv = (re.findall(r"\b__\w+call\b", head) or [""])[-1]
    member = bool(scope) and bool(re.match(r"\s*(public|private|protected):", head)) and \
        not re.search(r"\bstatic\b", head)
    if scope and not mangled.startswith("?"):
        return None, "an Itanium member name (no typed form)"
    pointer = "(%s %s::*)" % (conv, scope) if member else "(%s *)" % conv
    tmpl = "template <class R> static PORT_LINK_KEEP_RECEIVER void port_link_keep_typed_%d(R %s(%s)%s) {}\n" % (
        k, pointer, params, const if member else "")
    return tmpl, "port_link_keep_typed_%d(&%s);" % (k, q)


def keep_unit_text(src, stem, entries, forms, plain_inline):
    """The generated unit for one game file: entries are (mangled,
    demangled, qualified name), forms the form for each."""
    tmpls, stmts, skipped = [], [], {}
    for k, (mangled, d, q) in enumerate(entries):
        tmpl, stmt = keep_statement(k, mangled, d, q, forms[mangled])
        if tmpl is None:
            skipped[mangled] = stmt
            continue
        if tmpl:
            tmpls.append(tmpl)
        stmts.append("\t" + stmt + "  // " + d.replace("\n", " "))
    text = KEEP_HEAD % (src, KEEP_PLAIN_INLINE if plain_inline else "", str(ROOT / src)) + \
        "".join(tmpls) + "\nPORT_LINK_KEEP_FUNCTION void port_link_keep_%s()\n{\n%s\n}\n" % (
            re.sub(r"\W", "_", stem), "\n".join(stmts))
    return text, skipped


def other_variant(name):
    """The other Itanium variant of a constructor's or destructor's name
    (complete-object C1/D1, base-object C2/D2), or None. With no virtual
    base the two are one function (linux_names bridges one to the other)."""
    for a, b in (("C1E", "C2E"), ("C2E", "C1E"), ("D1E", "D2E"), ("D2E", "D1E")):
        k = name.rfind(a)
        if name.startswith("_Z") and k > 0:
            return name[:k] + b + name[k + 3:]
    return None


def keep_inline(args, compile_cmd, out, built, index, jobs):
    """Recompile each built game file that defines a function the link
    lacks through a generated unit (keep/<file>.cpp) that makes its
    out-of-line copy; the unit's object replaces the file's when it
    defines every name the file's own object did. With --reuse a unit's
    object an earlier link of the tag left is kept by the Windows objects'
    rule (reusable): the same command and unit text, made of the same
    sources, headers and compilers. Returns the rows of keep.tsv, (file,
    symbol, mangled, status), and the symbol tables."""
    tables = dict(zip([r["file"] for r in built], symbols_of([ROOT / r["object"] for r in built], jobs)))
    defined, refs = set(), collections.defaultdict(set)
    for f, syms in tables.items():
        for name, t, size in syms:
            if t in STRONG_TYPES or t in WEAK_TYPES:
                defined.add(name)
            elif t in UNDEF_TYPES:
                refs[name].add(f)
    missing = sorted(n for n in refs if n not in defined)
    dem = demangle_all(missing)
    built_files = set(r["file"] for r in built)
    wanted = collections.defaultdict(list)     # game file -> [(mangled, demangled, q)]
    rows = []
    for n in missing:
        d = dem.get(n, n)
        if split_signature(d) is None or "`" in d:
            continue                           # data, or a compiler-made name
        q, ident, cls = name_parts(d, n)
        if cls:
            continue
        # a definition of this very name (a function's type field holds its
        # qualified name, so a member of the same plain name is not taken)
        defs = [x for x in index.defs.get(q, []) if x.kind == "function" and x.type == q and
                x.file in built_files and x.file.startswith("src/") and x.file.endswith(".cpp") and
                index.branch_at(x.file, x.line) not in (1, "never")]
        if not defs:
            continue
        # a definition other files can link to before a file-local one of
        # the same name in another file
        x = sorted(defs, key=lambda d: d.linkage == "internal")[0]
        if x.linkage == "internal":
            rows.append((x.file, d, n, "not kept: static in %s:%d" % (x.file, x.line)))
            continue
        wanted[x.file].append((n, d, q))
    if not wanted:
        return rows, tables
    kdir = out / "keep"
    kdir.mkdir(parents=True, exist_ok=True)
    by_file = dict((r["file"], r) for r in built)
    # the included file's __FILE__ as the file's own compile spells it
    # (clang writes a remapped path with the target's separator unless told
    # to keep the host's)
    kcmd = compile_cmd + ["-fmacro-prefix-map=%s/=" % ROOT] + \
        (["-fno-file-reproducible"] if "clang" in os.path.basename(compile_cmd[0]) else [])
    own = dict((f, set(name for name, t, size in syms if t in STRONG_TYPES or t in WEAK_TYPES))
               for f, syms in tables.items())
    # a constructor's other Itanium variant stands for it only where the
    # Linux-names bridge joins the two (not with --no-linux-names)
    variants = not getattr(args, "no_linux_names", False)
    reuse = bool(getattr(args, "reuse", False))
    tools_state(), headers_state()

    def one(src):
        entries = wanted[src]
        stem = stem_of(src)
        unit = kdir / (stem + ".cpp")
        obj = kdir / (stem + ".o")
        record = obj.with_suffix(".cmd")
        tries = []                              # (forms, plain_inline, syms, skipped, log, text, record)
        made = made_of(src)

        def attempt(forms, plain_inline):
            text, skipped = keep_unit_text(src, stem, entries, forms, plain_inline)
            unit.write_text(text)
            cmd = kcmd + ["-c", "-o", os.path.relpath(obj, ROOT), str(unit)]
            digest = hashlib.sha1(text.encode()).hexdigest()
            line = " ".join(cmd[:-1] + [os.path.relpath(unit, ROOT)]) + "\n"
            if reuse and reusable(obj, [(cmd, digest)], made, out) is not None:
                log, syms = line + "# kept from an earlier build (--reuse)\n", read_symbols(obj)
            else:
                record.unlink(missing_ok=True)
                p = run(cmd[:-1] + [os.path.relpath(unit, ROOT)])
                log = line + p.stderr
                syms = read_symbols(obj) if p.returncode == 0 else None
            if syms is not None:
                shutil.copy2(obj, kdir / ("%s.try%d.o" % (stem, len(tries))))
            tries.append((dict(forms), plain_inline, syms, skipped, log, text, reuse_record(cmd, out, "", digest, made)))
            return syms

        def emitted(syms):
            return set(name for name, t, size in syms if t in STRONG_TYPES or t in WEAK_TYPES)

        def got(syms):
            # a wanted constructor or destructor counts when its other
            # variant is emitted (clang emits the base-object one only) and
            # the Linux-names bridge will jump to it
            e = emitted(syms)
            return set(n for n, d, q in entries if n in e or (variants and other_variant(n) in e))

        forms = dict((n, "plain") for n, d, q in entries)
        syms = attempt(forms, False)
        if syms is None:
            forms = dict((n, "typed") for n, d, q in entries)
            syms = attempt(forms, False)
        missing_now = [n for n, d, q in entries if syms is None or n not in got(syms)]
        local = set(name for name, t, size in (syms or ()) if t in "tdbr")
        retry = [n for n in missing_now if n not in local]
        if retry:
            forms3 = dict(forms)
            for n in retry:
                forms3[n] = "call"
            syms3 = attempt(forms3, True)
            if syms3 is not None and (syms is None or len(got(syms3)) > len(got(syms))):
                syms = syms3
        best = None
        for i, t in enumerate(tries):
            if t[2] is not None and t[2] is syms:
                best = i
        (kdir / (stem + ".log")).write_text("\n".join(t[4] for t in tries))
        if best is None:
            f, ln, msg = first_error(tries[-1][4].split("\n", 1)[1])
            return src, None, [(src, d, n, "not kept: the unit does not compile (%s)" % msg)
                               for n, d, q in entries]
        forms, plain_inline, syms, skipped, log, text, built_by = tries[best]
        unit.write_text(text)
        record.unlink(missing_ok=True)
        shutil.copy2(kdir / ("%s.try%d.o" % (stem, best)), obj)
        write_record(record, built_by, src)
        for i in range(len(tries)):
            tp = kdir / ("%s.try%d.o" % (stem, i))
            if tp.exists():
                tp.unlink()
        now = emitted(syms)
        lost = sorted(own[src] - now)
        if lost:
            return src, None, [(src, d, n, "not kept: the unit's object lacks %d of the file's own "
                                "names (%s)" % (len(lost), lost[0])) for n, d, q in entries]
        out_rows = []
        for n, d, q in entries:
            if n in now or (variants and other_variant(n) in now):
                how = {"plain": "", "typed": " (typed form)", "call": " (direct call)"}[forms[n]]
                if n not in now:
                    how += " as its other variant %s (the Linux-names bridge jumps to it)" % other_variant(n)
                out_rows.append((src, d, n, "kept" + how + (", __forceinline as inline" if plain_inline else "")))
            elif n in skipped:
                out_rows.append((src, d, n, "not kept: " + skipped[n]))
            else:
                is_local = any(name == n for name, t, size in syms if t in "tdbr")
                out_rows.append((src, d, n, "not kept: " + (
                    "file-local (static) in its file" if is_local else "the unit does not emit it")))
        return src, syms, out_rows

    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex:
        for src, syms, out_rows in ex.map(one, sorted(wanted)):
            rows += out_rows
            if syms is not None:
                r = by_file[src]
                r["plain_object"] = r["object"]
                r["object"] = os.path.relpath(kdir / (stem_of(src) + ".o"), ROOT)
                r["kept"] = [x[2] for x in out_rows if x[3].startswith("kept")]
                tables[src] = syms
    return rows, tables


# ------------------------------------------------------------------ main

def game_command(args, probe):
    """The probe's syntax-only command for args' compiler and target with
    this run's choices applied (the game build, --define, --flag,
    --port-flags, --ms-native), and where its flags came from. The Windows
    image's game objects are built with the same call, the target changed."""
    syntax_cmd, flag_source = base_command(args, probe)
    if args.no_game_build:
        syntax_cmd = [c for c in syntax_cmd if c != "-DGAME_BUILD=1"]
        flag_source += ", without GAME_BUILD (the checker's build)"
    elif args.game_build:
        if "-DGAME_BUILD=1" not in syntax_cmd:
            syntax_cmd += ["-DGAME_BUILD=1"]
        flag_source += ", GAME_BUILD=1"
    elif "-DGAME_BUILD=1" in syntax_cmd:
        flag_source += ", GAME_BUILD=1 (the probe's default)"
    if getattr(args, "game_opt", None):
        added = ["-O" + args.game_opt] + GAME_OPT_FLAGS[args.compiler]
        syntax_cmd += added
        flag_source += ", optimised (--game-opt %s: %s)" % (args.game_opt, " ".join(added))
    syntax_cmd += ["-D" + d for d in args.define] + list(args.flag)
    if args.flag:
        flag_source += ", with " + " ".join(args.flag)
    if args.port_flags:
        added = [f for f in PORT_CODEGEN_FLAGS if f not in syntax_cmd]
        syntax_cmd += added
        if added:
            flag_source += ", with the port's code generation flags " + " ".join(added)
    if args.ms_native and args.compiler == "clang" and "msvc" in args.target:
        for i in range(len(syntax_cmd) - 1):
            if syntax_cmd[i] == "-include" and syntax_cmd[i + 1].endswith("msvc.h"):
                del syntax_cmd[i:i + 2]
                flag_source += ", without the forced msvc.h"
                break
    if args.define:
        flag_source += ", with " + " ".join("-D" + d for d in args.define)
    return syntax_cmd, flag_source


def object_flags(args, compile_cmd):
    """The flags this link adds to the probe's command (compile_cmd, without
    -fsyntax-only) for the objects only, not for the probe: GCC_OBJECT_FLAGS
    for a GCC link unless --gcc-probe-flags, each one the command does not
    have yet; none for clang, whose command has them."""
    if getattr(args, "compiler", None) != "gcc" or getattr(args, "gcc_probe_flags", False):
        return []
    return [f for f in GCC_OBJECT_FLAGS if f not in compile_cmd]


# ------------------------------------------------------------ the Windows image

# lld-link's flags for the port's Windows image. port/probe.py keeps the
# list (its WINDOWS_LINK_FLAGS), and the
# Windows mode reads it from there (windows_link_flags); this copy, made from
# port/README.md's "What a Windows build of the port needs", is used only by a tree whose probe has no list yet. The entry
# point's name comes from port/runtime/test.py (WINDOWS_ENTRY).
WINDOWS_LINK_FLAGS = ["/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/NODEFAULTLIB", "/SAFESEH:NO",
                      "/LARGEADDRESSAWARE", "/STACK:8388608", "/DEMANGLE:NO"]
# What the Windows mode takes from its owners, so that it follows them when
# they change: from port/probe.py the tools, the folder of DLLs, the import
# libraries, the compiler layer's command and the other port C files'
# command; from port/runtime/test.py the runtime's Windows files and
# command and the start-up's files and entry point.
WINDOWS_PROBE_NAMES = ("windows_tools", "windows_dll_dir", "windows_import_libraries",
                       "windows_decorated_libraries", "windows_runtime_command", "load_runtime_test",
                       "WINDOWS_PORT_CC", "WINDOWS_HOST_HEADERS", "WINDOWS_C_LIBRARIES")
WINDOWS_RUNTIME_NAMES = ("WINDOWS_RUNTIME", "WINDOWS_CC", "WINDOWS_START", "WINDOWS_START_LIBRARY",
                         "WINDOWS_ENTRY")
WINDOWS_BASE = 0x400000            # the image base the linker gives a 32-bit program (the map's addresses)
WINDOWS_TIME_STATUS = 5            # the start-up's exit status when HALO2_PORT_WINDOWS_SECONDS ends a run
WINDOWS_CRASH_STATUS = 3           # and its crash report's
WINDOWS_GLOBAL_FLOOR = 65536       # a missing global whose size no Linux object gives
WINDOWS_DESKTOP_SIZE = "1920x1080"  # --windows-desktop's size when none is given
WINDOWS_DESKTOP_SIZE_RE = re.compile(r"^[1-9][0-9]{1,4}x[1-9][0-9]{1,4}$")
WINDOWS_DESKTOP_GRACE = 300        # seconds a desktop run's status is waited for past its time limit
WINDOWS_DESKTOP_STATUS_RE = re.compile(r"status (-?\d+)")
# what a run on a desktop of its own must not see: a display to reach
WINDOWS_DESKTOP_UNSET = ("DISPLAY", "WAYLAND_DISPLAY")
WINDOWS_OBJECT_FOLDERS = ("obj", "port", "keep")   # what --reuse keeps of windows/ (the objects and their records)
# the run's settings that name a host file: the Windows program gets each
# one given as a host path as a path on Wine's drive Z: (windows_run_env),
# as it gets the HALO2_PORT_DRIVE_<LETTER> folders. HALO2_PORT_XBE names the
# player's executable, which the port's loader reads in place. The window's
# scripted keys and its library:
# a library named without a '/' (SDL2.dll, system) is left as it is. The
# window's state file, which the window writes at its first frame, and its
# key map file
WINDOWS_PATH_SETTINGS = ("HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_FRAME_FILE", "HALO2_PORT_XBE",
                         "HALO2_PORT_WINDOWS_PLACES_FILE", "HALO2_PORT_WINDOW_STATE_FILE",
                         "HALO2_PORT_WINDOW_MAP_FILE", "HALO2_PORT_WINDOW_KEY_SCRIPT",
                         "HALO2_PORT_WINDOW_LIBRARY")
WINDOWS_DRIVE_PREFIX = "HALO2_PORT_DRIVE_"
WINDOWS_FIND_EVERY = 0.5           # seconds between two searches for the Windows run's process
WINDOWS_MAP_SECTION_RE = re.compile(r"^[0-9a-f]{4}:[0-9a-f]{8}$")   # a map row's section:offset
# prctl's option that makes a process the parent of its orphaned
# descendants: the desktop start's processes are orphans (Wine starts each
# one a few processes down), and a host that limits tracing to descendants
# lets link.py read the run's memory only so (WindowsProgressReader)
PR_SET_CHILD_SUBREAPER = 36
COFF_I386 = 0x14c                  # a COFF object's machine field for 32-bit x86

# The stand-ins of a Windows run: a function says which name was called and
# from where, in the words the Linux stand-ins use, and ends the program
# with the same status. The text is written in pieces through the C
# library DLL's own low-level write and the process's own exit, with no
# formatted print: one of the two C library DLLs exports none under the
# plain name. (Both calls are ones the port's start-up makes too, so the
# import libraries of the link have them.)
WINDOWS_STANDINS_HEAD = r"""/* generated by port/link.py --windows-run: a stand-in for every name the
   Windows image lacks. A function writes its name and its caller's address
   and ends the program; a global is zero-filled. */
int __cdecl _write(int handle, const void *data, unsigned int size);
__declspec(dllimport) void __stdcall ExitProcess(unsigned int status);
extern char __ImageBase[];
static void port_link_say(const char *text)
{
	unsigned int length = 0;
	while (text[length])
		length++;
	_write(2, text, length);
}
static void port_link_say_hex(unsigned long value)
{
	char text[11];
	int i;
	text[0] = '0';
	text[1] = 'x';
	for (i = 0; i < 8; i++)
		text[2 + i] = "0123456789abcdef"[(value >> (28 - 4 * i)) & 15];
	text[10] = 0;
	port_link_say(text);
}
static void __cdecl port_link_missing(const char *group, const char *name, const char *mangled, void *caller)
{
	port_link_say("port link: missing ");
	port_link_say(group);
	port_link_say(": ");
	port_link_say(name);
	port_link_say(" [");
	port_link_say(mangled);
	port_link_say("]\nport link: called from ");
	port_link_say_hex((unsigned long)caller);
	port_link_say(" (image base ");
	port_link_say_hex((unsigned long)__ImageBase);
	port_link_say(")\n");
	ExitProcess(@EXIT@);
}
"""

WINDOWS_MISSING_RE = re.compile(r"port link: missing ([\w-]+): (.*) \[(.*)\]\nport link: called from "
                                r"0x([0-9a-f]{8}) \(image base 0x([0-9a-f]{8})\)")
WINDOWS_CRASH_RE = re.compile(r"port windows: crash: exception 0x([0-9a-f]+) at 0x([0-9a-f]+) \(image base "
                              r"0x([0-9a-f]+)\)(?:; (reading|writing) 0x([0-9a-f]+))?(?:; stack: ([0-9a-fx ]+))?")
# the exceptions the start-up's crash filter treats on their own
# (port/runtime/windows/start.c: an access violation's address read or
# written; a stack overflow, whose report a thread of its own writes, with
# status 3), in words for the crash's row
WINDOWS_EXCEPTION_WORDS = (("c0000005", "an access violation"), ("c00000fd", "a stack overflow"))


def windows_exception_words(code):
    """The words for a crash line's exception code (its hex digits, as
    WINDOWS_CRASH_RE gives them); "" for a code the start-up does not treat
    on its own."""
    try:
        return dict(WINDOWS_EXCEPTION_WORDS).get("%08x" % int(code, 16), "")
    except ValueError:
        return ""
# the Windows start-up's lines at its time limit (port/runtime/windows/
# start.c): the main thread's place with the callers it found on its stack;
# and every thread's place: a line before
# them (their count, the stack words each gives), a line a thread (its id,
# whether it is the main thread, its instruction and stack pointers, its
# stack's top and its words from the stack pointer up; or that it could not
# be opened or read), a line after them (the lines written), or a line that
# says they could not be listed or were not done in time.
# port/runtime/test.py's WINDOWS_THREAD_LINE is the start-up's own pattern.
WINDOWS_MAIN_PLACE_RE = re.compile(r"^port windows: the main thread at (?:0x([0-9a-f]{8}) \(image base "
                                   r"0x([0-9a-f]{8})\)(?:; stack: ((?:0x[0-9a-f]{8} ?)+))?|(an unknown place .*))$",
                                   re.M)
# the line before the places: when they are written (at the time limit; at
# a crash, "the crash"), their count and the stack words a thread
WINDOWS_PLACES_HEAD_RE = re.compile(r"^port windows: the threads at (the time limit|the crash): (\d+) .*?up to (\d+) "
                                    r"stack words each.*$", re.M)
WINDOWS_PLACES_END_RE = re.compile(r"^port windows: the threads' places end \(lines written: (\d+)\)$", re.M)
WINDOWS_PLACES_FAILED_RE = re.compile(r"^port windows: the threads' places(?::| were) .*$", re.M)
# a list's last line wherever it stands in a stream's raw bytes
WINDOWS_PLACES_LAST_RE = re.compile(r"port windows: the threads' places end \(lines written: \d+\)")
WINDOWS_PLACE_RE = re.compile(
    r"^port windows: thread 0x([0-9a-f]{8})( \(the main thread\))?(?: at 0x([0-9a-f]{8}) \(image base "
    r"0x([0-9a-f]{8})\); stack pointer 0x([0-9a-f]{8}), top (0x[0-9a-f]{8}|unknown)(?:; stack words:(?:((?: "
    r"0x[0-9a-f]{8})+)| none \(([^)]*)\)))?| (could not be opened \(.*\))| at (an unknown place \(.*\)))$", re.M)
WINDOWS_PLACE_FRAMES = 24           # the image's return addresses a thread's row gives, as the Linux run's
WINDOWS_STACK_WORDS_SETTING = "HALO2_PORT_WINDOWS_STACK_WORDS"   # the start-up's words a thread (at most 4,096)
# the threads' places on request: with
# WINDOWS_PLACES_FILE_SETTING naming a file, a thread of the start-up's own
# looks for that file; when it is there it writes every other thread's
# place in the time limit's lines, under a line of its own that counts the
# requests from 1, and removes the file. --sample asks so at each sample of
# a Windows run (WindowsPlaceRequests), which is how a sample there reads
# the threads' places with no process stopped from here. A request is
# waited for WINDOWS_REQUEST_WAIT seconds, and each one that gets no answer
# in time doubles the next one's wait, up to WINDOWS_REQUEST_LONGEST (a busy
# machine's start-up can take longer than the first wait); after
# WINDOWS_REQUEST_TRIES requests with no answer, not even a late one, no
# more are made (a start-up that reads no such setting).
WINDOWS_PLACES_FILE_SETTING = "HALO2_PORT_WINDOWS_PLACES_FILE"
WINDOWS_REQUEST_HEAD_RE = re.compile(r"^port windows: the threads at request (\d+): (\d+) .*?up to (\d+) stack words "
                                     r"each.*$", re.M)
WINDOWS_REQUEST_FAILED_RE = re.compile(r"^port windows: the threads on request: .*$", re.M)
WINDOWS_REQUEST_WAIT = 2.0
WINDOWS_REQUEST_LONGEST = 10.0
WINDOWS_REQUEST_TRIES = 3
WINDOWS_IN_IMAGE, WINDOWS_OUTSIDE = "in the image's code", "outside the image"
# the Windows image's objects that are not a game file's, by their names'
# first letters: the port's files, the start-up's, link.py's own
WINDOWS_PORT_OBJECTS = ("port__", "start_", "stand-ins", "work-call")
WINDOWS_MAPPED_SUFFIXES = (".dll", ".exe", ".drv", ".sys", ".ocx", ".cpl", ".acm", ".ax")   # a Windows module's file


def windows_request_lists(text, mark=None):
    """The lists of threads' places a Windows run wrote on request, and the
    text without them: ([{number, said (the count its first line gives),
    words (the stack words a thread), places (WINDOWS_PLACE_RE's matches),
    lines (the thread lines, in that form or not), ended (the count its
    last line gives, or None when the line is missing)}], the rest). A
    list runs from its first line to its "places end" line, or to the next
    list's first line (a request's, the time limit's or a crash's) when
    that comes first; only its own lines are taken out, so a line another
    thread wrote meanwhile stays in the rest, where the time limit's or a
    crash's list is then read alone. With mark (a function of a list's
    dict) the line it gives stands in the rest where the list began."""
    heads = list(WINDOWS_REQUEST_HEAD_RE.finditer(text))
    if not heads:
        return [], text
    starts = sorted([m.start() for m in heads] + [m.start() for m in WINDOWS_PLACES_HEAD_RE.finditer(text)])
    lists, cuts = [], []
    for h in heads:
        stop = next((a for a in starts if a > h.start()), len(text))
        e = WINDOWS_PLACES_END_RE.search(text, h.end(), stop)
        last = e.start() if e else stop
        own, at = [], h.end()
        while at < last:
            nl = text.find("\n", at, last)
            nl = last if nl < 0 else nl
            if text.startswith("port windows: thread ", at):
                own.append((at, nl))
            at = nl + 1
        places = [m for a, b in own for m in [WINDOWS_PLACE_RE.match(text, a, b)] if m]
        lists.append({"number": int(h.group(1)), "said": int(h.group(2)), "words": int(h.group(3)),
                      "places": places, "lines": len(own), "ended": int(e.group(1)) if e else None})
        cuts.append((h.start(), h.end(), mark(lists[-1]) if mark else None))
        cuts += [(a, b, None) for a, b in own + ([(e.start(), e.end())] if e else [])]
    rest, at = [], 0
    for a, b, line in sorted(cuts, key=lambda c: c[0]):
        rest.append(text[at:a])
        if line is not None:
            rest.append(line + "\n")
        at = b + 1 if text[b:b + 1] == "\n" else b
    rest.append(text[at:])
    return lists, "".join(rest)


def windows_thread_places(text, rows, keys, dem, code):
    """run.txt's rows and the summary's words for the threads' places the
    Windows start-up writes at its time limit (WINDOWS_PLACE_RE and the
    lines around it; at a crash too, its line before them saying "at the
    crash"), or, from a start-up that writes only the main
    thread's line, for that line: a 'thread' row a thread, as the Linux run
    writes its threads at its time limit (its id, '(main)' after the main
    thread's; where it was, by the image's map, or outside the image; the
    image's return addresses on its stack, innermost first: the stack words
    in the image's range, rebased from where Wine put it, that follow a
    call in the image's bytes (code: pe_reader's, or None to take every
    such word); its stack pointer, top and words), and a 'thread' row when
    the counts before, in and after the lines disagree or the places were
    not read. dem ({name: demangled}) gets the names used. ([], '') when
    the text has none of these lines."""
    def rebase(word, base):
        return word - base + WINDOWS_BASE if 0 <= word - base < 0x4000000 else None

    def callers(words, base):
        got = []
        for w in words:
            a = rebase(w, base)
            if a is not None and (code is None or follows_call(code(a - WINDOWS_BASE - 7, 7))):
                got.append(a)
        return got

    def demangle_at(addresses):
        want = set()
        for a in addresses:
            i = bisect.bisect_right(keys, a)
            if i > 0 and rows[i - 1][1] not in dem:
                want.add(rows[i - 1][1])
        if want:
            dem.update(demangle_all(sorted(want)))

    def name(addresses):
        demangle_at([a - 1 for a in addresses])
        out = []
        for a in addresses:
            w = windows_where(rows, keys, dem, a - 1)
            if not out or out[-1] != w:
                out.append(w)
        return out

    def place(pc, base):
        a = rebase(pc, base)
        if a is None:
            return "at 0x%08x (outside the image)" % pc
        demangle_at([a])
        return "at " + windows_where(rows, keys, dem, a)
    # the lists written on request (--sample's, WindowsPlaceRequests) are
    # not the run's end's: taken out first
    text = windows_request_lists(text)[1]
    places = list(WINDOWS_PLACE_RE.finditer(text))
    heads, ends = WINDOWS_PLACES_HEAD_RE.findall(text), WINDOWS_PLACES_END_RE.findall(text)
    failed = WINDOWS_PLACES_FAILED_RE.findall(text)
    lines = [l for l in text.split("\n") if l.startswith("port windows: thread ")]
    out, main_note, crashed_note = [], None, None
    # at a crash the first line is the thread that crashed, as the exception
    # left it
    at_crash = bool(heads) and heads[0][0] == "the crash"
    if places or heads or ends or failed or lines:
        for k, m in enumerate(places):
            tid, is_main = int(m.group(1), 16), bool(m.group(2))
            label = "0x%08x%s" % (tid, " (main)" if is_main else "")
            crashed = at_crash and k == 0
            if m.group(9) or m.group(10):
                out.append(("thread", label, m.group(9) or m.group(10), "",
                            "the thread that crashed" if crashed else ""))
                continue
            pc, base, sp = int(m.group(3), 16), int(m.group(4), 16), int(m.group(5), 16)
            words = [int(w, 16) for w in (m.group(7) or "").split()]
            frames = name(callers(words, base))
            where = place(pc, base)
            detail = "stack pointer 0x%08x, top %s; %s" % (
                sp, m.group(6), "%d stack words, %d of them the image's return addresses" % (
                    len(words), len(callers(words, base))) if m.group(7) else
                "no stack words (%s)" % m.group(8) if m.group(8) else "no stack words asked")
            if crashed:
                detail = "the thread that crashed, as the exception left it; " + detail
                crashed_note = "the thread that crashed (%s) %s%s" % (
                    "the main thread" if is_main else "0x%08x" % tid, where,
                    ", with the image's return addresses on its stack (innermost first): %s" %
                    " <- ".join(frames[:8]) if frames else "")
            out.append(("thread", label, where, " <- ".join(frames[:WINDOWS_PLACE_FRAMES]), detail))
            if is_main and not crashed:
                main_note = "the main thread %s%s" % (where, ", with the image's return addresses on its stack "
                                                       "(innermost first): %s" % " <- ".join(frames[:8])
                                                       if frames else "")
        said = int(heads[0][1]) if heads else None
        ended = int(ends[0]) if ends else None
        if len(heads) != 1 or len(ends) != 1 or said != len(lines) or ended != len(lines) or \
                len(places) != len(lines):
            out.append(("thread", "count", "%s said before them, %d lines (%d in their form), %s said after them" % (
                said if said is not None else "nothing", len(lines), len(places),
                ended if ended is not None else "nothing"), "", ""))
        for f in failed:
            out.append(("thread", "not read", f[len("port windows: "):], "", ""))
        note = "the threads' places at %s (windows/run.txt): %d threads%s%s%s%s" % (
            heads[0][0] if heads else "the time limit", len(places),
            ", up to %s stack words each" % heads[0][2] if heads else "",
            "; " + crashed_note if crashed_note else "",
            "; " + main_note if main_note else "", "; " + "; ".join(r[2] for r in out[-len(failed):])
            if failed else "")
        return out, note
    m = WINDOWS_MAIN_PLACE_RE.search(text)
    if not m:
        return [], ""
    if m.group(4):
        out.append(("thread", "main", m.group(4), "", "the main thread's line (no other thread's place)"))
        return out, "the main thread at the time limit: %s" % m.group(4)
    pc, base = int(m.group(1), 16), int(m.group(2), 16)
    where = place(pc, base)
    frames = name(callers([int(w, 16) for w in (m.group(3) or "").split()], base))
    out.append(("thread", "main", where, " <- ".join(frames[:WINDOWS_PLACE_FRAMES]),
                "the main thread's line (no other thread's place)"))
    return out, "the main thread at the time limit %s%s (the start-up gives no other thread's place)" % (
        where, ", the image's return addresses on its stack (innermost first): %s" % " <- ".join(frames[:8])
        if frames else "")


def windows_link_flags(probe):
    """(lld-link's flags, where they come from): port/probe.py's
    WINDOWS_LINK_FLAGS when it has the list, else this file's copy."""
    flags = getattr(probe, "WINDOWS_LINK_FLAGS", None)
    if isinstance(flags, (list, tuple)) and flags and all(isinstance(f, str) for f in flags):
        return list(flags), "port/probe.py's WINDOWS_LINK_FLAGS"
    return list(WINDOWS_LINK_FLAGS), "port/link.py's copy (the probe has no WINDOWS_LINK_FLAGS)"


def windows_owners(probe):
    """(port/runtime/test.py as a module, []) when this tree's probe and
    runtime test have everything the Windows mode takes from them, else
    (None, the names they lack)."""
    if probe is None:
        return None, ["port/probe.py"]
    lacking = ["port/probe.py's " + n for n in WINDOWS_PROBE_NAMES if not hasattr(probe, n)]
    rt = probe.load_runtime_test() if hasattr(probe, "load_runtime_test") else None
    lacking += ["port/runtime/test.py's " + n for n in WINDOWS_RUNTIME_NAMES if not hasattr(rt, n)]
    return (None if lacking else rt), lacking


# clang makes pow(2, x) a call of exp2 wherever it can see the 2, and
# msvcrt.dll has no exp2: one such line in one port file leaves the image for
# that C library a name short. With this flag
# a call of pow stays one, in every port C file of the Windows build.
WINDOWS_C_LIBRARY_FLAGS = ["-fno-builtin-pow"]


def windows_port_c_commands(args, probe, rt, layer_obj):
    """The Windows build's commands for the port's own C files,
    each with the port's floating point (with_host_fp: SSE2 unless the
    command names its own; --host-fp folder leaves each as its owner wrote
    it): {"layer": the compiler layer's whole command (the probe's
    windows_runtime_command, naming its source and layer_obj), "runtime":
    the runtime's Windows files and the start-up (port/runtime/test.py's
    WINDOWS_CC, warnings off), "port": every other port C file (the probe's
    WINDOWS_PORT_CC)}. The step adds --port-opt and --define where it uses
    them. The first two need the flags (clang's i686-pc-windows-msvc has no
    SSE unless asked); the third's
    files compile to the same instructions with or without the flags it
    lacks (-mfpmath=sse beside its -msse2). The runtime's and the others',
    which call the C library, also get WINDOWS_C_LIBRARY_FLAGS at their
    end, whatever --host-fp says: those are about which names the image
    needs, not about its arithmetic."""
    mode = getattr(args, "host_fp", "sse")
    layer = list(probe.windows_runtime_command(probe_namespace(args, probe), layer_obj))
    runtime = [f for f in rt.WINDOWS_CC if not f.startswith("-W")] + ["-w"]
    return {"layer": with_host_fp(layer, mode), "runtime": with_host_fp(runtime, mode) + WINDOWS_C_LIBRARY_FLAGS,
            "port": with_host_fp(list(probe.WINDOWS_PORT_CC), mode) + WINDOWS_C_LIBRARY_FLAGS}


def coff_lines(nm, objects, flags=(), step=200):
    """(object, nm's line) for the names of COFF objects: one nm (-A, the
    object's path in front of each line) reads step objects, as starting one
    for each takes far longer than the reading."""
    by_path = dict((str(o), o) for o in objects)
    paths = list(by_path)
    for i in range(0, len(paths), step):
        for line in run([nm, "-A"] + list(flags) + paths[i:i + step]).stdout.splitlines():
            path, colon, rest = line.partition(": ")
            while colon and path not in by_path:         # a folder's name with a colon in it
                more, colon, rest = rest.partition(": ")
                path += ": " + more
            if colon:
                yield by_path[path], rest


def coff_symbols_of(nm, objects):
    """{object: (the external names it defines, those it refers to)} for
    COFF objects."""
    got = dict((o, (set(), set())) for o in objects)
    for obj, line in coff_lines(nm, objects):
        parts = line.split(None, 2)
        if len(parts) == 3 and parts[1].isupper() and parts[1] != "U":
            got[obj][0].add(parts[2])
        elif len(parts) == 2 and parts[0] == "U":
            got[obj][1].add(parts[1])
    return got


def coff_symbols(nm, obj):
    """One COFF object's external names: (defined, undefined)."""
    return coff_symbols_of(nm, [obj])[obj]


def coff_undefined(nm, objects):
    """[(object, name)] for each name a COFF object of objects refers to and
    does not define."""
    got = []
    for obj, line in coff_lines(nm, objects, ["-u"]):
        parts = line.split()
        if len(parts) == 2 and parts[0] == "U":
            got.append((obj, parts[1]))
    return got


def windows_elf_name(name):
    """A COFF object's name as the port's ELF objects spell it: a C name
    loses the underscore a COFF object puts in front of it; a decorated
    name (_Name@N, @Name@N) and a C++ name are the same in both. An import
    reference (__imp_) is named by what it imports."""
    if name.startswith("__imp_"):
        name = name[len("__imp_"):]
    if name.startswith("_") and "@" not in name:
        return name[1:]
    return name


def windows_coff_name(name):
    """windows_elf_name the other way, for a variable: a C name with the
    underscore a COFF object puts in front of it."""
    return name if name.startswith("?") else "_" + name


def pe_reader(path, code_only=False):
    """A Windows image's bytes by relative address: a function (rva, n) ->
    the n bytes there as its file holds them (b"" where the file holds none:
    outside every section, or past a section's stored bytes), read through
    its section table; None when the file is not such an image. With
    code_only, the sections marked as code or executable alone (a call
    chain's return addresses lie nowhere else)."""
    try:
        data = Path(path).read_bytes()
        pe = struct.unpack_from("<I", data, 0x3c)[0]
        if data[:2] != b"MZ" or data[pe:pe + 4] != b"PE\0\0":
            return None
        count, optional = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
        first = pe + 24 + optional
        sections = [struct.unpack_from("<IIII", data, first + 40 * i + 8) for i in range(count)
                    if not code_only or struct.unpack_from("<I", data, first + 40 * i + 36)[0] & PE_CODE_FLAGS]
    except (OSError, struct.error):
        return None

    def read(rva, n):
        for vsize, va, raw_size, raw in sections:
            if va <= rva and rva + n <= va + raw_size:
                return data[raw + rva - va:raw + rva - va + n]
        return b""
    return read


# a section's flags that mark it as code: "contains code", "may be executed"
PE_CODE_FLAGS = 0x00000020 | 0x20000000


def follows_call(before):
    """Whether the bytes just before an address end in a 32-bit x86 call
    instruction (before: the 7 bytes there, the last the one just before
    it), so the address is a return address: a call to a relative address
    (E8 and 4 bytes), or through a register or memory (FF with the
    register field 2, in each of its operand forms, 2 to 7 bytes). Data or
    a stale word on a stack seldom does."""
    if len(before) != 7:
        return False
    if before[2] == 0xE8:
        return True
    for length in range(2, 8):
        at = 7 - length
        if before[at] != 0xFF:
            continue
        modrm = before[at + 1]
        mod, reg, rm = modrm >> 6, (modrm >> 3) & 7, modrm & 7
        if reg != 2:
            continue
        size = 2
        if mod != 3 and rm == 4:
            size += 1                                   # a SIB byte
            if mod == 0 and (before[at + 2] & 7) == 5:
                size += 4                               # [index*scale + disp32]
        if mod == 0 and rm == 5:
            size += 4                                   # [disp32]
        elif mod == 1:
            size += 1
        elif mod == 2:
            size += 4
        if size == length:
            return True
    return False


def windows_map(map_file):
    """lld-link's map: [(address, name)] sorted, and {name: the object or
    library that defines it}."""
    rows, owner = [], {}
    try:
        text = map_file.read_text(errors="replace")
    except OSError:
        return rows, owner
    for line in text.splitlines():
        parts = line.split()
        if len(parts) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", parts[0]) and \
                re.match(r"^[0-9a-f]{8,16}$", parts[2]):
            rows.append((int(parts[2], 16), parts[1]))
            owner.setdefault(parts[1], parts[-1])
    rows.sort()
    return rows, owner


def windows_where(rows, keys, dem, address):
    """An address of the Windows image by the map's name at or before it."""
    i = bisect.bisect_right(keys, address) - 1
    if i < 0 or address - rows[i][0] >= 0x100000:
        return "0x%08x (outside the image's names)" % address
    name = rows[i][1]
    return "%s+0x%x" % (dem.get(name, name), address - rows[i][0])


def windows_standins_text(functions, globals_):
    """The Windows run's stand-ins (C, built for the COFF target) for
    [(mangled, demangled, group)] and [(mangled, bytes)]."""
    text = [WINDOWS_STANDINS_HEAD.replace("@EXIT@", str(STOP_EXIT))]
    for i, (n, d, g) in enumerate(functions):
        text.append('__attribute__((noinline, used)) void port_link_standin_%d(void) __asm__("%s");' % (
            i, asm_string(n)))
        text.append('void port_link_standin_%d(void) { port_link_missing("%s", "%s", "%s", '
                    '__builtin_return_address(0)); }' % (i, g, asm_string(d), asm_string(n)))
    for i, (n, size) in enumerate(globals_):
        text.append('__attribute__((used, aligned(16))) char port_link_global_%d[%d] __asm__("%s");' % (
            i, size, asm_string(n)))
    return "\n".join(text) + "\n"


def windows_link(args, probe, out, built, tables, obj_src, port_objs, group_of):
    """--windows: the whole game linked as a Windows program, after the
    port's own link (whose keep units and groups it uses), following
    port/README.md's "What a Windows build of the port needs":

    - every built game file compiled with the probe's command for its msvc
      target (COFF; game_command with the target changed), and each keep
      unit (keep/*.cpp) compiled the same way in place of its file's object
      when it defines every name that object did;
    - the port's own code for Windows: the compiler layer's runtime (the
      probe's windows_runtime_command), the runtime's Windows files
      (port/runtime/test.py's WINDOWS_RUNTIME, built with its WINDOWS_CC),
      every other port C file with the probe's WINDOWS_PORT_CC, a second
      time over the runtime's stand-in headers (WINDOWS_HOST_HEADERS) when
      it lacks a C or POSIX header, and the port's C++ files as game
      objects; a file that builds neither way has no Windows build yet;
      the C commands with the port's floating point, SSE2 unless the
      owner's command names its own (--host-fp, windows_port_c_commands);
    - the port's Windows start-up (test.py's WINDOWS_START and the part for
      the C library DLL, WINDOWS_START_LIBRARY), the entry WINDOWS_ENTRY;
    - import libraries from the export lists of a folder of 32-bit Windows
      DLLs (the probe's windows_import_libraries and
      windows_decorated_libraries; only export tables are read);
    - lld-link with the probe's WINDOWS_LINK_FLAGS (windows_link_flags),
      the port's objects first, then the game's, then the start-up's two,
      then the libraries; missing names allowed and listed. A name one
      port file and one game file both define has one definition left in
      the link's copies of the objects, the same as in the Linux link
      (port/link/whole.py); any other pair is listed as a duplicate.

    It writes under out/windows/: image-<library>.exe and .map, link-
    <library>.log, undefined.tsv (every name an image lacks, grouped as the
    Linux link groups names: by where each is or is not defined),
    duplicates.tsv, port-files.tsv (how each port file was built for
    Windows, or why not), codegen-fail.txt, and with --windows-run the
    stand-ins, run.log and run.txt. Returns the summary's lines."""
    rt, lacking = windows_owners(probe)
    if rt is None:
        return ["windows link: not made: this tree lacks %s (the Windows recipe, port/README.md)"
                % ", ".join(lacking)]
    tools = probe.windows_tools()
    if not tools:
        return ["windows link: not made: it needs lld-link, llvm-readobj, llvm-dlltool and llvm-nm"]
    dll_dir = probe.windows_dll_dir(args)
    if not dll_dir:
        return ["windows link: not made: no folder of 32-bit Windows DLLs found (--windows-dlls DIR)"]
    t0 = time.monotonic()
    win = out / "windows"
    reuse = bool(getattr(args, "reuse", False))
    if win.exists():
        if reuse:
            # --reuse: the object folders stay (each object is held to the
            # record of its command beside it); everything else goes
            for p in win.iterdir():
                if p.is_dir() and not p.is_symlink() and p.name in WINDOWS_OBJECT_FOLDERS:
                    continue
                if p.is_dir() and not p.is_symlink():
                    shutil.rmtree(p)
                else:
                    p.unlink()
        else:
            shutil.rmtree(win)
    for d in WINDOWS_OBJECT_FOLDERS:
        (win / d).mkdir(parents=True, exist_ok=True)
    tools_state(), headers_state()
    reused = []                                  # the objects --reuse kept (one entry each)
    log = []

    def record(obj, cmd, made, source, kind="", digest="", own=True):
        write_record(obj.with_suffix(".cmd"), reuse_record(cmd, out, kind, digest, made), source, own)

    def forget(obj):
        for f in (obj, obj.with_suffix(".cmd")):
            if f.exists():
                f.unlink()

    def wrun(cmd, **kw):
        p = run([str(c) for c in cmd], **kw)
        log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
        return p

    # 1. the game's objects for the msvc target, and the keep units
    wargs = argparse.Namespace(**vars(args))
    wargs.target = "msvc"
    wsyntax, wsource = game_command(wargs, probe)
    wcompile = [c for c in wsyntax if c != "-fsyntax-only"]

    def game_places(r):
        obj = win / "obj" / (stem_of(r["file"]) + ".obj")
        return obj, wcompile + ["-c", "-o", str(obj), r["file"]]

    def game_keep(r):
        obj, cmd = game_places(r)
        if reuse and reusable(obj, [(cmd, "")], made_of(r["file"]), out) is not None:
            reused.append(obj)
            return r["file"], obj, ""
        return None

    def game_one(r):
        obj, cmd = game_places(r)
        failed_log = win / "obj" / (obj.stem + ".log")
        made = made_of(r["file"])
        obj.with_suffix(".cmd").unlink(missing_ok=True)
        p = run(cmd)
        if p.returncode != 0:
            forget(obj)
            failed_log.write_text(p.stderr)
            return r["file"], None, first_error(p.stderr)[2]
        if failed_log.exists():
            failed_log.unlink()
        record(obj, cmd, made, r["file"])
        return r["file"], obj, ""

    compiled = list(kept_or_built(built, game_keep, game_one, args.jobs))
    game_failed = [(f, why) for f, obj, why in compiled if obj is None]
    (win / "codegen-fail.txt").write_text("".join("%s\t%s\n" % x for x in game_failed))
    game_objects = [obj for f, obj, why in compiled if obj is not None]
    source_of = dict((obj.name, f) for f, obj, why in compiled if obj is not None)
    by_stem = dict((obj.stem, obj) for obj in game_objects)
    units = sorted((out / "keep").glob("*.cpp")) if (out / "keep").is_dir() else []
    kcmd = wcompile + ["-fmacro-prefix-map=%s/=" % ROOT, "-fno-file-reproducible"]

    def unit_places(unit):
        obj = win / "keep" / (unit.stem + ".obj")
        # a keep unit is written again by every link: it is held to its text
        return obj, kcmd + ["-c", "-o", str(obj), str(unit)], hashlib.sha1(unit.read_bytes()).hexdigest()

    def unit_keep(unit):
        obj, cmd, digest = unit_places(unit)
        if reuse and reusable(obj, [(cmd, digest)], made_of(unit, own=False), out) is not None:
            reused.append(obj)
            return obj, True
        return None

    def unit_one(unit):
        obj, cmd, digest = unit_places(unit)
        made = made_of(unit, own=False)
        obj.with_suffix(".cmd").unlink(missing_ok=True)
        if run(cmd).returncode:
            forget(obj)
            return obj, False
        record(obj, cmd, made, unit, digest=digest, own=False)
        return obj, True

    unit_objects = list(zip(units, kept_or_built(units, unit_keep, unit_one, args.jobs)))
    names = coff_symbols_of(tools["nm"], [o for unit, (obj, ok) in unit_objects if ok and unit.stem in by_stem
                                          for o in (obj, by_stem[unit.stem])])
    kept = []                                    # (the unit, its object or None, why not)
    for unit, (obj, ok) in unit_objects:
        if not ok or unit.stem not in by_stem:
            kept.append((unit, None, "no such game object" if ok else "does not compile"))
            continue
        lost = names[by_stem[unit.stem]][0] - names[obj][0]
        kept.append((unit, None if lost else obj, "lacks %d of its file's names" % len(lost) if lost else ""))
    for unit, obj, why in kept:
        if obj is not None:
            game_objects[game_objects.index(by_stem[unit.stem])] = obj
            source_of[obj.name] = source_of.get(by_stem[unit.stem].name, unit.stem)
    keep_refused = ["%s (%s)" % (unit.name, why) for unit, obj, why in kept if obj is None]

    # 2. the port's own code for Windows
    scratch = {}
    for pair in args.windows_source:
        port_file, _, other = pair.partition("=")
        if not other or not (ROOT / port_file).exists() or not os.path.exists(other):
            return ["windows link: not made: --windows-source wants PORTFILE=FILE, both existing (%s)" % pair]
        scratch[port_file] = other

    def source_args(src):
        # a scratch form keeps its folder's headers in reach of its quoted
        # includes (source_built)
        return ["-c", src] if src not in scratch else ["-iquote", os.path.dirname(src), "-c", scratch[src]]

    def port_c(cmd, src):
        cmd = with_port_opt(cmd, getattr(args, "port_opt", None)) + ["-D" + d for d in args.define]
        if args.online_native and src.startswith("port/online/"):
            cmd.append(ONLINE_NATIVE_DEFINE)
        return cmd

    def obj_of(src):
        return win / "port" / (port_object_stem(src) + ".obj")

    runtime_files = ["port/runtime/" + f for f in rt.WINDOWS_RUNTIME]
    compat = "port/compat/msvc_runtime.c"
    # the port's C commands, each with the port's floating point (--host-fp)
    wcc = windows_port_c_commands(wargs, probe, rt, obj_of(compat))
    jobs, no_build = [], {}                     # (source, object, command, kind); {source: why not}
    for pat in PORT_SOURCE_GLOBS:
        for h in sorted(glob.glob(str(ROOT / pat))):
            src = os.path.relpath(h, ROOT)
            if is_port_test(src) or any(j[0] == src for j in jobs):
                continue
            obj = obj_of(src)
            if src == compat:
                jobs.append((src, obj, list(wcc["layer"]), "the compiler layer"))
            elif src in runtime_files:
                jobs.append((src, obj, port_c(wcc["runtime"], src) + source_args(src) + ["-o", str(obj)],
                             "the runtime's Windows list"))
            elif src.startswith("port/runtime/"):
                no_build[src] = "a Linux backend (not in the runtime's Windows list)"
            elif src.endswith(".cpp"):
                cmd = wcompile + ([ONLINE_NATIVE_DEFINE] if args.online_native and src.startswith("port/online/")
                                  else []) + stand_in_defines(args, src)
                jobs.append((src, obj, cmd + source_args(src) + ["-o", str(obj)], "C++, as a game file"))
            else:
                jobs.append((src, obj, port_c(wcc["port"], src) + source_args(src) +
                             ["-o", str(obj)], "C, the compiler's own headers"))
    host_headers = probe.WINDOWS_HOST_HEADERS

    def port_retry(job):
        src, obj, cmd, kind = job
        if kind.startswith("C, ") and (ROOT / host_headers).is_dir():
            # a C or POSIX header: once more over the runtime's stand-in headers
            return port_c(wcc["port"], src) + ["-I" + host_headers] + source_args(src) + ["-o", str(obj)]
        return None

    def port_keep(job):
        src, obj, cmd, kind = job
        if reuse:
            retry = port_retry(job)
            kept = reusable(obj, [(cmd, "")] + ([(retry, "")] if retry else []), made_of(scratch.get(src, src)), out)
            if kept is not None:
                # with the command that built it, as the Linux link's logs have
                # it: port/online's tests compile their own file with it
                made_with = retry if retry and kept.get("command") != command_key(cmd, out) else cmd
                log.append("$ %s\n# kept from an earlier build (--reuse): %s" % (
                    " ".join(str(c) for c in made_with), obj))
                reused.append(obj)
                return src, obj, kept.get("kind") or kind, None
        return None

    def port_one(job):
        src, obj, cmd, kind = job
        retry = port_retry(job)
        made = made_of(scratch.get(src, src))
        obj.with_suffix(".cmd").unlink(missing_ok=True)
        p = wrun(cmd)
        if p.returncode != 0 and retry and re.search(r"'[\w./]+' file not found", p.stderr):
            cmd = retry
            p = wrun(cmd)
            kind = "C, over the runtime's stand-in headers (%s)" % host_headers
        if p.returncode == 0:
            record(obj, cmd, made, scratch.get(src, src), kind)
        else:
            forget(obj)
        return src, obj, kind, p

    port_done = list(kept_or_built(jobs, port_keep, port_one, args.jobs, None, lambda job: file_size(job[0])))
    port_kind, port_objects = {}, []
    failed = {}                                  # {source: (where, the compiler's first error)}
    for src, obj, kind, p in port_done:
        failed_log = win / "port" / (obj.stem + ".log")
        if p is None or p.returncode == 0:
            port_kind[src] = kind
            port_objects.append((src, obj))
            if failed_log.exists():
                failed_log.unlink()                  # of an earlier build (--reuse keeps the folder)
            continue
        header = re.search(r"'([\w./]+)' file not found", p.stderr)
        f_, ln_, msg_ = first_error(p.stderr)
        failed[src] = ("%s:%d" % (f_, ln_) if f_ else "", msg_ or "?")
        no_build[src] = "needs <%s>" % header.group(1) if header else \
            "does not compile: %s" % (msg_ or "?")[:160]
        failed_log.write_text(p.stderr)
    # the runtime's objects first, then the compiler layer's, the other C files' and the C++ files'
    order = ("the runtime", "the compiler", "C, ", "C++")
    port_objects.sort(key=lambda so: (next(i for i, k in enumerate(order) if port_kind[so[0]].startswith(k)),
                                      so[1].name))
    with open(win / "port-files.tsv", "w") as f:
        f.write("file\tWindows build\tnote\n")
        for src in sorted(set(port_kind) | set(no_build)):
            note = port_kind.get(src) or no_build[src]
            if src in failed and failed[src][0]:
                note += " (%s)" % failed[src][0]
            f.write("%s\t%s\t%s\n" % (src, "built" if src in port_kind else "none", note)
                    if src not in scratch else
                    "%s\t%s\t%s\n" % (src, "built" if src in port_kind else "none",
                                      "from %s in its place (--windows-source); %s" % (scratch[src], note)))
    for s_, o_ in port_objects:
        source_of[o_.name] = s_
    # the port files this link leaves out (port-left-out.tsv): the ones that
    # do not compile for Windows fail it unless --allow-left-out, and the
    # compiler layer's file and the runtime's own fail it either way; the
    # rest are left out by rule (the runtime's Linux-only files, tests,
    # files a folder deeper that are no part of the start-up)
    left_out = getattr(args, "left_out", [])
    for src in sorted(no_build):
        if src in failed:
            left_out.append(("windows", src, LEFT_OUT_COMPILE + " for Windows", "yes", failed[src][0],
                             failed[src][1], os.path.relpath(win / "port" / (obj_of(src).stem + ".log"), ROOT)))
        else:
            left_out.append(("windows", src, no_build[src], "no", "", "", ""))
    start_files = [n if n.startswith("port/") else "port/runtime/" + n
                   for n in [rt.WINDOWS_START] + list(rt.WINDOWS_START_LIBRARY.values())]
    left_out.extend(("windows", f, why, "no", "", "", "") for f, why in port_files_by_rule(start_files))
    failing = left_out_failing(left_out, "windows")
    allowed = bool(getattr(args, "allow_left_out", False))
    needed = [r for r in failing if r[1] in [compat] + runtime_files]
    if needed:
        # no image without these, whatever the flag: the step fails
        args.left_out_needed = getattr(args, "left_out_needed", []) + [r[1] for r in needed]
    if needed or (failing and not allowed):
        (win / "link.log").write_text("\n".join(log))
        rows_ = needed or failing
        return ["windows link: failed, not linked: %d port file%s not compile for Windows%s: %s (%s; "
                "windows/port-files.tsv, windows/link.log, port-left-out.tsv)" % (
                    len(rows_), " does" if len(rows_) == 1 else "s do",
                    ", and the image cannot do without %s" % ("it" if len(rows_) == 1 else "them")
                    if needed else " and would be left out of the image", left_out_named(rows_),
                    "the compiler layer's file and the runtime's own are needed by every Windows image"
                    if needed else "%s links the image without %s" % (
                        LEFT_OUT_FLAG, "it" if len(rows_) == 1 else "them")),
                "  port files left out of the Windows link by rule: %s (port-left-out.tsv)" %
                left_out_rules(left_out, "windows")]

    # 3. the start-up: its entry file and the part for each C library DLL
    start = {}
    # a build with a name says it under Properties, Details (demo.py --build-name)
    named, details = [d.split("=", 1)[1].strip('"') for d in args.define if d.startswith("PORT_BUILD_NAME=")], []
    if named:
        (win / "version.bin").write_bytes(load_version_resource().version_info(named[-1], "halo2-port.exe"))
        details = ['-DPORT_VERSION_FILE="%s"' % (win / "version.bin").as_posix()]
    for key, name in [("start", rt.WINDOWS_START)] + sorted(rt.WINDOWS_START_LIBRARY.items()):
        src = name if name.startswith("port/") else "port/runtime/" + name
        obj = win / ("start_" + key + ".obj")
        # --windows-source may name these too
        if wrun(wcc["runtime"] + (details if key == "start" else []) + source_args(src) +
                ["-o", str(obj)]).returncode != 0:
            (win / "link.log").write_text("\n".join(log))
            return ["windows link: not made: the start-up's %s does not compile (windows/link.log)" % src]
        start[key] = obj
        source_of[obj.name] = src

    # 4. the import libraries
    pobjs = [o for s_, o in port_objects]
    c_libraries = probe.windows_import_libraries(tools, dll_dir, win, wrun)
    system, own, owner, namesakes = probe.windows_decorated_libraries(tools, dll_dir, win, wrun,
                                                                      pobjs + list(start.values()))
    libraries = [l for l in (args.windows_library or probe.WINDOWS_C_LIBRARIES)
                 if l in c_libraries and l in start]
    if not libraries:
        (win / "link.log").write_text("\n".join(log))
        return ["windows link: not made: no C library DLL (%s) in %s with a start-up part" % (
            ", ".join(args.windows_library or probe.WINDOWS_C_LIBRARIES), dll_dir)]

    # 4b. the game's sound work call: a counting entry in front of it, in
    # the link's copies of the game objects that call it (windows_work_call)
    work_swap, work_entry, work_note = windows_work_call(win, wrun, tools["nm"], game_objects,
                                                         [o for s_, o in port_objects])
    for o in work_entry:
        source_of[o.name] = os.path.relpath(o.with_suffix(".s"), ROOT)

    # 4c. the globals inside another file's record, joined as the Linux link
    # joins them (its rows: a COFF object gives no sizes to decide by)
    inside, inside_rows = load_inside(), getattr(args, "inside_rows", [])
    link_ports, link_games = list(pobjs), [work_swap.get(o, o) for o in game_objects]
    if inside.to_join(inside_rows):
        of_source = dict((source_of[o.name], o) for o in pobjs + game_objects)
        wkeys = [os.path.relpath(o, ROOT) for o in pobjs + game_objects]
        elf_key = dict((k, os.path.relpath(of_source[obj_src[k]], ROOT)) for r in inside.to_join(inside_rows)
                       for k in r.homes + (r.record_home,) if obj_src.get(k) in of_source)
        wrows = [r._replace(homes=tuple(elf_key.get(k, k) for k in r.homes),
                            record_home=elf_key.get(r.record_home, r.record_home))
                 for r in inside.to_join(inside_rows)]
        try:
            linked = inside_join(inside, wrows, wkeys, link_ports + link_games, win / "inside", windows_coff_name,
                                 inside.Coff)
        except (ValueError, KeyError) as e:
            (win / "link.log").write_text("\n".join(log))
            args.inside_wrong.append("windows: not joined: %s" % e)
            return ["windows link: not made: a name inside a record could not be joined to it: %s" % e]
        link_ports, link_games = linked[:len(pobjs)], linked[len(pobjs):]

    # 4d. the names a port file and a game file both define: the same one is
    # taken as in the Linux link (port/link/whole.py), and the other becomes a
    # reference to it, so lld-link has no pair to choose from
    whole = load_whole()
    doubled_known, missing_known = whole_known(whole)
    settled = getattr(args, "doubled", {})
    wkeys = [os.path.relpath(o, ROOT) for o in pobjs + work_entry + game_objects]
    begins = [start["start"]] + [start[l] for l in libraries]
    program = whole.Program([(k, Path(o).read_bytes()) for k, o in zip(wkeys, link_ports + work_entry + link_games)] +
                            [(os.path.relpath(o, ROOT), o.read_bytes()) for o in begins], windows_elf_name)
    starts = [rt.WINDOWS_ENTRY]
    pkeys, gkeys = set(wkeys[:len(pobjs)]), set(wkeys[len(pobjs) + len(work_entry):])
    doubles = program.doubles(gkeys, pkeys)
    nowhere = set(n for n in program.named if n.startswith("?") and program.definition(n) is None)
    double_rows = whole.choose(program, starts, doubles, nowhere, doubled_known, settled)
    try:
        linked = set_doubles_aside(whole, double_rows, doubles, wkeys, link_ports + work_entry + link_games, win / "aside",
                                   inside.Coff, windows_coff_name)
    except ValueError as e:
        (win / "link.log").write_text("\n".join(log))
        return ["windows link: not made: a definition could not be set aside: %s" % e]
    link_ports, link_games = linked[:len(pobjs)], linked[len(pobjs) + len(work_entry):]
    taken = dict((r.name, r.port if r.kept == whole.PORT else r.game) for r in double_rows)

    # 5. the link, once for each C library
    link_flags, link_flags_from = windows_link_flags(probe)
    log.append("# lld-link's flags: %s (%s)" % (" ".join(link_flags), link_flags_from))

    def link(library, image, extra=(), more=()):
        rsp = win / (image.stem + ".rsp")
        rsp.write_text("\n".join('"%s"' % o for o in link_ports + work_entry + link_games +
                                 [start["start"], start[library]] + list(more)) + "\n")
        return wrun([tools["lld"]] + link_flags + ["/ENTRY:" + rt.WINDOWS_ENTRY,
                                                           "/MAP:" + str(image.with_suffix(".map")),
                                                           "/OUT:" + str(image)] + list(extra) +
                    ["@" + str(rsp), str(c_libraries[library][0])] + [str(l) for l in system])

    def defined_twice(text):
        found = {}
        for m in re.finditer(r"duplicate symbol: (.*)\n((?:>>> .*\n?)*)", text):
            found.setdefault(m.group(1).strip(), set()).update(re.findall(r">>> defined at (\S+)", m.group(2)))
        return found

    # the Linux link's definitions, to say where a name the Windows image lacks is defined
    elf_defined = collections.defaultdict(set)
    elf_data = {}
    for obj, syms in tables.items():
        for name, t, size in syms:
            if t in STRONG_TYPES or t in WEAK_TYPES:
                elf_defined[name].add(obj)
                if t in "DBRGSCV":
                    elf_data[name] = max(elf_data.get(name, 0), size or 0)
    missing_all = collections.defaultdict(dict)      # name -> {library: referencing objects}
    missing_port = {}                                # name -> [library], a port file referring to it
    twice_all = collections.defaultdict(dict)        # name -> {library: (definers, what the image kept)}
    held_from = collections.defaultdict(set)         # a doubled name -> the files the images have it from
    per_library = []
    for library in libraries:
        image = win / ("image-%s.exe" % library)
        p = link(library, image, ["/FORCE:UNRESOLVED"])
        text = p.stdout + p.stderr
        twice = defined_twice(text)
        (win / ("link-%s.log" % library)).write_text(text)
        rows, map_owner = windows_map(image.with_suffix(".map"))
        if image.exists():
            for r in double_rows:
                home = map_owner.get(windows_coff_name(r.name), "")
                held_from[r.name].add(source_of.get(home, home))
        off_place = inside.misplaced(inside_rows, dict((windows_elf_name(n), a) for a, n in rows))
        for n, record, at, where in off_place if image.exists() else ():
            args.inside_wrong.append("%s is not at %s+0x%x in %s (%s)" % (n, record, at, image.name, where))
        for n, where in twice.items():
            twice_all[n][library] = (sorted(source_of.get(os.path.basename(w), os.path.basename(w))
                                            for w in where), map_owner.get(n, ""))
        for m in re.finditer(r"undefined symbol: (.*)\n((?:>>> .*\n?)*)", text):
            missing_all[m.group(1).strip()][library] = sorted(set(
                source_of.get(os.path.basename(r.split(":(")[0]), os.path.basename(r.split(":(")[0]))
                for r in re.findall(r">>> referenced by (\S+)", m.group(2))))
        wrong = sorted(n for n in namesakes
                       if map_owner.get("_%s@%d" % (n, own[n])) != owner.get("_%s@%d" % (n, own[n])))
        per_library.append((library, image, wrong, sorted(n for n in namesakes
                                                          if "__imp__%s@%d" % (n, own[n]) in map_owner)))

    # 6. the lists: every name an image lacks, grouped by where it is or is not defined
    wdem = demangle_all(sorted(set(missing_all) | set(twice_all)))
    no_build_objs = dict((o, s_) for o, s_ in obj_src.items() if s_ in no_build)
    urows = []
    for n in sorted(missing_all):
        e = windows_elf_name(n)
        defs = elf_defined.get(e, ())
        srcs = sorted(set(obj_src.get(o, o) for o in defs))
        if defs and all(o in no_build_objs for o in defs):
            g, where = "platform", "%s defines it on Linux and has no Windows build yet (%s)" % (
                ", ".join(srcs), no_build[srcs[0]])
        elif defs and all(o in port_objs for o in defs):
            g, where = "platform", "%s defines it for an ELF host only" % ", ".join(srcs)
        elif defs:
            g, where = "game-not-emitted", "%s defines it in the Linux link; its COFF object does not" % \
                ", ".join(srcs[:3])
        else:
            g, where = group_of(e)
            if g in ("runtime", "compiler-helper"):
                where = "no object or import library of this link defines it (the Linux host's %s does)" % where
        d = wdem.get(n, n) if n.startswith("?") else c_name(e) if "@" in e else e
        refs_ = sorted(set(r for rs in missing_all[n].values() for r in rs))
        urows.append((g, d, n, len(refs_), ", ".join(refs_), where,
                      ", ".join(l for l in libraries if l in missing_all[n])))
    urows.sort(key=lambda r: (GROUPS.index(r[0]), -r[3], r[1]))
    with open(win / "undefined.tsv", "w") as f:
        f.write("group\tsymbol\tmangled\tobjects\treferenced by\twhere\tmissing with\n")
        for r in urows:
            f.write("\t".join(str(x) for x in r) + "\n")
    with open(win / "duplicates.tsv", "w") as f:
        f.write("symbol\tmangled\tdefined by\tkept from\twith\n")
        for n in sorted(twice_all):
            for library, (definers, keeper) in sorted(twice_all[n].items()):
                f.write("%s\t%s\t%s\t%s\t%s\n" % (wdem.get(n, n), n, ", ".join(definers),
                                                 source_of.get(keeper, keeper), library))

    kinds = collections.Counter(k.split(" (")[0] for k in port_kind.values())
    lines = ["windows link (lld-link, %s; flags: %s; import libraries from the DLLs in %s): %d game objects (COFF; "
             "%d keep units in place of their files' objects%s%s)%s" % (
                 wsource, link_flags_from, dll_dir, len(game_objects), sum(1 for u, o, w in kept if o is not None),
                 "; not used: " + ", ".join(keep_refused) if keep_refused else "",
                 "; %d game files do not compile for it (windows/codegen-fail.txt)" % len(game_failed)
                 if game_failed else "",
                 "; objects kept from an earlier build (--reuse): %d (game %d, keep units %d, port %d)" % (
                     len(reused), sum(1 for o in reused if o.parent.name == "obj"),
                     sum(1 for o in reused if o.parent.name == "keep"),
                     sum(1 for o in reused if o.parent.name == "port")) if reuse else "")]
    lines.append("  the port's own code for Windows: %d of %d files built (%s)%s; windows/port-files.tsv" % (
        len(port_kind), len(port_kind) + len(no_build),
        "; ".join("%s %d" % kv for kv in sorted(kinds.items())),
        "; no Windows build yet: " + ", ".join("%s (%s)" % kv for kv in sorted(no_build.items()))
        if no_build else ""))
    lines.append("  " + left_out_line(left_out, "windows", allowed))
    for src, other in sorted(scratch.items()):
        lines.append("  %s built from %s in its place (--windows-source)" % (src, other))
    lines.append("  the game's sound work call: %s" % work_note)
    if inside.to_join(inside_rows):
        lines.append("  names inside another file's record: %d joined as in the Linux link (windows/inside/); "
                     "%s" % (len(inside.to_join(inside_rows)), "each at its place in every image" if not
                             args.inside_wrong else "WRONG: " + "; ".join(args.inside_wrong)))
    for library, image, wrong, pulled in per_library:
        mine = [r for r in urows if library in r[6].split(", ")]
        counts = collections.Counter(r[0] for r in mine)
        dup = [n for n in twice_all if library in twice_all[n]]
        lines.append("  %s.dll: %s; %d names missing (%s); %d defined twice%s; the console's namesakes in the "
                     "system DLLs: %d of %d defined by the port's objects%s, imported: %s" % (
                         library, "%s linked, %d bytes" % (image.name, image.stat().st_size) if image.exists()
                         else "no image (windows/link-%s.log)" % library, len(mine),
                         ", ".join("%s %d" % (g, counts[g]) for g in GROUPS if counts[g]) or "none", len(dup),
                         " (windows/duplicates.tsv: %s)" % ", ".join(wdem.get(n, n) for n in sorted(dup)[:3])
                         if dup else "", len(namesakes) - len(wrong), len(namesakes),
                         " (not: %s)" % ", ".join(wrong) if wrong else "", ", ".join(pulled) or "none"))
        # each name a port file refers to that this image lacks, on a line of
        # its own (MISSING_STATUS): the port file's call or read of it is
        # the image's fault waiting
        for name, line in windows_port_missing(image.name, mine):
            missing_port.setdefault(name, []).append(library)
            lines.append(line)
    # what the programs lack and can come to
    lacks = whole.lacking(program, starts, set(windows_elf_name(n) for n in missing_all), missing_known, taken, windows_elf_name)
    if lacks:
        args.windows_lacks = [("Windows", [l._replace(asked_by=source_of.get(os.path.basename(l.asked_by), l.asked_by))
                                           for l in lacks])]
    args.windows_doubled = held_from
    lacking = [l for l in lacks if l.reached and not l.known]
    ldem = demangle_all(set(n for l in lacks for n in (l.name,) + l.way))
    lines.extend("  " + l for l in lacks_known_lines("the Windows program", lacks, ldem))
    lines.append("  (windows/undefined.tsv, duplicates.tsv; %.0f s)" % (time.monotonic() - t0))
    args.windows_missing = sorted(missing_port)
    missing_allowed = bool(getattr(args, "allow_missing", False))
    if lacking and not missing_allowed and getattr(args, "asked_whole", False):
        # no program that ends where the game comes to a hole
        for library, image, wrong, pulled in per_library:
            image.unlink(missing_ok=True)
        lines.append("windows link: failed, names missing: %d name%s the game can come to (%s): no program is made and link.py "
                     "exits with %d (%s goes on)" % (len(lacking), "" if len(lacking) == 1 else "s", ", ".join(
                         bare_name(ldem.get(l.name, l.name)) for l in lacking), MISSING_STATUS, MISSING_FLAG))

    # the same game in both programs: what each game function asks the system for
    lines.extend("  " + l for l in two_programs_lines(
        args, [(out / "obj" / (stem_of(f) + ".o"), obj) for f, obj, why in compiled if obj is not None]))

    # 7. the run under Wine, with stand-ins (--windows-run)
    if args.windows_run and lacking and not missing_allowed and getattr(args, "asked_whole", False):
        lines.append("  windows run: not made: the program lacks what the line above names (%s lets the run go on)" %
                     MISSING_FLAG)
    elif args.windows_run and missing_port and not missing_allowed:
        lacking = ["image-%s.exe" % l for l in libraries if any(l in ls for ls in missing_port.values())]
        lines.append("  windows run: not made: %s lack%s %d name%s the port's own files refer to (%s lets the "
                     "run go on)" % (" and ".join(lacking), "s" if len(lacking) == 1 else "", len(missing_port),
                                     "" if len(missing_port) == 1 else "s", MISSING_FLAG))
    elif args.windows_run:
        lines += windows_run(args, probe, rt, win, wrun, link, libraries[0], urows, elf_defined, elf_data,
                             tables, wdem)
    (win / "link.log").write_text("\n".join(log))
    return lines


def windows_port_missing(image_name, rows):
    """[(name, line)] for each name of an image's missing-name rows (the
    rows of windows/undefined.tsv for that image: group, name, mangled,
    objects, the sources that refer to it, where it is defined) that one of
    the port's own files refers to: the summary's line of its own for it
    (MISSING_STATUS)."""
    got = []
    for r in rows:
        port_refs = [x for x in r[4].split(", ") if x.startswith("port/")]
        if port_refs:
            got.append((r[1], "    missing from %s: %s (%s), referred to by %s; %s" % (
                image_name, r[1], r[0], ", ".join(port_refs), r[5])))
    return got


def windows_missing_line(names, allowed):
    """The summary's line for the names the port's own files refer to that
    a Windows image lacks: the step failed (link.py's MISSING_STATUS), or
    let go on by --allow-missing."""
    return "%s: %d name%s the port's own files refer to missing from the Windows image (each on a line " \
           "above): %s%s" % (
               "windows link: names missing (%s lets the step go on)" % MISSING_FLAG if allowed else
               "windows link: failed, names missing", len(names), "" if len(names) == 1 else "s",
               ", ".join(names[:10]) + (", ..." if len(names) > 10 else ""),
               "" if allowed else "; the Windows run is not made and link.py exits with %d (%s lets the step "
               "go on)" % (MISSING_STATUS, MISSING_FLAG))


def windows_work_entry_text(target):
    """The counting entry's assembly for the msvc target (COFF): the
    work_call_plan entry's two names with the underscore a COFF object puts
    in front of a C name, and no ELF directives; it jumps to target, the
    work call's own COFF name, quoted (a decorated name has '@'). Its
    feature symbol says it has no exception handlers, as the compiler's
    objects say it, so an image linked with safe exception handlers takes
    it too."""
    return "\n".join([WORK_HEAD, "\t.def\t@feat.00;", "\t.scl\t3;", "\t.type\t0;", "\t.endef",
                      "\t.globl\t@feat.00", ".set @feat.00, 1",
                      "\t.text", "\t.globl\t_%s" % WORK_ENTRY, "_%s:" % WORK_ENTRY,
                      "\tlock incl\t_%s" % WORK_COUNTER, '\tjmp\t"%s"' % target, "\t.data",
                      "\t.globl\t_%s" % WORK_COUNTER, "\t.p2align\t2", "_%s:" % WORK_COUNTER, "\t.long\t0", ""])


def windows_work_call(win, wrun, nm, game_objects, port_objects, work=None):
    """The game's sound work call in the Windows link, as work_call_plan
    puts it in an ELF link: ({game object: its copy}, [the entry's object],
    the summary's words). The game objects that call the work call (work,
    or sound_work_call's) by a name one port object defines are copied to
    windows/work-call/ under their own file names, with the call pointed at
    the entry (llvm-objcopy --redefine-sym); the entry adds one to the
    counter and jumps on to that name. ({}, [], why not) when it cannot be
    done: the images are then linked without the count."""
    work = work or sound_work_call()
    if not work:
        return {}, [], "not counted (no function of %s has %s's call as its whole body)" % (
            SOUND_FOLDER, SOUND_PUMP)
    callers = collections.defaultdict(set)
    for obj, n in coff_undefined(nm, game_objects):
        if work_call_name(n, work):
            callers[n].add(obj)
    if not callers:
        return {}, [], "not counted (no game object calls %s)" % work
    defined = set(n for d, u in coff_symbols_of(nm, port_objects).values() for n in d)
    names = sorted(n for n in callers if n in defined)
    if len(names) != 1:
        return {}, [], "not counted (%s defined by a port object)" % (
            "none of its names (%s) is" % ", ".join(sorted(callers)) if not names else
            "%d of its names are" % len(names))
    name = names[0]
    if '"' in name or not name.isprintable():
        return {}, [], "not counted (its name %s cannot be named in the entry)" % name
    objcopy = find_tool("llvm-objcopy")
    if not objcopy:
        return {}, [], "not counted (it needs llvm-objcopy)"
    wdir = win / "work-call"
    if wdir.exists():
        shutil.rmtree(wdir)
    wdir.mkdir(parents=True)
    src, entry = wdir / "work-call.s", wdir / "work-call.obj"
    src.write_text(windows_work_entry_text(name))
    p = wrun(["clang", "--target=i686-pc-windows-msvc", "-c", src, "-o", entry])
    if p.returncode or not entry.exists():
        return {}, [], "not counted (the counting entry does not assemble: %s)" % first_error(p.stderr)[2]
    swap = {}
    for obj in sorted(callers[name]):
        copy = wdir / obj.name
        if copy in swap.values() or wrun([objcopy, "--redefine-sym", "%s=_%s" % (name, WORK_ENTRY), obj,
                                          copy]).returncode or not copy.exists():
            return {}, [], "not counted (llvm-objcopy did not copy %s)" % obj.name
        swap[obj] = copy
    return swap, [entry], "a counting entry in front of %s for %d game object%s (windows/work-call/)" % (
        name, len(swap), "" if len(swap) == 1 else "s")


def windows_run_env(env):
    """The run's settings as the Windows program under Wine sees them: each
    HALO2_PORT_DRIVE_<LETTER> folder and each of WINDOWS_PATH_SETTINGS given
    as a host path (one that starts with '/') becomes a path on Wine's drive
    Z:; the rest is left as it is. Changes env in place and returns it."""
    for name in list(env):
        if (name.startswith(WINDOWS_DRIVE_PREFIX) or name in WINDOWS_PATH_SETTINGS) and env[name].startswith("/"):
            env[name] = "Z:" + env[name]
    return env


def windows_end_kind(missing, crashed, interrupted, waited_out, status, said_still):
    """The Windows run's "ended" row's kind, in the words the Linux run's
    row uses: missing function, fault (the start-up's crash report),
    interrupt (Ctrl+C), time limit (the start-up's own end at
    HALO2_PORT_WINDOWS_SECONDS), exit; and "no status" when a desktop run's
    status file never came."""
    if missing:
        return "missing function"
    if crashed:
        return "fault"
    if interrupted:
        return "interrupt"
    if waited_out:
        return "no status"
    if status == WINDOWS_TIME_STATUS or said_still:
        return "time limit"
    return "exit"


def windows_image_process(image, marker):
    """(pid, base) of the process whose environment holds marker (a
    NAME=VALUE string the run alone has) and whose memory maps the image's
    file from its first byte (base, from /proc/PID/maps); None when there
    is none. So the run's Wine process is found wherever Wine started it:
    the plain start runs the image in the process link.py starts, the
    desktop start a few processes down."""
    real = os.path.realpath(str(image))
    want = marker.encode()
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/environ" % entry, "rb") as f:
                if want not in f.read().split(b"\0"):
                    continue
            with open("/proc/%s/maps" % entry) as f:
                for line in f:
                    parts = line.split(None, 5)
                    if len(parts) == 6 and int(parts[2], 16) == 0 and parts[5].rstrip("\n") == real:
                        return int(entry), int(parts[0].split("-")[0], 16)
        except (OSError, ValueError):
            continue
    return None


def child_subreaper(on):
    """Make this process the parent of its orphaned descendants, or stop
    (prctl's PR_SET_CHILD_SUBREAPER): True when the host took it. An
    orphan that came while it was on stays this process's child."""
    try:
        import ctypes
        prctl = ctypes.CDLL(None, use_errno=True).prctl
        return prctl(PR_SET_CHILD_SUBREAPER, 1 if on else 0, 0, 0, 0) == 0
    except (OSError, AttributeError, TypeError):
        return False


def coff_section(path, name):
    """The bytes of a COFF object's section of that name, as its file holds
    them (from the section table after the 20-byte file header), or None
    when the file has no such section or is no COFF object of this kind."""
    try:
        data = Path(path).read_bytes()
        if struct.unpack_from("<H", data, 0)[0] != COFF_I386:
            return None
        count, = struct.unpack_from("<H", data, 2)
        optional, = struct.unpack_from("<H", data, 16)
        for i in range(count):
            at = 20 + optional + 40 * i
            sname = data[at:at + 8].rstrip(b"\0").decode("ascii", "replace")
            size, offset = struct.unpack_from("<II", data, at + 16)
            if sname == name:
                return data[offset:offset + size] if offset + size <= len(data) else None
    except (OSError, struct.error):
        pass
    return None


def windows_progress_fields(probe, win, rows):
    """[(label, address, struct format)] for the PROGRESS_FIELDS the
    Windows run's image has (rows: its map's [(address, name)]; a C global
    is _NAME there), and a note on any it cannot read. Each field's offset
    and size are the Windows build's own, which may differ from the host's
    (a 64-bit field is 8-aligned there): a table of them (offsetof, sizeof)
    is compiled with the probe's command for the port's C files on Windows
    (WINDOWS_PORT_CC, then over the runtime's stand-in headers, as the
    Windows step builds those files) and read back from the object's data
    section (coff_section); nothing is run."""
    addresses = dict((n, a) for a, n in rows)
    got, missing = [], []
    cc = list(getattr(probe, "WINDOWS_PORT_CC", None) or [])
    host_headers = getattr(probe, "WINDOWS_HOST_HEADERS", None)
    for folder in sorted(set(f[1] for f in PROGRESS_FIELDS)):
        fields = [f for f in PROGRESS_FIELDS if f[1] == folder]
        if not cc or not all("_" + r[5] in addresses for r in fields) or \
                not (ROOT / folder / fields[0][2]).exists():
            missing += [r[0] for r in fields]
            continue
        hdir = win / "progress"
        hdir.mkdir(parents=True, exist_ok=True)
        stem = os.path.basename(folder)
        src, obj = [os.path.relpath(hdir / (stem + x), ROOT) for x in ("-offsets.c", "-offsets.obj")]
        (ROOT / src).write_text(
            "/* generated by port/link.py: the offsets and sizes of the fields --windows-run reads, as the "
            "Windows build lays them out */\n#include <stddef.h>\n#include \"%s\"\nunsigned int "
            "port_link_offsets[] = {\n%s};\n" % (fields[0][2], "".join(
                "\t(unsigned int)offsetof(%s, %s), (unsigned int)sizeof(((%s *)0)->%s),\n" % (r[3], r[4], r[3], r[4])
                for r in fields)))
        tries = [cc + ["-I" + folder, "-c", src, "-o", obj]]
        if host_headers and (ROOT / host_headers).is_dir():
            tries.append(cc + ["-I" + host_headers, "-I" + folder, "-c", src, "-o", obj])
        vals = None
        for cmd in tries:
            if run(cmd).returncode == 0:
                table = coff_section(ROOT / obj, ".data")
                if table is not None and len(table) >= 8 * len(fields):
                    vals = struct.unpack_from("<%dI" % (2 * len(fields)), table)
                break
        if vals is None:
            missing += [r[0] for r in fields]
            continue
        for i, r in enumerate(fields):
            fmt = {4: "<I", 8: "<Q"}.get(vals[2 * i + 1])
            if fmt:
                got.append((r[0], addresses["_" + r[5]] + vals[2 * i], fmt))
            else:
                missing.append(r[0])
    return got, ("not read: " + ", ".join(missing)) if missing else ""


def windows_globals(map_file):
    """{plain name: address} of the Windows image's names outside its code
    sections, from lld-link's map (its section table's CODE class marks
    those): a Microsoft name's own name (?NAME@@... gives NAME) and a C
    name without its leading underscore, the first of a name kept. These
    are the names --watch and the script threads' globals use, as the
    Linux run reads them from its image's symbol table."""
    try:
        text = Path(map_file).read_text(errors="replace")
    except OSError:
        return {}
    code, got = set(), {}
    for line in text.splitlines():
        parts = line.split()
        if len(parts) == 4 and WINDOWS_MAP_SECTION_RE.match(parts[0]) and parts[1].endswith("H"):
            if parts[3] == "CODE":
                code.add(parts[0].split(":")[0])
            continue
        if len(parts) < 4 or not WINDOWS_MAP_SECTION_RE.match(parts[0]) or \
                not re.match(r"^[0-9a-f]{8,16}$", parts[2]) or parts[0].split(":")[0] in code:
            continue
        name = parts[1]
        m = re.match(r"^\?(\w+?)(?:$|[^\w])", name) if name.startswith("?") else \
            re.match(r"^_(\w+)$", name)
        if m:
            got.setdefault(m.group(1), int(parts[2], 16))
    return got


class WindowsCode(ImageCode):
    """The Windows image's names by address, from its map's rows
    ([(address, name)] sorted, windows_map), for write_samples as
    ImageCode serves a Linux run's: function(address) gives (start, name,
    its object or library when owner ({name: it}, windows_map's) has it,
    else None) of the name at or before an address of the running image
    (delta: where Wine put the image less WINDOWS_BASE), the name
    demangled, or None outside the image's names. With the image's file
    (image: its code sections' bytes, pe_reader) it also reads the code at
    an address of the running image, which is what ImageCode's call_before
    and call_chain need to tell a return address on a thread's stack from
    another word (the threads' places a sample asks for); with
    no file it reads nothing, and a chain is empty."""

    def __init__(self, rows, delta=0, image=None, owner=None):
        self.rows, self.keys, self.delta, self.names = rows, [a for a, n in rows], delta, {}
        self.owner = owner or {}
        self.code = pe_reader(image, True) if image is not None and Path(image).exists() else None

    def read(self, addr, n):
        if self.code is None:
            return None
        got = self.code(addr - self.delta - WINDOWS_BASE, n)
        return got if len(got) == n else None

    def function(self, address):
        at = address - self.delta
        i = bisect.bisect_right(self.keys, at) - 1
        if i < 0 or at - self.rows[i][0] >= 0x100000:
            return None
        start, name = self.rows[i]
        if name not in self.names:
            self.names[name] = demangle_all([name]).get(name, name)
        return start + self.delta, self.names[name], self.owner.get(name)


class WindowsPlaceRequests:
    """The threads' places of a running Windows program, asked of its
    start-up (WINDOWS_PLACES_FILE_SETTING).
    begin() makes the request's file; answer() then says how the request
    stands: None while the file is still there and the wait (`wait`
    seconds) is not over, the answer's list (windows_request_lists' form)
    once the start-up has removed the file (its answer is then whole on the
    program's standard error, read from errs_path from where the last
    answer ended), False when the wait is over with no answer (the file is
    then taken away again, so a late look answers nothing), and the next wait
    is twice as long, up to WINDOWS_REQUEST_LONGEST. ask() does
    both and waits. After WINDOWS_REQUEST_TRIES requests with no answer,
    none before and none that came late, no more are made: off says why (a
    start-up that reads no such setting leaves the file where it is; one
    whose answers come late is only slow). Nothing is stopped from
    here: the start-up holds each thread still in turn for its own read.
    asked, answered and late (answers that came after their wait) count."""

    def __init__(self, request_file, errs_path, wait=WINDOWS_REQUEST_WAIT):
        self.file, self.errs_path, self.wait = Path(request_file), Path(errs_path), wait
        self.first_wait = wait
        self.asked = self.answered = self.late = self.number = 0
        self.offset, self.off, self.said, self.until = 0, "", [], None

    def read(self):
        """The lists written since the last read whose last line is there,
        newest last; the next read starts after the last of them."""
        try:
            with open(self.errs_path, "rb") as f:
                f.seek(self.offset)
                text = f.read().decode("latin-1")
        except OSError:
            return []
        plain = text.replace("\r", "")
        lists = [l for l in windows_request_lists(plain)[0] if l["ended"] is not None]
        # the next read starts after the last list's last line, in the
        # file's own bytes (one a character here, carriage returns kept)
        ends = [m.end() for m in WINDOWS_PLACES_LAST_RE.finditer(text)]
        if ends:
            self.offset += ends[-1]
        for line in WINDOWS_REQUEST_FAILED_RE.findall(plain):
            if line not in self.said:
                self.said.append(line)
        return lists

    def begin(self):
        """Make a request: True when its file was made; False when none is
        made (no more are, or the last one is still out)."""
        if self.off or self.until is not None:
            return False
        self.asked += 1
        try:
            self.file.write_bytes(b"")
        except OSError as e:
            self.off = "the request's file could not be made (%s)" % (e.strerror or e)
            return False
        self.until = time.monotonic() + self.wait
        return True

    def answer(self, last=False):
        """How the request that is out stands (see the class); with last
        its wait ends now. False when none is out."""
        if self.until is None:
            return False
        gone = not self.file.exists()
        if not gone:
            if time.monotonic() < self.until and not last:
                return None
            try:
                self.file.unlink()
            except OSError:
                pass
        self.until = None
        lists = [l for l in self.read() if l["number"] > self.number]
        if lists:
            self.number = lists[-1]["number"]
        if gone and lists:
            # the newest list is this request's; one before it came after
            # an earlier request's wait, and is counted and left out
            self.late += len(lists) - 1
            self.answered += 1
            return lists[-1]
        # the file was still there (no list is this request's), or it went
        # with no list written
        self.late += len(lists)
        self.wait = max(self.wait, min(2 * self.wait, WINDOWS_REQUEST_LONGEST))
        if self.said:
            self.off = "the start-up answers no more (%s)" % self.said[-1][len("port windows: "):]
        elif not self.answered and not self.late and self.asked >= WINDOWS_REQUEST_TRIES:
            self.off = "the start-up answered none of the first %d (an older one reads no %s)" % (
                self.asked, WINDOWS_PLACES_FILE_SETTING)
        return False

    def ask(self):
        """A request and its answer, waited for: the list, or None."""
        if not self.begin():
            return None
        while True:
            got = self.answer()
            if got is not None:
                return got or None
            time.sleep(0.005)

    def words(self):
        """The requests in a few words, for the samples' note."""
        return "%d request%s, %d answered%s%s" % (
            self.asked, "" if self.asked == 1 else "s", self.answered,
            ", %d answer%s late and left out (the wait grown from %g s to %g s)" % (
                self.late, "" if self.late == 1 else "s", self.first_wait, self.wait) if self.late else "",
            "; no more were made: " + self.off if self.off else "")


class WindowsSampler(WatchList):
    """--sample for the Windows run (--windows-run): every SECONDS, what
    Sampler reads of a Linux run's memory, from the run's Wine process
    while it runs (WindowsProgressReader calls take once it has found the
    process): the game time and the script threads (read_scripts), the
    --watch values (read_watches) and the frame file's picture. The
    globals are the image's map's (windows_globals), moved to where Wine
    put the image (at). The process is never stopped (a Wine process is
    never stopped from here), so one sample's values are read a moment
    apart. With requests (a WindowsPlaceRequests) each sample
    also asks the start-up for every thread's place (take makes the
    request; poll, which the reader calls between its reads, takes the
    answer when it has come, so no read waits for it), and a sample whose
    request was answered has a row a thread as a Linux run's has: its id,
    whether it is the main thread, where it was (WINDOWS_IN_IMAGE or
    WINDOWS_OUTSIDE in the system call's place), its stack pointer, its
    instruction pointer and its call chain from the stack words the
    start-up gave (ImageCode's call_chain over the image's code, the
    image's file being the map's name with .exe). A sample taken while the
    request before it is still out asks none. Without requests, or while
    none has been answered, no thread's place is read (threads False:
    write_samples writes a row a sample). With bodies (ScriptBodies,
    --script-body) the scripts' bodies asked for too. chains as in
    Sampler."""
    stops = 0
    ran_words = "was in the image's code"
    unowned = "the image"

    def __init__(self, map_file, every, frame_file=None, watch=(), bodies=None, requests=None,
                 watch_file=None, watch_log=None, chains="all"):
        self.every, self.frame_file, self.chains = every, frame_file, chains
        rows, owner = windows_map(map_file)
        names = windows_globals(map_file)
        self.code = WindowsCode(rows, 0, Path(map_file).with_suffix(".exe"), owner)
        self.script_addrs = dict((n, names[n]) for n in SCRIPT_GLOBALS + (SCENARIO_GLOBAL,) if n in names) \
            if all(n in names for n in SCRIPT_GLOBALS) else {}
        self.start_watches(None, names, watch, watch_file, watch_log)
        self.samples, self.last, self.now, self.delta = [], 0.0, None, 0
        self.bodies = bodies
        # out: the rows of the sample whose request is out, filled by poll
        self.requests, self.maps, self.out = requests, [], None

    @property
    def threads(self):
        """Whether a sample has a thread's place (write_samples then writes
        a row a thread)."""
        return any(s[1] for s in self.samples)

    def places(self, answer):
        """A request's answer as a sample's thread rows."""
        rows = []
        for m in answer["places"]:
            tid, is_main = int(m.group(1), 16), bool(m.group(2))
            if m.group(9) or m.group(10):
                rows.append((tid, is_main, m.group(9) or m.group(10), None, None, []))
                continue
            pc, sp = int(m.group(3), 16), int(m.group(5), 16)
            words = [int(w, 16) for w in (m.group(7) or "").split()]
            data = struct.pack("<%dI" % len(words), *words)
            inside = self.code.read(pc, 1) is not None
            wanted = self.chains == "all" or self.chains == "main" and is_main
            rows.append((tid, is_main, WINDOWS_IN_IMAGE if inside else WINDOWS_OUTSIDE, sp, pc,
                         self.code.call_chain(sp, pc, data, lambda addr, n: None) if wanted else []))
        return rows

    def at(self, base):
        """The image is at base in the run's process: the globals moved
        there (once)."""
        delta = base - WINDOWS_BASE
        if not delta or self.delta:
            return
        self.delta = self.code.delta = delta
        self.script_addrs = dict((n, (a + delta) & 0xffffffff) for n, a in self.script_addrs.items())
        with self.watch_lock:
            self.watch_shift = delta            # the watches added later are moved as they come
            self.watches = [(spec,) + watch_moved(addr, steps, delta) + (kind,)
                            for spec, addr, steps, kind in self.watches]

    def due(self, now):
        """Whether a sample is due at now, by the caller's clock; take goes by the same one."""
        self.now = now
        return now - self.last >= self.every

    def take(self, read_mem, seconds, pid=None):
        self.last = time.monotonic() if self.now is None else self.now
        self.look_for_watches(seconds)
        rows = []
        if self.requests is not None and self.requests.begin():
            self.out = rows
        scripts = read_scripts(read_mem, self.script_addrs) if self.script_addrs else None
        if self.bodies is not None:
            self.bodies.take(read_mem, self.script_addrs, seconds, scripts[0] if scripts else None)
        if self.watches:
            vals = watched_row(read_mem, self.watches)
            if vals is not None:
                self.watched.append((seconds, vals))
        picture = None
        if self.frame_file is not None:
            try:
                raw = Path(self.frame_file).read_bytes()
                fn = frame_numbers(self.frame_file) if raw[:2] == b"BM" else None
                if fn:
                    picture = ("%08x" % (zlib.crc32(raw[54:]) & 0xffffffff), fn[2], fn[3])
            except OSError:
                pass
        self.samples.append((seconds, rows, scripts, picture))

    def poll(self, pid=None, last=False):
        """The request that is out, looked at once: its answer, when it has
        come, becomes its sample's thread rows; with last (the run's end)
        it is not waited for any longer. pid: the run's process, whose
        memory map then names what holds a place outside the image."""
        if self.requests is None or self.out is None:
            return
        answer = self.requests.answer(last)
        if answer is None:
            return
        if answer:
            self.out.extend(self.places(answer))
            if pid:
                self.maps = read_maps(pid) or self.maps
        self.out = None

    def where(self, addr):
        """An address outside the image's names: the DLL or host library
        the run's process maps there, with the offset from its first byte
        (and a host library's nearest exported name), when the map was
        read."""
        what = host_place(self.maps, addr) if self.maps else None
        if what and what.startswith("the host library ") and \
                what.split()[3].split("+")[0].lower().endswith(WINDOWS_MAPPED_SUFFIXES):
            what = "the DLL " + what[len("the host library "):]
        return "0x%08x (%s)" % (addr, what) if what else "0x%08x" % addr


class WindowsProgressReader(threading.Thread):
    """Reads the progress fields of the Windows run's image (fields:
    [(label, address in the image's map, struct format)]; the devices'
    counters, windows_progress_fields, and the sound work calls,
    windows_work_call) from the run's Wine process while it runs, every
    PROGRESS_INTERVAL seconds, as ProgressReader reads a Linux run's: rows
    of (seconds, values) when the values changed, from the first read. The
    process is looked for every WINDOWS_FIND_EVERY seconds until found
    (windows_image_process, by marker: the run's own HALO2_PORT_ROOT
    setting). With a sampler (WindowsSampler, --sample) its samples are
    taken from the same process when due. Reading ends when the process
    has ended (its memory reads nothing: the image's first bytes are read
    each time too) or at stop(); problem says why nothing was read, when
    nothing was."""

    def __init__(self, image, marker, fields, t0, sampler=None):
        threading.Thread.__init__(self, daemon=True)
        self.image, self.marker, self.fields, self.t0 = image, marker, list(fields), t0
        self.sampler = sampler
        self.rows, self.done = [], threading.Event()
        self.pid, self.problem = None, "the run's process was not found"

    def run(self):
        mem, last, searched, base = None, None, 0.0, None

        def read_mem(addr, n):
            if addr is None or addr <= 0 or n <= 0:
                return None
            try:
                mem.seek(addr)
                return mem.read(n)
            except (OSError, ValueError, OverflowError):
                return None
        try:
            while not self.done.wait(PROGRESS_INTERVAL):
                if mem is None:
                    if time.monotonic() - searched < WINDOWS_FIND_EVERY:
                        continue
                    searched = time.monotonic()
                    found = windows_image_process(self.image, self.marker)
                    if found is None:
                        continue
                    self.pid, base = found
                    try:
                        mem = open("/proc/%d/mem" % self.pid, "rb", buffering=0)
                    except OSError as e:
                        self.problem = "the run's process (%d) cannot be read: %s" % (self.pid, e.strerror)
                        return
                    if self.sampler is not None:
                        self.sampler.at(base)
                values, why = [], ""
                for label, address, fmt in [("the image's first bytes", WINDOWS_BASE, "<H")] + self.fields:
                    size = struct.calcsize(fmt)
                    try:
                        mem.seek(address - WINDOWS_BASE + base)
                        data = mem.read(size)
                    except (OSError, ValueError, OverflowError) as e:
                        data, why = b"", getattr(e, "strerror", None) or str(e)
                    if len(data) != size:
                        why = why or "it read %d bytes of %s" % (len(data), label)
                        break
                    values.append(struct.unpack(fmt, data)[0])
                if len(values) != len(self.fields) + 1:
                    if last is None and not (self.sampler and self.sampler.samples):
                        self.problem = "the run's process (%d) cannot be read: %s" % (self.pid, why)
                    return                   # the process has ended
                self.problem = ""
                values = tuple(values[1:])
                if self.fields and values != last:
                    last = values
                    self.rows.append((time.monotonic() - self.t0, last))
                if self.sampler is not None:
                    # the answer to the last sample's request for the
                    # threads' places, when it has come
                    self.sampler.poll(self.pid)
                    if self.sampler.due(time.monotonic()):
                        self.sampler.take(read_mem, time.monotonic() - self.t0, self.pid)
        finally:
            if self.sampler is not None:
                self.sampler.poll(self.pid, True)
            if mem is not None:
                mem.close()

    def stop(self):
        self.done.set()
        self.join(5)


def windows_host_path(path):
    """A host path as a Windows program under Wine names it (drive Z:,
    backslashes)."""
    return "Z:" + str(path).replace("/", "\\")


def windows_desktop_start(wine, image, rdir, size, name):
    """--windows-desktop: (the command, the batch file, its text) that start
    the image on a desktop of Wine's own with no display driver: Wine's
    explorer opens the desktop (explorer /desktop=NAME,SIZE,null) and runs
    cmd there with the batch file, which runs the image in rdir. A program
    started so has no standard output or error its starter can read, so
    the batch sends the image's to rdir's stdout.txt and stderr.txt (the
    files the plain start writes) and writes the image's exit status to
    status.txt ("status N", cmd's errorlevel: the whole status, signed).
    A percent sign in a path is doubled, as cmd reads the batch."""
    def quoted(path):
        return '"%s"' % windows_host_path(path).replace("%", "%%")
    batch = rdir / "start.bat"
    text = "\r\n".join([
        "@echo off",
        "cd /d " + quoted(rdir),
        "%s > %s 2> %s" % (quoted(image), quoted(rdir / "stdout.txt"), quoted(rdir / "stderr.txt")),
        "echo status %%errorlevel%% > %s" % quoted(rdir / "status.txt"),
    ]) + "\r\n"
    cmd = [wine, "explorer", "/desktop=%s,%s,null" % (name, size), "cmd", "/c", windows_host_path(batch)]
    return cmd, batch, text


def windows_desktop_status(text):
    """The image's whole exit status from the batch's status file (an
    unsigned 32-bit number), or None when the file has none."""
    m = WINDOWS_DESKTOP_STATUS_RE.search(text or "")
    return int(m.group(1)) & 0xffffffff if m else None


def windows_wait(cmd, cwd, env, stdout, stderr, preexec_fn, each=None):
    """Start a Wine command and wait for it to end: (its exit status, None).
    each: called at every step of the wait and once more after it (a
    FileLines that reads what the program has written so far).
    At Ctrl+C, which the program gets from the terminal too, it is waited
    for up to WINDOWS_INTERRUPT_WAIT seconds more (a second Ctrl+C ends
    that wait) and never stopped from here: (its status, or None when it had
    not ended; the seconds the wait had gone when the interrupt came).
    While it waits, Ctrl+C is only noted (InterruptNotes, in place of
    Python's handler, which raises): an exception raised just after the
    wait had collected the program's end, as when the interrupt ends the
    program, would lose its status (Python then reads 0)."""
    notes = InterruptNotes()
    noted = notes.times
    try:
        proc = subprocess.Popen(cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=stdout, stderr=stderr,
                                preexec_fn=preexec_fn)
        t0 = time.monotonic()
        while True:
            try:
                status = proc.wait(WINDOWS_WAIT_STEP)
            except subprocess.TimeoutExpired:
                status = None
            at = max(0.0, noted[0] - t0) if noted else None
            if each is not None:
                each()
            if status is not None:
                return status, at
            if noted and (len(noted) > 1 or time.monotonic() - noted[0] > WINDOWS_INTERRUPT_WAIT):
                return None, at
    finally:
        notes.close()


def windows_run(args, probe, rt, win, wrun, link, library, urows, elf_defined, elf_data, tables, wdem):
    """--windows-run SECONDS: the image for one C library DLL linked once
    more with a stand-in for every missing name (a function says its name
    and caller and ends the program with the Linux stand-ins' status; a
    global is zero-filled, at the size its Linux object gives it), and run
    under Wine as the probe runs its own: only in a prefix that needs no
    update (the probe's wine_ready; no wineboot is ever started), the
    host's address randomisation off, the output in files (a pipe can
    outlive the program), HALO2_PORT_ROOT the folder --port-root names
    (else a fresh one: run_root, the Linux run's rule), and the time
    limit the start-up's own (HALO2_PORT_WINDOWS_SECONDS: the program ends
    itself; a Wine process is never stopped from here). With
    --windows-desktop the image starts on a desktop of Wine's own with no
    display driver (windows_desktop_start), where its windows open and
    nothing reaches a display (the display's variables are taken out of
    its environment); its output and status come back through files, and
    the status file is waited for up to the time limit and
    WINDOWS_DESKTOP_GRACE more. Ctrl+C, which the program gets from the
    terminal too, ends the wait (windows_wait): the program is waited for a
    little more, never stopped, and the report and the deletion of the
    drive folders the run made go on (the Linux run is then left out). Returns the summary's
    lines; windows/run.log and run.txt keep the run."""
    functions, globals_ = [], []
    types = {}
    for syms in tables.values():
        for name, t, size in syms:
            if t in STRONG_TYPES or t in WEAK_TYPES:
                types[name] = t
    for g, d, n, count, refs_, where, with_ in urows:
        if library not in with_.split(", ") or n.startswith("__imp_"):
            continue
        e = windows_elf_name(n)
        is_data = types.get(e, "T") in "DBRGSCV" if e in types else \
            bool(n.startswith("?") and (MS_DATA_RE.match(n) or "(" not in d))
        if is_data:
            globals_.append((n, max(16, elf_data.get(e) or WINDOWS_GLOBAL_FLOOR)))
        else:
            functions.append((n, d, g))
    src, obj = win / "stand-ins.c", win / "stand-ins.obj"
    src.write_text(windows_standins_text(functions, globals_))
    if wrun(["clang", "--target=i686-pc-windows-msvc", "-O1", "-w", "-c", src, "-o", obj]).returncode:
        return ["  windows run: the stand-ins do not compile (windows/stand-ins.c)"]
    image = win / ("image-run-%s.exe" % library)
    p = link(library, image, more=[obj])
    if p.returncode != 0 or not image.exists():
        return ["  windows run: the image with stand-ins does not link: %s" % (
            (p.stdout + p.stderr).strip().splitlines() or ["?"])[-1][:200]]
    head = "  windows run (%s, %d stand-ins: %d functions, %d globals)" % (
        image.name, len(functions) + len(globals_), len(functions), len(globals_))
    ready = getattr(probe, "wine_ready", None)
    wine, why_not = ready() if ready else (None, "this tree's probe has no wine_ready")
    if not wine:
        return [head + ": linked, not run (%s)" % why_not]
    rdir = win / "run"
    rdir.mkdir()
    root, root_before, root_show = run_root(args.port_root, rdir)
    seconds = max(1, int(args.windows_run))
    # Wine turns a path's letters by the locale's character set: with "C" a
    # folder named outside ASCII cannot be opened
    env = dict(os.environ, WINEDEBUG="-all", LC_ALL="C.UTF-8", HALO2_PORT_ROOT="Z:" + str(root),
               HALO2_PORT_WINDOWS_SECONDS=str(seconds), **off_the_network(os.environ))
    # each thread's stack words at the time limit: as many as the Linux run
    # reads (THREAD_STACK_BYTES), unless the environment asks for its own
    # (an older start-up reads no such setting)
    env.setdefault(WINDOWS_STACK_WORDS_SETTING, str(THREAD_STACK_BYTES // 4))
    script = pad_script(args.press)
    if args.pad_script:
        env["HALO2_PORT_GAMEPAD_SCRIPT"] = str(Path(args.pad_script).resolve())
    elif script:
        (rdir / "gamepad-script.txt").write_text(runtime_pad_script(script))
        env["HALO2_PORT_GAMEPAD_SCRIPT"] = str(rdir / "gamepad-script.txt")
    frame_file = None
    if args.frame is not None:
        frame_file = rdir / "frame.bmp"
        env["HALO2_PORT_FRAME_FILE"] = str(frame_file)
        if args.frame > 0:
            env["HALO2_PORT_FRAME_NUMBER"] = str(args.frame)
    # --sample: the file the start-up is asked for the threads' places by
    # (WindowsPlaceRequests; a start-up that reads no such setting never
    # answers, and the samples then read no thread's place, as before)
    out_path, err_path = rdir / "stdout.txt", rdir / "stderr.txt"
    requests = None
    if getattr(args, "sample", None):
        requests = WindowsPlaceRequests(rdir / "places-request", err_path)
        env[WINDOWS_PLACES_FILE_SETTING] = str(requests.file)
    # the user's folders and files and this run's as the Windows program sees them
    windows_run_env(env)
    # what the run reached, read while it goes: the devices' counters as the
    # Windows build lays them out (windows_progress_fields), and the game's
    # sound work calls, where the link counts them (windows_work_call)
    map_rows = windows_map(image.with_suffix(".map"))[0]
    pfields, pnote = windows_progress_fields(probe, win, map_rows)
    counter = next((a for a, n in map_rows if n == "_" + WORK_COUNTER), None)
    if counter is not None:
        pfields.append((WORK_LABEL, counter, "<I"))
    # --sample: the game time, the script threads, the --watch values and
    # the frame file's picture, read from the same process while it runs
    sampler = WindowsSampler(image.with_suffix(".map"), args.sample, frame_file, args.watch,
                             script_bodies(args), requests, watch_file_of(args), win / WATCH_ADDED_FILE,
                             args.sample_chains or "all") \
        if getattr(args, "sample", None) else None
    reaper = False
    t0 = time.monotonic()
    reader = WindowsProgressReader(image, "HALO2_PORT_ROOT=" + env["HALO2_PORT_ROOT"], pfields, t0, sampler) \
        if pfields or sampler else None
    where, whole, waited_out, stopped_at = "", None, False, None
    # what the program says of the game's data, printed as it says it
    told = FileLines(err_path, say_data_line)
    if reader is not None:
        reader.start()
    if args.windows_desktop:
        # a desktop of Wine's own with no display driver: the image's output
        # and status come back through files (windows_desktop_start); Wine's
        # explorer returns when the batch has ended, and the status file is
        # still waited for, never anything stopped
        for name in WINDOWS_DESKTOP_UNSET:
            env.pop(name, None)
        desktop = "halo2-port-run-%d" % os.getpid()
        where = " on a desktop with no display driver (%s, %s)" % (desktop, args.windows_desktop)
        cmd, batch, text = windows_desktop_start(wine, image, rdir, args.windows_desktop, desktop)
        with open(batch, "w", newline="") as f:
            f.write(text)
        status_path = rdir / "status.txt"
        # the image's process is an orphan a few processes down: link.py its
        # parent while the run goes, so the counter can be read (a host may
        # let a process read only its descendants' memory)
        reaper = reader is not None and child_subreaper(True)
        with open(rdir / "wine-stdout.txt", "wb") as fo, open(rdir / "wine-stderr.txt", "wb") as fe:
            wine_status, stopped_at = windows_wait(cmd, rdir, env, fo, fe, getattr(rt, "no_randomisation", None),
                                                   told)
        until = time.monotonic() + WINDOWS_INTERRUPT_WAIT if stopped_at is not None else t0 + seconds + WINDOWS_DESKTOP_GRACE
        while True:
            whole = windows_desktop_status(status_path.read_text(errors="replace")) \
                if status_path.exists() else None
            if whole is not None or time.monotonic() > until:
                break
            try:
                time.sleep(0.5)
            except KeyboardInterrupt:
                stopped_at = time.monotonic() - t0 if stopped_at is None else stopped_at
                until = min(until, time.monotonic())
        waited_out = whole is None
        # the plain start's status is the low byte a Linux parent gets
        status = whole & 0xff if whole is not None else None
        for path in (out_path, err_path):
            if not path.exists():
                path.write_bytes(b"")
    else:
        with open(out_path, "wb") as fo, open(err_path, "wb") as fe:
            status, stopped_at = windows_wait([wine, str(image)], rdir, env, fo, fe,
                                              getattr(rt, "no_randomisation", None), told)
    took = time.monotonic() - t0
    if reader is not None:
        reader.stop()
    if reaper:
        child_subreaper(False)
    if stopped_at is not None:
        getattr(args, "interrupted", []).append("the Windows run (Ctrl+C after %.0f s)" % stopped_at)
    # each stream as the program wrote it, each byte one character
    # (latin-1, as the Linux run's run.log), its carriage returns taken out
    outs = out_path.read_bytes().decode("latin-1").replace("\r", "")
    errs = err_path.read_bytes().decode("latin-1").replace("\r", "")
    # the lists written on request (--sample's) are read from the run
    # folder's whole stream (samples.tsv has them); the report and run.log
    # go on without them, one line in each one's place in run.log
    asked_lists, errs = windows_request_lists(errs, lambda l: (
        "(port/link.py: the threads' places at request %d, %d lines, left out here: windows/run/stderr.txt has "
        "them, samples.tsv their names)" % (l["number"], l["lines"])))
    if requests is not None and requests.file.exists():
        requests.file.unlink()
    wine_errs = None
    if args.windows_desktop:
        wine_errs = (rdir / "wine-stderr.txt").read_bytes().decode("latin-1").replace("\r", "")
        head_line = "%s under Wine%s, %.1f s, exit %s (the program's status %s; Wine's explorer exit %s)" % (
            image.name, where, took, status, "0x%08X" % whole if whole is not None else "not written",
            wine_status)
    else:
        head_line = "%s under Wine, %.1f s, exit %s" % (image.name, took, status)
    if stopped_at is not None:
        head_line += " (Ctrl+C after %.0f s)" % stopped_at
    # run.log keeps each stream's last RUN_LOG_KEEP characters; the run
    # folder keeps each whole (windows/run/stdout.txt, stderr.txt), and the
    # log's first line names each stream it cut (windows_log_cut)
    log_cut = windows_log_cut(outs, errs, wine_errs)
    if log_cut:
        head_line += "; " + log_cut
    write_log(win / "run.log", head_line + "\n", windows_run_log(outs, errs, wine_errs))
    rows, _ = windows_map(image.with_suffix(".map"))
    keys = [a for a, n in rows]
    mdem = dict(wdem)
    both = outs + errs
    started = "start-up done; calling main" in both
    rlines = []
    m = WINDOWS_MISSING_RE.search(both)
    c = WINDOWS_CRASH_RE.search(both)
    if m:
        caller = int(m.group(4), 16) - int(m.group(5), 16) + WINDOWS_BASE
        mdem.update(demangle_all([n for a, n in rows[max(0, bisect.bisect_right(keys, caller) - 1):][:1]]))
        stop = "stopped at the first missing function: %s (%s), called from %s" % (
            m.group(2), m.group(1), windows_where(rows, keys, mdem, caller - 1))
        rlines.append(("missing", m.group(1), m.group(2), m.group(3), windows_where(rows, keys, mdem, caller - 1)))
    elif c:
        base = int(c.group(3), 16)
        at = int(c.group(2), 16) - base + WINDOWS_BASE
        at_inside = 0 <= at - WINDOWS_BASE < 0x4000000
        # the stack's words in the image's range: a caller only where the
        # image's bytes show a call just before it (a return address); the
        # others are data or stale, and are left out
        stacked = [w - base + WINDOWS_BASE for w in [int(w, 16) for w in (c.group(6) or "").split()[:16]]
                   if 0 <= w - base < 0x4000000]
        code = pe_reader(image)
        callers = [a for a in stacked if code is None or follows_call(code(a - WINDOWS_BASE - 7, 7))]
        inside = ([at] if at_inside else []) + callers
        mdem.update(demangle_all(sorted(set(rows[bisect.bisect_right(keys, a) - 1][1] for a in inside
                                            if bisect.bisect_right(keys, a) > 0))))
        words = windows_exception_words(c.group(1))
        stop = "crashed (exception 0x%s%s) %s%s" % (
            c.group(1), ", " + words if words else "", "in " + windows_where(rows, keys, mdem, at) if at_inside
            else "at 0x%s, outside the image" % c.group(2),
            ", %s 0x%s" % (c.group(4), c.group(5)) if c.group(4) else "")
        rlines.append(("crash", c.group(1), stop, "", ""))
        for a in callers:
            rlines.append(("stack", "", windows_where(rows, keys, mdem, a - 1), "", ""))
        if callers:
            stop += "; the image's return addresses on its stack: " + ", ".join(
                windows_where(rows, keys, mdem, a - 1) for a in callers[:4])
        if code is not None and len(callers) < len(stacked):
            stop += " (%d other word%s in the image's range left out: no call just before %s)" % (
                len(stacked) - len(callers), "" if len(stacked) - len(callers) == 1 else "s",
                "it" if len(stacked) - len(callers) == 1 else "them")
            rlines.append(("stack", "left out", "%d words in the image's range with no call just before them" %
                           (len(stacked) - len(callers)), "", ""))
    elif stopped_at is not None:
        stop = "interrupted (Ctrl+C) after %.0f s: %s" % (
            stopped_at, "the program ended with exit %s" % status if status is not None else
            "the program had not ended %d s later (it got the interrupt too; nothing was stopped)" %
            WINDOWS_INTERRUPT_WAIT)
    elif waited_out:
        stop = "no status after %.0f s: the batch on the desktop did not end (Wine's own standard error is in " \
               "run.log); nothing was stopped" % took
    elif status == WINDOWS_TIME_STATUS or "still running after" in both:
        stop = "still going after %d s (the start-up ended it)" % seconds
    else:
        stop = "ended with exit %s" % status
    rlines.append(("status", str(status), stop, "%.1f s" % took, "" if started else "the start-up did not finish"))
    # how the run ended, in one row whatever the kind, as the Linux run's
    # run.txt has it ("ended", kind, the words of the status row)
    rlines.append(("ended", windows_end_kind(m, c, stopped_at is not None, waited_out, status,
                                             "still running after" in both), stop, "", ""))
    if args.windows_desktop:
        rlines.append(("desktop", desktop, args.windows_desktop + ", no display driver",
                       "the program's status 0x%08X" % whole if whole is not None else "no status written", ""))
    pads = RUNTIME_PAD_RE.findall(both)
    if pads:
        rlines.append(("pad", "runtime", "%d lines; last: %s" % (len(pads), pads[-1]), "", ""))
    note = ""
    drows, dnote = data_words(both)
    rlines.extend(drows)
    if dnote:
        note += "; " + dnote
    if log_cut:
        # the streams windows/run.log keeps only the end of
        rlines.append(("log", "cut", log_cut, "run.log", ""))
        note += "; " + log_cut
    # the threads' places the start-up wrote at its time limit
    trows, tnote = windows_thread_places(errs, rows, keys, mdem, pe_reader(image))
    rlines.extend(trows)
    if tnote:
        note += "; " + tnote
    if reader is not None and pfields:
        # what it reached while it ran (WindowsProgressReader), in
        # progress.tsv and the words of the Linux run's progress row
        if reader.rows:
            with open(win / "progress.tsv", "w") as fo:
                fo.write("seconds\t" + "\t".join(f[0] for f in pfields) + "\n")
                for t, v in reader.rows:
                    fo.write("%.2f\t%s\n" % (t, "\t".join(str(x) for x in v)))
            psum = progress_summary(pfields, reader.rows)[0]
            rlines.append(("progress", "", psum, "progress.tsv", pnote))
            note += "; what it reached (windows/progress.tsv): %s%s" % (psum, "; " + pnote if pnote else "")
        else:
            rlines.append(("progress", "", "", "", "not read: " + reader.problem + ("; " + pnote if pnote else "")))
            note += "; what it reached: not read (%s)" % reader.problem
    elif pnote:
        rlines.append(("progress", "", "", "", pnote))
    if sampler is not None:
        # the samples' files in windows/ and the Linux run's samples rows
        if sampler.samples:
            def game_code(fn):
                # a game file's object or a keep unit's, by the map's owner
                # (none known: every name counts)
                o = fn[2] or ""
                return not o or (o.endswith(".obj") and ":" not in o and not o.startswith(WINDOWS_PORT_OBJECTS))
            snote, slines = write_samples(win, sampler, sampler.where, game_code)
            rlines.extend(slines)
            note += "; samples: " + snote
            if requests is not None:
                rlines.append(("samples", "threads' places", requests.words(), "samples.tsv",
                               "%d lists in the run's standard error" % len(asked_lists)))
        else:
            rlines.append(("samples", "", "", "", "none taken: " + reader.problem))
            note += "; samples: none taken (%s)" % reader.problem
    if frame_file is not None:
        fn = frame_numbers(frame_file)
        fnote = "the newest frame: %d x %d, %d pixels not black, %d distinct colours" % fn[:4] if fn \
            else "no frame file was written"
        rlines.append(("frame", "", fnote, "", ""))
        note += "; " + fnote
    # what the run left on its drives, and what it made deleted, both by
    # the Linux run's rules (drive_summary, remove_run_files): a drive
    # folder a --port-root folder held before the run is never touched
    drives = drive_summary(root) or "none"
    rlines.append(("drives", "", drives, root_show, ""))
    note += "; the drives after the run (%s): %s" % (root_show, drives)
    if not args.keep_run_files:
        gone = remove_run_files(root, root_before, [frame_file, companion_file(frame_file)] if frame_file else [])
        if gone:
            note += "; " + gone + " (--keep-run-files keeps them)"
            rlines.append(("deleted", "", gone, root_show, ""))
        if not args.port_root:
            shutil.rmtree(root, ignore_errors=True)
    with open(win / "run.txt", "w") as f:
        for r in rlines:
            f.write("\t".join(r) + "\n")
    return [head + " under Wine%s, %.1f s, exit %s: %s%s%s (windows/run.log, run.txt)" % (
        where, took, status, "" if started else "(the start-up did not finish) ", stop, note)]


# ------------------------------------------- names inside another object

INSIDE_COLUMNS = ("verdict", "name", "mangled", "bytes", "record", "at", "record's bytes", "why", "defined in",
                  "record defined in", "in the known list")


FIELDS_KEPT_FILE = "places.json"             # in inside_fields' folder: its answers, for --reuse


def inside_fields(inside, files, compile_cmd, outdir, jobs, reuse=False):
    """Where the records begin that the game's source names without an address
    but defines names with one as fields of ("#define g_48574c
    (g_frame_storage.fog_mode.value)"): ({the record's name in the objects:
    its retail address}, faults: a line for each name defined at another
    place than its address says, the files that define such names, those of
    them the compiler could not read). Each file is asked with a small file
    that includes it (inside.field_text), in outdir; a header that does not
    stand by itself is read through the first source file that names it. With
    reuse the answers of the last time are taken while the command,
    inside.py, the compilers and the texts of the files and of every header
    are the same (the objects' own rule)."""
    kept = outdir / FIELDS_KEPT_FILE
    asks = [list(compile_cmd), hashlib.sha256(Path(inside.__file__).read_bytes()).hexdigest(), list(files),
            [made_of(f) for f in files]]
    if reuse:
        try:
            told = json.loads(kept.read_text())
            if told["asks"] == asks and None not in asks[3]:
                bases, faults = inside.bases_of([tuple(p) for p in told["places"]])
                return bases, faults, told["asked"], told["unread"]
        except (OSError, ValueError, KeyError, TypeError):
            pass                                 # none yet, or not whole: they are asked again
    if outdir.exists():
        shutil.rmtree(outdir)
    outdir.mkdir(parents=True)
    texts = dict((f, (ROOT / f).read_text(errors="replace")) for f in files)
    asked = [f for f in files if inside.field_names(texts[f])]

    def ask(f):
        names, refused, through = inside.field_names(texts[f]), [], f
        made = outdir / (re.sub(r"\W", "_", f) + ".cpp")
        obj = made.with_suffix(".o")
        while True:
            made.write_text(inside.field_text(str(ROOT / through), names, refused))
            p = run(list(compile_cmd) + ["-c", "-o", os.path.relpath(obj, ROOT), os.path.relpath(made, ROOT)])
            if p.returncode == 0:
                break
            more = [n for n in inside.field_errors(p.stderr) if refused.count(n) < 2]
            if not more:
                here = re.compile(r'^[ \t]*#[ \t]*include[ \t]+"(?:[^"\n]*/)?%s"' % re.escape(os.path.basename(f)), re.M)
                through = next((s for s in files if s.endswith(".cpp") and here.search(texts[s])), None) \
                    if through == f and f.endswith(".h") else None
                if through is None:
                    return f, None
                refused = []                    # (refused for what the header lacked)
            refused += more
        try:
            got = inside.field_places(inside.Elf(obj.read_bytes()), names)
        except (OSError, ValueError, IndexError, struct.error):
            return f, None
        return f, [(f,) + place for place in got]
    places, unread = [], []
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as pool:
        for f, got in pool.map(ask, asked):
            if got is None:
                unread.append(f)
            else:
                places += got
    kept.write_text(json.dumps({"asks": asks, "places": places, "asked": asked, "unread": unread}))
    _WRITTEN[str(kept)] = set(f for one in files for f, digest in source_files(one) or ())
    bases, faults = inside.bases_of(places)
    return bases, faults, asked, unread


def inside_plan(inside, tables, index, whole, known=True, bases=None):
    """The names that lie inside another object: (port/link/inside.py's rows,
    the known list's rows no pair answers any more). whole: every game file is
    in the link, so a listed pair it lacks is gone from the source; known:
    whether the known list is asked, or read_known's of another; bases:
    inside_fields' addresses of the records whose names give none."""
    objs = {}

    def load(key):
        if key not in objs:
            try:
                objs[key] = inside.Elf((ROOT / key).read_bytes())
            except (OSError, ValueError, IndexError, struct.error):
                objs[key] = None
        return objs[key]

    def aligned(key, name):
        """What in an object's code needs a table's alignment, in words."""
        try:
            q = run([find_tool("objdump") or "objdump", "-dr", "--no-show-raw-insn", key])
            wrong = q.stderr.strip()[-120:] if q.returncode else ""
        except OSError as e:
            wrong = str(e)
        return "its file's code cannot be read (objdump: %s) and may need its alignment (16)" % wrong if wrong else \
            inside.aligned_use(q.stdout, name)
    path = ROOT / inside.KNOWN_FILE
    listed = known if isinstance(known, dict) else inside.read_known(path.read_text()) if known and path.exists() \
        else None
    rows = inside.plan(tables, load, lambda keys, names: data_offsets([ROOT / k for k in keys], names),
                       lambda ident: any("[" in d[2] for d in index.var_decls.get(ident, ())), listed, bases, aligned)
    return rows, inside.gone(rows, listed) if listed and whole else []


def inside_failing(rows):
    """The rows that have to be joined and cannot be."""
    return [r for r in rows if r.verdict == "cannot be joined"]


def write_inside(path, rows, obj_src):
    """inside.tsv: the joined names first, the constants last."""
    order = ("cannot be joined", "joined", "apart", "constant")
    with open(path, "w") as f:
        f.write("\t".join(INSIDE_COLUMNS) + "\n")
        for r in sorted(rows, key=lambda r: (order.index(r.verdict), r.record, r.at)):
            f.write("\t".join((r.verdict, r.ident, r.name, str(r.size), r.record, "0x%x" % r.at, str(r.record_size),
                               r.why, ", ".join(obj_src.get(h, h) for h in r.homes) or "no file of this link",
                               obj_src.get(r.record_home, r.record_home or ""), r.state)) + "\n")


def inside_lines(inside, rows, gone):
    """The summary's lines: the names joined, by record; the objects that are
    no record; the constants; then a line for each pair the known list lacks
    or the rule would now decide otherwise, and each that cannot be joined."""
    joined = collections.OrderedDict()
    for r in inside.to_join(rows):
        joined.setdefault(r.record, []).append("%s +0x%x" % (r.ident, r.at))
    apart = collections.Counter(r.record for r in rows if r.verdict == inside.APART)
    constants = [r for r in rows if r.verdict == inside.CONSTANT]
    differ = [r for r in constants if "DIFFER" in r.why]
    new = [r for r in rows if r.state == "new"]
    lines = ["names inside another object (inside.tsv): %d joined to %d records (%s); left apart: %d names in %d "
             "objects that are declared too long or are no one record (%s); %d constants, %s; held to %s: %d new, %d "
             "gone%s" % (
                 sum(len(v) for v in joined.values()), len(joined),
                 "; ".join("%s: %s" % (k, ", ".join(v)) for k, v in joined.items()) or "none",
                 sum(apart.values()), len(apart),
                 ", ".join("%s %d" % kv for kv in sorted(apart.items())) or "none", len(constants),
                 "the start values the same wherever both hold one" if not differ else
                 "START VALUES THAT DIFFER: %s" % ", ".join("%s in %s" % (r.ident, r.record) for r in differ[:8]),
                 inside.KNOWN_FILE, len(new), len(gone),
                 " (%s: delete the row)" % ", ".join("%s in %s" % (n, r) if n != "*" else r for r, n in gone)
                 if gone else "")]
    lines += ["  new: %s at %s+0x%x: %s (%s)" % (r.ident, r.record, r.at, r.verdict, r.why) for r in new]
    said = collections.OrderedDict()
    for r in rows:
        if r.state.startswith("listed"):
            said.setdefault((r.record, r.state), []).append("%s +0x%x" % (r.ident, r.at))
    lines += ["  %s: %s: %s" % (record, state, ", ".join(names[:4]) + (
        " and %d more" % (len(names) - 4) if len(names) > 4 else "")) for (record, state), names in said.items()]
    lines += ["  CANNOT BE JOINED: %s at %s+0x%x: %s" % (r.ident, r.record, r.at, r.why) for r in inside_failing(rows)]
    return lines


def past_places(built, path, jobs):
    """(the lines for the places the objects name outside their variables,
    those places): port/link/past.py over the link's objects as they were
    compiled, and past.tsv when it finds one."""
    past = load_past()
    files = dict((str(ROOT / r["object"]), r["file"]) for r in built)
    # the port's C files are always optimised (their folders' commands)
    places, total, unread = past.outside(files, jobs, [o for o, f in files.items() if f.endswith(".c")])
    if path.exists():
        path.unlink()
    lines = ["places past a variable's end: %s of the %d places the objects name in a variable%s" % (
        "%d (past.tsv)" % len(places) if places else "none", total,
        "; %d objects not read" % len(unread) if unread else "")]
    if places:
        dem = demangle_all(set(p.name for p in places))
        with open(path, "w") as f:
            f.write("variable\tmangled\tbytes\tplace\tfile\tsection\n")
            for p in places:
                f.write("%s\t%s\t%d\t%d\t%s\t%s\n" % (dem.get(p.name, p.name), p.name, p.size, p.at,
                                                     files[str(p.object)], p.section))
        for p in places[:12]:
            lines.append("  PAST A VARIABLE: %s names %s (%d bytes) at %+d (%s)" % (
                files[str(p.object)], dem.get(p.name, p.name), p.size, p.at, p.section))
    return lines, places


def inside_join(inside, rows, keys, paths, outdir, spell, load=None):
    """The joined rows' objects written anew in outdir: paths with the new
    ones in their places. keys: the objects' names in rows, beside paths."""
    if outdir.exists():
        shutil.rmtree(outdir)
    if not inside.to_join(rows):
        return list(paths)
    outdir.mkdir(parents=True)

    def write(key, path, data):
        new = outdir / Path(path).name
        new.write_bytes(data)
        return new
    new = inside.join(rows, dict(zip(keys, paths)), lambda p: Path(p).read_bytes(), write, load or inside.Elf, spell)
    return [new.get(k, p) for k, p in zip(keys, paths)]


# ------------------------------------------------- replaced game objects

# A Linux-named link's member call is the host's (the object first on the
# stack, the caller takes the arguments off), so an object whose table of
# virtual functions the game source builds by hand from standard calls
# cannot be called through its class there. port/link/member_tables.cpp
# gives each such object a twin of the same name whose entries take the
# host's call and pass it on through the game's own table, and marks the
# name; here the game file's definition is made weak in the link's copy of
# its object, so every reference reaches the twin.

def port_replacements(tables, built, port_built):
    """The game names a port object says it takes the place of: a constant
    named REPLACES_PREFIX + name in the port object's symbol table, beside
    its own strong definition of name (port/link/member_tables.cpp, in a
    Linux-named link). Returns (rows, weaken): rows are [name, the port
    file, its size there, the game file whose definition steps aside, its
    size there, status]; weaken is {game object: names to make weak in the
    link's copy of it}, so the linker keeps the port's definition for every
    reference, that game file's own too. A mark in an object that does not
    define the name replaces nothing, and says so."""
    port_objs = dict((r["object"], r["file"]) for r in port_built)
    game_objs = dict((r["object"], r["file"]) for r in built)
    marks = []
    for obj in sorted(port_objs):
        syms = tables.get(obj, ())
        own = dict((n, s) for n, t, s in syms if t in STRONG_TYPES)
        for n, t, s in syms:
            if n.startswith(REPLACES_PREFIX) and t not in UNDEF_TYPES:
                marks.append((n[len(REPLACES_PREFIX):], obj, own))
    rows, weaken = [], collections.defaultdict(set)
    if not marks:
        return rows, weaken
    wanted = set(m[0] for m in marks)
    game_defs = collections.defaultdict(list)
    for g in sorted(game_objs):
        for n, t, s in tables.get(g, ()):
            if n in wanted and t in STRONG_TYPES:
                game_defs[n].append((g, s))
    for name, obj, own in sorted(marks):
        if name not in own:
            rows.append([name, port_objs[obj], "", "", "", "not replaced: the port file marks the name but "
                         "does not define it"])
            continue
        if not game_defs.get(name):
            rows.append([name, port_objs[obj], str(own[name]), "", "", "no built game file defines it: the "
                         "port's definition is the only one"])
            continue
        for g, s in game_defs[name]:
            weaken[g].add(name)
            rows.append([name, port_objs[obj], str(own[name]), game_objs[g], str(s),
                         "replaced" if s == own[name] else "replaced (the sizes differ)"])
    return rows, weaken


# ------------------------------------------- one name, two files' work

# A name one of the port's files and a game file both define, and a name
# nobody does: port/link/whole.py has the rule for the first and the search
# for the second; what is here gives it the objects of a link and says what
# came of it, for the Linux program and the Windows ones in the same words.

def whole_known(whole, root=None):
    """(doubled_known.tsv, missing_known.tsv) as {name: (what it says, why)}."""
    root = Path(root) if root is not None else ROOT
    got = []
    for path, sides in ((whole.DOUBLED_FILE, whole.SIDES), (whole.MISSING_FILE, (whole.REACHED, whole.NOT_REACHED))):
        try:
            got.append(whole.read_known((root / path).read_text(encoding="utf-8"), sides))
        except OSError:
            got.append({})
        except ValueError as e:
            sys.exit("port/link.py: %s: %s" % (path, e))
    return got


def known_as_spelled(known, names):
    """doubled_known.tsv's rows for names as another compiler spells them:
    the list has the port's compiler's, which hold a class's table of
    virtual functions and a global's type in another way."""
    def plain(text):
        return re.sub(r"^const |::`vftable'$", "", bare_name(text))
    said = dict((plain(d), known[n]) for n, d in demangle_all(set(known)).items() if n in known)
    return dict((n, said[plain(d)]) for n, d in demangle_all(set(names)).items() if n in names and plain(d) in said)


def doubled_names(tables, built, port_built, leave=()):
    """{name: (the game object, the port object, whether the port's is a
    placeholder: weak, so any other definition takes its place)} for every
    name both define, but the ones in leave and GCC's own helpers, which
    every object that needs one has, all alike."""
    ours, got = {}, {}
    for r in port_built:
        for n, t, s in tables.get(r["object"], ()):
            if n.startswith("__x86.get_pc_thunk."):
                continue
            if t in STRONG_TYPES or t in WEAK_TYPES and n not in ours:
                ours[n] = r["object"], t in WEAK_TYPES
    for r in built:
        for n, t, s in tables.get(r["object"], ()):
            if n in ours and n not in leave and (t in STRONG_TYPES or t in WEAK_TYPES):
                if t in STRONG_TYPES or n not in got:
                    got[n] = (r["object"],) + ours[n]
    return got


def set_doubles_aside(whole, rows, doubles, keys, paths, outdir, load, spell):
    """paths with a copy in outdir for each object that gives a definition up
    (whole.set_aside); a placeholder gives way in the linker's own hands."""
    if outdir.exists():
        shutil.rmtree(outdir)
    outdir.mkdir(parents=True)

    def write(key, path, data):
        new = outdir / Path(path).name
        new.write_bytes(data)
        return new
    new = whole.set_aside([r for r in rows if not doubles[r.name][2]], dict(zip(keys, paths)),
                          lambda p: Path(p).read_bytes(), write, load, spell)
    return [new.get(k, p) for k, p in zip(keys, paths)]


def table_size(tables, key, name):
    return next((s for n, t, s in tables.get(key, ()) if n == name), None)


def write_doubled(path, rows, doubles, known, dem, file_of, image_sizes, sizes, windows):
    """doubled.tsv: every name the port and the game both define, whose the
    programs hold and why. sizes: {name: (the game's, the port's)}, from
    the objects; windows: {name: the file each Windows program has it
    from}, or None without one. Returns the sentences for a program that
    holds another one than the rule says."""
    wrong = []
    with open(path, "w") as f:
        f.write("name\tmangled\tkept\tthe game's file\tits size there\tthe port's file\tits size there\twhy\t"
                "size in the Linux program\tthe Windows programs have it from\tport/link/doubled_known.tsv\n")
        for r in rows:
            game, port = sizes[r.name]
            here, mine, other = image_sizes.get(r.name), *((game, port) if r.kept == "game" else (port, game))
            if here is not None and mine is not None and here != mine:
                wrong.append("the Linux program holds %s with %d bytes, and the %s's has %d" % (
                    bare_name(dem.get(r.name, r.name)), here, r.kept, mine))
            # (a name joined to a record is in the record's file, another of the game's)
            there = sorted(windows.get(r.name, ())) if windows is not None else []
            astray = [x for x in there if x.startswith("port/") != (r.kept == "port")]
            if astray:
                wrong.append("a Windows program has %s from %s, and the rule says the %s's" % (
                    bare_name(dem.get(r.name, r.name)), ", ".join(astray), r.kept))
            f.write("\t".join((dem.get(r.name, r.name), r.name, r.kept, file_of(r.game), str(game or ""), file_of(r.port),
                               str(port or ""), r.why, str(here or ""), ", ".join(there),
                               "%s: %s" % known[r.name] if r.name in known else "no row yet")) + "\n")
    return wrong


def write_missing(path, programs, dem, file_of):
    """missing.tsv: every function and variable a program lacks. programs:
    [(which one, [whole.Lack])]."""
    with open(path, "w") as f:
        f.write("program\tname\tmangled\tthe program comes to it\tasked for by\tthrough (the nearest first)\taccepted\t"
                "why (port/link/missing_known.tsv)\n")
        for what, lacks in programs:
            for l in sorted(lacks, key=lambda l: (not l.reached, l.name)):
                f.write("\t".join((what, dem.get(l.name, l.name), l.name, "yes" if l.reached else "no",
                                   file_of(l.asked_by) if l.asked_by else "",
                                   " <- ".join(bare_name(dem.get(n, n)) for n in l.way),
                                   "" if not l.reached else "yes" if l.known else "NO", l.why)) + "\n")


def lack_said(lack, dem, file_of):
    """One missing name the program can come to, and how, in words."""
    way = [bare_name(dem.get(n, n)) for n in lack.way]
    return "%s (%s%s)" % (bare_name(dem.get(lack.name, lack.name)),
                          "from %s" % way[0] if way else "asked for by %s" % file_of(lack.asked_by),
                          ", by %s" % way[1] if len(way) > 1 else "")


def lacks_line(what, lacks, dem, file_of, most=None):
    """What one program lacks and can come to, each by its name; most: how
    many are named (all without it)."""
    names = [lack_said(l, dem, file_of) for l in lacks[:most]]
    return "%s can come to %d function%s or variable%s nobody has written: %s%s" % (
        what, len(lacks), "" if len(lacks) == 1 else "s", "" if len(lacks) == 1 else "s", "; ".join(names),
        "; and %d more" % (len(lacks) - len(names)) if len(lacks) > len(names) else "")


def two_programs_lines(args, pairs):
    """The lines about the game's objects for the two systems, held against
    each other (port/link/two_programs_test.py). A function that asks the C
    library for one thing on Linux and for another on Windows may round
    differently, and one that makes its calls in another order (looked at in
    an unoptimised build) does something else: a network game between the two
    drifts apart. Such a function is named, here and in the summary's end
    (args.two_programs). It fails nothing, for either program plays by
    itself."""
    pairs = [(str(a), str(b)) for a, b in pairs if a.exists() and b.exists()]
    args.two_programs = []
    if not pairs:
        return []
    both = load_two_programs()
    plain = not both.optimised(game_command(args, load_probe())[0])
    total, same, rows, turned = both.compare(pairs, args.jobs, plain)
    dem = demangle_all(sorted(set(n for _, name, a, b in rows + turned for n in [name] + [c for c in (a, b) if isinstance(c, str)])))
    args.two_programs = ["%s (src/%s.cpp) asks for %s on Linux and %s on Windows" % (
        bare_name(dem.get(name, name)), stem, ", ".join(left) or "nothing", ", ".join(right) or "nothing")
        for stem, name, left, right in rows]
    args.two_programs += ["%s (src/%s.cpp) calls %s on Linux where it calls %s on Windows" % (
        bare_name(dem.get(name, name)), stem, bare_name(dem.get(left, left)), bare_name(dem.get(right, right)))
        for stem, name, left, right in turned]
    if total and same < both.SAME_AT_LEAST * total and getattr(args, "asked_whole", False):
        args.two_programs.append("only %.1f %% of the functions have the same instructions, and %.0f %% is usual: a flag or a "
                                 "header is not the same for both" % (100 * same / total, 100 * both.SAME_AT_LEAST))
    return ["held against the Linux program: %d game functions in both, %d with the same instructions (%.1f %%); %s" % (
        total, same, 100 * same / max(total, 1), "; ".join(
            ["all ask the system for the same" if not rows else
             "WRONG: %d ask%s the system for something else" % (len(rows), "s" if len(rows) == 1 else "")] +
            (["all make their calls in the same order" if not turned else
              "WRONG: %d make%s %s calls in another order" % (len(turned), *(("s", "its") if len(turned) == 1 else ("", "their")))]
             if plain else [])))] + [
        "  " + l for l in args.two_programs[:20]]


def lacks_known_lines(what, lacks, dem):
    """The lines for the missing names nothing fails for: what the program
    never comes to, and what a person has accepted."""
    lines = []
    never = [l for l in lacks if not l.reached]
    if never:
        lines.append("%s lacks %d function%s or variable%s that it never comes to: %s" % (
            what, len(never), "" if len(never) == 1 else "s", "" if len(never) == 1 else "s", "; ".join(
                "%s%s" % (bare_name(dem.get(l.name, l.name)), " (%s)" % l.why if l.why else
                          " (not in port/link/missing_known.tsv yet)") for l in never[:12])))
    taken = [l for l in lacks if l.reached and l.known]
    if taken:
        lines.append("%s can come to %d that nobody has written, known and accepted (port/link/missing_known.tsv): %s" % (
            what, len(taken), "; ".join("%s (%s)" % (bare_name(dem.get(l.name, l.name)), l.why) for l in taken)))
    return lines


def doubled_lines(rows, dem, file_of, gone):
    """The summary's lines for the names the port and the game both define:
    every one, with whose the programs hold."""
    if not rows and not gone:
        return []
    lines = ["defined by the port and by the game's source: %d (doubled.tsv); the rule for both programs is in port/link/"
             "whole.py" % len(rows)]
    for r in rows:
        lines.append("  %s: the %s's (%s), not the %s's (%s); %s%s" % (
            bare_name(dem.get(r.name, r.name)), r.kept, file_of(r.port if r.kept == "port" else r.game),
            "game" if r.kept == "port" else "port", file_of(r.game if r.kept == "port" else r.port), r.why,
            "" if not r.state else ". NEW: read both and add a row to port/link/doubled_known.tsv" if r.state == "new" else
            ". CHANGED: %s" % r.state))
    for name in gone:
        lines.append("  %s: no longer defined twice: its row in port/link/doubled_known.tsv can go" % bare_name(
            dem.get(name, name)))
    return lines


# ------------------------------------------- the game's C runtime calls

# The game's objects call C runtime functions (memset, sqrt, strncpy, ...)
# that no object of the link defines: the console's C library was linked
# into the game; here the host's libraries define them. game_runtime_plan
# lists each such name and where its definition comes from: a port file
# that defines GAME_RUNTIME_PREFIX + name (port/link/game_runtime.c: the
# host C library's function where its meaning is the one the game uses,
# otherwise the port's own), to which the link's copies of the game's
# objects are pointed; otherwise the host's library itself. The port's own
# code keeps calling the host's library by the plain name. --count-calls
# puts a counting entry in front of every such call of the game's
# (count_calls_text), so a run says which of them the game calls.


def game_runtime_plan(tables, built, port_built, host):
    """([row], {game object: {name: new name}}): a row for each C runtime
    name the game's objects call that no object of the link defines and
    that the host's libraries define as code, or that a port file defines
    under GAME_RUNTIME_PREFIX + name: [name, kind (runtime or
    compiler-helper), game objects, port objects, the port file that
    defines it for the game ("" if none), the host file that defines it
    ("" if none)]. The map points the game objects' calls at the port's
    definitions (none when no port file defines one)."""
    defined = set()
    for syms in tables.values():
        defined.update(n for n, t, size in syms if t not in UNDEF_TYPES)
    gref, pref = collections.defaultdict(set), collections.defaultdict(set)
    for refs_of, rs in ((gref, built), (pref, port_built)):
        for r in rs:
            for n, t, size in tables.get(r["object"], ()):
                if t in UNDEF_TYPES:
                    refs_of[n].add(r["object"])
    port_defs = {}
    for r in port_built:
        for n, t, size in tables.get(r["object"], ()):
            if t in STRONG_TYPES and n.startswith(GAME_RUNTIME_PREFIX) and len(n) > len(GAME_RUNTIME_PREFIX):
                port_defs.setdefault(n[len(GAME_RUNTIME_PREFIX):], r["file"])
    rows, renames = [], collections.defaultdict(dict)
    for n in sorted(gref):
        if n in defined or not (n in host.code or n in port_defs):
            continue
        # grouped as undefined.tsv groups a name (group_of): a support file's first
        kind = "compiler-helper" if n in host.helper else "runtime"
        rows.append([n, kind, sorted(gref[n]), sorted(pref.get(n, ())), port_defs.get(n, ""),
                     host.helper.get(n) or host.runtime.get(n) or ""])
        if n in port_defs:
            for o in gref[n]:
                renames[o][n] = GAME_RUNTIME_PREFIX + n
    return rows, renames


COUNT_HEAD = """# generated by port/link.py --count-calls: a counting entry for each C
# runtime name the game's objects call (runtime-calls.tsv). The game's
# objects call the entry in place of the name; it adds one to the name's
# counter in %s, which the run reads while it goes, and jumps on to the
# definition (the port's, or the host library's), so the call's arguments,
# result and stack are the definition's own.
""" % COUNT_TABLE


def count_calls_text(rows):
    """The assembly of the counting entries, one per row of
    game_runtime_plan in order, and their counters."""
    lines = [COUNT_HEAD, "\t.text"]
    for i, r in enumerate(rows):
        name, target = COUNT_PREFIX + r[0], (GAME_RUNTIME_PREFIX + r[0]) if r[4] else r[0]
        lines += ["\t.globl\t%s" % name, "\t.type\t%s, @function" % name, "%s:" % name,
                  "\tlock incl\t%s+%d" % (COUNT_TABLE, 4 * i), "\tjmp\t%s" % target,
                  "\t.size\t%s, .-%s" % (name, name)]
    lines += ["\t.data", "\t.globl\t%s" % COUNT_TABLE, "\t.p2align\t2", "%s:" % COUNT_TABLE,
              "\t.zero\t%d" % (4 * max(1, len(rows))), "\t.section\t.note.GNU-stack,\"\",@progbits", ""]
    return "\n".join(lines)


# The game's sound update: its work call, the port/sound function whose whole
# body is the device's pump (SOUND_PUMP: a render that delivers the
# completion callbacks, which only the game's work call does). The console's
# sound hardware plays between the game's calls; the device renders on the
# game's calls and, while a host output plays, on a clock of its own, so the
# mixer's frame moves without the game. Every link of ELF objects whose game
# objects call the work call puts a counting entry in front of it
# (work_call_plan; the entry adds one to WORK_COUNTER and jumps on), and a
# run reads the counter with the devices' (progress.tsv, WORK_LABEL). The
# name is read from the port's file (sound_work_call), not kept here.
SOUND_FOLDER, SOUND_PUMP = "port/sound", "sound_pump"
WORK_ENTRY, WORK_COUNTER = "port_link_work_entry", "port_link_work_calls"
WORK_LABEL = "sound work calls"
WORK_HEAD = """# generated by port/link.py: a counting entry in front of the game's sound
# work call. The game's objects call the entry in place of the call's name;
# it adds one to %s, which the run reads while it goes, and jumps on to the
# definition, so the call's arguments, result and stack are the definition's
# own.
""" % WORK_COUNTER
SOUND_WORK_RE = re.compile(r"^(?!static\b)[^\n;{}#]*?\b(\w+)\s*\(\s*void\s*\)\s*\{\s*%s\s*\(\s*\)\s*;\s*\}" %
                           SOUND_PUMP, re.M)


def sound_work_call():
    """The game's sound work call's name: the one function of SOUND_FOLDER's
    C files (tests left out) whose whole body is SOUND_PUMP's call, or
    None."""
    found = set()
    for path in sorted((ROOT / SOUND_FOLDER).glob("*.c")):
        if path.name.endswith("_test.c"):
            continue
        try:
            found.update(SOUND_WORK_RE.findall(path.read_text(errors="replace")))
        except OSError:
            pass
    return found.pop() if len(found) == 1 else None


def work_call_name(name, work):
    """Whether an object's name is the work call's (work, a plain name): a
    plain C name, a Microsoft-decorated one (_name@N, @name@N) or an
    Itanium one."""
    return bool(work) and (name == work or (C_DECORATED_RE.match(name) is not None and c_name(name) == work) or
                           re.match(r"_Z%d%sv$" % (len(work), work), name) is not None)


def work_call_plan(tables, built, link_names, work=None):
    """(the counting entry's assembly, {game object: {name: WORK_ENTRY}},
    the name) for the game objects that call the sound work call (work, or
    sound_work_call's), when one name of it is called and some object of
    the link defines it; (None, {}, note) otherwise. The entry jumps to the
    name as the link's copies of the objects have it (link_names)."""
    work = work or sound_work_call()
    if not work:
        return None, {}, "no function of %s has %s's call as its whole body" % (SOUND_FOLDER, SOUND_PUMP)
    defined = set(n for syms in tables.values() for n, t, size in syms if t not in UNDEF_TYPES)
    callers = collections.defaultdict(set)
    for r in built:
        for n, t, size in tables.get(r["object"], ()):
            if t in UNDEF_TYPES and work_call_name(n, work):
                callers[n].add(r["object"])
    if not callers:
        return None, {}, "no game object calls %s" % work
    names = sorted(n for n in callers if n in defined)
    if len(names) != 1:
        return None, {}, "%s defined in the link" % (
            "none of its names (%s) is" % ", ".join(sorted(callers)) if not names else
            "%d of its names are" % len(names))
    name = names[0]
    # the name as the link's copies have it ('@' replaced by one of
    # LINK_NAME_CHARS), quoted for the assembler; a name that still has '@'
    # (--no-rename) would be read as a symbol version by the linkers
    target = link_names.get(name, name)
    if "@" in target or '"' in target or not target.isprintable():
        return None, {}, "its name %s cannot be linked from the entry (--no-rename)" % target
    text = "\n".join([WORK_HEAD, "\t.text", "\t.globl\t%s" % WORK_ENTRY, "\t.type\t%s, @function" % WORK_ENTRY,
                      "%s:" % WORK_ENTRY, "\tlock incl\t%s" % WORK_COUNTER, '\tjmp\t"%s"' % target,
                      "\t.size\t%s, .-%s" % (WORK_ENTRY, WORK_ENTRY), "\t.data", "\t.globl\t%s" % WORK_COUNTER,
                      "\t.type\t%s, @object" % WORK_COUNTER, "\t.p2align\t2", "%s:" % WORK_COUNTER,
                      "\t.zero\t4", "\t.size\t%s, 4" % WORK_COUNTER,
                      "\t.section\t.note.GNU-stack,\"\",@progbits", ""])
    return text, dict((o, {name: WORK_ENTRY}) for o in callers[name]), name


def symbol_address(image, name):
    """The address of a global name in an image (nm), or None."""
    p = subprocess.run([find_tool("nm") or "nm", str(image)], capture_output=True, text=True, errors="replace")
    for line in p.stdout.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[2] == name:
            return int(parts[0], 16)
    return None


def image_reader(image):
    """A function that reads size bytes at an address of the image from its
    load segments' file bytes (None where the file does not hold them all)."""
    data = Path(image).read_bytes()
    segs = []
    phoff, = struct.unpack_from("<I", data, 0x1c)
    phsize, phnum = struct.unpack_from("<HH", data, 0x2a)
    for i in range(phnum):
        ptype, off, vaddr, _, filesz = struct.unpack_from("<5I", data, phoff + i * phsize)
        if ptype == 1 and filesz:
            segs.append((vaddr, off, filesz))

    def read(addr, size):
        for vaddr, off, filesz in segs:
            if vaddr <= addr and addr + size <= vaddr + filesz:
                return data[off + addr - vaddr:off + addr - vaddr + size]
        return None
    return read


def image_word_reader(image):
    """The same for the 4-byte word at an address."""
    read = image_reader(image)

    def word(addr):
        held = read(addr, 4)
        return None if held is None else struct.unpack("<I", held)[0]
    return word


def replaced_in_image(image, rows, tables, port_built, unlink):
    """What the image kept for each replaced name, and whether that is the
    port's. Of a function: its code, held to the port object's (without the
    addresses the linker fills in). Of an object, which is a pointer to a
    table: where its first word points, named by the image's own symbols, and
    whether the replacing port file's object defines that name. Fills each
    row's last columns in place and returns how many replaced names the image
    holds the port's of."""
    port_of = dict((r["file"], r["object"]) for r in port_built)
    dsyms = data_symbols(image)
    addr_of = {}
    for a, size, name in dsyms:
        addr_of.setdefault(unlink.get(name, name), a)
    word, read, functions, objects = image_word_reader(image), image_reader(image), None, {}
    kept = 0
    for r in rows:
        if not r[5].startswith("replaced"):
            r += ["", ""]
            continue
        key = port_of.get(r[1], "")
        if key and key not in objects:
            path = ROOT / key
            objects[key] = ObjectBodies(path.read_bytes(), key) if path.exists() and is_elf(path) else None
        code = objects[key].code(r[0]) if objects.get(key) else None
        if code is not None:
            if functions is None:
                functions = dict((unlink.get(name, name), at) for at, name in reversed(text_symbols(image)))
            at = functions.get(r[0])
            held = read(at, len(code[0])) if at is not None else None
            if held is None:
                r += ["", "not checked: the image does not hold its bytes"]
                continue
            bare = [bytearray(b) for b in (held, code[0])]
            for b in bare:
                for place in code[1]:
                    b[place:place + 4] = bytes(4)
            if bare[0] == bare[1]:
                kept += 1
            r += ["code at 0x%08x" % at, "the port's (%s)" % r[1] if bare[0] == bare[1] else "NOT the port's"]
            continue
        a = addr_of.get(r[0])
        v = word(a) if a is not None else None
        if v is None:
            r += ["", "not checked: the image does not hold its bytes"]
            continue
        tname, off = data_at(dsyms, v)
        own = set(n for n, t, s in tables.get(port_of.get(r[1], ""), ()) if t not in UNDEF_TYPES)
        where = "%s%s" % (tname, "+%d" % off if off else "") if tname else "0x%08x" % v
        if tname in own:
            kept += 1
            r += [where, "the port's (%s)" % r[1]]
        else:
            r += [where, "NOT the port's"]
    return kept


# ------------------------------------------------- Linux names (the bridge)

# A Linux-named link (GCC, clang's linux target) names a platform or
# library call plainly (GetTickCount, or the Itanium name of a C++
# function), while the port's own code is written for the port's compiler
# and defines the call only under its Microsoft name (_GetTickCount@0,
# ?function@@YG...): the same function, under a name this link does not
# ask for. linux_names() writes, for each such name, a jump from the Linux
# name to the Microsoft one (linux-names/linux-names.s, assembled into an
# object that joins the link as the port's own code). A jump changes
# nothing a call passes or returns, so it is right exactly when the caller
# and the definition agree on the calling convention and the bytes of
# arguments; each name is checked first, with the link's own compiler, in
# a unit that includes a game file that calls it (the declaration that
# caller saw): the convention, the argument bytes (each argument rounded up
# to 4, as both the Microsoft decoration and the i386 stack count them)
# and whether it returns a class or union. Only names that pass are
# bridged; linux-names.tsv lists every candidate and why it was or was not.
# The port's C files are built with __thiscall read as the host's member
# call (host_member_call), so its members are bridged the same way, each
# checked as a member of the class the game file declares; a datum takes
# the Linux name by name (checked by its size); and a class whose table of
# virtual functions the port writes under its Microsoft name gets the
# Itanium table the game's objects name, one jump a slot through the
# port's (linux_names).
# The other way round: a C++ function the port's own code calls
# by its Microsoft name that no object of the link defines, while the
# game's objects call the same function under its Itanium name: the page
# allocator of port/library releases an object the game allocated with
# operator delete's Microsoft name, which the compiler layer defines only
# for a compiler that writes such a label. The Microsoft name then jumps
# to the definition the game's objects get: the port's own for the game
# (GAME_RUNTIME_PREFIX + the name) when there is one, else the host's. So
# the port's release pairs with the game's allocation in this link. Only a
# plain function the Microsoft name declares __cdecl (the host's
# convention), matched by its name and parameters.

LINUX_NAMES_ARITY = 24      # the most parameters a checked declaration may have

C_MS_NAME_RE = re.compile(r"^([_@])([A-Za-z_]\w*)@(\d+)$")
CC_NAMES = {1: "__cdecl", 2: "__stdcall", 3: "__fastcall", 4: "a member call", 5: "data"}
MS_TABLE_RE = re.compile(r"^\?\?_7([A-Za-z_]\w*)@@6B@$")     # a plain class's table of virtual functions


def abi_check_templates():
    """C++98 (GCC's probe command reads it too) that classifies a function
    type: port_cc (1 cdecl, 2 stdcall, 3 fastcall; 4 a member with no
    convention of its own, the link's member call), port_bytes (argument
    bytes, each rounded up to 4, a member's object with them; a reference
    counts as a pointer) and port_aggregate (returns a class or union)."""
    out = ["namespace port_link_abi {",
           "template <class T> struct slot { enum { size = (sizeof(T) + 3) & ~3 }; };",
           "template <class T> struct slot<T &> { enum { size = 4 }; };",
           "template <class T> struct of { enum { port_cc = 0, port_bytes = -1, port_aggregate = 0 }; };"]
    # a member with no convention of its own (4: the link's member call),
    # its bytes with the object's
    for n in range(LINUX_NAMES_ARITY + 1):
        ps = "".join(", class A%d" % i for i in range(n))
        args = ", ".join("A%d" % i for i in range(n))
        size = " + ".join(["4"] + ["slot<A%d>::size" % i for i in range(n)])
        for const in ("", " const"):
            out.append("template <class R, class C%s> struct of<R (C::*)(%s)%s> { enum { port_cc = 4, "
                       "port_bytes = %s, port_aggregate = __is_class(R) || __is_union(R) }; };" % (
                           ps, args, const, size))
    # each convention written out: the default one is not always cdecl (the
    # probe's clang command makes fastcall the default, as the console's /Gr)
    for num, attr in ((1, " __attribute__((cdecl))"), (2, " __attribute__((stdcall))"),
                      (3, " __attribute__((fastcall))")):
        for n in range(LINUX_NAMES_ARITY + 1):
            ps = "".join(", class A%d" % i for i in range(n))
            args = ", ".join("A%d" % i for i in range(n))
            size = " + ".join("slot<A%d>::size" % i for i in range(n)) or "0"
            out.append("template <class R%s> struct of<R%s (%s)> { enum { port_cc = %d, port_bytes = %s, "
                       "port_aggregate = __is_class(R) || __is_union(R) }; };" % (ps, attr, args, num, size))
    out.append("}")
    return "\n".join(out) + "\n"


def sig_key(d, ms):
    """A function's qualified name and parameters, comparable between
    llvm-undname's form of a Microsoft name and c++filt's of an Itanium
    one: no return type, access or calling-convention words, no struct or
    class keywords, no spaces."""
    if ms:
        d = linux_key(d)
        if d is None:
            return None
    d = re.sub(r"\b(?:__)?(?:cdecl|stdcall|fastcall|thiscall|vectorcall)\b", "", d)
    d = re.sub(r"\b(?:struct|class|union|enum)\s+", "", d)
    d = d.replace("__int64", "long long").replace("__ptr32", "").replace("(void)", "()")
    return re.sub(r"\s+", "", d)


VIRTUAL_BASE_RE = re.compile(r"^\s*(?:class|struct)\s+[^;(){}]*:\s*(?:[^;(){}]*,\s*)?"
                             r"(?:virtual\b|(?:public|protected|private)\s+virtual\b)", re.M)


def virtual_bases():
    """Where the game's source (src/, include/ and the port's headers it
    includes) declares a class with a virtual base: file:line, or none."""
    hits = []
    for base in ("src", "include", "port/compat", "port/platform"):
        for dirpath, dirs, names in os.walk(ROOT / base):
            for nm in sorted(names):
                if not nm.endswith((".cpp", ".h", ".hpp", ".inl")):
                    continue
                path = os.path.join(dirpath, nm)
                try:
                    text = open(path, errors="replace").read()
                except OSError:
                    continue
                for m in VIRTUAL_BASE_RE.finditer(text):
                    hits.append("%s:%d" % (os.path.relpath(path, ROOT), text.count("\n", 0, m.start()) + 1))
    return hits


MS_NUMBER_SIZES = {"char": 1, "bool": 1, "short": 2, "wchar_t": 2, "int": 4, "long": 4, "float": 4, "double": 8,
                   "__int64": 8}


def ms_number_size(demangled, name):
    """The size in bytes of a global whose Microsoft name, demangled, gives
    it a plain number type (long g, unsigned char g, double g), or None:
    a pointer's form stands for a pointer and for an array of any length
    alike, and a class's size is not in the name."""
    head = demangled.strip()
    if not head.endswith(name):
        return None
    words = [w for w in head[:-len(name)].split() if w not in ("signed", "unsigned", "const", "volatile")]
    if not words or any(w not in MS_NUMBER_SIZES for w in words):
        return None
    if words == ["long", "long"]:
        return 8
    if words in (["long", "int"], ["short", "int"]):
        return MS_NUMBER_SIZES[words[0]]
    if words == ["long", "double"]:
        return 8
    return MS_NUMBER_SIZES[words[0]] if len(words) == 1 else None


def linux_names(args, compile_cmd, out, built, port_built, tables, host, jobs):
    """The bridge from Linux names to the port's Microsoft names (above).
    A name the host's runtime or the compiler's helpers define is left to
    them (operator new and delete: the port's compiler layer defines the
    Microsoft-named ones only because that target's names need them).
    A constructor's or destructor's complete-object variant (C1, D1) that
    the game calls where only its base-object variant (C2, D2) is emitted,
    or the other way round, is bridged to the other: the Itanium ABI makes
    the two one function when the class has no virtual base (clang emits
    one of them only and calls the base-object one for a complete object),
    and no class in the game's source has one (virtual_bases); if one ever
    does, no variant is bridged.
    A member function the port defines with __thiscall is bridged too: the
    port's C files are built with the host's member call in such a link
    (host_member_call), so caller and definition agree, checked as a
    member of the class the game file declares (a constructor or a
    destructor, whose address cannot be taken, by its name and parameters).
    A datum is bridged by name: the port's Microsoft name becomes the
    Linux one in every link copy, checked by its size. A class's table of
    virtual functions the port writes under its Microsoft name
    (??_7CLASS@@6B@) gets the Itanium table the game's objects name
    (_ZTV): two words the game's code never reads (the offset to the top,
    and no run-time type), then one jump for each slot through the port's
    table; a strong one, so it takes the place of the weak, partial table
    a game file emits (port/library's network page allocator). A class with
    a virtual destructor is not bridged: the two layouts count its slots
    differently.
    The other way round, a plain __cdecl C++ function the port's own code
    calls by its Microsoft name that no object defines is bridged to the
    function the game's objects call for it under its Itanium name: the
    port's own definition for the game (GAME_RUNTIME_PREFIX + the name)
    when there is one, else the host's (operator delete in the page
    allocator of port/library, which releases an object the game
    allocated). The same holds for such a name that a port object does
    define while the game's objects call the function under its Itanium
    name, defined by the host or by the port for the game (clang builds the
    compiler layer's operator new and delete under their Microsoft names
    for the links whose game objects carry those names; in a Linux-named
    link they are a second implementation, and a block the game allocated
    would be released by the other one): the port object's definition
    steps aside, local to its object in the link's copy (aside), and the
    name is bridged to the game's function like the others.
    A global of the game's that only the port's own code names, by its
    Microsoft name, and that nothing defines under that name is bridged by
    name as well: when exactly one game object defines a global of that
    plain name (no scope), the port's name becomes the game's in every link
    copy (renames), unless the Microsoft name's type is a number of another
    size than the game's definition (port/library's start-up loader fills
    seven of the physics library's globals this way).
    Returns (rows, the bridge's result row for port_built or None, note,
    renames: {Microsoft name of a datum: its Linux name}, aside: {port
    object: the Microsoft names whose definitions step aside}).
    rows: (name, demangled, what it is bridged to, convention, bytes,
    objects, checked in, the check's answer, status)."""
    ldir = out / "linux-names"
    if ldir.exists():
        shutil.rmtree(ldir)
    port_objs = set(r["object"] for r in port_built)
    obj_src = {r["object"]: r["file"] for r in built}
    port_src = {r["object"]: r["file"] for r in port_built}
    defined, refs = set(), collections.defaultdict(set)
    port_refs = collections.defaultdict(set)    # Microsoft names of C++ functions the port's own code names
    for obj, syms in tables.items():
        for name, t, size in syms:
            if t in UNDEF_TYPES:
                if obj not in port_objs:
                    refs[name].add(obj)
                elif name.startswith("?"):
                    port_refs[name].add(obj)
            else:
                defined.add(name)
    missing = sorted(n for n in refs if n not in defined)
    hosted = set(n for n in missing if n in host.runtime or n in host.helper)
    # the other way round: a Microsoft name only the port's own code calls
    # and nothing defines, whose function the game's objects call under its
    # Itanium name (the host's, or the port's own definition for the game)
    back = []      # (Microsoft name, demangled, the game's name, the jump's target, where that is defined)
    aside = collections.defaultdict(set)    # {port object: Microsoft names whose definition there steps aside}
    port_lacks = sorted(n for n in port_refs if n not in defined)
    # and a Microsoft name a port object defines that no game object names
    port_twins = collections.defaultdict(list)
    for obj in sorted(port_objs):
        for name, t, size in tables.get(obj, ()):
            if t == "T" and name.startswith("?") and name not in refs:
                port_twins[name].append(obj)
    game_z = sorted(n for n in refs if n.startswith("_Z") and
                    (n in hosted or GAME_RUNTIME_PREFIX + n in defined))
    if (port_lacks or port_twins) and game_z:
        bdem = demangle_all(game_z + port_lacks + sorted(port_twins))
        by_sig = collections.defaultdict(list)
        for n in game_z:
            k = sig_key(bdem.get(n, n), False)
            if k:
                by_sig[k].append(n)
        for m in port_lacks + sorted(port_twins):
            d = bdem.get(m, m)
            if d == m or not re.search(r"\b__cdecl\b", d) or re.match(r"^(public|private|protected): ", d):
                continue
            hits = by_sig.get(sig_key(d, True), [])
            if len(hits) == 1:
                lin = hits[0]
                own = GAME_RUNTIME_PREFIX + lin
                back.append((m, d, lin, own if own in defined else lin,
                             "the port's own definition for the game, %s" % own if own in defined else
                             "the host's %s" % (host.runtime.get(lin) or host.helper.get(lin) or "runtime")))
                for obj in port_twins.get(m, ()):
                    aside[obj].add(m)
    missing = [n for n in missing if n not in hosted]
    # data, the other way round: a global's Microsoft name that only the
    # port's own code names and nothing defines, whose global one game
    # object defines under its plain name
    back_data = []     # (Microsoft name, demangled, the game's name, its size there, its object, why not or "")
    port_data = [n for n in port_lacks if MS_DATA_QUAL_RE.match(n) and "@" not in MS_DATA_QUAL_RE.match(n).group(1)]
    if port_data:
        game_data = collections.defaultdict(list)    # plain name -> [(size, object)] of the game's definitions
        wanted = set(MS_DATA_QUAL_RE.match(n).group(1) for n in port_data)
        for obj, syms in tables.items():
            if obj in port_objs:
                continue
            for name, t, size in syms:
                if name in wanted and t in STRONG_TYPES and t != "T":
                    game_data[name].append((size, obj))
        ddem = demangle_all(port_data)
        for m in port_data:
            lin = MS_DATA_QUAL_RE.match(m).group(1)
            if len(game_data.get(lin, ())) != 1:
                continue
            size, obj = game_data[lin][0]
            d = ddem.get(m, m)
            if d == m:
                continue          # no demangler: the name's type cannot be read, so the name is left alone
            number = ms_number_size(d, lin)
            back_data.append((m, d, lin, size, obj, "" if number is None or size is None or number == size else
                              "the port names it as a number of %d bytes; the game's is %d bytes" % (number, size)))
    # what the port's own code defines under a Microsoft name
    ms_c = collections.defaultdict(list)     # identifier -> [(name, cc, bytes)]
    ms_cpp, ms_cpp_data = [], []
    ms_size = {}
    for obj in sorted(port_objs):
        for name, t, size in tables.get(obj, ()):
            if t not in STRONG_TYPES:
                continue
            ms_size.setdefault(name, size)
            m = C_MS_NAME_RE.match(name)
            if m and t == "T":
                ms_c[m.group(2)].append((name, 2 if m.group(1) == "_" else 3, int(m.group(3))))
            elif name.startswith("?"):
                (ms_cpp if t == "T" else ms_cpp_data).append(name)
    cand = []      # (linux name, demangled, ms name, expected cc or 0, expected bytes or None, kind)
    plain = [n for n in missing if re.fullmatch(r"[A-Za-z_]\w*", n) and n in ms_c]
    for n in plain:
        cand.append([n, n, None, None, None, "C"])
    zs = [n for n in missing if n.startswith("_Z")]
    dem = demangle_all(zs + ms_cpp + ms_cpp_data) if zs else {}
    if zs and (ms_cpp or ms_cpp_data):
        by_key = collections.defaultdict(list)
        for m in ms_cpp:
            k = sig_key(dem.get(m, m), True)
            if k:
                by_key[k].append(m)
        data_q = collections.defaultdict(list)
        for m in ms_cpp_data:
            data_q[name_parts(dem.get(m, m), m)[0]].append(m)
        for n in zs:
            d = dem.get(n, n)
            k = sig_key(d, False)
            hits = by_key.get(k, [])
            if len(hits) == 1:
                cand.append([n, d, hits[0], None, None, dem.get(hits[0], hits[0])])
            elif not d.endswith(")") and d in data_q:
                cand.append([n, d, data_q[d][0], None, None, "data"])
    # the Itanium tables of classes whose tables the port writes under
    # Microsoft names: where a game object names one (its own weak copy, or
    # a reference). A virtual destructor takes one slot in the port's table
    # and two in the Itanium one, so every slot after it would be one off:
    # such a class (its deleting destructor D0 is named) is left alone
    vtables, vtables_not = [], []
    game_names = set(n for o, syms in tables.items() if o not in port_objs for n, t, sz in syms)
    for m in sorted(ms_cpp_data):
        tm = MS_TABLE_RE.match(m)
        if tm:
            lin = "_ZTV%d%s" % (len(tm.group(1)), tm.group(1))
            if lin in game_names and ms_size.get(m):
                if "_ZN%d%sD0Ev" % (len(tm.group(1)), tm.group(1)) in game_names:
                    vtables_not.append((lin, m, ms_size[m] // 4))
                else:
                    vtables.append((lin, m, ms_size[m] // 4))
    taken = set(c[0] for c in cand)
    for n in zs:
        for a, b in (("C1E", "C2E"), ("C2E", "C1E"), ("D1E", "D2E"), ("D2E", "D1E")):
            k = n.rfind(a)
            if n not in taken and k > 0:
                other = n[:k] + b + n[k + 3:]
                if other in defined:
                    cand.append([n, dem.get(n, n), other, None, None, "variant"])
                break
    if not cand and not vtables and not vtables_not and not back and not back_data:
        return [], None, "linux names: none to bridge (no name the game lacks is one the port defines under " \
            "a Microsoft name)", {}, {}
    ldir.mkdir(parents=True, exist_ok=True)
    rows = {}
    checks = []    # candidates that need the check: [index into cand]
    variants = []  # (name, the variant it jumps to)
    cdtors = []    # (name, the port's constructor or destructor)
    renames = {}   # a datum's Microsoft name -> the Linux name the game asks for
    vb = None
    for i, c in enumerate(cand):
        n, d, m, _, _, kind = c
        if kind == "C":
            checks.append(i)
            continue
        if kind == "variant":
            if vb is None:
                vb = virtual_bases()
            objs = ", ".join(sorted(set(obj_src.get(o, o) for o in refs[n]))[:4])
            if vb:
                rows[n] = (n, d, m, "", "", objs, "", "", "not bridged: a class in the game's source has a "
                           "virtual base (%s), so a constructor's variants may differ" % vb[0])
            else:
                rows[n] = (n, d, m, "", "", objs, "", "", "bridged")
                variants.append((n, m))
            continue
        if kind == "data":
            c[3] = 5
            checks.append(i)
            continue
        access = re.match(r"^(public|private|protected): (static )?", kind)
        if access and not access.group(2):
            objs = ", ".join(sorted(set(obj_src.get(o, o) for o in refs[n]))[:4])
            if re.search(r"D0E", n):
                rows[n] = (n, d, m, "", "", objs, "", "", "not bridged: a deleting destructor (the port's is "
                           "the destructor only)")
            elif not re.search(r"\b__thiscall\b", kind):
                rows[n] = (n, d, m, "", "", objs, "", "", "not bridged: the port's member has a convention "
                           "of its own (%s)" % kind.split("(")[0])
            elif m.startswith(("??0", "??1")):
                rows[n] = (n, d, m, "a member call", "", objs, "", "by its name and parameters (a "
                           "constructor's or destructor's address cannot be taken)", "bridged")
                cdtors.append((n, m))
            else:
                c[3] = 4
                checks.append(i)
            continue
        cm = re.search(r"\b__(cdecl|stdcall|fastcall)\b", kind)
        if not cm:
            rows[n] = (n, d, m, "", "", "", "", "", "not bridged: no calling convention in the Microsoft name")
            continue
        c[3] = {"cdecl": 1, "stdcall": 2, "fastcall": 3}[cm.group(1)]
        checks.append(i)
    # one unit per game file: the file that calls the most unchecked names
    game_refs = {}
    for i in checks:
        n = cand[i][0]
        game_refs[i] = set(obj_src[o] for o in refs[n] if o in obj_src)
    todo, units = set(checks), []
    while todo:
        count = collections.Counter(f for i in todo for f in game_refs[i])
        if not count:
            for i in todo:
                n, d, m = cand[i][:3]
                rows[n] = (n, d, m or "", "", "", "", "", "", "not bridged: no built game file calls it")
            break
        f = sorted(count.items(), key=lambda kv: (-kv[1], kv[0]))[0][0]
        mine = sorted(i for i in todo if f in game_refs[i])
        units.append((f, mine))
        todo -= set(mine)
    head = abi_check_templates()

    def check_unit(job):
        f, idx = job
        stem = stem_of(f)
        unit = ldir / ("check-" + stem + ".cpp")
        asm = ldir / ("check-" + stem + ".s")
        idx = list(idx)
        errors = {}
        for attempt in range(4):
            lines = ["/* generated by port/link.py: the calls this game file makes that the bridge",
                     "   would carry, classified as the file declares them */",
                     '#include "%s"' % os.path.relpath(ROOT / f, ldir), head]
            line_of = {}
            for i in idx:
                kind = cand[i][5]
                q = cand[i][0] if kind == "C" else cand[i][1] if kind == "data" else strip_params(cand[i][1])
                q = q if "::" in q or kind == "C" else "::" + q
                line_of[len(lines) + 1] = i
                if kind == "data":
                    lines.append('extern "C" const int port_link_abi_check_%d[4] = { 5, (int)sizeof(%s), 0, 1 };'
                                 % (i, q))
                    continue
                q = "&" + q if cand[i][3] == 4 else q
                lines.append('extern "C" const int port_link_abi_check_%d[4] = { port_link_abi::of<__typeof__(%s)>'
                             '::port_cc, port_link_abi::of<__typeof__(%s)>::port_bytes, '
                             'port_link_abi::of<__typeof__(%s)>::port_aggregate, 1 };' % (i, q, q, q))
            unit.write_text("\n".join(lines) + "\n")
            cmd = list(compile_cmd) + ["-fno-access-control", "-S", "-o", os.path.relpath(asm, ROOT),
                                       os.path.relpath(unit, ROOT)]
            p = run(cmd)
            (ldir / ("check-" + stem + ".log")).write_text(" ".join(cmd) + "\n" + p.stderr)
            if p.returncode == 0:
                break
            bad = set()
            for em in ERROR_RE.finditer(p.stderr):
                if os.path.basename(em.group("file")) == unit.name and int(em.group("line")) in line_of:
                    i = line_of[int(em.group("line"))]
                    bad.add(i)
                    errors.setdefault(i, em.group("msg").strip())
            if not bad:
                f0, l0, msg = first_error(p.stderr)
                return f, {i: ("error", msg) for i in idx}, errors
            idx = [i for i in idx if i not in bad]
            if not idx:
                break
        else:
            return f, {i: ("error", "the unit did not compile") for i in idx}, errors
        got = {}
        if idx and asm.exists():
            text = asm.read_text(errors="replace").splitlines()
            for k, line in enumerate(text):
                lm = re.match(r"^port_link_abi_check_(\d+):", line)
                if lm:
                    vals = []
                    for nxt in text[k + 1:k + 8]:
                        vm = re.match(r"^\s*\.long\s+(-?\d+)", nxt)
                        if vm:
                            vals.append(int(vm.group(1)))
                        if len(vals) == 4:
                            break
                    if len(vals) == 4:
                        got[int(lm.group(1))] = ("ok", vals)
        return f, got, errors

    answers = {}
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex:
        for f, got, errors in ex.map(check_unit, units):
            for i in [i for u in units if u[0] == f for i in u[1]]:
                if i in got:
                    answers[i] = (f,) + got[i]
                else:
                    answers[i] = (f, "error", errors.get(i, "not classified"))
    thunks = []
    for i in checks:
        n, d, m, want_cc, _, kind = cand[i]
        f, status, val = answers.get(i, ("", "error", "not checked"))
        if status != "ok":
            rows[n] = (n, d, m or ", ".join(x[0] for x in ms_c.get(n, ())), "", "", "", f, val,
                       "not bridged: the check did not classify it (%s)" % val)
            continue
        cc, nbytes, agg = val[0], val[1], val[2]
        answer = "%s, %d bytes%s" % (CC_NAMES.get(cc, "convention %d" % cc), nbytes,
                                     ", returns a class or union" if agg else "")
        if kind == "C":
            fits = [x for x in ms_c[n] if x[1] == cc and x[2] == nbytes]
            if fits:
                m = fits[0][0]
                status = "bridged"
            else:
                m = ", ".join(x[0] for x in ms_c[n])
                status = "not bridged: the game calls it as %s; the port defines %s" % (answer, m)
            want = CC_NAMES.get(fits[0][1] if fits else ms_c[n][0][1], "")
            wbytes = fits[0][2] if fits else ms_c[n][0][2]
        elif want_cc == 5:
            want, wbytes = CC_NAMES[5], "" if ms_size.get(m) is None else ms_size[m]
            status = "bridged" if cc == 5 and nbytes == ms_size.get(m) else \
                "not bridged: the game's is %d bytes, the port's %s" % (nbytes, ms_size.get(m))
            answer = "data, %d bytes" % nbytes
        else:
            want, wbytes = CC_NAMES[want_cc], ""
            status = "bridged" if cc == want_cc else \
                "not bridged: the game calls it as %s; the port defines it as %s" % (answer, want)
        rows[n] = (n, d, m, want, str(wbytes), ", ".join(sorted(set(obj_src.get(o, o) for o in refs[n]))[:4]),
                   f, answer, status)
        if status == "bridged" and want_cc == 5:
            renames[m] = n
        elif status == "bridged":
            thunks.append((n, m))
    thunks = variants + cdtors + thunks
    for m, d, lin, target, where in back:
        stepping = sorted(port_src.get(o, o) for o in port_twins.get(m, ()))
        rows[m] = (m, d, target, CC_NAMES[1], "", ", ".join(sorted(port_src.get(o, o) for o in port_refs[m])[:4]),
                   "", ("the port's own code calls it by this name; " if not stepping else
                        "%s defines it for a link whose game objects carry Microsoft names; here that definition "
                        "steps aside (local to its object), and any call by this name goes where the game's go: "
                        % ", ".join(stepping)) +
                   "the game's objects call the same function as %s (%s)" % (lin, where), "bridged")
        thunks.append((m, target))
    for m, d, lin, size, obj, why_not in back_data:
        rows[m] = (m, d, lin, CC_NAMES[5], "" if size is None else str(size),
                   ", ".join(sorted(port_src.get(o, o) for o in port_refs[m])[:4]), "",
                   "the port's own code names the game's global by this name; %s defines it as %s" % (
                       obj_src.get(obj, obj), lin),
                   "bridged" if not why_not else "not bridged: " + why_not)
        if not why_not:
            renames[m] = lin
    for lin, m, slots in vtables + vtables_not:
        objs = ", ".join(sorted(set(obj_src.get(o, o) for o, syms in tables.items() if o not in port_objs
                                    for nm, t, sz in syms if nm == lin))[:4])
        rows[lin] = (lin, dem.get(lin) or demangle_all([lin]).get(lin, lin), m, "each slot by a jump",
                     str(slots * 4), objs, "", "%d slots, as the port's table lays them out" % slots,
                     "bridged" if (lin, m, slots) in vtables else
                     "not bridged: the class has a virtual destructor, one slot in the port's table and two "
                     "in the Itanium one")
    result = None
    if thunks or vtables:
        src = ldir / "linux-names.s"
        body = ["# generated by port/link.py: a jump from each Linux name the game's objects call to",
                "# the port's definition of the same function under its Microsoft name, or to the",
                "# other variant of a constructor or destructor, and for each class whose table of",
                "# virtual functions the port writes the Itanium table the game's objects name (its",
                "# two leading words zero, then one jump a slot through the port's table), for a",
                "# Linux-named link; and from a Microsoft name only the port's own code calls to",
                "# the function the game's objects call for it (linux-names.tsv says why each one",
                "# is here)", "\t.text"]
        for lin, m, slots in vtables:
            for k in range(slots):
                body += ["\t.p2align\t2", ".Lport_link_slot_%d_%d:" % (vtables.index((lin, m, slots)), k),
                         '\tjmp\t*"%s"+%d' % (m, 4 * k)]
            body += ['\t.section\t.data.rel.ro,"aw",@progbits', '\t.globl\t"%s"' % lin,
                     '\t.type\t"%s", @object' % lin, "\t.p2align\t2", '"%s":' % lin, "\t.long\t0, 0"]
            body += ["\t.long\t.Lport_link_slot_%d_%d" % (vtables.index((lin, m, slots)), k) for k in range(slots)]
            body += ['\t.size\t"%s", .-"%s"' % (lin, lin), "\t.text"]
        for n, m in thunks:
            body += ['\t.globl\t"%s"' % n, '\t.type\t"%s", @function' % n, "\t.p2align\t2",
                     '"%s":' % n, '\tjmp\t"%s"' % m, '\t.size\t"%s", .-"%s"' % (n, n)]
        body.append('\t.section\t.note.GNU-stack,"",@progbits')
        src.write_text("\n".join(body) + "\n")
        obj = ldir / "linux-names.o"
        asm_cmd = (["gcc", "-m32"] if args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + \
            ["-c", "-o", os.path.relpath(obj, ROOT), os.path.relpath(src, ROOT)]
        p = run(asm_cmd)
        (ldir / "linux-names.log").write_text(" ".join(asm_cmd) + "\n" + p.stderr)
        if p.returncode == 0:
            result = {"file": os.path.relpath(src, ROOT), "status": "built", "object": os.path.relpath(obj, ROOT)}
        else:
            thunks = []
            aside.clear()                        # no jump takes their place: the definitions stay
            f0, l0, msg = first_error(p.stderr)
            for n in list(rows):
                if rows[n][8] == "bridged":
                    rows[n] = rows[n][:8] + ("not bridged: the bridge did not assemble (%s)" % msg,)
    out_rows = sorted(rows.values(), key=lambda r: (r[8] != "bridged", -len(refs[r[0]]), r[0]))
    with open(out / "linux-names.tsv", "w") as fh:
        fh.write("name\tdemangled\tbridged to (the port's Microsoft name, or the other variant)\t"
                 "its convention\tits argument bytes\t"
                 "first objects\tchecked in\tthe game file's declaration\tstatus\n")
        for r in out_rows:
            fh.write("\t".join(r) + "\n")
    nb = sum(1 for r in out_rows if r[8] == "bridged")
    why = collections.Counter(re.sub(r" \(.*$|: the game calls.*$", "", r[8]) for r in out_rows
                              if r[8] != "bridged")
    vnames = set(n for n, m in variants)
    tnames = set(t[0] for t in vtables)
    gnames = set(b[0] for b in back_data)         # the game's globals the port names: counted apart, as back's
    bnames = set(b[0] for b in back) | gnames
    ok = [r for r in out_rows if r[8] == "bridged"]
    mem = [r for r in ok if r[3] == "a member call"]
    data = [r for r in ok if r[0] in renames.values()]
    backed = [r for r in ok if r[0] in bnames and r[0] not in gnames]
    named = [r for r in ok if r[0] in gnames]
    nb -= len(named)
    note = "linux names: %d of %d names the game lacks bridged: %d C and %d C++ names the port defines under a " \
        "Microsoft name (%d of them members, %d data, by name; checked in %d game files), %d constructor or " \
        "destructor variants, %d tables of virtual functions%s%s (linux-names.tsv)" % (
            nb - len(backed), len(out_rows) - len(bnames), sum(1 for r in ok if r[0] == r[1]),
            sum(1 for r in ok if r[0] != r[1] and r[0] not in vnames and r[0] not in tnames
                and r[0] not in bnames), len(mem),
            len(data), len(units), len(vnames), len(tnames),
            "" if not why else "; not bridged: " + ", ".join("%d %s" % (v, k.replace("not bridged: ", ""))
                                                             for k, v in why.most_common()),
            "" if not backed else "; the other way round, %d Microsoft name%s only the port's own code calls "
            "bridged to the function the game's objects call: %s%s" % (
                len(backed), "" if len(backed) == 1 else "s",
                ", ".join("%s to %s" % (r[1], r[2]) for r in backed),
                "" if not aside else "; %d of them defined by %s, whose definition%s aside" % (
                    len(set(n for names in aside.values() for n in names)),
                    ", ".join(sorted(port_src.get(o, o) for o in aside)),
                    " steps" if sum(len(v) for v in aside.values()) == 1 else "s step")))
    if gnames:
        refused = len(gnames) - len(named)
        note = note.replace(" (linux-names.tsv)", "; %d of %d globals of the game's that only the port's own code "
                            "names, by their Microsoft names, given the game's names (%s)%s (linux-names.tsv)" % (
                                len(named), len(gnames), ", ".join(r[2] for r in named) or "none",
                                "" if not refused else "; %d not: the type's size differs" % refused))
    return out_rows, result, note, renames, dict(aside)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="link", help="output folder under build/port (default: link)")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once (default: 8; 0: one for each "
                                                        "processor)")
    ap.add_argument("--files", nargs="+", default=["src/*.cpp"],
                    help="source files or globs, relative to the repository (default: src/*.cpp)")
    ap.add_argument("--compiler", choices=("gcc", "clang"), default="gcc")
    ap.add_argument("--target", default=None,
                    help="clang's target: a target name port/probe.py defines (msvc-elf, "
                         "linux, ...) or a target triple (default: msvc-elf, the port's "
                         "compiler, when port/probe.py defines it; otherwise i686-linux-gnu)")
    ap.add_argument("--std", default=None, metavar="STD",
                    help="the C++ standard, passed to port/probe.py's command (default: the "
                         "probe's: gnu++98 for GCC, gnu++11 for clang)")
    ap.add_argument("--cc", choices=("cdecl", "fastcall"), default=None,
                    help="the default calling convention, passed to port/probe.py's command "
                         "(default: the probe's: fastcall for clang, as the console build's "
                         "/Gr, cdecl for GCC)")
    ap.add_argument("--host-headers", action="store_true",
                    help="clang msvc targets: the host's C and C++ headers after port/compat "
                         "(port/probe.py's --host-headers)")
    ap.add_argument("--port-flags", action="store_true",
                    help="add the port's code generation flags that the probe's command may "
                         "lack (-fcheck-new -fno-rtti -fno-exceptions); they change the object "
                         "code, not what compiles")
    ap.add_argument("--gcc-probe-flags", action="store_true",
                    help="GCC: build the objects with the probe's command alone, without the flags a GCC "
                         "link adds for its objects (GCC_OBJECT_FLAGS: %s)" %
                         " ".join(GCC_OBJECT_FLAGS))
    ap.add_argument("--compare", metavar="TAG",
                    help="compare with an earlier run's build/port/TAG: files that now build or no "
                         "longer build, and undefined names that are new or gone, by group "
                         "(compare.txt)")
    ap.add_argument("--no-host-link", action="store_true",
                    help="skip the second link, through the compiler driver with the host's "
                         "32-bit libraries and -no-pie (image-host.elf)")
    ap.add_argument("--game-build", action="store_true",
                    help="define GAME_BUILD=1, as tools/game_build.py compiles the whole game: the "
                         "drafts that do not match yet in (port/probe.py's --game-build; with clang "
                         "the probe defines it by default, so this matters for GCC)")
    ap.add_argument("--no-game-build", action="store_true",
                    help="clang: leave GAME_BUILD out, as the checker's build does (port/probe.py's "
                         "--no-game-build), to compare with the whole game's build")
    ap.add_argument("--define", action="append", default=[], metavar="NAME[=VALUE]",
                    help="a macro added to the probe's command and to the port's own C files (repeatable)")
    ap.add_argument("--flag", action="append", default=[], metavar="FLAG",
                    help="a compiler flag added to the probe's command, to measure a "
                         "proposed one (repeatable; write --flag=-fno-rtti)")
    ap.add_argument("--port-opt", choices=["0", "1", "2", "3", "s"], metavar="LEVEL",
                    help="build the port's own C files (the runtime, the graphics device and its "
                         "software pixel stage, the sound) at -O<LEVEL> in place of the level their "
                         "folder's command names (-O1): a long data run spends nearly all its time "
                         "in the pixel stage. The game's files keep the probe's command")
    ap.add_argument("--port-flag", action="append", default=[], metavar="FLAG",
                    help="a compiler flag added to the command of each of the port's own C files in "
                         "the Linux link, after the folder's own (repeatable; write "
                         "--port-flag=-fsanitize=undefined): a program that checks the port's code "
                         "while the game's files keep theirs, and --flag's opposite")
    ap.add_argument("--host-fp", choices=["sse", "folder"], default="sse",
                    help="the floating point of the port's own C files, on Linux and in the "
                         "Windows build: 'sse' (the default) adds -msse2 -mfpmath=sse to "
                         "each command unless it names an -mfpmath of its own; 'folder' keeps each "
                         "owner's command as it is (x87 arithmetic in a command that names no SSE "
                         "flag). The game's files keep the probe's command")
    ap.add_argument("--game-opt", choices=["1", "2", "3", "s"], metavar="LEVEL",
                    help="build the game's files (and the port's C++ files) at -O<LEVEL>, with the flags "
                         "that take away what the compiler would assume and the game's source does not keep "
                         "to (GAME_OPT_FLAGS; port/link/README.md, \"An optimised game build\"); implies "
                         "--loops")
    ap.add_argument("--loops", action="store_true",
                    help="list the loops of the game's objects that only another thread's write, or "
                         "nothing at all, can end (loops.tsv, by port/link/loops.py); with --compare, the "
                         "waits whose read this build's compiler folded and the endless loops it dropped")
    ap.add_argument("--short", action="store_true",
                    help="for a player's start: no line longer than %d characters while the link goes, and after a run "
                         "one line that names the report (summary.txt in the tag's folder) in place of the whole; a "
                         "link that fails or runs nothing still prints it" % SHORT_LINE)
    ap.add_argument("--relink", action="store_true",
                    help="with --reuse --run: link the program again also when nothing it is made of has changed "
                         "since the tag's last link, which otherwise starts at once, with link.py's own steps beside it")
    ap.add_argument("--no-loops", action="store_true",
                    help="leave that list out with --game-opt too: it takes 10 to 20 s after a build's first run and "
                         "tells a player nothing")
    ap.add_argument("--reach", action="store_true",
                    help="clang only: list the variables that code reads or writes past the end of through their "
                         "address, also in functions other files define (reach.tsv, by port/link/reach.py; about "
                         "half a minute more), each held to port/link/reach_known.tsv (the summary names the "
                         "variables it lacks); and the functions and globals the files do not agree on "
                         "(signatures.tsv, held to port/link/names_known.tsv)")
    ap.add_argument("--ms-native", action="store_true",
                    help="with a clang msvc target: leave out the forced port/compat/msvc.h, so "
                         "clang reads Microsoft's keywords itself and every name carries its "
                         "calling convention as the console's names do")
    ap.add_argument("--no-types", action="store_true",
                    help="skip the debug-information pass that compares globals' types (gcc)")
    ap.add_argument("--reuse", action="store_true",
                    help="keep an object whose log shows the same command, the object's own path left "
                         "out, and that was made of the texts that are there now: its source, the source files it "
                         "includes by name, every header, and the compilers (quick re-runs; a new tag can start from a "
                         "copy of another tag's obj/); the port's own objects too, and with --windows the Windows "
                         "objects (each has a record beside it, <object>.cmd), and what an earlier link of the tag "
                         "read in each source file whose text is the same (source-index.json); a file the compiler "
                         "refused for its source is not tried again until the source, a header or the command "
                         "changes")
    ap.add_argument("--no-keep-inline", action="store_true",
                    help="do not compile the files that define inline functions other files "
                         "call through generated units that keep out-of-line copies "
                         "(keep/, keep.tsv)")
    ap.add_argument("--run", nargs="?", type=float, const=30.0, default=None, metavar="SECONDS",
                    help="run the run image (image-run.elf: the host link with stand-ins for "
                         "every missing function) in build/port/TAG/run/, stopped after SECONDS "
                         "(default 30), and report where it stopped (run.log); Ctrl+C stops it the same "
                         "way, and link.py then exits with %d after its lists" % INTERRUPT_STATUS)
    ap.add_argument("--run-through", action="store_true",
                    help="with --run: a stand-in whose argument bytes its name gives reports its "
                         "first call and returns zero instead of stopping, so the run lists the "
                         "missing functions in the order the game first calls them "
                         "(run-order.tsv); it ends at a fault, a stand-in that cannot return, "
                         "or the time limit")
    ap.add_argument("--online-native", action="store_true", default=True,
                    help="the network, system link and voice are real (port/online's native families, as its README "
                         "says). This is the default. A run with no window (HALO2_PORT_WINDOW) stays off the "
                         "network (%s=off) unless a setting of the network's (%s...) is given" % (
                             ONLINE_ADDRESS_SETTING, ONLINE_SETTINGS))
    ap.add_argument("--no-online-native", dest="online_native", action="store_false",
                    help="leave them out: every networking, online and voice call is answered as a console with no "
                         "network cable, no sign-in and no headset would answer it")
    ap.add_argument("--fake-objects", action="store_true",
                    help="with --run-through: a returning stand-in also stores a fresh zero-filled "
                         "block through each argument its declaration gives as a pointer to a "
                         "writable pointer (T **), so a caller that checks for the object it "
                         "creates goes on (fake-objects.tsv)")
    ap.add_argument("--no-linux-names", action="store_true",
                    help="a Linux-named link (GCC, clang's linux target): leave out the bridge, the "
                         "generated jumps from the names the game calls to the port's definitions of "
                         "them under their Microsoft names (linux-names.tsv), and build the port's C "
                         "files with Microsoft's member call, so every such name is listed missing")
    ap.add_argument("--no-member-tables", action="store_true",
                    help="a Linux-named link: leave port/link/member_tables.cpp empty, so the game's own "
                         "hand-built objects stay (tables of standard-call functions the game calls as "
                         "virtual functions, which only Microsoft's member call reaches), to measure "
                         "what the replacements fix")
    ap.add_argument("--no-rename", action="store_true",
                    help="link Microsoft-named objects as they are (to measure what the renamed link "
                         "fixes: GNU ld then makes '?f@a@@...' and '?f@b@@...' one symbol '?f')")
    ap.add_argument("--port-root", metavar="DIR", default=None,
                    help="with --run, --windows-run or both: the folder the run's "
                         "console drives map to (the platform runtime's HALO2_PORT_ROOT; default: a fresh "
                         "run/root under the tag's folder, windows/run/root for the Windows run, so the "
                         "start-up's files, cache partitions, saved games and preferences, stay out of the "
                         "user's data folder). With both runs the Windows run comes first and the Linux run "
                         "starts from what it left there (with --keep-run-files; without it the drives the "
                         "first made are gone)")
    ap.add_argument("--trace-files", action="store_true",
                    help="with --run: run the image under strace, recording every file it opens by name "
                         "(paths, flags and results only), and list them by console drive in files.tsv "
                         "(opens, failed opens, opens for writing, size), with a summary in run.txt")
    ap.add_argument("--stack-words", type=int, default=STACK_WORDS, metavar="N",
                    help="with --run: how many of the interrupted stack's words a fault report lists "
                         "(default %d; a deeper window reaches the callers of a function with a large "
                         "frame, and may end the report early on a thread whose stack ends sooner)" % STACK_WORDS)
    ap.add_argument("--stack-limit", type=int, default=None, metavar="KB",
                    help="with --run: the run's stack limit in KB (the host's soft stack limit, for the run "
                         "alone; at least %d): the main thread's stack grows no further (a thread started "
                         "without a size of its own has 2 MB either way). A game run whose "
                         "main thread goes deeper ends at a stack overflow, to see its report: the port "
                         "runtime's line, then the run image's (run.txt's overflow rows)" % STACK_LIMIT_LEAST)
    ap.add_argument("--no-global-stand-ins", action="store_true",
                    help="leave the missing globals at address 0 in the run image (by default each "
                         "gets a zero-filled stand-in sized from its declaration: globals.tsv)")
    ap.add_argument("--press", action="append", default=[], metavar="BUTTON@SECONDS[/HOLD]",
                    help="with --run: a scripted gamepad is plugged in at the start and presses "
                         "BUTTON (the game's own names: start-button, a-button, dpad-down, ...) at "
                         "SECONDS, for HOLD seconds (default 0.5); repeatable, or a comma list. It is "
                         "the port runtime's own (port/runtime/gamepad_script.c: a script file in the "
                         "run's folder, SECONDS after the game's input start-up) when the runtime has "
                         "one, else port/link/pad.c (SECONDS after the run starts). The host's gamepad "
                         "search is turned off (HALO2_PORT_GAMEPADS=0) unless the environment sets it; "
                         "run.txt lists each press with the second of the run it came in")
    ap.add_argument("--pad-script", metavar="FILE",
                    help="with --run: the port runtime's scripted gamepad replays FILE (its own format: "
                         "port/runtime/gamepad_script.c), in place of --press")
    ap.add_argument("--sample", type=float, default=None, metavar="SECONDS",
                    help="with --run: every SECONDS while the run goes, stop it for a moment and read "
                         "each thread's place and call chain, the game's script threads and game time, "
                         "and the frame file's picture (with --frame): samples.tsv, scripts.tsv, and "
                         "run.txt's lines on the functions the main thread spent its samples in, the "
                         "game time's steps back and the pictures seen again. With --windows-run too: the "
                         "Windows run's game time, script threads, --watch values and pictures, read from "
                         "its Wine process without stopping it, in windows/; each thread's place and call "
                         "chain too where the start-up answers a request for them (%s: it holds each "
                         "thread still in turn for its own read; a start-up that reads no such setting "
                         "gives none)" % WINDOWS_PLACES_FILE_SETTING)
    ap.add_argument("--sample-chains", choices=SAMPLE_CHAINS, default=None,
                    help="with --sample: whose call chains are worked out: every thread's (all, the default), the "
                         "main thread's alone (main; in the game the thread its own code runs on) or no "
                         "thread's (none). A thread left out keeps its place. The Linux run stands still only "
                         "while its stacks are copied, whichever is asked for: this saves link.py's own work "
                         "between the samples. A --sample-module file sets the same with view.sampler.chains")
    ap.add_argument("--sample-command", default=None, metavar="'PROGRAM [ARGUMENTS]'",
                    help="with --run and --sample: call PROGRAM after each sample of the Linux run, once the "
                         "run goes on again, with ARGUMENTS (split as a shell would, but no shell runs) and "
                         "then the run's process id, the sample's seconds, its number (1 up) and the game "
                         "time read ('-' when none); link.py waits for it, up to %d s, before it reads on. "
                         "Its output and status: %s beside run.txt; run.txt's sample line counts the calls. "
                         "Not for the Windows run" % (SAMPLE_COMMAND_SECONDS, SAMPLE_COMMAND_LOG))
    ap.add_argument("--sample-module", default=None, metavar="'FILE [WORDS]'",
                    help="with --run and --sample: load the Python file FILE (before anything is built) and "
                         "call its sample(view) after each sample of the Linux run, once the run goes on "
                         "again; link.py waits for it before it reads on. The view has the sample's reads: "
                         "reads ({a --watch's text: its value}), texts (as watch.tsv writes them), labels "
                         "({LABEL: value}), game_time, scripts (the script threads), threads (each thread's "
                         "place and call chain), picture, the lines the run's two streams wrote since the "
                         "last call (output, errors; streams has them whole), pid, seconds, number, words "
                         "(WORDS), folder, sampler, link (this program's own names), watch(SPEC, ...), which "
                         "adds watches from the next sample on (--watch-file), and say(text), which "
                         "writes to %s beside run.txt. Its begin(view) is called as the run starts and its "
                         "end(view) once it has ended, where the file has them. A call that raises is "
                         "written there and counted in run.txt's sample line, and the run goes on. Not for "
                         "the Windows run" % SAMPLE_MODULE_LOG)
    ap.add_argument("--watch", action="append", default=[],
                    metavar="[LABEL=]NAME[+OFFSET|-OFFSET|->OFFSET|+[INDEX&MASK]*SCALE...][:SIZE|:float[N]|:double]",
                    help="with --sample: also read a value at each sample, from the global NAME (its name "
                         "in the game's source): +OFFSET or -OFFSET adds to the address, ->OFFSET reads "
                         "the pointer there and adds OFFSET to it (steps chain: NAME->0x44->0x2c), "
                         "+[INDEX&MASK]*SCALE adds an index times SCALE, INDEX being an earlier watch's "
                         "LABEL or an expression read as 4 bytes (&MASK and *SCALE may be left out; an "
                         "index all ones under its mask is the game's none, and the watch has no value): "
                         "OBJECTS->0x44->8+[unit&0xffff]*12->0x64:float3 after unit=PLAYERS->0x44->0x2c. "
                         ":SIZE reads SIZE bytes as a whole number (default 4, at most 8), :float one "
                         "float (:float2 to :float4 that many in a row), :double one double; watch.tsv, "
                         "a row each time a value changes (repeatable)")
    ap.add_argument("--watch-file", default=None, metavar="FILE",
                    help="with --sample: more --watch values, one a line in FILE (what follows a # is a comment), "
                         "which may grow while the run goes: it is read again before a sample when it has "
                         "changed, and a line added is watched from that sample on, its index naming the label "
                         "of any watch before it. In the Windows run too. %s (in windows/ for the Windows run) "
                         "says as they come which can be read, and why the others cannot; watch.tsv has a column "
                         "for each, empty before it was added. A --sample-module file adds watches with "
                         "view.watch(SPEC, ...)" % WATCH_ADDED_FILE)
    ap.add_argument("--script-body", action="append", default=[], metavar="N[,N...]|all",
                    help="with --sample: also read the whole body of each script named by its index in the "
                         "scenario's script block (decimal, or hex with 0x; all: every script), at each "
                         "sample, as the runtime walks it: script-bodies.txt (in windows/ for the Windows "
                         "run), each body when first read and again whenever it reads otherwise (another "
                         "map). A script that never sleeps never shows in scripts.tsv; this reads it by "
                         "its index (repeatable, or a comma list)")
    ap.add_argument("--script-depth", type=int, default=HS_TREE_DEPTH, metavar="N",
                    help="with --sample: how many levels of calls scripts.tsv shows of the expression a "
                         "script thread evaluates (default %d, at most %d; %d nodes a level, %d arguments "
                         "a call)" % (HS_TREE_DEPTH, HS_TREE_MOST, HS_TREE_NODES_LEVEL, HS_TREE_ARGUMENTS))
    ap.add_argument("--frame", nargs="?", type=int, const=0, default=None, metavar="N",
                    help="with --run: the graphics device writes presented frame N (without N: the "
                         "newest, at most once a second) to the run's folder; run.txt gives the "
                         "picture's numbers (size, pixels not black, distinct colours), and the file "
                         "is deleted unless --keep-run-files")
    ap.add_argument("--windows", action="store_true",
                    help="after the link: the whole game linked as a Windows program too (clang with a "
                         "Microsoft target): every game file compiled for the probe's msvc target (COFF), "
                         "the keep units in place of their files' objects, the port's own code built for "
                         "Windows, the port's Windows start-up, import libraries made from the export "
                         "lists of a folder of 32-bit Windows DLLs, and lld-link, once for each C library "
                         "DLL (build/port/TAG/windows/: image-<library>.exe, undefined.tsv, "
                         "duplicates.tsv, port-files.tsv); before the Linux run (--run), so a long run does "
                         "not hold it back; with --reuse its unchanged objects are kept")
    ap.add_argument("--windows-library", action="append", default=[], metavar="NAME",
                    help="with --windows: the C library DLL to link against (msvcrt, ucrtbase; repeatable; "
                         "default: each one the DLL folder has)")
    ap.add_argument("--windows-dlls", metavar="DIR", default=None,
                    help="with --windows: the folder of 32-bit Windows DLLs whose export lists make the "
                         "import libraries (default: a Wine installation's; only export tables are read)")
    ap.add_argument("--source", action="append", default=[], metavar="PORTFILE=FILE",
                    help="FILE built in PORTFILE's place in the Linux link and its run (a scratch form of a "
                         "port file, linked and run without changing the tree; repeatable). PORTFILE is a "
                         "port file the Linux link takes, named from the tree's root; --windows-source does "
                         "the same for the Windows image")
    ap.add_argument("--windows-source", action="append", default=[], metavar="PORTFILE=FILE",
                    help="with --windows: FILE built in PORTFILE's place in the Windows image (a scratch "
                         "form of a port file, measured without changing it; repeatable). The start-up's "
                         "files (port/runtime/windows/start.c and its part for each C library DLL) may be "
                         "named too; port/probe.py's own Windows builds (its "
                         "windows_start_objects) and port/runtime/test.py's still take the tree's files")
    ap.add_argument(MISSING_FLAG, action="store_true",
                    help="go on when a program lacks a function or variable that it can come to, with a "
                         "stand-in for each that ends the program (missing.tsv lists them), or when a "
                         "Windows program lacks a name one of the port's own files refers to. Without it "
                         "no such program is made, the last line names each one, and link.py exits with "
                         "%d after its lists; port/link/missing_known.tsv holds the ones the game may lack"
                         % MISSING_STATUS)
    ap.add_argument("--windows-run", nargs="?", type=float, const=30.0, default=None, metavar="SECONDS",
                    help="with --windows: link the Windows image once more with a stand-in for every "
                         "missing name and run it under Wine for SECONDS (default 30; the program ends "
                         "itself), in a prefix that needs no update; windows/run.txt says where it "
                         "stopped. Its console drives and what becomes of them: --port-root and "
                         "--keep-run-files, as with --run")
    ap.add_argument("--windows-desktop", nargs="?", const=WINDOWS_DESKTOP_SIZE, default=None, metavar="WxH",
                    help="with --windows-run: start the image on a desktop of Wine's own with no display "
                         "driver (Wine's explorer /desktop=NAME,WxH,null; default %s), where the program's "
                         "windows open and nothing reaches a display (DISPLAY and WAYLAND_DISPLAY are taken "
                         "out of its environment); such a start has no standard output to read, so a batch "
                         "file sends the image's output and its exit status to files (windows/run/)"
                         % WINDOWS_DESKTOP_SIZE)
    ap.add_argument(APART_FLAG, action="store_true",
                    help="go on when a global that lies inside a record another file defines cannot be made a "
                         "place in it (port/link/inside.py; inside.tsv says why). Without it the images are "
                         "not linked for a run and link.py exits with %d after its lists" % APART_STATUS)
    ap.add_argument("--no-join", action="store_true",
                    help="leave every global with memory of its own, those inside another object's record "
                         "too (for a comparison: the game reads zeros there)")
    ap.add_argument(LEFT_OUT_FLAG, action="store_true",
                    help="go on when a port file does not compile and is left out of a link. Without it "
                         "such a file fails the step: the run image is not linked or run, with --windows "
                         "the Windows image is not linked, and link.py exits with %d after its lists. "
                         "Either way the summary and port-left-out.tsv name each file left out, with the "
                         "place and text of the compiler's first error; files left out by rule (tests, "
                         "files a folder deeper, the runtime's Linux-only files in a Windows link) are "
                         "listed there too and fail nothing" % LEFT_OUT_STATUS)
    ap.add_argument("--stand-in", action="append", default=[], metavar="NAME",
                    help="a stand-in for a game global nothing in the source sets, from "
                         "port/link/stand_ins.cpp (repeatable; the names it offers: %s); it gives the "
                         "global a value before the game's main runs and says so on the standard "
                         "output (run.txt lists it); the game's objects are the same with or without it. "
                         "Where the game source fills the global itself in this link (a start-up "
                         "registration that takes its address) the stand-in is left out, so the game's own "
                         "block is made, and link.py says so before it builds and in the run's notes; a "
                         "name the file does not offer is left out the same way where the game fills its "
                         "global in either build (g_484b38, which older scripts name), and refused "
                         "where it fills it in none"
                         % (", ".join(stand_ins_offered()) or "none"))
    ap.add_argument("--count-calls", action="store_true",
                    help="put a counting entry in front of every C runtime call of the game's objects "
                         "(the names no object defines: runtime-calls.tsv); with --run the run's "
                         "counts of each, and the second of its first call, go to runtime-calls.tsv")
    ap.add_argument("--check-tools", action="store_true",
                    help="only list the tools the other options need, each with where it was found or "
                         "MISSING, and the host's 32-bit libraries; exit 0 when nothing needed is missing, "
                         "else 1 (every link makes the same check first and stops there when one is missing)")
    ap.add_argument("--keep-run-files", action="store_true",
                    help="with --run or --windows-run: keep what the run wrote (by default the console "
                         "drives' folders the run made, its cache partitions, saved games and preferences, "
                         "and the frame file are deleted once run.txt has their numbers); with --port-root "
                         "the next run given that folder starts from them")
    args = ap.parse_args()
    # the runs Ctrl+C ended (the Linux run, the Windows run): link.py then
    # finishes its lists and summary and exits with INTERRUPT_STATUS
    args.interrupted = interrupted = []
    # the port files each link leaves out (port-left-out.tsv's rows); one
    # that does not compile fails its step unless --allow-left-out
    args.left_out = left_out = []
    offered = stand_ins_offered()
    args.stand_in = [n for i, n in enumerate(args.stand_in) if n not in args.stand_in[:i]]
    # a name the file does not offer is refused here, before anything is
    # built, unless the game source fills its global itself in some build:
    # that one is decided once the link's build is known (stand_in_choice)
    unknown = [n for n in args.stand_in if n not in offered]
    if unknown:
        answered = stand_in_elsewhere(unknown, True)
        unknown = [n for n in unknown if n not in answered]
    if unknown:
        sys.exit("--stand-in: %s not offered by %s (it offers: %s)" % (
            ", ".join(unknown), STAND_INS_FILE, ", ".join(offered) or "none"))
    args.scratch_sources, wrong = scratch_sources(args.source)
    if wrong:
        sys.exit(wrong)
    # --watch: a spec that cannot be read is refused before anything is
    # built (one whose global the image lacks is listed after the run)
    labels = {}
    for i, spec in enumerate(args.watch):
        try:
            label, expr, kind = watch_parse(spec, labels)
        except WatchError as e:
            sys.exit("--watch %s: %s" % (spec, e))
        if label:
            labels[label] = (i, kind)
    if args.watch_file is not None:
        # the file's lines as they are now are held to the same; those that
        # come later are answered in WATCH_ADDED_FILE
        if not args.sample:
            sys.exit("--watch-file goes with --sample: its values are read at the samples")
        if not os.path.isfile(args.watch_file):
            sys.exit("--watch-file: no such file: %s" % (args.watch_file or "none named"))
        args.watch_file = os.path.abspath(args.watch_file)
        given = set(spec.strip() for spec in args.watch)
        for spec in WatchFile(args.watch_file).look(True):
            if spec in given:
                continue
            given.add(spec)
            try:
                label, expr, kind = watch_parse(spec, labels)
            except WatchError as e:
                sys.exit("--watch-file %s: %s: %s" % (args.watch_file, spec, e))
            if label:
                labels[label] = (len(given), kind)
    if args.script_body:
        wrong = script_body_list(args.script_body)[1]
        if wrong:
            sys.exit("--script-body: %s" % wrong)
        if not args.sample:
            sys.exit("--script-body goes with --sample: the bodies are read at the samples")
    if args.sample_chains is not None and not args.sample:
        sys.exit("--sample-chains goes with --sample: the call chains are the samples'")
    if args.sample_command is not None:
        if not args.sample or args.run is None:
            sys.exit("--sample-command goes with --run and --sample: it is called after each sample")
        try:
            if not shlex.split(args.sample_command):
                sys.exit("--sample-command: no program named")
        except ValueError as e:
            sys.exit("--sample-command: %s" % e)
    args.sample_module_loaded = None
    if args.sample_module is not None:
        if not args.sample or args.run is None:
            sys.exit("--sample-module goes with --run and --sample: it is called after each sample")
        args.sample_module_loaded = load_sample_module(args.sample_module)
    if args.port_root is not None and (not args.port_root or (
            os.path.exists(args.port_root) and not os.path.isdir(args.port_root))):
        # said before anything is built, not after the whole link
        sys.exit("--port-root: %s (it names the folder the run's console drives map to)" % (
            args.port_root + " is not a folder" if args.port_root else "no folder named"))
    if args.stack_limit is not None:
        if args.run is None:
            sys.exit("--stack-limit goes with --run: it is the run's stack limit")
        if args.stack_limit < STACK_LIMIT_LEAST:
            sys.exit("--stack-limit %d: the least is %d KB" % (args.stack_limit, STACK_LIMIT_LEAST))
    if not 1 <= args.script_depth <= HS_TREE_MOST:
        sys.exit("--script-depth %d: the levels shown are 1 to %d" % (args.script_depth, HS_TREE_MOST))
    set_script_depth(args.script_depth)
    if args.windows_desktop is not None:
        if args.windows_run is None or not args.windows:
            sys.exit("--windows-desktop goes with --windows and --windows-run: it says where that run starts "
                     "the image")
        if not WINDOWS_DESKTOP_SIZE_RE.match(args.windows_desktop):
            sys.exit("--windows-desktop %s: the desktop's size is WIDTHxHEIGHT in pixels, for example %s" % (
                args.windows_desktop, WINDOWS_DESKTOP_SIZE))

    if args.loops and args.no_loops:
        sys.exit("--loops and --no-loops exclude each other")
    asked = dict(vars(args))
    if args.jobs < 1:
        args.jobs = os.cpu_count() or 1
    SAID_MOST[0] = SHORT_LINE if args.short else None

    t0 = time.monotonic()
    probe = load_probe()
    if args.target is None:
        args.target = "msvc-elf" if "msvc-elf" in probe_attr(probe, "CLANG_TARGETS", {}) \
            else "i686-linux-gnu"
    # the tools this link's options need, before anything is built or any
    # folder made: a missing one is named in one line, with its package,
    # where it would otherwise end the run later in a long error
    tool_lines, tools_missing = tool_report(args, probe)
    if args.check_tools:
        print("port/link.py --check-tools (%s): the tools this link uses" % link_options_text(args))
        print("\n".join(tool_lines))
        print("missing: %d (each MISSING line above that is not optional)" % len(tools_missing)
              if tools_missing else "every tool this link needs is installed")
        return 1 if tools_missing else 0
    if tools_missing:
        sys.exit("port/link.py: stopped before building anything: this link (%s) needs what is not "
                 "installed:\n%s\nport/link/README.md (\"Building and running the port\") lists what each step "
                 "needs; --check-tools with the same options lists every tool." % (
                     link_options_text(args), "\n".join(tools_missing)))
    clash = one_object_twice(port_link_files())
    if clash:
        sys.exit("port/link.py: stopped before building anything: %s" % clash)
    ensure_shims(probe)
    if args.game_build and args.no_game_build:
        sys.exit("--game-build and --no-game-build exclude each other")
    syntax_cmd, flag_source = game_command(args, probe)
    # a stand-in whose global the game source fills itself in this link:
    # left out, and said before anything is built; so is a
    # retired one (not offered) whose global the game fills only in the
    # other build or in a file this link does not build
    game_build = game_build_defined(syntax_cmd)
    own = stand_in_own_answers(args.stand_in, game_build, expand_files(args.files)) if args.stand_in else {}
    rest = [n for n in args.stand_in if n not in own and n not in offered]
    elsewhere = stand_in_elsewhere(rest, game_build) if rest else {}
    args.stand_in, args.stand_in_left, refused = stand_in_choice(args.stand_in, offered, own, elsewhere)
    if refused:
        sys.exit("--stand-in: %s not offered by %s (it offers: %s)" % (
            ", ".join(refused), STAND_INS_FILE, ", ".join(offered) or "none"))
    args.stand_in_own = stand_in_own_lines(own, game_build, offered, elsewhere)
    for line in args.stand_in_own:
        say(line)
    compile_cmd = [c for c in syntax_cmd if c != "-fsyntax-only"]
    added = object_flags(args, compile_cmd)
    if added:
        compile_cmd += added
        flag_source += ", the objects with %s (GCC_OBJECT_FLAGS)" % " ".join(added)
    out = ROOT / "build" / "port" / args.tag
    objdir = out / "obj"
    objdir.mkdir(parents=True, exist_ok=True)
    held = hold_tag(out)                          # until this process ends, and the game it starts
    if held is None:
        sys.exit("port/link.py: stopped before building anything: another link.py builds in, or plays from, %s. Wait until "
                 "it has ended, or name a folder of your own with --tag" % os.path.relpath(out, ROOT))
    _TAG_HELD[:] = [held] if held >= 0 else []
    files = expand_files(args.files)
    if not files:
        say("no files match"); return 1
    say("port link: %d files, %s (flags: %s), tag %s" % (len(files), args.compiler, flag_source, args.tag))

    started = False                 # whether the run image was started (--run)
    # nothing changed since the last link: the program starts now, and the
    # steps below find what they found then
    image_key = start_key(asked, dict((a.dest, a.default) for a in ap._actions), compile_cmd)
    early = early_start(args, out, image_key) if not args.relink else None
    if early is not None:
        started = True
        SAID_MOST[0] = 0
    else:
        (out / START_RECORD).unlink(missing_ok=True)
    # with nothing of an earlier link here, the source's names are read in a
    # process beside the compilers (begun before the first thread), and the
    # port's own files are compiled beside the game's
    scanning = None if args.reuse and SourceIndex.record_counts(out / SOURCE_RECORD) else \
        SourceIndex.scan_beside(out / SOURCE_RECORD)
    keep_one, build_one = game_compile(objdir, syntax_cmd, compile_cmd, args.reuse)
    results, port_beside = [], None
    with concurrent.futures.ThreadPoolExecutor(1) as beside, Compiles(args.jobs) as compiles:
        for i, r in enumerate(kept_or_built(files, keep_one, build_one, args.jobs, compiles), 1):
            results.append(r)
            if port_beside is None and r["status"] == "built" and not r.get("reused") and is_elf(ROOT / r["object"]):
                port_beside = beside.submit(build_port_sources, args, compile_cmd, objdir, compiles)
            if i % 200 == 0 and not r.get("reused"):
                say("  %d/%d compiled, %.0f s" % (i, len(files), time.monotonic() - t0))
        if port_beside is not None:
            port_beside.result()
    t_compile = time.monotonic() - t0
    if port_beside is not None:
        say("  %d/%d compiled and the port's own files, %.0f s; now the names, then the link" % (
            len(files), len(files), t_compile))
    elif all(r.get("reused") for r in results):
        say("  %d files as an earlier build left them, %.0f s" % (len(files), t_compile))
    built = [r for r in results if r["status"] == "built"]
    codegen = [r for r in results if r["status"] == "codegen"]
    probe_fail = [r for r in results if r["status"] == "probe"]

    # where the game's names are defined, read from the source text
    read = scanning is not None and SourceIndex.beside_done(scanning)
    index = SourceIndex().scan(out / SOURCE_RECORD, args.reuse or read)
    if index.kept_files and not read:
        say("source text: %d of %d files as an earlier build read them (--reuse)" % (
            index.kept_files, len(index.includes)))
    host = Host()
    classifier = Classifier(probe, index, host)
    kinds = collections.Counter()
    blocked = collections.defaultdict(set)    # platform name -> files whose probe log names it
    for r in probe_fail:
        log = r.pop("log")
        kind, name, msg, where = classifier.classify(log)
        r.update(kind=kind, name=name, error=msg, where=where)
        kinds[kind] += 1
        for m in ERROR_RE.finditer(log):
            if int(m.group("line")) in asm_lines(m.group("file")):
                continue
            hm = HEADER_RE.search(m.group("msg"))
            if hm and classifier.header_kind(hm.group(1)) == "platform layer":
                blocked[hm.group(1)].add(r["file"])
                continue
            for rx in NAME_RES:
                nm = rx.search(m.group("msg"))
                if nm:
                    # an all-lower-case name here is a local or member that an
                    # earlier unknown type left undeclared, not a library name
                    n = nm.group(1)
                    if (re.search(r"[A-Z]", n) or n.startswith("_")) and \
                            classifier.name_kind(n) == "platform layer":
                        blocked[n].add(r["file"])
                    break
    with open(out / "probe-platform-names.tsv", "w") as f:
        f.write("rank\tname\tfiles\tfirst files\n")
        ranked = sorted(blocked.items(), key=lambda kv: (-len(kv[1]), kv[0]))
        for i, (name, fs) in enumerate(ranked, 1):
            f.write("%d\t%s\t%d\t%s\n" % (i, name, len(fs), ", ".join(sorted(fs)[:4])))

    (out / "codegen-fail.txt").write_text(
        "".join("%s\t%s\t%s\n" % (r["file"], r.get("where", ""), r["error"]) for r in
                sorted(codegen, key=lambda r: r["file"])))

    # the port's own code joins the link
    # (ELF hosts only: the runtime is built for the host's ABI, so it joins
    # no link of another object format)
    port_results = port_beside.result() if port_beside is not None else \
        build_port_sources(args, compile_cmd, objdir) if built and is_elf(ROOT / built[0]["object"]) else []
    port_built = [r for r in port_results if r["status"] == "built"]
    if early is not None:
        other = [r["file"] for r in results + port_results if r["status"] == "built" and not r.get("reused")]
        if other:
            # the key held and an object did not: the next start links again
            (out / START_RECORD).unlink(missing_ok=True)
            print("port link: %d files were built again beside the program that runs (%s): it is the last link's; start it "
                  "again for the new one" % (len(other), ", ".join(other[:3])), flush=True)
    if port_results:
        nkept = sum(1 for r in port_built if r.get("reused"))
        say("port sources: %d built of %d%s%s (%s)" % (len(port_built), len(port_results),
                                                   ", %d of them kept from an earlier build (--reuse)" % nkept
                                                   if nkept else "",
                                                   port_c_note(args),
                                                   ", ".join(r["file"] for r in port_results)))
        for line in scratch_lines(port_results):
            say(line)
        # the files this link leaves out: the ones that do not compile (they
        # fail the link unless --allow-left-out), and the ones left out by rule
        for r in port_results:
            if r["status"] != "built":
                left_out.append(left_out_unbuilt(r, args.compiler))
        left_out.extend(("linux", f, why, "no", "", "", "") for f, why in port_files_by_rule())
        if left_out_failing(left_out, "linux"):
            say(left_out_line(left_out, "linux", args.allow_left_out))
    linux_refused = bool(left_out_failing(left_out, "linux")) and not args.allow_left_out
    if args.stand_in:
        say("stand-ins asked (%s): %s" % (STAND_INS_FILE, ", ".join(args.stand_in)))

    # out-of-line copies of the inline functions other files call: their
    # files compiled through generated units (keep_inline)
    keep_rows = []
    if built and not args.no_keep_inline and is_elf(ROOT / built[0]["object"]):
        keep_rows, _ = keep_inline(args, compile_cmd, out, built, index, args.jobs)
        say("inline-only functions: %d of %d kept, from %d files" % (
            sum(1 for r in keep_rows if r[3].startswith("kept")), len(keep_rows),
            len(set(r[0] for r in keep_rows if r[3].startswith("kept")))))
    with open(out / "keep.tsv", "w") as f:
        f.write("file\tsymbol\tmangled\tstatus\n")
        for r in sorted(keep_rows):
            f.write("\t".join(r) + "\n")

    # the link
    objects = [ROOT / r["object"] for r in built]
    port_objects = [ROOT / r["object"] for r in port_built]
    image = out / "image.elf"
    link_note = ""
    link_ok = False
    ms_names = microsoft_names(args)
    # the objects' symbols (read before the link: the link's names come
    # from them)
    tables = dict(zip([r["object"] for r in built + port_built], symbols_of(objects + port_objects, args.jobs)))
    clash = one_name_in_two([(r["file"], tables[r["object"]]) for r in port_built])
    if clash:
        sys.exit("port/link.py: stopped before the link: %s" % clash)
    # a Linux-named link: a jump from each plain name the game calls to the
    # port's definition of it under its Microsoft name (linux_names)
    linux_rows, linux_note, data_renames, linux_aside = [], "", {}, {}
    if not ms_names and not args.no_linux_names and objects and all(is_elf(o) for o in objects[:20]):
        linux_rows, lres, linux_note, data_renames, linux_aside = linux_names(
            args, compile_cmd, out, built, port_built, tables, host, args.jobs)
        if lres:
            port_built.append(lres)
            port_objects.append(ROOT / lres["object"])
            tables[lres["object"]] = read_symbols(ROOT / lres["object"])
        say(linux_note)
    # the C runtime calls of the game's objects: pointed at the port's
    # definitions for the game (port/link/game_runtime.c), and with
    # --count-calls at a counting entry in front of each (game_runtime_plan)
    elf_link = bool(objects) and all(is_elf(o) for o in objects[:20])
    runtime_rows, game_renames = game_runtime_plan(tables, built, port_built, host) if elf_link else ([], {})
    count_note, count_obj = "", None
    if args.count_calls and runtime_rows:
        cdir = out / "count"
        cdir.mkdir(parents=True, exist_ok=True)
        cs, co = cdir / "count-calls.s", cdir / "count-calls.o"
        cs.write_text(count_calls_text(runtime_rows))
        if co.exists():
            co.unlink()
        p = run((["gcc", "-m32"] if args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) +
                ["-c", "-o", os.path.relpath(co, ROOT), os.path.relpath(cs, ROOT)])
        if p.returncode == 0 and co.exists():
            count_obj = os.path.relpath(co, ROOT)
            port_built.append({"file": os.path.relpath(cs, ROOT), "status": "built", "object": count_obj})
            port_objects.append(co)
            tables[count_obj] = read_symbols(co)
            game_renames = collections.defaultdict(dict)
            for r in runtime_rows:
                for o in r[2]:
                    game_renames[o][r[0]] = COUNT_PREFIX + r[0]
            count_note = "counting entries for %d C runtime names the game's objects call (count/)" % len(
                runtime_rows)
        else:
            count_note = "the counting entries do not assemble: " + first_error(p.stderr)[2]
        say(count_note)
    elif args.count_calls:
        count_note = "no C runtime names to count (the objects are not ELF, or the game's objects call none)"
    # the game objects a port object takes the place of (a Linux-named link:
    # port/link/member_tables.cpp): each game file's definition is made weak
    # in the link's copy of its object, so every link below keeps the port's
    replace_rows, weaken = port_replacements(tables, built, port_built)
    obj_file = dict((r["object"], r["file"]) for r in built)
    link_names, unlink = {}, {}
    inside, inside_rows, inside_gone, inside_wrong = load_inside(), [], [], []
    args.inside_rows, args.inside_wrong = [], inside_wrong
    past_lines, past_rows = [], []
    whole, program, doubles, double_rows = load_whole(), None, {}, []
    doubled_known, missing_known = whole_known(whole)
    args.doubled = {}                           # {name: whole.Double}: the Windows link takes the same ones
    # where the program begins for the graph: its main, and what the host's
    # libraries call in it (a name of theirs that an object here defines)
    starts = ["main", THREAD_ENTRY] + sorted(set(
        n for r in port_built for n, t, s in tables.get(r["object"], ()) if t in STRONG_TYPES and n in host.runtime))
    link_objects = objects + port_objects
    if objects and all(is_elf(o) for o in objects[:20]):
        # Microsoft names carry '@', and both linkers read 'name@rest' as a
        # symbol version of 'name': GNU ld makes every definition of
        # '?f@class@@...' one symbol '?f' (two classes' f clash, and with
        # --allow-multiple-definition the first wins for every caller),
        # ld.lld cannot leave such a name unresolved. So a Microsoft-named
        # link takes copies of the objects whose names have '@' replaced by
        # a character no name uses (rename_objects; link-objects/), and
        # every name read back from the link is turned back.
        # A Linux-named link renames too when the port's own code names a
        # Microsoft name (port/library's page allocator refers to the
        # Microsoft-named operator delete, which only clang's build of
        # port/compat defines): ld.lld stops at an unresolved name with '@'.
        if ms_names:
            linker = gnu_ld()
        else:
            linker = shutil.which("ld.lld") or shutil.which("ld")
        link_names, unlink = link_name_map(tables) if not args.no_rename else ({}, {})
        if data_renames and not args.no_rename:
            # a datum the port defines under its Microsoft name takes the
            # Linux name the game asks for, in every copy (linux_names)
            for ms, lin in data_renames.items():
                unlink.pop(link_names.get(ms, ms), None)
                link_names[ms] = lin
        # the game's sound work call: a counting entry in front of it
        # (work_call_plan), named in the link's copies of its callers only
        # (the lists below keep the game's own name)
        work_text, work_renames, work_name = work_call_plan(tables, built, link_names)
        own_maps = game_renames
        if work_text:
            wdir = out / "work-call"
            wdir.mkdir(parents=True, exist_ok=True)
            ws, wo = wdir / "work-call.s", wdir / "work-call.o"
            ws.write_text(work_text)
            if wo.exists():
                wo.unlink()
            p = run((["gcc", "-m32"] if args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) +
                    ["-c", "-o", os.path.relpath(wo, ROOT), os.path.relpath(ws, ROOT)])
            if p.returncode == 0 and wo.exists():
                port_built.append({"file": os.path.relpath(ws, ROOT), "status": "built",
                                   "object": os.path.relpath(wo, ROOT)})
                port_objects.append(wo)
                tables[os.path.relpath(wo, ROOT)] = [(unlink.get(n, n), t, size) for n, t, size in read_symbols(wo)]
                own_maps = collections.defaultdict(dict, ((k, dict(v)) for k, v in game_renames.items()))
                for o, m in work_renames.items():
                    own_maps[o].update(m)
                say("the game's sound work call: a counting entry in front of %s for %d game object%s "
                    "(work-call/)" % (work_name, len(work_renames), "" if len(work_renames) == 1 else "s"))
            else:
                say("the game's sound work call: the counting entry does not assemble: %s" %
                    first_error(p.stderr)[2])
        else:
            say("the game's sound work call: not counted (%s)" % work_name)
        if link_names or weaken or own_maps or linux_aside:
            link_keys = [r["object"] for r in built + port_built]
            link_objects, rename_note = rename_objects(
                objects + port_objects, link_keys, tables,
                link_names, out / "link-objects", args.jobs, weaken, own_maps, linux_aside, args.reuse)
            say("link names: %s" % rename_note)
            # a Microsoft-named definition that stepped aside is local in the
            # link's copy of its object (one objcopy could not copy keeps it,
            # and the lists then show it beside the bridge's)
            for key, src_obj, dst_obj in zip(link_keys, objects + port_objects, link_objects):
                if key in linux_aside and src_obj != dst_obj:
                    tables[key] = [(n, t.lower() if n in linux_aside[key] and t in STRONG_TYPES else t, s)
                                   for n, t, s in tables[key]]
            # a game object objcopy could not copy keeps its strong definition,
            # and the first definition in the link is the game's
            for key, src_obj, dst_obj in zip(link_keys, objects + port_objects, link_objects):
                if key in weaken and src_obj == dst_obj:
                    for r in replace_rows:
                        if r[3] == obj_file.get(key) and r[5].startswith("replaced"):
                            r[5] = "not replaced: objcopy could not copy the game file's object"
                    del weaken[key]
            # the symbol tables as linked: the definitions that stepped aside
            # are weak, and a renamed datum has the name the game asks for
            for key, names in weaken.items():
                tables[key] = [(n, "V" if n in names and t in STRONG_TYPES else t, s)
                               for n, t, s in tables[key]]
            if data_renames and not args.no_rename:
                for key in list(tables):
                    if any(n in data_renames for n, t, s in tables[key]):
                        tables[key] = [(data_renames.get(n, n), t, s) for n, t, s in tables[key]]
            # the game objects' C runtime calls, as the link's copies name them
            for key, m in game_renames.items():
                if key in tables:
                    tables[key] = [(m.get(n, n), t, s) for n, t, s in tables[key]]
        # a name the port and the game both define: which one the program
        # takes (port/link/whole.py), and the other made a reference to it
        dkeys = [r["object"] for r in built + port_built]
        program = whole.Program(((k, Path(o).read_bytes()) for k, o in zip(dkeys, link_objects)),
                                lambda n: unlink.get(n, n))
        doubles = doubled_names(tables, built, port_built, set(r[0] for r in replace_rows))
        if not ms_names:
            doubled_known = known_as_spelled(doubled_known, doubles)
        have = set(n for syms in tables.values() for n, t, s in syms if t not in UNDEF_TYPES)
        nowhere = set(n for r in built for n, t, s in tables.get(r["object"], ())
                      if t == "U" and n not in have and n not in host.runtime and n not in host.helper)
        table_sizes = dict((n, (table_size(tables, d[0], n), table_size(tables, d[1], n))) for n, d in doubles.items())
        double_rows = whole.choose(program, starts, doubles, nowhere, doubled_known)
        args.doubled = dict((r.name, r) for r in double_rows)
        try:
            link_objects = set_doubles_aside(whole, double_rows, doubles, dkeys, link_objects, out / "aside",
                                             inside.Elf, lambda n: link_names.get(n, n))
        except ValueError as e:
            sys.exit("port/link.py: stopped before the link: a definition could not be set aside: %s" % e)
        for r in double_rows:
            if not doubles[r.name][2]:
                loser = r.port if r.kept == whole.GAME else r.game
                tables[loser] = [(n, "U" if n == r.name else t, None if n == r.name else s) for n, t, s in tables[loser]]
        # what the unoptimised objects name past a variable's declared end
        # (an optimised one names such places for a loop's sake: past.py)
        if not args.game_opt:
            past_lines, past_rows = past_places(built + port_built, out / "past.tsv", args.jobs)
            for line in past_lines:
                say(line)
        elif (out / "past.tsv").exists():
            (out / "past.tsv").unlink()
        # the globals whose retail address lies inside another object: a
        # place in it where the game uses that object as one record
        # (port/link/inside.py; inside/ holds the objects this changes)
        if not args.no_join:
            here = set(r["file"] for r in built)
            bases, elsewhere, asked, unread = inside_fields(
                inside, sorted(os.path.relpath(h, ROOT) for h in glob.glob(str(ROOT / "include" / "**" / "*.h"), recursive=True)) +
                sorted(f for f in here if f.startswith("src/")), list(compile_cmd) + ["-O0"], out / "fields", args.jobs,
                args.reuse)
            inside_rows, inside_gone = inside_plan(inside, tables, index, whole_game(built), True, bases)
            say("records named without an address: %d have one by the names defined as their fields (%d files read%s); %d "
                "names defined elsewhere than their address says" % (
                    len(bases), len(asked) - len(unread), ", %d the compiler refuses: %s" % (
                        len(unread), ", ".join(unread[:3]) + (", ..." if len(unread) > 3 else "")) if unread else "",
                    len(elsewhere)))
            for line in elsewhere:
                say("  DEFINED ELSEWHERE: " + line)
            inside_keys = [r["object"] for r in built + port_built]
            try:
                link_objects = inside_join(inside, inside_rows, inside_keys, link_objects, out / "inside",
                                           lambda n: link_names.get(n, n))
                inside.joined_tables(inside_rows, tables)
            except ValueError as e:
                inside_wrong.append("not joined: %s" % e)
            write_inside(out / "inside.tsv", inside_rows, dict((r["object"], r["file"]) for r in built + port_built))
            args.inside_rows = inside_rows
            for line in inside_lines(inside, inside_rows, inside_gone):
                say(line)
        elif (out / "inside.tsv").exists():
            (out / "inside.tsv").unlink()
        # every object goes to the linkers as an object, the port's runtimes
        # too, never as an archive: GNU ld takes an archive member only for a
        # name still undefined when it reaches the archive, and never for a
        # weak reference (the compiler layer's file opening reaches the
        # platform runtime's path mapping by one, so paths.c must be linked)
        rsp = out / "objects.rsp"
        rsp.write_text("\n".join(os.path.relpath(o, ROOT) for o in link_objects) + "\n")
        if early is not None:
            link_note, link_ok = early.kept["link_note"], True
        elif linker:
            lcmd = [linker, "-m", "elf_i386", "--unresolved-symbols=ignore-all",
                    "--allow-multiple-definition", "--noinhibit-exec", "-o", os.path.relpath(image, ROOT),
                    "@" + os.path.relpath(rsp, ROOT)]
            if os.path.basename(linker) == "ld.lld":
                lcmd.insert(1, "--error-limit=0")
            p = run(lcmd)
            (out / "link.log").write_text(" ".join(lcmd) + "\n" + p.stdout + p.stderr)
            if image.exists() and ms_names:
                link_note_extra = " (GNU ld: Microsoft names)"
            else:
                link_note_extra = ""
            link_ok = p.returncode == 0 and image.exists()
            errs = [l for l in p.stderr.splitlines() if re.search(r"\b(error|warning)\b", l)]
            kinds_l = collections.Counter(re.sub(r"^\S+: (error|warning): ([^:]*?)(:.*)?$", r"\2", l)
                                          for l in errs)
            link_note = "%s%s: %s, %d bytes%s" % (
                os.path.basename(linker), link_note_extra, "linked" if link_ok else "failed",
                image.stat().st_size if image.exists() else 0,
                "" if not errs else " (%s; see link.log)" % ", ".join(
                    "%d %s" % (v, k) for k, v in kinds_l.most_common()))
        else:
            link_note = "no linker found (%s)" % ("GNU ld" if ms_names else "ld.lld or ld")
    elif objects:
        link_note = "objects are not ELF (target %s); not linked" % args.target
    else:
        link_note = "no objects"

    # the second link: through the compiler driver, with the host's start-up
    # objects and 32-bit libraries, not position-independent (code for
    # Microsoft's targets is not), every missing name reported as a warning
    host_note = ""
    host_missing = None
    thread_wrap = thread_wrap_on(tables)
    thread_library = thread_library_on(tables)
    if early is not None:
        host_note, host_missing = early.kept["host_note"], set(early.kept["host_missing"])
    elif objects and not args.no_host_link and all(is_elf(o) for o in objects[:20]):
        himage = out / "image-host.elf"
        if args.compiler == "gcc":
            drv = ["g++", "-m32"]
        else:
            drv = ["clang++", "--target=i686-linux-gnu"] + (["-fuse-ld=bfd"] if ms_names else [])
        # -pthread: the port's runtimes start threads (the gamepad search, the
        # graphics device's vertical blank); a no-op where the C library has them
        hcmd = drv + ["-no-pie", "-pthread", "-o", os.path.relpath(himage, ROOT), "@" + os.path.relpath(rsp, ROOT),
                      "-Wl,--warn-unresolved-symbols", "-Wl,--no-demangle",
                      "-Wl,--allow-multiple-definition", "-Wl,--noinhibit-exec"] + own_library_flags()
        # every thread the port's code starts gets the runtime's alternate
        # signal stack (port/link/thread_start.c, THREAD_WRAP)
        if thread_wrap:
            hcmd.append("-Wl,--wrap=" + THREAD_WRAP)
        # and so does every thread a host library starts inside itself: the
        # image's own definition of the thread start, kept among its
        # exported names (THREAD_EXPORT_FLAG)
        if thread_library:
            hcmd.append(THREAD_EXPORT_FLAG)
        if himage.exists():
            himage.unlink()
        p = run(hcmd)
        (out / "host-link.log").write_text(" ".join(hcmd) + "\n" + p.stdout + p.stderr)
        host_missing = set(unlink.get(n, n) for n in host_unresolved(p.stderr))
        # the host's start-up code calls main, which the port has not written
        no_main = "main" in host_missing
        host_missing.discard("main")
        other = [l for l in p.stderr.splitlines() if re.search(r"\b(error|warning)\b", l)
                 and "undefined reference" not in l]
        host_note = "%s, %d bytes; %d names left undefined%s" % (
            "linked" if himage.exists() else "failed (exit %d)" % p.returncode,
            himage.stat().st_size if himage.exists() else 0, len(host_missing),
            "" if not other else "; %d other messages (host-link.log)" % len(other)) + \
            ("; no main yet (the host's start-up code calls it)" if no_main else "") + \
            ("; the threads the port's code starts get the runtime's alternate signal stack (port/link/"
             "thread_start.c wraps their start)" if thread_wrap else "") + \
            ("; so do the threads a host library starts inside itself (the image exports its own %s, which the "
             "dynamic loader gives the libraries)" % THREAD_WRAP if thread_library and himage.exists() and
             image_exports(himage, THREAD_WRAP) else
             "; the image defines %s but does not export it: a host library's threads get no alternate stack" %
             THREAD_WRAP if thread_library and himage.exists() else "")

    # symbols
    strong = collections.defaultdict(list)     # name -> [(object, size)]
    weak = collections.defaultdict(list)
    # the names an object defines as code, not weak (nm's T): a function
    strong_code = set()
    refs = collections.defaultdict(set)        # name -> objects
    weak_refs = set()
    defined_in = collections.defaultdict(set)  # name -> objects (any definition)
    for obj, syms in tables.items():
        for name, t, size in syms:
            if t in STRONG_TYPES:
                strong[name].append((obj, size))
                defined_in[name].add(obj)
                if t == "T":
                    strong_code.add(name)
            elif t in WEAK_TYPES:
                weak[name].append((obj, size))
                defined_in[name].add(obj)
            elif t in UNDEF_TYPES:
                # the library's own thread start, by the linker's name for it
                # where the host links wrap it (THREAD_WRAP)
                if thread_wrap and name == THREAD_REAL:
                    name = THREAD_WRAP
                refs[name].add(obj)
                if t != "U":
                    weak_refs.add(name)
    undefined = sorted(n for n in refs if n not in defined_in)
    # of what the host link leaves missing, what the program can come to: a
    # whole game in the port's names does not end well with one that no
    # person has accepted (missing_known.tsv). The links with Linux names
    # only measure, and one of a few files is no program
    asked_whole = args.asked_whole = set(expand_files(["src/*.cpp"])) <= set(r["file"] for r in results)
    taken = dict((r.name, r.port if r.kept == whole.PORT else r.game) for r in double_rows)
    lacks = whole.lacking(program, starts, (host_missing or set()) - weak_refs, missing_known, taken,
                          lambda n: unlink.get(n, n)) if program is not None else []
    lacking = [l for l in lacks if l.reached and not l.known]
    lack_strict = ms_names and asked_whole
    lack_allowed = args.allow_missing or args.run_through
    lack_refused = bool(lacking) and lack_strict and not lack_allowed
    image_defs = set()
    image_sizes = {}    # name -> its size in the image (where nm gives one)
    if image.exists():
        p = run(["nm", "-S", "--defined-only", os.path.relpath(image, ROOT)])
        for line in p.stdout.splitlines():
            parts = line.split()
            if len(parts) >= 3:
                name = unlink.get(parts[-1], parts[-1])
                image_defs.add(name)
                if len(parts) == 4:
                    image_sizes[name] = int(parts[1], 16)
        # what the linker itself defines: names in the image that no object
        # defines, not even as a file's own (local) name
        for syms in tables.values():
            for name, t, size in syms:
                if t not in UNDEF_TYPES:
                    image_defs.discard(name)

    all_names = set(undefined) | set(n for n, v in strong.items() if len(v) > 1) | \
        set(n for n in weak) | set(defined_in)
    dem = demangle_all(sorted(all_names))
    if ms_names:
        for n in all_names:
            if not n.startswith("?"):
                dem[n] = c_name(n)
    obj_src = {r["object"]: r["file"] for r in built + port_built}
    port_objs = set(r["object"] for r in port_built)
    # names the game objects need that only the port's own code defines
    port_resolved = sorted(n for n, objs in refs.items()
                           if n in defined_in and defined_in[n] <= port_objs and objs - port_objs)
    # names a game object defines that the host's runtime also defines: in
    # an executable the game's definition takes the name from the library,
    # for the library's own callers too
    shadows = sorted(n for n, objs in defined_in.items() if n in strong and n in host.runtime)
    built_files = set(obj_src.values())
    status_of = {r["file"]: r["status"] for r in results}
    csv_va, csv_names = load_functions_csv()

    # defined names in the built objects, by qualified name without parameters
    defined_qual = collections.defaultdict(set)
    for n in defined_in:
        q, ident, cls = name_parts(dem.get(n, n), n)
        defined_qual[q].add(n)

    def text_defs(q, ident, cls):
        """Source files whose text defines this name with external linkage."""
        hits = []
        if cls:
            for key, ds in index.defs.items():
                if key.startswith(cls + "::"):
                    hits += [d for d in ds if d.kind == "function" and d.linkage == "external"]
            return hits
        ds = index.defs.get(q, []) if "::" in q else \
            [d for d in index.defs.get(ident, []) if d.kind != "function" or d.type == ident]
        hits = [d for d in ds if d.linkage in ("external", "weak") and d.file.startswith("src/")]
        # a const global defined with no extern of its own reads as the
        # file's own, but a header's extern declaration of it, which the
        # file includes, makes it external (g_render_mode_pass_table in
        # src/render_device.cpp, declared in include/render_modes_storage.h)
        if not hits and "::" not in q and any(f.startswith("include/") for f, l, t in index.var_decls.get(ident, ())):
            hits = [d for d in ds if d.kind == "variable" and d.linkage == "internal" and d.file.startswith("src/")]
        # only file-local definitions: the name is still the game's (its
        # callers in other files need a definition they can see)
        return hits or [d for d in ds if d.kind == "function" and d.linkage == "internal" and
                        d.file.startswith("src/")]

    # the outermost scopes (namespaces, classes) of which src/ defines a member
    defined_scopes = set(k.split("::")[0] for k, ds in index.defs.items()
                         if "::" in k and any(not d.file.startswith("src/stubs/") for d in ds))

    def group_of(name):
        d = dem.get(name, name)
        q, ident, cls = name_parts(d, name)
        look = c_name(name) if ms_names and not name.startswith("?") else name
        if name in host.helper:
            return "compiler-helper", host.helper[name]
        if name in image_defs:
            return "compiler-helper", "defined by the linker"
        if name in host.runtime:
            return "runtime", host.runtime[name]
        if look != name and (look in host.runtime or look in host.helper):
            # a host function the game calls with another convention: the
            # host's plain C name does not satisfy the decorated one
            return "platform", "the host's %s defines %s as a C call; the game calls it as %s" % (
                host.runtime.get(look) or host.helper.get(look), look, c_convention(name))
        hits = text_defs(q, ident, cls)
        src_hits = sorted(set(h.file for h in hits if not h.file.startswith("src/stubs/")))
        unbuilt = [f for f in src_hits if f not in built_files]
        if unbuilt:
            where = "; ".join("%s:%d (%s)" % (h.file, h.line, status_of.get(h.file, "not probed"))
                              for h in hits if h.file in unbuilt[:3])
            return "game-not-compiled", where
        others = [o for o in defined_qual.get(q, ()) if o != name]
        same = [o for o in others if dem.get(o, o) == d]
        if same and not cls:
            return "game-not-emitted", "only another variant of it is emitted (%s, in %s)" % (
                same[0], ", ".join(sorted(obj_src.get(x, x) for x in defined_in[same[0]])[:2]))
        if others and not cls:
            return "game-other-signature", "defined as " + "; ".join(
                "%s in %s" % (dem.get(o, o), ", ".join(sorted(obj_src.get(x, x) for x in defined_in[o])[:2]))
                for o in sorted(others)[:2])
        if src_hits:
            h = [h for h in hits if h.file in src_hits][0]
            branch = index.branch_at(h.file, h.line)
            why = "inside #if GAME_BUILD" if branch == 1 else "inside #if 0" if branch == "never" \
                else "inline" if h.linkage == "weak" else "static in its file" if h.linkage == "internal" \
                else "an inline declaration elsewhere"
            return "game-not-emitted", "%s:%d (%s)" % (h.file, h.line, why)
        if ident in index.declared_port and "::" not in q:
            return "platform", "declared at " + index.declared_port[ident]
        if ident in host.runtime_names and "::" not in q:
            return "runtime", "C name declared with C++ linkage (%s)" % host.runtime[ident]
        va = None
        m = ADDR_NAME_RE.search(ident)
        if m:
            va = m.group(1).zfill(8)
        elif q in index.retail:
            va = index.retail[q].zfill(8)
        if va and va in csv_va:
            owner, source = csv_va[va]
            if not game_owner(owner):
                return "platform", "library function in config/functions.csv"
            if source and source not in built_files and os.path.exists(ROOT / source):
                return "game-not-compiled", "%s (functions.csv, %s)" % (source, status_of.get(source, "not probed"))
            if source and source in built_files:
                return "game-not-emitted", "%s (functions.csv; not found in its text)" % source
            return "game-no-source", "functions.csv: %s" % (source or "no source")
        if ident in csv_names and not game_owner(csv_names[ident]):
            return "platform", "library function in config/functions.csv"
        game_decl = [x for x in index.decls.get(ident, ()) if not x[0].startswith(("port/", "src/stubs/"))]
        in_header = [x for x in game_decl if x[0].startswith("include/")]
        scopes = [x for x in q.split("::")[:-1] if x]
        if scopes:
            # a member of a class or namespace: judged by where its scopes
            # are declared, as a plain name is by where it is declared
            for sc in scopes:
                if sc in index.declared_port:
                    return "platform", "its scope %s is declared at %s" % (sc, index.declared_port[sc])
            sdecl = [x for sc in scopes for x in index.decls.get(sc, ())
                     if not x[0].startswith(("port/", "src/stubs/"))]
            if scopes[0] not in defined_scopes and not any(x[0].startswith("include/") for x in sdecl):
                return "platform", "its scope %s is declared only locally in game source files%s, " \
                    "and the game defines no member of it" % ("::".join(scopes), " (%s:%d)" % (
                        sdecl[0][0], sdecl[0][1]) if sdecl else "")
        elif game_decl and not in_header and not ADDR_NAME_RE.search(ident) and \
                set(w for f, l, w in game_decl) <= {"variable", "function declaration"} and \
                all(f.startswith("src/") and f.endswith(".cpp") for f, l, w in game_decl):
            return "platform", "declared only locally in game source files (%s:%d), defined nowhere" % (
                game_decl[0][0], game_decl[0][1])
        if cls or "::" in q or in_header or index.is_game_name(ident):
            stubs = sorted(set(h.file for h in index.defs.get(ident, []) if h.file.startswith("src/stubs/")))
            dl = in_header or game_decl
            where = "declared at %s:%d" % (dl[0][0], dl[0][1]) if dl else "declared in the game"
            return "game-no-source", where + ("; stub in " + stubs[0] if stubs else "")
        if game_decl:
            stubs = sorted(set(h.file for h in index.defs.get(ident, []) if h.file.startswith("src/stubs/")))
            return "platform", "declared only in game source files (%s:%d), defined nowhere%s" % (
                game_decl[0][0], game_decl[0][1], "; stub in " + stubs[0] if stubs else "")
        return "platform", "declared by no game source file"

    rows = []
    by_group = collections.Counter()
    for name in undefined:
        g, where = group_of(name)
        by_group[g] += 1
        if g == "platform" and name in weak_refs and named_by(refs[name], port_objs) == NAMED_BY_PORT:
            where = OPTIONAL_WHERE
        elif any(l.name == name and not l.reached for l in lacks):
            where += "; the program never comes to it (missing.tsv)"
        objs = sorted(obj_src.get(o, o) for o in refs[name])
        rows.append((g, dem.get(name, name), name, len(objs), ", ".join(objs), where,
                     "weak" if name in weak_refs else "", named_by(refs[name], port_objs)))
    rows.sort(key=lambda r: (GROUPS.index(r[0]), -r[3], r[1]))
    with open(out / "undefined.tsv", "w") as f:
        f.write("group\tsymbol\tmangled\tobjects\treferenced by\twhere\tweak\tnamed by\n")
        for r in rows:
            f.write("\t".join(str(x) for x in r) + "\n")

    # the platform layer's work list, by how many objects reference each name
    plat = platform_work(rows)
    def convention(mangled, demangled):
        if not ms_names:
            return ""
        if not mangled.startswith("?"):
            return c_convention(mangled)
        m = re.search(r"\b__(cdecl|stdcall|fastcall|thiscall)\b", demangled)
        return "__" + m.group(1) if m else ""

    # A Linux-named link (GCC, clang's linux target) names a platform call
    # plainly, while the port's runtimes are written for the port's compiler
    # and define it under its Microsoft name (_Name@N, @Name@N, ?Name@...):
    # such a name is written, only not under the name this link asks for.
    ms_defined = collections.defaultdict(list)    # identifier -> Microsoft names the port defines
    if not ms_names:
        for obj in port_objs:
            for name, t, size in tables.get(obj, ()):
                if t in UNDEF_TYPES:
                    continue
                m = re.match(r"^[_@]?([A-Za-z_]\w*)@\d+$", name) or re.match(r"^\?([A-Za-z_]\w*)@", name)
                if m and name not in ms_defined[m.group(1)]:
                    ms_defined[m.group(1)].append(name)

    def port_ms_name(r):
        if ms_names:
            return ""
        ident = name_parts(r[1], r[2])[1]
        return ", ".join(sorted(ms_defined.get(ident, ()))[:3])
    plat_ms = sum(1 for r in plat if port_ms_name(r))

    # a name only the port's own code references is the port's own question
    # (one of its files calls a name another defines for some links only),
    # not a platform call the game needs: the last column says which
    plat_port = sum(1 for r in plat if r[7] == NAMED_BY_PORT)
    with open(out / "platform-todo.tsv", "w") as f:
        f.write("rank\tname\tobjects\tconvention\tmangled\twhere\tfirst objects\t"
                "the port defines it as (a Microsoft name this link does not match)\tnamed by\n")
        for i, r in enumerate(plat, 1):
            f.write("%d\t%s\t%d\t%s\t%s\t%s\t%s\t%s\t%s\n" % (
                i, r[1], r[3], convention(r[2], r[1]), r[2], r[5], ", ".join(r[4].split(", ")[:4]),
                port_ms_name(r), r[7]))

    # the platform work list by the header that declares each name (the
    # platform lanes' files), with the objects that reference any of them
    by_header = collections.defaultdict(lambda: [0, set(), []])
    for r in plat:
        q, ident, cls = name_parts(r[1], r[2])
        site = index.declared_port.get(ident) if "::" not in q else None
        for sc in [x for x in q.split("::")[:-1] if x]:
            site = site or index.declared_port.get(sc)
        if site:
            key = site.rsplit(":", 1)[0]
        else:
            key = "no port header (library function in config/functions.csv)" \
                if "functions.csv" in r[5] else "no port header"
        e = by_header[key]
        e[0] += 1
        e[1].update(r[4].split(", "))
        e[2].append(r[1] if not r[2].startswith(("?", "_Z")) else r[1].split("(")[0].split()[-1])
    with open(out / "platform-by-header.tsv", "w") as f:
        f.write("header\tnames\tobjects referencing any\tfirst names\n")
        for key, (n, objs, names) in sorted(by_header.items(), key=lambda kv: (-len(kv[1][1]), kv[0])):
            f.write("%s\t%d\t%d\t%s\n" % (key, n, len(objs), ", ".join(names[:8])))

    # the grouping checked against the host link: a name grouped runtime or
    # compiler-helper should be resolved by the host's libraries, any other
    # should still be missing
    host_check = []
    if host_missing is not None:
        grouped = dict((r[2], r[0]) for r in rows)
        for name in sorted(host_missing):
            g = grouped.get(name)
            if g is None or g in ("runtime", "compiler-helper"):
                host_check.append((name, dem.get(name, name), g or "(not in undefined.tsv)",
                                   "still missing after the host link"))
        for name, g in sorted(grouped.items()):
            if g not in ("runtime", "compiler-helper") and name not in host_missing:
                host_check.append((name, dem.get(name, name), g, "resolved by the host link"))
        with open(out / "host-check.tsv", "w") as f:
            f.write("mangled\tsymbol\tgroup\thost link\n")
            for r in host_check:
                f.write("\t".join(r) + "\n")

    # the Windows image (--windows): the same sources linked as a Windows
    # program, and what that image lacks; before the Linux run (--run), so
    # a long run does not hold it back
    windows_lines = []
    elf_objects = bool(objects) and is_elf(objects[0])
    join_refused = bool(inside_failing(inside_rows) or inside_wrong) and not args.allow_apart
    if args.windows and (join_refused or lack_refused):
        # nor does a Windows program an earlier link of this tag left
        for stale in (out / "windows").glob("image-*.exe"):
            stale.unlink()
    if args.windows:
        if join_refused:
            windows_lines = ["windows link: not made: a name that has to be joined to a record cannot be (inside.tsv; "
                             "%s links the images with it apart)" % APART_FLAG]
        elif lack_refused:
            windows_lines = ["windows link: not made: the Linux link's program lacks what the game can come to, and so would "
                             "this one (missing.tsv; %s goes on)" % MISSING_FLAG]
        elif not (ms_names and elf_objects):
            windows_lines = ["windows link: not made: it follows the port's compiler (--compiler clang with "
                             "the msvc-elf target), whose keep units and groups it uses"]
        else:
            windows_lines = windows_link(args, probe, out, built, tables, obj_src, port_objs, group_of)
        for l in windows_lines[:1]:
            say(l)

    # a file changed after this link read it: the objects made from it may
    # hold either text, so their records go, and no start takes this program
    # for the one of what is there now
    meanwhile = changed_meanwhile() if early is None else []
    if meanwhile:
        print("port link: %s changed while the link ran, so the program may hold the text from before: the next start makes "
              "it again" % (meanwhile[0] if len(meanwhile) == 1 else "%d files (%s)" % (
                  len(meanwhile), ", ".join(meanwhile[:3]))), flush=True)

    # the run image: the host link with a stand-in for every function it
    # still lacks (stand-ins.s) and every missing global it can size
    # (zero-filled); a global left at address 0 (a virtual table, or all of
    # them with --no-global-stand-ins) faults at its first use, and the
    # stand-ins' handler reports it
    run_note = ""
    debug_note = ""     # where the run image's debug information went (split_debug)
    run_lines = []
    counters = None     # --count-calls: the run's counts of the game's C runtime calls
    left = set()        # the names the run image leaves at address 0
    if linux_refused:
        # an image without a port file is not the port: none is linked or
        # run, and one an earlier link of this tag left does not stay
        failing = left_out_failing(left_out, "linux")
        for stale in ("image-run.elf", "image-run.elf" + DEBUG_FILE_SUFFIX, "run.txt", "run.log"):
            if (out / stale).exists():
                (out / stale).unlink()
        run_note = "not linked%s: %d port file%s left out of the link, which FAILS it: %s (%s links and " \
            "runs the image without %s)" % (
                " and not run" if args.run is not None else "", len(failing),
                " is" if len(failing) == 1 else "s are", left_out_named(failing), LEFT_OUT_FLAG,
                "it" if len(failing) == 1 else "them")
    elif join_refused:
        for stale in ("image-run.elf", "image-run.elf" + DEBUG_FILE_SUFFIX, "run.txt", "run.log"):
            if (out / stale).exists():
                (out / stale).unlink()
        run_note = "not linked%s: %s, which FAILS it (%s links and runs the image with each apart)" % (
            " and not run" if args.run is not None else "", "; ".join(
                ["%s cannot be joined to %s: %s" % (r.ident, r.record, r.why) for r in inside_failing(inside_rows)] +
                inside_wrong), APART_FLAG)
    elif lack_refused:
        for stale in ("image-run.elf", "image-run.elf" + DEBUG_FILE_SUFFIX, "run.txt", "run.log"):
            if (out / stale).exists():
                (out / stale).unlink()
        run_note = "not linked%s: %s, which FAILS it (%s links and runs the image with a stand-in for each)" % (
            " and not run" if args.run is not None else "",
            lacks_line("the program", lacking, dem, lambda o: obj_src.get(o, o)), MISSING_FLAG)
    if host_missing is not None and not linux_refused and not join_refused and not lack_refused:
        grouped = dict((r[2], r[0]) for r in rows)
        decided = {}
        unsure = []
        for n in sorted(host_missing):
            d = dem.get(n, n)
            if n.startswith("?"):
                decided[n] = not MS_DATA_RE.match(n) and "`" not in d
            elif C_DECORATED_RE.match(n) or n.startswith("_Z"):
                decided[n] = n.startswith(("_", "@")) and (not n.startswith("_Z") or
                                                            split_signature(d) is not None)
            else:
                unsure.append(n)
        if unsure:
            called = called_names(set(o for n in unsure for o in refs.get(n, ())), unsure)
            for n in unsure:
                decided[n] = n in called
        cdecl_default = cdecl_default_of(compile_cmd)
        funcs = [(n, dem.get(n, n), grouped.get(n, "unknown")) +
                 callee_pops(n, dem.get(n, n), ms_names, cdecl_default)
                 for n in sorted(decided) if decided[n]]
        # the missing globals: a zero-filled stand-in for each, sized from
        # its declaration (global_sizes), unless --no-global-stand-ins
        gstand, grows = [], []
        if not args.no_global_stand_ins:
            data = []
            for n in sorted(decided):
                d = dem.get(n, n)
                if decided[n] or SPECIAL_RE.match(d) or "`" in d:
                    continue
                q = name_parts(d, n)[0] if n.startswith(("?", "_Z")) else c_name(n)
                ident = q.split("::")[-1]
                if not (MS_DATA_RE.match(n) or n.startswith("_Z") or ident in index.var_decls):
                    continue            # not declared as a variable: left at 0
                srcs = sorted(obj_src[o] for o in refs.get(n, ()) if o in obj_src and o not in port_objs
                              and obj_src[o].endswith(".cpp"))
                data.append((n, d, q, ident, srcs))
            # the files tried for each size: those whose objects use it, then
            # built game files that declare it, then built game files that name
            # it (a later one may see its type complete)
            built_srcs = set(r["file"] for r in built)
            texts = {}
            tries = []
            for n, d, q, ident, srcs in data:
                more = sorted(set(x[0] for x in index.var_decls.get(ident, ())
                                  if x[0] in built_srcs and x[0] not in srcs))
                if len(srcs) + len(more) < GLOBAL_TRIES and srcs:
                    word = re.compile(r"\b%s\b" % re.escape(ident))
                    for f in sorted(built_srcs):
                        if f in srcs or f in more:
                            continue
                        if f not in texts:
                            try:
                                texts[f] = (ROOT / f).read_text(errors="replace")
                            except OSError:
                                texts[f] = ""
                        if word.search(texts[f]):
                            more.append(f)
                            if len(srcs) + len(more) >= GLOBAL_TRIES:
                                break
                if srcs:
                    tries.append((n, q, srcs + more))
            sizes = global_sizes(compile_cmd, out, tries, args.jobs)
            offsets = data_offsets([ROOT / o for n, d, q, i, s in data for o in refs.get(n, ())],
                                   [x[0] for x in data])
            for n, d, q, ident, srcs in data:
                size, how, by = sizes.get(n, (None, None, None))
                top = offsets.get(n)
                if how == "whole":
                    nbytes, why = size, "sizeof"
                    if srcs and by != srcs[0]:
                        why = "sizeof in %s (incomplete in %s)" % (by, srcs[0])
                elif how == "element":
                    nbytes = max(GLOBAL_FLOOR, ((top or 0) // size + 1) * size)
                    why = "array without a bound: element %d bytes, highest constant offset %s, " \
                        "at least %d" % (size, "%d" % top if top is not None else "none", GLOBAL_FLOOR)
                else:
                    nbytes = max(GLOBAL_FLOOR, (top or 0) + 16)
                    ntried = len(next((t[2] for t in tries if t[0] == n), ()))
                    why = "not measured (%s), highest constant offset %s, at least %d" % (
                        "no game file uses it" if not srcs else "sizeof failed in %d file%s: globals/%s.log%s" % (
                            ntried, "" if ntried == 1 else "s", stem_of(srcs[0]),
                            " and the next files' logs" if ntried > 1 else ""),
                        "%d" % top if top is not None else "none", GLOBAL_FLOOR)
                nbytes = (nbytes + 3) & ~3
                at = index.visible_decl(ident, by or srcs[0], False) if srcs else ("", 0)
                if not at[1]:
                    site = index.declared_port.get(ident)
                    at = tuple(site.rsplit(":", 1)) if site else \
                        (index.var_decls[ident][0][:2] if index.var_decls.get(ident) else ("", 0))
                decl = next((x[2] for x in index.var_decls.get(ident, ())
                             if (x[0], str(x[1])) == (at[0], str(at[1]))), "")
                if not at[0]:
                    for s in srcs:
                        ln, decl = text_declaration(s, ident)
                        if ln:
                            at = (s, ln)
                            break
                gstand.append((n, nbytes))
                grows.append((grouped.get(n, "unknown"), d, n, nbytes, why,
                              "%s:%s" % at if at[0] else "", decl, len(srcs), ", ".join(srcs[:6])))
        with open(out / "globals.tsv", "w") as f:
            f.write("group\tsymbol\tmangled\tbytes\tsized by\tdeclared at\tdeclaration\tgame files\t"
                    "first files\n")
            for r in grows:
                f.write("\t".join(str(x) for x in r) + "\n")
        # stand-in objects for the creating calls (--fake-objects)
        fills = {}
        if args.run_through and args.fake_objects:
            tdefs = all_typedefs(index)
            for fn in funcs:
                if fn[3] is not None:
                    slots = fake_object_slots(fn[0], fn[1], ms_names, index, tdefs, cdecl_default)
                    if slots:
                        fills[fn[0]] = slots
            with open(out / "fake-objects.tsv", "w") as f:
                f.write("symbol\tmangled\targument places (at entry)\n")
                for fn in funcs:
                    if fn[0] in fills:
                        f.write("%s\t%s\t%s\n" % (fn[1], fn[0], ", ".join(
                            x if isinstance(x, str) else "%d(%%esp)" % x for x in fills[fn[0]])))
        stand = out / "stand-ins.s"
        stand.write_text(standins_text(funcs, through=args.run_through, globals_=gstand, fills=fills,
                                       names=link_names, words=max(1, args.stack_words)))
        stand_obj = out / "stand-ins.o"
        asm = (["gcc", "-m32"] if args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + \
            ["-c", "-o", os.path.relpath(stand_obj, ROOT), os.path.relpath(stand, ROOT)]
        rimage = out / "image-run.elf"
        if early is None:
            p = run(asm)
            if rimage.exists():
                rimage.unlink()
        if early is not None:
            run_note, debug_note = early.kept["run_note"], early.kept["debug_note"]
            run_note += "; started at once, as the last link of the same files left it (--relink links it again)"
        elif p.returncode != 0:
            run_note = "the stand-ins do not assemble: " + first_error(p.stderr)[2]
        else:
            i = hcmd.index("-o")
            rcmd = hcmd[:i] + ["-o", os.path.relpath(rimage, ROOT), os.path.relpath(stand_obj, ROOT)] + \
                hcmd[i + 2:]
            p = run(rcmd)
            (out / "run-link.log").write_text(" ".join(asm) + "\n" + " ".join(rcmd) + "\n" + p.stdout + p.stderr)
            left = set(unlink.get(n, n) for n in host_unresolved(p.stderr))
            asks = None
            if rimage.exists():
                debug_note = split_debug(rimage)
                asks = asked_libraries(rimage)
            run_note = "image-run.elf %s, %d bytes; stand-ins for %d missing functions%s; %d missing " \
                "globals given zero-filled stand-ins (globals.tsv), %d left at address 0" % (
                    "linked" if rimage.exists() else "failed (exit %d)" % p.returncode,
                    rimage.stat().st_size if rimage.exists() else 0, len(funcs),
                    " (%d return when the run goes through%s)" % (
                        sum(1 for f in funcs if f[3] is not None),
                        "; %d store stand-in objects, fake-objects.tsv" % len(fills) if args.fake_objects else "")
                    if args.run_through else "", len(gstand), len(left))
            if asks is not None:
                run_note += "; it asks the system for %s" % (", ".join(asks) or "no library")
            if image_key is not None and not meanwhile and link_ok and p.returncode == 0 and rimage.exists() and \
                    not (any(l.reached for l in lacks) or left or gstand or args.stand_in):
                write_start_record(out, image_key, rimage, link_note=link_note, host_note=host_note, run_note=run_note,
                                   debug_note=debug_note, host_missing=sorted(host_missing))
        if args.run is not None and rimage.exists() and interrupted:
            run_note += "; not run: Ctrl+C ended %s first" % ", ".join(interrupted)
        elif args.run is not None and rimage.exists():
            rdir = out / "run"
            if early is None:
                if rdir.exists():
                    shutil.rmtree(rdir)
                rdir.mkdir()
            # the console drives (the platform runtime's paths: HALO2_PORT_ROOT)
            # go to a fresh folder of the run's own unless --port-root names one:
            # the start-up makes its cache partitions, save buffers and
            # preferences there (about 1.5 GB nominal, sparse)
            proot, proot_before, proot_show = early.root if early is not None else run_root(args.port_root, rdir)
            renv = dict(off_the_network(os.environ), HALO2_PORT_ROOT=str(proot))
            script = pad_script(args.press)
            rscript = None
            if args.pad_script:
                rscript = Path(args.pad_script).resolve()
            elif script and (ROOT / "port" / "runtime" / "gamepad_script.c").exists():
                # the runtime's own scripted gamepad, from a script file
                rscript = rdir / "gamepad-script.txt"
                rscript.write_text(runtime_pad_script(script))
            if rscript is not None:
                renv["HALO2_PORT_GAMEPAD_SCRIPT"] = str(rscript)
            elif script:
                # the scripted gamepad of port/link/pad.c
                renv["HALO2_PORT_LINK_PAD"] = script
            if (script or rscript) and "HALO2_PORT_GAMEPADS" not in os.environ:
                # the host's own gamepads stay out of a scripted run unless asked for
                renv["HALO2_PORT_GAMEPADS"] = "0"
            frame_file = None
            if args.frame is not None:
                frame_file = rdir / "frame.bmp"
                renv["HALO2_PORT_FRAME_FILE"] = str(frame_file)
                if args.frame > 0:
                    renv["HALO2_PORT_FRAME_NUMBER"] = str(args.frame)
            t_run = early.t0 if early is not None else time.monotonic()
            snaps = []
            late_note = ""
            trace = None
            if args.trace_files:
                if find_tool("strace") or shutil.which("strace"):
                    trace = out / "files-trace.txt"
                    if trace.exists():
                        trace.unlink()
                else:
                    say("--trace-files: strace is not installed; the run goes without the file trace")
            pfields, pnote = progress_fields(rimage, out)
            prows = []
            maps_seen = []
            sym_obj = {}
            for obj, osyms in tables.items():
                for name, t, size in osyms:
                    if t in STRONG_TYPES or t in WEAK_TYPES or t in "tw":
                        sym_obj.setdefault(name, obj_src.get(obj, obj))
            sampler = Sampler(rimage, args.sample, unlink, sym_obj, frame_file, args.watch, script_bodies(args),
                              shlex.split(args.sample_command) if args.sample_command else None,
                              out / SAMPLE_COMMAND_LOG, args.sample_module_loaded,
                              out / SAMPLE_MODULE_LOG, watch_file_of(args), out / WATCH_ADDED_FILE,
                              args.sample_chains or "all") \
                if args.sample else None
            stamps = []
            if count_obj:
                caddr = symbol_address(rimage, COUNT_TABLE)
                if caddr is not None:
                    counters = {"address": caddr, "count": len(runtime_rows)}
            ended = {}
            # Ctrl+C is noted, never raised, from the run's start until
            # run.txt is written: during the run it ends the run (run_image);
            # at the moment the run ends by itself, or while the report is
            # written and the run's folder emptied, it changes nothing in
            # them, and link.py still ends with INTERRUPT_STATUS
            notes = early.notes if early is not None else InterruptNotes()
            census = {"table": thread_table(rimage)}
            if early is None:
                say("  the program is linked and starts now, %.0f s" % (time.monotonic() - t0))
                started = True
            else:
                SAID_MOST[0] = SHORT_LINE if args.short else None
            status, outs, errs = run_image(rimage, rdir, args.run, env=renv, threads=snaps, trace=trace,
                                           progress=(pfields, prows), maps=maps_seen, sampler=sampler,
                                           stamps=stamps, counters=counters, ended=ended, notes=notes,
                                           stack_limit=args.stack_limit * 1024 if args.stack_limit else None,
                                           census=census, early=early)
            at_end = notes.take()
            if args.stack_limit:
                # the run's stack limit (--stack-limit), in run.txt and the summary
                run_lines.append(("stack limit", "%d KB" % args.stack_limit, "the run's soft stack limit "
                                  "(--stack-limit): the main thread's stack, and the C library's threads "
                                  "started without a size of their own", "", ""))
                run_note += "; the run's stack limit %d KB (--stack-limit)" % args.stack_limit
            # what ended the run from here: the time limit, or Ctrl+C (which
            # ends it the same way, and link.py with INTERRUPT_STATUS)
            if ended.get("interrupted") is not None:
                stopped_by = "Ctrl+C after %.0f s" % ended["interrupted"]
                interrupted.append("the run (%s)" % stopped_by)
                still_going = "the run was interrupted (Ctrl+C) after %.0f s" % ended["interrupted"]
            else:
                stopped_by = "the time limit"
                still_going = "the run was still going after %.0f s" % args.run
                if at_end:
                    # the run's own end is what the report below gives
                    late_note = "Ctrl+C came %.1f s after the run's start, as the run ended: the report is of " \
                        "the run's own end, and link.py exits with %d" % (max(0.0, at_end[0] - t_run),
                                                                           INTERRUPT_STATUS)
                    interrupted.append("link.py (Ctrl+C %.1f s after the run's start, as the run ended)" %
                                       max(0.0, at_end[0] - t_run))
            whole_note = write_run_log(out, "%s (in %s, drives in %s), %.1f s, exit %s%s" % (
                os.path.relpath(rimage, ROOT), os.path.relpath(rdir, ROOT), proot_show, time.monotonic() - t_run,
                status, "" if not ended else " (%s; then %s)" % (
                    stopped_by, "killed" if ended["killed"] else "exit %s, %.1f s after the signal" % (
                        ended["status"], ended["seconds"]))), outs, errs)
            rnames = RunNames(rimage, unlink, sym_obj, maps_seen)
            syms, sdem, ranges_x = rnames.syms, rnames.sdem, rnames.ranges
            where, data_where, host_frames = rnames.where, rnames.data_where, rnames.host_frames

            calls = list(re.finditer(r"port link: missing ([\w-]+): (.*) \[(.*)\]\n(?:port link: called "
                                     r"from 0x([0-9a-f]{8}))?", errs))
            f = FAULT_RE.search(errs)
            for c in calls:
                run_lines.append(("missing", c.group(1), c.group(2), c.group(3),
                                  where(int(c.group(4), 16) - 1) if c.group(4) else ""))
            # the port runtime's stack overflow lines,
            # each with its callers named
            rover = runtime_overflows(errs)
            for o in rover:
                run_lines.append(("overflow", "%d%s" % (o["thread"], " (main)" if o["main"] else ""), where(o["ip"]),
                                  runtime_overflow_words(o), " <- ".join(where(c - 1) for c in o["callers"])))
            pops = dict((fn[0], fn[3]) for fn in funcs)
            m = calls[-1] if calls else None
            stopped_at_stand_in = bool(m) and (not args.run_through or pops.get(m.group(3)) is None) \
                and status == STOP_EXIT
            if args.run_through:
                plat_calls = [c for c in calls if c.group(1) == "platform"]
                run_note += "; the run went through %d missing functions (%d platform; first: %s)" % (
                    len(calls), len(plat_calls), ", ".join(c.group(2) for c in plat_calls[:3]) or "none")
                with open(out / "run-order.tsv", "w") as fo:
                    fo.write("order\tgroup\tsymbol\tmangled\tfirst called from\tstand-in objects\n")
                    for i, r in enumerate(run_lines, 1):
                        fo.write("%d\t%s\t%s\t%s\t%s\t%d\n" % (i, r[1], r[2], r[3], r[4],
                                                               len(fills.get(r[3], ()))))
            # how the run ended, in one row of run.txt whatever the kind
            # ("ended", kind, the note's words): fault, missing function,
            # signal, time limit, interrupt or exit
            end_kind, end_note = None, ""
            if stopped_at_stand_in:
                end_note = "the run stopped at %s: %s (%s)%s" % (
                    "a missing function whose stand-in cannot return" if args.run_through else
                    "the first missing function", m.group(2), m.group(1), ", called from " +
                    where(int(m.group(4), 16) - 1) if m.group(4) else "")
                run_note += "; " + end_note
                end_kind = "missing function"
            elif f:
                sig, ip, near = fault_description(rnames, errs, f, len(left))
                if sig == TIME_SIGNAL and status is None:
                    near = stopped_by
                    end_note = "%s: at %s it was in %s" % (
                        still_going, "the time limit" if stopped_by == "the time limit" else "the interrupt",
                        where(ip))
                    run_note += "; " + end_note
                    end_kind = "time limit" if stopped_by == "the time limit" else "interrupt"
                    # each thread as /proc showed it just before the signal:
                    # what it waited in, and the image's code on its stack
                    ranges_t = ranges_x
                    for tid, is_main, nr, sp, pc, data in snaps:
                        tframes = []
                        words = [struct.unpack_from("<I", data, i)[0] for i in range(0, len(data) - 3, 4)]
                        for a in words:
                            name, off = symbol_at(syms, a - 1)
                            if any(lo < a <= hi for lo, hi in ranges_t) and name is not None and \
                                    off < 0x100000 and not name.startswith("port_link_"):
                                w = where(a - 1)
                                if not tframes or tframes[-1] != w:
                                    tframes.append(w)
                        doing = "running" if nr is None else "running (read with the run stopped)" \
                            if nr == -1 else WAIT_WORDS.get(nr, "in system call %d" % nr)
                        short = doing
                        if pc is not None:
                            # where its instruction pointer was, and the host
                            # library frames above the image's (where the time
                            # goes when it is not in the game's own code); the
                            # summary keeps the first two
                            doing += " at %s" % where(pc)
                            pname, poff = symbol_at(syms, pc)
                            hf = host_frames(words) if pname is None or poff >= 0x100000 else []
                            short = doing + (", from %s" % " <- ".join(hf[:2]) if hf else "")
                            if hf:
                                doing += ", from %s" % " <- ".join(hf)
                        run_lines.append(("thread", "%d%s" % (tid, " (main)" if is_main else ""), doing,
                                          " <- ".join(tframes[:24]), census_thread_words(census, tid)))
                        if is_main:
                            run_note += "; the main thread was %s%s" % (
                                short, ", with the image's code on its stack (innermost first, some "
                                "stale): %s" % " <- ".join(tframes[:8]) if tframes else "")
                    if snaps:
                        run_note += "; %d threads (run.txt)" % len(snaps)
                    cwords = census_summary(census)
                    if cwords:
                        run_note += "; " + cwords
                        run_lines.append(("threads", "census", cwords, "", ""))
                    fixup = FIXUP_END_RE.search(errs)
                    if fixup:
                        run_note += "; the runtime's SSE fix-up made %s aligned moves unaligned in the run, at %s " \
                            "place%s" % (fixup.group(1), fixup.group(2), "" if fixup.group(2) == "1" else "s")
                    tnote = time_end_note(ended, errs, where)
                    if tnote:
                        run_note += "; " + tnote
                        end_note += "; " + tnote
                        run_lines.append(("end", "time limit" if stopped_by == "the time limit" else "Ctrl+C",
                                          tnote, "", ""))
                else:
                    end_note = "the run stopped at signal %d in %s: %s" % (sig, where(ip), near)
                    run_note += "; " + end_note
                    # the time limit's signal from outside the run (not this
                    # run's limit) is a signal; any other the handler reports
                    # is a fault
                    end_kind = "signal" if sig == TIME_SIGNAL else "fault"
                run_lines.append(("signal", str(sig), where(ip), near, ""))
                # the code addresses among the stack's top words: return
                # addresses of the calls that led there (and stale ones),
                # and the host library frames above the first of them
                ranges = ranges_x
                frames = []
                # (the first report's words: a fault in an exit-time function
                # after the time limit's signal writes a report of its own)
                nxt = FAULT_RE.search(errs, f.end())
                swords = [int(w, 16) for w in re.findall(r"port link: stack 0x([0-9a-f]{8})",
                                                         errs[:nxt.start()] if nxt else errs)]
                if sig != TIME_SIGNAL:
                    for w in host_frames(swords):
                        run_lines.append(("stack", "", w, "a host library", ""))
                for a in swords:
                    name, off = symbol_at(syms, a - 1)
                    if any(lo < a <= hi for lo, hi in ranges) and name is not None and \
                            off < 0x100000 and not name.startswith("port_link_"):
                        frames.append(where(a - 1))
                        run_lines.append(("stack", "", where(a - 1), "", ""))
                if frames:
                    run_note += "; code addresses on the stack: %s" % ", ".join(frames[:4])
                # the callers by the frame pointer chain (a faulting run:
                # at the time limit the snapshot names every thread)
                chain = frame_chain(rnames, errs) if sig != TIME_SIGNAL else []
                for i, w in enumerate(chain, 1):
                    run_lines.append(("frame", str(i), w, "", ""))
                if chain:
                    run_note += "; its callers by the frame pointer chain (%d, innermost first; run.txt): %s" % (
                        len(chain), " <- ".join(short_place(w) for w in chain[:16]))
            elif status is not None and status < 0:
                end_note = "the run ended by signal %d (run.log)" % -status
                # through exit first (port/link/time_limit.c's handler)
                if any(int(g[0]) == -status for g in SIGNAL_END_LINE_RE.findall(errs)):
                    end_note += "; first through exit (port/link/time_limit.c), so the exit-time functions " \
                                "registered after main started ran"
                rs = list(RUNTIME_STOP_RE.finditer(errs))
                if rs:
                    r = rs[-1]
                    end_note += "; the port runtime refused %s of %s, called from %s" % (
                        r.group(1), data_where(int(r.group(2), 16)), where(int(r.group(3), 16) - 1))
                # a stack overflow the runtime wrote its line for, where the run
                # image's report did not follow (a handler of another's next)
                if rover:
                    end_note += "; the port runtime wrote a stack overflow's line first: %s (run.txt's overflow " \
                                "rows)" % runtime_overflow_words(rover[-1], where)
                run_note += "; " + end_note
                end_kind = "signal"
            elif status is None:
                end_note = "%s (stopped; run.log)" % still_going
                run_note += "; " + end_note
                end_kind = "time limit" if stopped_by == "the time limit" else "interrupt"
                tnote = time_end_note(ended, errs, where)
                if tnote:
                    run_note += "; " + tnote
                    end_note += "; " + tnote
                    run_lines.append(("end", "time limit" if stopped_by == "the time limit" else "Ctrl+C",
                                      tnote, "", ""))
            else:
                end_note = "the run ended with exit %s (run.log)" % status
                run_note += "; " + end_note
                end_kind = "exit"
            run_lines.append(("ended", end_kind, end_note, "", ""))
            if whole_note:
                run_note += "; " + whole_note
            if trace is not None:
                frows, fother = traced_files(trace, proot)
                with open(out / "files.tsv", "w") as fo:
                    fo.write("drive\tpath in the drive's folder\topens\tfailed opens\topens for writing\t"
                             "first failure\tbytes now\tkind\n")
                    for r in frows:
                        fo.write("\t".join(str(x) for x in r) + "\n")
                fsum = files_summary(frows)
                run_note += "; files the run opened (files.tsv): %s%s" % (
                    fsum or "none in a console drive", "; %d other host paths" % fother if fother else "")
                run_lines.append(("files", "", fsum, "files.tsv", ""))
            if pfields:
                # what the run reached: the devices' counters while it ran
                with open(out / "progress.tsv", "w") as fo:
                    fo.write("seconds\t" + "\t".join(f[0] for f in pfields) + "\n")
                    for t, v in prows:
                        fo.write("%.2f\t%s\n" % (t, "\t".join(str(x) for x in v)))
                psum, pfirst = progress_summary(pfields, prows)
                run_note += "; what it reached (progress.tsv): %s%s" % (psum, "; " + pnote if pnote else "")
                run_lines.append(("progress", "", psum, "progress.tsv", pnote))
            elif pnote:
                run_lines.append(("progress", "", "", "", pnote))
            drows, dnote = data_words(errs)
            run_lines.extend(drows)
            if dnote:
                run_note += "; " + dnote
            when = dict((line, t) for t, line in reversed(stamps))
            if rscript is not None:
                # the runtime's scripted gamepad: each step as it wrote it,
                # with the second of the run the line came in
                steps = ["%s (at %.1f s of the run)" % (x, when[m.group(0)]) if m.group(0) in when else x
                         for m in RUNTIME_PAD_RE.finditer(errs) for x in [m.group(1)]]
                downs = [x for x in steps if re.search(r"\): \S+ down", x)]
                left = [x for x in steps if "left out" in x or "cannot be read" in x]
                run_note += "; the runtime's scripted gamepad (%s): %s" % (
                    script or os.path.basename(str(rscript)), "; ".join(steps[:1] + downs + left) if steps
                    else "it never started")
                for x in steps:
                    run_lines.append(("pad", "runtime", x, "", ""))
            elif script:
                # the scripted gamepad's presses, as port/link/pad.c wrote them
                pads = PAD_LINE_RE.findall(errs)
                downs = [x for x in pads if " down at " in x]
                run_note += "; the scripted gamepad (%s): %s" % (script, "; ".join(
                    [pads[0]] + downs + [x for x in pads if x.startswith("entry left out")]) if pads
                    else "it never started")
                for x in pads:
                    run_lines.append(("pad", "", x, "", ""))
            stands = STAND_IN_LINE_RE.findall(outs + "\n" + errs)
            if args.stand_in or stands:
                # --stand-in: what each stand-in said when it set its global
                run_note += "; stand-ins (--stand-in %s): %s" % (
                    ", ".join(args.stand_in) or "none asked",
                    "; ".join(stands) if stands else "none said it set its global")
                for x in stands:
                    run_lines.append(("stand-in", "", x, STAND_INS_FILE, ""))
            # one asked for and left out: the game source fills its global
            # itself (stand_in_choice)
            for x in getattr(args, "stand_in_own", ()):
                run_note += "; " + x
                run_lines.append(("stand-in", "left out", x, STAND_INS_FILE, ""))
            if sampler is not None:
                def game_code(fn):
                    return fn[2].startswith("src/") or "/keep/" in fn[2]
                snote, slines = write_samples(out, sampler, where, game_code)
                run_note += "; samples: " + snote
                run_lines.extend(slines)
            if frame_file is not None:
                fn = frame_numbers(frame_file)
                fdesc = "frame %d" % args.frame if args.frame else "the newest frame"
                if fn:
                    fnote = "%s: %d x %d, %d pixels not black (%.1f%%), %d distinct colours" % (
                        fdesc, fn[0], fn[1], fn[2], 100.0 * fn[2] / (fn[0] * fn[1]), fn[3])
                else:
                    fnote = "%s: none written" % fdesc
                run_note += "; the frame file: " + fnote
                run_lines.append(("frame", "", fnote, "run/frame.bmp" if fn else "", ""))
                # the drawing layer's counts beside it (the same name with
                # ".txt" added) are kept in frame-counts.tsv
                counts = companion_file(frame_file)
                if counts.exists():
                    shutil.copyfile(counts, out / "frame-counts.tsv")
                    run_lines.append(("frame counts", "", "the drawing layer's counts",
                                      "frame-counts.tsv", ""))
            drives = drive_summary(proot)
            if drives:
                run_note += "; the drives after the run (%s): %s" % (proot_show, drives)
                run_lines.append(("drives", "", drives, proot_show, ""))
            if not args.keep_run_files:
                # the run's generated files go once their numbers are read
                gone = remove_run_files(proot, proot_before, [frame_file, companion_file(frame_file)]
                                        if frame_file else [])
                if gone:
                    run_note += "; " + gone + " (--keep-run-files keeps them)"
                    run_lines.append(("deleted", "", gone, proot_show, ""))
            if late_note:
                run_note += "; " + late_note
                run_lines.append(("interrupt", "Ctrl+C", late_note, "", ""))
            with open(out / "run.txt", "w") as fo:
                fo.write(run_note + "\n")
                for r in run_lines:
                    fo.write("\t".join(r) + "\n")
            notes.close()
            if notes.take() and not interrupted:
                interrupted.append("link.py (Ctrl+C while the run's report was written)")
    with open(out / "port-resolved.tsv", "w") as f:
        f.write("symbol\tmangled\tdefined by\tgame objects\n")
        for n in port_resolved:
            f.write("%s\t%s\t%s\t%d\n" % (dem.get(n, n), n, ", ".join(sorted(
                obj_src.get(o, o) for o in defined_in[n])), len(refs[n] - port_objs)))
    with open(out / "shadows.tsv", "w") as f:
        f.write("symbol\tmangled\thost library\tdefined by\tkind\n")
        for n in shadows:
            f.write("%s\t%s\t%s\t%s\t%s\n" % (dem.get(n, n), n, host.runtime.get(n, ""), ", ".join(
                sorted(obj_src.get(o, o) for o in defined_in[n])[:4]),
                "game" if defined_in[n] - port_objs else "port"))

    # types of globals, from debug information (gcc only: clang does not
    # describe the globals a file only declares)
    var_types = collections.defaultdict(list)   # symbol -> [(type, size, file, line, is_def, source)]
    types_note = ""
    dwarfdump = find_tool("llvm-dwarfdump")
    if args.no_types:
        types_note = "skipped (--no-types)"
    elif ms_names:
        # a Microsoft name carries the global's type: every name a global
        # has in the objects is one symbol of the console build
        for obj, syms in tables.items():
            src = obj_src.get(obj, obj)
            for name, t, size in syms:
                if not MS_DATA_RE.match(name) or not (t in STRONG_TYPES or t in WEAK_TYPES or
                                                      t in UNDEF_TYPES):
                    continue
                d = dem.get(name, name)
                q = ms_name_parts(d)[0]
                ty = re.sub(r"\s+(?=[*&])", "", d[:d.rfind(q)].strip()) if q in d else d
                ty = re.sub(r"^(?:public|private|protected): (?:static )?", "", ty)
                is_def = t not in UNDEF_TYPES
                fl, ln = index.visible_decl(q.split("::")[-1], src, is_def)
                var_types[q].append((ty, size if is_def else None, fl, ln, is_def, src))
        types_note = "%d globals named in the objects (Microsoft names)" % len(var_types)
    elif args.compiler != "gcc":
        types_note = "skipped: clang does not describe globals a file only declares"
    elif not dwarfdump:
        types_note = "skipped: llvm-dwarfdump not found"
    else:
        dbgdir = out / "dbg"
        dbgdir.mkdir(exist_ok=True)

        for src, vs in debug_types([r["file"] for r in built], compile_cmd, dbgdir, out, dwarfdump, args.jobs,
                                   args.reuse):
            for sym, t, size, f, ln, is_def in vs:
                var_types[sym].append((t, size, f, ln, is_def, src))
        types_note = "%d globals described" % len(var_types)

    clashes = []
    for sym, entries in sorted(var_types.items()):
        kinds_t = collections.OrderedDict()
        for t, size, f, ln, is_def, src in entries:
            key = outer_bound_free(t)
            kinds_t.setdefault(key, []).append((t, size, f, ln, is_def, src))
        if len(kinds_t) > 1:
            clashes.append((sym, "type", kinds_t))
        else:
            sizes = set(e[1] for e in entries if e[4] and e[1] is not None)
            full = set(e[0] for e in entries)
            if len(full) > 1 and any("[]" not in t for t in full) and \
                    len(set(t for t in full if not t.endswith("[]"))) > 1:
                clashes.append((sym, "array bound", kinds_t))
            elif len(sizes) > 1:
                clashes.append((sym, "size", kinds_t))
    # functions (Microsoft names): a name that differs only in what a Linux
    # name leaves out (calling convention, return type) is one symbol there
    if ms_names:
        fkeys = collections.defaultdict(lambda: collections.defaultdict(dict))
        for obj, syms in tables.items():
            for name, t, size in syms:
                if not name.startswith("?") or MS_DATA_RE.match(name) or "`" in dem.get(name, "`"):
                    continue
                if not (t in STRONG_TYPES or t in WEAK_TYPES or t in UNDEF_TYPES):
                    continue
                key = linux_key(dem.get(name, name))
                if key is None:
                    continue
                fkeys[key][name][obj_src.get(obj, obj)] = (
                    "inline definition" if t in WEAK_TYPES else
                    "definition" if t in STRONG_TYPES else "declaration")
        for key, names in sorted(fkeys.items()):
            if len(names) > 1:
                kt = collections.OrderedDict()
                qual = re.sub(r"\(.*$", "", key)
                for name, per_src in sorted(names.items()):
                    for src, is_def in sorted(per_src.items()):
                        ln, site = 0, src
                        for dd in index.defs.get(qual, []) + index.defs.get(qual.split("::")[-1], []):
                            if dd.file == src and dd.kind == "function":
                                ln = dd.line
                                break
                        if not ln:
                            ln = next((l for f2, l, w in index.decls.get(qual.split("::")[-1], ())
                                       if f2 == src), 0)
                        if not ln and is_def != "declaration":
                            hdr = [dd for dd in index.defs.get(qual, []) if dd.file.endswith(".h")]
                            if hdr:
                                site, ln = hdr[0].file, hdr[0].line
                        kt.setdefault(dem.get(name, name), []).append(
                            (dem.get(name, name), None, site, ln, is_def, src))
                clashes.append((key, "function: " + ("convention" if len(set(
                    re.sub(r"__\w+call ", "", k) for k in kt)) == 1 else "return type or convention"), kt))
    with open(out / "type-clashes.tsv", "w") as f:
        f.write("symbol\tkind\ttype\tdefines\tsite\tobjects\n")
        for sym, kind, kt in clashes:
            for key, es in kt.items():
                sites = collections.OrderedDict()
                for t, size, fl, ln, is_def, src in es:
                    sites.setdefault((fl, ln, t, is_def), set()).add(src)
                for (fl, ln, t, is_def), srcs in sites.items():
                    f.write("%s\t%s\t%s\t%s\t%s:%d\t%s\n" % (
                        dem.get(sym, sym), kind, t,
                        is_def if isinstance(is_def, str) else "definition" if is_def else "declaration",
                        fl, ln, ", ".join(sorted(srcs)[:4]) + (" (+%d)" % (len(srcs) - 4) if len(srcs) > 4 else "")))

    # the same question from the source text, for every file whether it
    # compiles or not (not verified by a compiler)
    tclash = text_type_clashes(index)
    seen_obj = set(var_types) | set(dem.get(c[0], c[0]) for c in clashes)
    with open(out / "type-clashes-text.tsv", "w") as f:
        f.write("name\tin objects\ttype (normalized)\tdeclared as\tkind\tsite\n")
        for name, rows_t in tclash:
            for key, tt, fl, ln, kind in rows_t:
                f.write("%s\t%s\t%s\t%s\t%s\t%s:%d\n" % (
                    name, "yes" if name in seen_obj else "no", key, tt, kind, fl, ln))

    # duplicates: a name two or more objects define strongly, and weak data
    # (class tables, inline statics) whose objects disagree on the size
    def def_sites(name, obj):
        src = obj_src.get(obj, obj)
        sites = sorted(set("%s:%d (%s)" % (e[2], e[3], e[0]) for e in var_types.get(name, [])
                           if e[4] and e[5] == src))
        if sites:
            return sites[0]
        q, ident, cls = name_parts(dem.get(name, name), name)
        for d in index.defs.get(q, []) + (index.defs.get(ident, []) if q == ident else []):
            if d.file == src:
                return "%s:%d%s" % (d.file, d.line, " (%s)" % d.type if d.type else "")
        hdr = [d for d in index.defs.get(q, []) if d.file.endswith(".h")]
        if hdr:
            return "%s:%d%s" % (hdr[0].file, hdr[0].line, " (%s)" % hdr[0].type if hdr[0].type else "")
        return src

    dups = []
    # COFF objects (the msvc target) keep shared inline code in COMDAT
    # sections that nm lists as plain definitions, so no duplicate list
    for name, ds in (strong.items() if elf_objects else ()):
        if len(ds) > 1:
            sizes = set(s for _, s in ds)
            dups.append((name, "strong", ds, len(sizes) == 1))
    for name, ds in weak.items():
        if len(ds) > 1 and name not in strong:
            sizes = set(s for _, s in ds)
            if len(sizes) > 1 and not dem.get(name, name).endswith(")"):
                dups.append((name, "weak data, sizes differ", ds, False))
    # weak data a strong definition of another size overrides: the linkers
    # keep the strong one wherever it comes in the link (port/library's
    # network page allocator table, 14 slots, over the one-slot table the
    # game's own file emits as weak); the last column says what the image
    # kept, so a link that took the weak one would show. Not a function: a
    # name whose strong definition is code (a C function's name has no
    # parameter list to tell it by) is a weak fallback the strong function
    # replaces, as the port's own files mean it to (port/graphics'
    # port_raster_finish)
    for name, ds in weak.items():
        if name in strong and len(strong[name]) == 1 and name not in strong_code and \
                not dem.get(name, name).endswith(")"):
            ssize = strong[name][0][1]
            if any(s != ssize for _, s in ds):
                dups.append((name, "weak data a strong definition overrides", strong[name] + ds, False))
    dups.sort(key=lambda d: (d[1] != "strong", -len(d[2]), dem.get(d[0], d[0])))

    def image_keeps(name, kind, ds):
        if name not in image_sizes:
            return ""
        size = image_sizes[name]
        if kind.startswith("weak data a strong"):
            sobj = strong[name][0][0]
            return "%d bytes: %s" % (size, "the strong definition (%s)" % obj_src.get(sobj, sobj)
                                     if size == strong[name][0][1] else "NOT the strong definition")
        return "%d bytes" % size
    with open(out / "duplicates.tsv", "w") as f:
        f.write("symbol\tmangled\tkind\tdefinitions\tsizes agree\tsizes\tdefined at\timage keeps\n")
        for name, kind, ds, agree in dups:
            f.write("%s\t%s\t%s\t%d\t%s\t%s\t%s\t%s\n" % (
                dem.get(name, name), name, kind, len(ds), "yes" if agree else "no",
                ", ".join(str(s) for s in sorted(set(s for _, s in ds), key=lambda x: (x is None, x))),
                "; ".join(sorted(set(def_sites(name, o) for o, _ in ds))), image_keeps(name, kind, ds)))

    # the inline definitions the files do not agree on, and with --reach the
    # functions and globals they do not
    whole = set(expand_files(["src/*.cpp"])) <= built_files
    body_line, bodies_new = body_report(
        args, out, [(r["object"], ROOT / r["object"]) for r in built + port_built if r["object"] in tables],
        tables, obj_src, port_objs, ms_names, whole)
    signatures_new = []

    # the loops nothing inside them can end
    loop_lines, loops_found = [], None
    if args.loops or args.game_opt and not args.no_loops:
        if built and is_elf(ROOT / built[0]["object"]):
            loops_found, gave_up = loop_rows([(r["file"], r["object"]) for r in built], out, args.jobs,
                                             args.reuse)
        else:
            gave_up = "the objects are not ELF"
        if loops_found is None:
            loop_lines.append("loops: not listed (%s)" % gave_up)
        else:
            ldem = demangle_all(set(r[2] for r in loops_found))
            with open(out / "loops.tsv", "w") as f:
                f.write("kind\tfile\tfunction\tmangled\tat\tinstructions\tlisting\n")
                for kind, src, name, at, n, text in loops_found:
                    f.write("\t".join((kind, src, ldem.get(name, name), name, at, n, text)) + "\n")
            loop_lines.append("loops with no call that end only by another thread's write: %d; that nothing ends: "
                              "%d (loops.tsv)" % (sum(1 for r in loops_found if r[0] == "wait"),
                                                  sum(1 for r in loops_found if r[0] == "endless")))

    # the variables code reaches past the end of through their address
    if args.reach:
        loop_lines.append(reach_report(args, built, compile_cmd, port_built, out, image, unlink))
        line, signatures_new = signature_report(out, whole)
        if line:
            loop_lines.append(line)

    # comparison with an earlier run
    compare_lines = []
    if args.compare:
        old_dir = ROOT / "build" / "port" / args.compare
        try:
            old_res = json.loads((old_dir / "results.json").read_text())
            old_rows = list(csv.reader(open(old_dir / "undefined.tsv"), delimiter="\t"))[1:]
        except (OSError, ValueError) as e:
            compare_lines.append("compare: no earlier run in %s (%s)" % (os.path.relpath(old_dir, ROOT), e))
        else:
            old_built = set(r["file"] for r in old_res.get("files", []) if r["status"] == "built")
            now_built = set(r["file"] for r in built)
            old_group = dict((r[2], r[0]) for r in old_rows if len(r) > 2)
            new_group = dict((r[2], r[0]) for r in rows)
            # whether game objects name each one: the earlier list's last
            # column, or (an older list, without that column) its referencing files
            old_game = set(r[2] for r in old_rows if len(r) > 4 and (
                r[7] != NAMED_BY_PORT if len(r) > 7 else
                any(f.strip().startswith("src/") for f in r[4].split(","))))
            new_game = set(r[2] for r in rows if r[7] != NAMED_BY_PORT)
            gained = sorted(now_built - old_built)
            lost = sorted(old_built - now_built)
            compare_lines.append("compare with %s: objects %d -> %d (%d now build, %d no longer build); "
                                 "undefined %d -> %d" % (args.compare, len(old_built), len(now_built),
                                                        len(gained), len(lost), len(old_group), len(new_group)))
            for g in GROUPS:
                a = set(n for n, x in old_group.items() if x == g)
                b = set(n for n, x in new_group.items() if x == g)
                if a or b:
                    compare_lines.append("  %-22s %5d -> %5d (%d new, %d gone)" % (g, len(a), len(b),
                                                                             len(b - a), len(a - b)))
            compare_lines.append("  %-22s %5d -> %5d (%d new: %s; %d gone: %s)" % (
                "named by game objects", len(old_game), len(new_game), len(new_game - old_game),
                ", ".join(sorted(new_game - old_game)[:12]) or "-", len(old_game - new_game),
                ", ".join(sorted(old_game - new_game)[:12]) or "-"))
            loop_note, loop_details = compare_loops(old_dir / "loops.tsv", loops_found) \
                if loops_found is not None else (None, [])
            if loop_note:
                loop_lines.append("  " + loop_note + (" (%s)" % "; ".join(
                    d.split("\t")[2] for d in loop_details[:6]) if loop_details else ""))
            with open(out / "compare.txt", "w") as f:
                f.write("\n".join(compare_lines) + "\n")
                if loop_note:
                    f.write("\n# %s\n" % loop_note + "".join(d + "\n" for d in loop_details))
                f.write("\n# files that now build\n" + "".join(x + "\n" for x in gained))
                f.write("\n# files that no longer build\n" + "".join(x + "\n" for x in lost))
                for title, names in (("new undefined names", sorted(set(new_group) - set(old_group))),
                                     ("undefined names now resolved", sorted(set(old_group) - set(new_group)))):
                    f.write("\n# %s\n" % title)
                    for n in names:
                        f.write("%s\t%s\t%s\n" % (new_group.get(n) or old_group.get(n), dem.get(n, n), n))

    # every global at its object's alignment in the image the run uses
    # (the run image, else the host link's, else the objects-only one)
    align_note = ""
    aimage = next((i for i in (out / "image-run.elf", out / "image-host.elf", image) if i.exists()), None)
    if aimage is not None and elf_objects:
        arows, achecked, aobjs = alignment_check(aimage, [(ROOT / r["object"], r["file"])
                                                          for r in built + port_built], unlink)
        # a joined name lies where its record puts it (its need of 16 bytes
        # was looked at as it was joined)
        moved = set(r.name for r in inside.to_join(inside_rows))
        arows = [r for r in arows if r[5] or r[0] not in moved]
        adem = demangle_all(sorted(set(r[0] for r in arows)))
        with open(out / "alignment.tsv", "w") as f:
            f.write("symbol\tmangled\tdefined in\tsection\talignment in its object\timage address\t"
                    "address mod 16\tkept\n")
            for name, src, sec, align, a, kept in sorted(arows, key=lambda r: (r[5], r[1], r[0])):
                f.write("%s\t%s\t%s\t%s\t%d\t%s\t%s\t%s\n" % (
                    adem.get(name, name), name, src, sec, align, "0x%08x" % a if a is not None else "not in the image",
                    a % 16 if a is not None else "", "yes" if kept else "NO"))
        broken = [r for r in arows if not r[5]]
        align_note = "data alignment (%s): %d globals of %d objects checked; %d at 16 bytes or more; %d not at " \
            "their object's alignment%s (alignment.tsv)" % (
                aimage.name, achecked, aobjs, sum(1 for r in arows if r[3] >= 16), len(broken),
                ": " + ", ".join(adem.get(r[0], r[0]) for r in broken[:5]) if broken else "")

    # the joined names: each at its place in its record in that image
    joined_note = ""
    if aimage is not None and inside.to_join(inside_rows) and not inside_wrong:
        off_place = inside.misplaced(inside_rows, dict((unlink.get(n, n), a) for a, _, n in data_symbols(aimage)))
        joined_note = "  in %s: %d of %d joined names at their place in the record" % (
            aimage.name, len(inside.to_join(inside_rows)) - len(off_place), len(inside.to_join(inside_rows)))
        inside_wrong.extend("%s is not at %s+0x%x in %s (%s)" % (n, r, at, aimage.name, where)
                            for n, r, at, where in off_place)

    # the replaced game objects: what the image kept for each
    replace_note = ""
    if replace_rows:
        nkept = replaced_in_image(aimage, replace_rows, tables, port_built, unlink) \
            if aimage is not None and elf_objects else 0
        with open(out / "replaced.tsv", "w") as f:
            f.write("name\treplaced by (the port file that defines it)\tits size there\t"
                    "the game file whose definition steps aside\tits size there\tstatus\t"
                    "the image's copy points at (a function: where its code is)\tthe image keeps\n")
            for r in replace_rows:
                f.write("\t".join(r + [""] * (8 - len(r))) + "\n")
        done = [r for r in replace_rows if r[5].startswith("replaced")]
        other = [r for r in replace_rows if not r[5].startswith("replaced")]
        replace_note = "replaced game objects and functions: %d (%s), each game file's own definition made weak in the " \
            "link's copy of its object; the image (%s) keeps the port's for %d of %d%s (replaced.tsv)" % (
                len(done), ", ".join("%s by %s" % (r[0], r[1]) for r in done) or "none",
                aimage.name if aimage is not None else "none", nkept, len(done),
                "" if not other else "; %d marked but not replaced: %s" % (
                    len(other), "; ".join("%s (%s)" % (r[0], r[5]) for r in other)))
    elif (out / "replaced.tsv").exists():
        (out / "replaced.tsv").unlink()

    # the game's C runtime calls: each name, where its definition for the
    # game comes from, and (--count-calls with --run) how often the game
    # called it in the run; then the runtime and helper names only the
    # port's own code calls
    runtime_note = ""
    if runtime_rows or rows:
        counts = counters.get("counts") if counters else None
        firsts = counters.get("first", {}) if counters else {}
        planned = set(r[0] for r in runtime_rows)
        crows = []
        for i, r in enumerate(runtime_rows):
            if counts is not None:
                calls, first = str(counts[i]), ("%.2f" % firsts[i]) if i in firsts else ""
            else:
                calls, first = "not counted" if not count_obj else "not run", ""
            crows.append([r[0], r[1], "the port: %s" % r[4] if r[4] else "the host: %s" % r[5],
                          str(len(r[2])), str(len(r[3])), calls, first,
                          ", ".join(sorted(obj_src.get(o, o) for o in r[2])[:6])])
        for r in rows:
            if r[0] in ("runtime", "compiler-helper") and r[2] not in planned:
                crows.append([r[2], r[0], "the host: %s" % r[5].split(" (")[0], "0", str(r[3]),
                              "the game's objects do not name it", "", ""])
        with open(out / "runtime-calls.tsv", "w") as f:
            f.write("name\tkind\tdefined for the game by\tgame objects\tport objects\tcalls by the game "
                    "in the run\tfirst call (s)\tfirst game objects\n")
            for r in crows:
                f.write("\t".join(r) + "\n")
        nport = sum(1 for r in runtime_rows if r[4])
        runtime_note = "the game's C runtime calls (runtime-calls.tsv): %d names the game's objects call " \
            "that no game object defines, %d defined for the game by the port (%s), %d by the host's " \
            "libraries; %d more only the port's own code calls" % (
                len(runtime_rows), nport, ", ".join(sorted(set(r[4] for r in runtime_rows if r[4]))) or "none",
                len(runtime_rows) - nport, len(crows) - len(runtime_rows))
        if counts is not None:
            called = [(firsts.get(i, 0.0), runtime_rows[i][0], counts[i]) for i in range(len(runtime_rows))
                      if counts[i]]
            runtime_note += "; in the run the game called %d of the %d (%s)" % (
                len(called), len(runtime_rows), ", ".join("%s %d" % (n, c) for t, n, c in sorted(called)))
        elif count_obj:
            runtime_note += "; %s" % count_note + (", not read in a run" if not counters else
                                                   ", the run's counters were not read")

    # summary
    lines = []
    lines.append("port link (%s%s), tag %s: %s" % (
        args.compiler, "" if args.compiler == "gcc" else " " + args.target, args.tag, flag_source))
    lines.append("files: %d; the probe accepts %d; objects built %d; codegen failures %d%s"
                 % (len(results), len(built) + len(codegen), len(built), len(codegen),
                    "; objects kept from an earlier build (--reuse): %d" % sum(1 for r in built if r.get("reused"))
                    if args.reuse else "") + (
                        "; refused files not tried again (--reuse; the same source, headers and command): %d" % sum(
                            1 for r in probe_fail if r.get("reused")) if any(r.get("reused") for r in probe_fail)
                        else ""))
    if probe_fail:
        lines.append("probe failures by first error's kind:")
        for k in KINDS:
            if kinds[k]:
                lines.append("  %-30s %d" % (k, kinds[k]))
        for k, v in kinds.items():
            if k not in KINDS:
                lines.append("  %-30s %d" % (k, v))
    if port_results:
        lines.append("port sources: %d built of %d%s (%s); they define %d names game objects need "
                     "(port-resolved.tsv)" % (sum(1 for r in port_results if r["status"] == "built"),
                                              len(port_results),
                                              port_c_note(args),
                                              ", ".join(
                         r["file"] + ("" if r["status"] == "built" else " FAILED: " + r["error"])
                         for r in port_results), len(port_resolved)))
    if port_results:
        lines.extend(scratch_lines(port_results))
        lines.append(left_out_line(left_out, "linux", args.allow_left_out))
    if linux_note:
        lines.append(linux_note)
    if replace_note:
        lines.append(replace_note)
    doubled_wrong = False
    def file_of(o):
        return obj_src.get(o, o)
    doubled_gone = sorted(n for n in doubled_known if n not in doubles) if lack_strict and program is not None else []
    if double_rows or doubled_gone:
        ddem = demangle_all([r.name for r in double_rows] + doubled_gone)
        held = write_doubled(out / "doubled.tsv", double_rows, doubles, doubled_known, ddem, file_of, image_sizes, table_sizes,
                             getattr(args, "windows_doubled", None))
        lines.extend(doubled_lines(double_rows, ddem, file_of, doubled_gone))
        lines.extend("  WRONG: " + w for w in held)
        doubled_wrong = bool(held)
    elif (out / "doubled.tsv").exists():
        (out / "doubled.tsv").unlink()
    lack_dem = demangle_all(set(n for _, ls in [("", lacks)] + getattr(args, "windows_lacks", []) for l in ls
                                for n in (l.name,) + l.way))
    write_missing(out / "missing.tsv", [("Linux", lacks)] + getattr(args, "windows_lacks", []), lack_dem, file_of)
    lines.extend(lacks_known_lines("the program", lacks, lack_dem))
    if runtime_note:
        lines.append(runtime_note)
    if getattr(args, "stand_in", None):
        lines.append("stand-ins asked (%s): %s" % (STAND_INS_FILE, ", ".join(args.stand_in)))
    if getattr(args, "stand_in_left", None):
        # each one's reason is the line said before the build: the game
        # source fills the global itself in this link, or (a retired
        # stand-in) only in another build or file
        lines.append("stand-ins asked but left out (each one's reason, in this link or another, is in the "
                     "words before the build and run.txt's stand-in rows): %s" % ", ".join(args.stand_in_left))
    lines.append("link: %s" % link_note)
    if host_note:
        nres = sum(1 for r in host_check if r[3] == "resolved by the host link")
        nmis = len(host_check) - nres
        lines.append("host link (-no-pie, host libraries): %s; check against the groups: %s" % (
            host_note, "agrees" if not host_check else
            "%d grouped as missing are resolved, %d grouped runtime/helper are still missing "
            "(host-check.tsv)" % (nres, nmis)))
    if run_note:
        lines.append("run image (host link with stand-ins): %s" % run_note)
    if debug_note:
        lines.append("the program's file (image-run.elf): " + debug_note)
    if align_note:
        lines.append(align_note)
    if not args.no_join and elf_objects:
        lines.extend(inside_lines(inside, inside_rows, inside_gone))
        lines.extend(([joined_note] if joined_note else []) + ["  WRONG: " + w for w in inside_wrong])
    elif args.no_join:
        lines.append("names inside another object: each left with memory of its own (--no-join)")
    lines.extend(past_lines)
    if keep_rows or not args.no_keep_inline:
        kept = [r for r in keep_rows if r[3].startswith("kept")]
        lines.append("inline-only functions: %d kept by generated units in %d files, %d not kept "
                     "(keep.tsv)%s" % (len(kept), len(set(r[0] for r in kept)), len(keep_rows) - len(kept),
                                       "" if not args.no_keep_inline else " (--no-keep-inline)"))
    nport = sum(1 for n in shadows if not defined_in[n] - port_objs)
    lines.append("definitions that take a host runtime name: %d by game objects, %d by the port's own "
                 "code (shadows.tsv)" % (len(shadows) - nport, nport))
    lines.append("undefined symbols: %d (weak references %d)" % (len(undefined), len(weak_refs & set(undefined))))
    port_only = collections.Counter(r[0] for r in rows if not refs[r[2]] - port_objs)
    for g in GROUPS:
        lines.append("  %-22s %d%s" % (g, by_group[g], " (%d only by the port's own code)" % port_only[g]
                                       if port_only[g] else ""))
    game_named = collections.Counter(r[0] for r in rows if r[7] != NAMED_BY_PORT)
    lines.append("  named by the game's objects: %d%s; only by the port's own code: %d (undefined.tsv's "
                 "last column)" % (sum(game_named.values()), " (%s)" % ", ".join(
                     "%s %d" % (g, game_named[g]) for g in GROUPS if game_named[g]) if game_named else "",
                     sum(port_only.values())))
    nstrong = sum(1 for d in dups if d[1] == "strong")
    if elf_objects:
        over = [d for d in dups if d[1].startswith("weak data a strong")]
        lines.append("duplicate definitions: %d strong (%d with sizes that differ), %d weak data with sizes "
                     "that differ, %d weak data a strong definition of another size overrides%s" % (
                         nstrong, sum(1 for d in dups if d[1] == "strong" and not d[3]),
                         sum(1 for d in dups if d[1] == "weak data, sizes differ"), len(over),
                         " (the image keeps the strong one: %d of %d; duplicates.tsv)" % (
                             sum(1 for d in over if image_sizes.get(d[0]) == strong[d[0]][0][1]), len(over))
                         if over else ""))
    else:
        lines.append("duplicate definitions: not checked (objects are not ELF; nm does not mark their "
                     "COMDAT sections); runtime groups need the host's object format too")
    lines.append(body_line)
    lines.append("type check: %s; %d globals whose objects disagree (%s)" % (
        types_note, len(clashes), ", ".join("%s %d" % (k, v) for k, v in
                                            collections.Counter(c[1] for c in clashes).items()) or "none"))
    lines.append("type check from the source text (every file, unverified): %d globals declared "
                 "with two or more types (type-clashes-text.tsv)" % len(tclash))
    lines.append("platform names to implement: %d%s%s (platform-todo.tsv; by declaring header: "
                 "platform-by-header.tsv)" % (len(plat), "; %d of them the port's own code defines under "
                                              "a Microsoft name only, which this Linux-named link does not "
                                              "match" % plat_ms if plat_ms else "",
                                              "; %d named only by the port's own code, none of them a call "
                                              "of the game's (%s)" % (plat_port, ", ".join(
                                                  r[1] for r in plat if r[7] == NAMED_BY_PORT)[:300])
                                              if plat_port else ""))
    if optional_line(rows):
        lines.append(optional_line(rows))
    lines.append("platform names in the probe failures' logs: %d (probe-platform-names.tsv; "
                 "every error up to the error limit)" % len(blocked))
    lines.extend(loop_lines)
    lines.extend(compare_lines[:1 + len(GROUPS)])
    lines.extend(windows_lines)
    write_left_out(out / "port-left-out.tsv", left_out)
    failing = left_out_failing(left_out)
    # a file every Windows image needs fails the step whatever the flag
    left_out_fails = bool(failing) and (not args.allow_left_out or bool(getattr(args, "left_out_needed", [])))
    if failing:
        links = sorted(set(r[0] for r in failing))
        lines.append("%s: %d port file%s left out of the %s link%s: %s (port-left-out.tsv)%s" % (
            "failed" if left_out_fails else "port files left out (%s lets the link go on)" % LEFT_OUT_FLAG,
            len(set(r[1] for r in failing)), " is" if len(set(r[1] for r in failing)) == 1 else "s are",
            " and the ".join(LEFT_OUT_LINKS[l] for l in links), "" if len(links) == 1 else "s",
            left_out_named(failing) if len(links) == 1 else
            "; ".join("%s link: %s" % (LEFT_OUT_LINKS[l], left_out_named(left_out_failing(left_out, l)))
                      for l in links),
            "; link.py exits with %d (%s)" % (
                LEFT_OUT_STATUS, "%s lets a link go on without them" % LEFT_OUT_FLAG
                if not args.allow_left_out else
                "every Windows image needs %s" % ", ".join(getattr(args, "left_out_needed", [])))
            if left_out_fails else ""))
    windows_missing = getattr(args, "windows_missing", [])
    windows_lacking = [("the %s program" % what, [l for l in ls if l.reached and not l.known])
                       for what, ls in getattr(args, "windows_lacks", [])]
    windows_lacking = [(what, ls) for what, ls in windows_lacking if ls]
    missing_fails = bool(windows_missing) and not args.allow_missing or lack_refused or doubled_wrong or \
        bool(windows_lacking) and lack_strict and not lack_allowed
    if windows_missing:
        lines.append(windows_missing_line(windows_missing, args.allow_missing))
    apart_fails = bool(inside_failing(inside_rows) or inside_wrong) and not args.allow_apart
    if apart_fails:
        lines.append("failed: %d name%s inside a record not joined to it (the lines above; inside.tsv); link.py exits "
                     "with %d (%s lets a link go on)" % (
                         len(inside_failing(inside_rows)) + len(inside_wrong),
                         "" if len(inside_failing(inside_rows)) + len(inside_wrong) == 1 else "s", APART_STATUS,
                         APART_FLAG))
    if interrupted:
        lines.append("interrupted (Ctrl+C): %s; the lists above are whole, link.py exits with %d" % (
            "; ".join(interrupted), INTERRUPT_STATUS))
    lines.append("time: compile %.0f s, total %.0f s" % (t_compile, time.monotonic() - t0))
    differ = getattr(args, "two_programs", [])
    if differ:
        lines.append("NOT THE SAME GAME ON BOTH SYSTEMS: a network game between a Linux and a Windows PC can drift apart (each "
                     "program is good by itself): %s%s. A flag in port/probe.py or a name in compat's headers mends it "
                     "(port/link/README.md)" % ("; ".join(differ[:4]), "" if len(differ) < 5 else "; and %d more" % (len(differ) - 4)))
    # last of all, a program that is not whole
    if (lacking or windows_lacking) and asked_whole:
        says = [lacks_line(what, ls, lack_dem, file_of, None if lack_strict else 12) for what, ls in
                ([("the Linux program", lacking)] if lacking else []) + windows_lacking]
        lines.append("%s: %s. %s" % (
            "failed" if lack_strict and not lack_allowed else "NOT A WHOLE GAME", "; ".join(says),
            "No such program is made and link.py exits with %d: write the function, or if the game may lack it add a row to "
            "port/link/missing_known.tsv (%s goes on with a stand-in for each)" % (MISSING_STATUS, MISSING_FLAG)
            if lack_strict and not lack_allowed else "It ends when it comes to a function it lacks (missing.tsv)"))
    summary = "\n".join(lines) + "\n"
    (out / "summary.txt").write_text(summary)
    with open(out / "results.json", "w") as f:
        json.dump({"compiler": args.compiler, "target": args.target if args.compiler == "clang" else None,
                   "flags": flag_source, "command": syntax_cmd, "files": results,
                   "link": link_note, "host_link": host_note, "undefined_by_group": dict(by_group),
                   "port_sources": port_results, "port_resolved": len(port_resolved),
                   "run": run_note, "interrupted": interrupted,
                   "left_out": [dict(zip(LEFT_OUT_COLUMNS, r)) for r in left_out],
                   "left_out_fails": left_out_fails,
                   "windows_missing": windows_missing, "windows_missing_fails": missing_fails,
                   "two_programs": differ,
                   "doubled": [[r.name, r.kept, r.state] for r in double_rows],
                   "lacking": [[what, [l.name for l in ls]] for what, ls in [("Linux", lacking)] + windows_lacking if ls],
                   "kept": sum(1 for r in keep_rows if r[3].startswith("kept")),
                   "shadows": shadows, "host_check": len(host_check),
                   "names_new": bodies_new + signatures_new,
                   "joined": [[r.ident, r.record, r.at] for r in inside.to_join(inside_rows)],
                   "joined_new": [r.ident for r in inside_rows if r.state], "apart_fails": apart_fails,
                   "past": [[p.name, p.size, p.at] for p in past_rows],
                   "replaced": [r[0] for r in replace_rows if r[5].startswith("replaced")],
                   "game_runtime": dict((r[0], {"defined by": r[4] or r[5], "game objects": len(r[2]),
                                                "calls": counters["counts"][i] if counters and
                                                counters.get("counts") else None})
                                        for i, r in enumerate(runtime_rows))}, f, indent=1)
    fails = LEFT_OUT_STATUS if left_out_fails else MISSING_STATUS if missing_fails else \
        APART_STATUS if apart_fails else 0
    if args.short and started and not fails:
        say("port link: the program has ended; the link's whole report (%d lines) is in %s" % (
            len(lines), os.path.relpath(out / "summary.txt", ROOT)))
    else:
        sys.stdout.write(summary)
    return INTERRUPT_STATUS if interrupted else fails


if __name__ == "__main__":
    try:
        sys.exit(main())
    except FileNotFoundError as e:
        # a program the tool check above does not know of: one plain line
        # instead of the traceback (a missing file of another kind is
        # still an error to read whole)
        if e.filename and os.sep not in str(e.filename) and not os.path.exists(str(e.filename)):
            sys.exit("port/link.py: stopped: the program %s is not installed (or not on the PATH); "
                     "--check-tools with the same options lists what this link needs" % e.filename)
        raise
    finally:
        for one in EARLY:
            one.end()
