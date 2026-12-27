#!/usr/bin/env python3
"""port/compat/float_unit.py: a game file compiled so that its floats are rounded where the console rounds them.

    python3 port/compat/float_unit.py [--whole|--sse] clang++ ... -O2 -c -o FILE.o FILE.cpp   # port/probe.py's command
    python3 port/compat/float_unit.py --list FILE.ll [--whole]                                # what it makes of one file

It stands before clang in the game's usual PC build. float_rules/ is a compiler pass over LLVM's text form: it says what
the console rounds and does the work, between clang's optimiser and its code writer. This front finds out whether the
command is one for it, and asks kept_objects.py for the object of an earlier compile first, where somebody keeps them.

The command runs as it is without optimisation (-O0), for another purpose than an object, with clang's run-time checks
(each run would put those of memory in, and the branches of the others cut the code into other basic blocks), and with
-DPORT_PLAIN_FLOATS among its arguments (port/link.py's --flag gives a whole game that)."""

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
INCLUDED = re.compile(r'^#include "([^"]*/src/[^"/]+\.cpp)"', re.M)


def game_file(command):
    """The game's source file that a command compiles: the file itself, or the one that a file of port/link.py's includes."""
    for argument in reversed(command):
        if argument.endswith(".cpp") and not argument.startswith("-") and os.path.isfile(argument):
            if os.path.basename(os.path.dirname(os.path.abspath(argument))) == "src":
                return argument
            with open(argument, errors="replace") as file:
                m = INCLUDED.search(file.read())
            path = os.path.join(os.path.dirname(argument), m.group(1)) if m else ""
            return path if os.path.isfile(path) else None
    return None


def without_sse(source):
    """Whether the console's compiler had no leave to use SSE for the file: its own line of flags near the top says so."""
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
    source = [w for w in command if w.endswith(".cpp") and os.path.isfile(w)][-1]
    made_by = [os.path.join(HERE, name) for name in ("float_unit.py", "float_order.py", "float_returns.txt")] + sorted(
        glob.glob(os.path.join(HERE, "float_rules", "*.py")))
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
        os.execvp("clang++", ["clang++"] + command)     # a question to clang, asked by the command's first argument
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
