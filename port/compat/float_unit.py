#!/usr/bin/env python3
"""port/compat/float_unit.py: a game file compiled so that its floats are rounded where the console rounds them.

    python3 port/compat/float_unit.py [--whole|--sse] clang++ ... -O2 -c -o FILE.o FILE.cpp   # port/probe.py's command
    python3 port/compat/float_unit.py --list FILE.ll [--whole]                                # what it makes of one file

This script runs before clang in the game's usual PC build. It decides whether to apply the rounding rules.
If the object cache is enabled, it asks kept_objects.py for a matching object before compiling.

The game file's // @flags line has the flags of the console's compiler. With /arch:SSE there the script works as with
--sse, otherwise as with --whole. Either option overrides that line.
--whole treats all float arithmetic as x87 arithmetic. --sse allows both SSE and x87 arithmetic.
Any other option with -- ahead of clang++ is ignored. port/probe.py passes --version=DIGEST, so that its command changes
when the rules do.
In SSE mode, float_order.py reorders sums of products before optimization, and sums of squares and the sums in sum_orders.txt after it.
In both modes, float_rules/ adjusts rounding in LLVM's text form before clang writes the object file.

The script skips the rounding pass for commands that do not build an optimized object file.
Without --whole or --sse it also skips the pass unless the file is a game source or includes one.
It also skips the pass with clang's -fsanitize= options. Each run of clang would add the memory checks again.
Other checks introduce branches that change the boundaries of basic blocks.
-DPORT_PLAIN_FLOATS also skips the pass. Use port/link.py's --flag to set it for the whole game."""

import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

PLAIN_FLOATS = "-DPORT_PLAIN_FLOATS"
# (clang takes more arguments from this setting of its own, each with a + in front)
OVERRIDES = os.environ.get("CCC_OVERRIDE_OPTIONS", "").split()
CHECKED = re.compile(r"\+?-fsanitize=")
CONSOLE_FLAGS = re.compile(r"^\s*//\s*@flags\s+(.+?)\s*$")
INCLUDED = re.compile(r'^#include "([^"]+\.cpp)"', re.M)


def of_the_game(path):
    """Whether a file lies under the src/ of the tree that the command runs in, and not among the stubs there."""
    folders = os.path.relpath(path).split(os.sep)
    return folders[0] == "src" and folders[1] != "stubs" and os.path.isfile(path)


def source_arguments(arguments):
    """List existing .cpp files in command order. The last is the file clang compiles."""
    return [argument for argument in arguments if argument.endswith(".cpp") and os.path.isfile(argument)]


def game_file(command):
    """Return the game source that supplies the rounding flags, or None.
    Ignore options and look inside a wrapper for the first game file it includes."""
    sources = source_arguments(arg for arg in command if not arg.startswith("-"))
    if not sources:
        return None
    source = sources[-1]
    if of_the_game(source):
        return source
    with open(source, errors="replace") as file:
        included = [os.path.join(os.path.dirname(source), name) for name in INCLUDED.findall(file.read())]
    return next(filter(of_the_game, included), None)


def without_sse(source):
    """Return True if the console compiler flags omit /arch:SSE.
    Also return True if the first 30 lines contain no @flags line."""
    with open(source, errors="replace") as file:
        for _, line in zip(range(30), file):
            m = CONSOLE_FLAGS.match(line)
            if m:
                return "/arch:SSE" not in m.group(1).split()
    return True


def is_optimised(command):
    """Return True if the last optimization option enables the rounding pass.
    This test excludes a bare -O, -O0 and commands without an optimization option."""
    levels = [argument for argument in command if re.fullmatch(r"-O[\w]*", argument)]
    return bool(levels) and levels[-1] not in ("-O0", "-O")


def compile_or_find(command, whole):
    """Compiles as float_rules/ does, or takes the same object from an earlier compile. Returns clang's exit status.
    The rules are loaded only for a compile: reading them takes several times as long as finding an object."""
    folder = os.environ.get("HALO2_PORT_KEPT_OBJECTS")
    if not folder:
        import float_rules
        return float_rules.compile_rounded(command, whole)
    import kept_objects
    # The cache key covers the wrapper itself, even when an included file supplies the flags.
    source = source_arguments(command)[-1]
    made_by = [os.path.join(HERE, name) for name in ("float_unit.py", "float_order.py", "float_returns.txt", "sum_orders.txt")]
    made_by += sorted(glob.glob(os.path.join(HERE, "float_rules", "*.py")))
    try:
        kept = kept_objects.KeptObject(folder, command, source, made_by + ["whole" if whole else "with SSE"])
        if kept.find():
            return 0
    except OSError as e:
        print("float_unit.py: nothing is kept: %s" % e, file=sys.stderr)
        kept = None
    import float_rules
    rule = kept.target + ".read" if kept else None
    status = float_rules.compile_rounded(command, whole, rule)
    if not kept:
        return status
    try:
        if status == 0:
            with open(rule, errors="surrogateescape") as file:
                kept.keep(file.read())
    except OSError as e:
        print("float_unit.py: not kept: %s" % e, file=sys.stderr)
    finally:
        if os.path.exists(rule):
            os.unlink(rule)
    return status


def main():
    command, whole = sys.argv[1:], None
    if command[:1] == ["--list"]:
        import float_rules
        return float_rules.list_one(command[1:])
    if command and command[0].startswith("-print-"):
        os.execvp("clang++", ["clang++"] + command)     # port/link/reach.py asks a command's first word for clang's opt
    while command and command[0].startswith("--"):
        whole = {"--whole": True, "--sse": False}.get(command.pop(0), whole)
    if any(argument.startswith("-fmacro-prefix-map") for argument in command) and "-fno-file-reproducible" not in command:
        command.insert(1, "-fno-file-reproducible")     # (port/link.py asks for it where it sees clang's own name)
    source = game_file(command) if whole is None else command[-1]
    if source is None or "-c" not in command or "-o" not in command or not is_optimised(command) or \
            "-emit-llvm" in command or PLAIN_FLOATS in command or any(CHECKED.match(w) for w in command + OVERRIDES):
        os.execvp(command[0], command)
    return compile_or_find(command, without_sse(source) if whole is None else whole)


if __name__ == "__main__":
    sys.exit(main())
