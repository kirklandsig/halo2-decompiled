#!/usr/bin/env python3
"""Compare the port's functions with the console's code on the same inputs.

Start at main. choose finds functions that both programs can run in isolation.
answers builds and runs the comparison. report separates known differences
from new ones and lists the reasons for skipping functions.

    python3 port/compat/console_code_test.py --tag TAG            # functions with at least two float arithmetic instructions
    python3 port/compat/console_code_test.py --tag TAG --all      # the others too
    python3 port/compat/console_code_test.py --tag TAG --show FUNCTION ...

tools/check.py leaves the game's source as the console's compiler makes it in build/halo2.exe, where every function has the
console's code. (An old one will not do: a function that did not match yet is not the console's in it.) This test takes the functions out of it that can run alone, with all that they call (no call through a
pointer, none of the system), calls each and the port's function of the same name on the same made-up input, and compares
what comes back and what they write, bit by bit, ignoring returned pointers and treating two NaNs in memory or a
float result as equal. So it finds the last digit of a float that the port rounds elsewhere than the console. The input is made of numbers, for the records that a function is given and for the game's variables that it
uses; which words of these are pointers or counts is learnt by trying (console_code/learn.h and truths.h). The registers in
which the console's function takes its arguments stand in its code (registers.py); which argument is in which is tried (ways.h).

The port's functions are those of a linked game, the player's kind:

    python3 port/link.py --compiler clang --tag TAG --game-opt 2

Where a difference is known, console_code/known.txt says why. Needs clang with a 32-bit host C library and GNU's objdump and
nm. The exit status is 0 when no other function differs, 1 when one does or none are compared, 2 when either program
is missing."""

import argparse
import collections
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import game_tests
import same_code

sys.path.insert(1, str(Path(__file__).resolve().parent / "console_code"))
import console_program                                    # noqa: E402

MIN_OUTPUT_CHANGES = 20
WHY_NOT = {-1: "no way to call it found", -2: "more than one way to call it fits", -3: "made-up input leads it nowhere",
           -4: "it wrote over the test, ended the program or took too long"}
KINDS = {"M": "f", "X": "v", "C": "b", "D": "b", "E": "b", "F": "s", "G": "s", "H": "i", "I": "i", "J": "i", "K": "i"}
METHOD = re.compile(r"\?(?:\?[01]|\w+)@\w+@@(?:[AEIMQU][AB]|([CKS]))(?=E|[AGI])")
PLACES = {"arguments": 16, "variables": 24, "size": 1024}  # the most that a test has room for (console_code/)

Function = collections.namedtuple("Function", "name start port kinds variables stack_words_popped registers")


class Signature:
    """Read the calling convention, result and argument types from a decorated name.

    The convention is A for cdecl, G for stdcall, E for thiscall or I for fastcall.
    The types are P for a pointer, f for a float, b for a bool or byte, s for a short,
    i for another integer and v for no value. Raise ValueError for an unsupported
    type, such as a record passed by value."""

    def __init__(self, name):
        method = METHOD.match(name)
        if not method and "@@Y" not in name:
            raise ValueError(name)
        self.text = name[method.end() if method else name.index("@@Y") + 3:]
        self.at, self.seen = 1, []
        self.convention = self.text[0]
        has_this = bool(method) and not method.group(1)
        arguments = "P" if has_this else ""
        # A method returning a record takes its destination pointer after this.
        returns_record_by_pointer = has_this and re.match(r".\?[AB][UTV]\*@@", self.text)
        if returns_record_by_pointer:
            self.at = returns_record_by_pointer.end()
            self.result = "P"
            arguments += "P"
        else:
            self.result = self.one("@")
        self.seen.clear()                                # (the digits count from the first argument)
        while self.at < len(self.text) and self.text[self.at] not in "@Z":
            arguments += self.one()
        self.arguments = arguments.replace("v", "")

    def one(self, nothing=""):
        """Read the next type from the decorated name and return its type code.
        A digit refers to a type already read. The caller supplies the marker
        for a constructor's missing return type in nothing."""
        start, letter = self.at, self.text[self.at]
        self.at += 1
        if letter == nothing:
            return "v"
        if letter.isdigit():
            return self.seen[int(letter)]
        if letter in "PQRSA":
            if self.text[self.at] == "6":
                raise ValueError(self.text)
            self.at += 1
            self.pointed()
            kind = "P"
        elif letter == "_" and self.text[self.at] == "N":
            self.at += 1
            kind = "b"
        elif letter in KINDS:
            kind = KINDS[letter]
        else:
            raise ValueError(self.text)
        if self.at - start > 1:
            self.seen.append(kind)                       # (a digit after this stands for the same again)
        return kind

    def pointed(self):
        """passes over what a pointer points to"""
        if self.text[self.at] not in "UTVW":
            self.one()
        elif self.text[self.at + 1].isdigit():
            self.at += 3                                 # (a name that was there before)
        else:
            self.at = self.text.index("*@@", self.at) + 3               # (same_code.plain left the name out)


def signature(name):
    """Return the Signature of a decorated name, or None for unsupported types, no arguments or too many arguments."""
    try:
        found = Signature(name)
    except (ValueError, IndexError):
        return None
    return found if 0 < len(found.arguments) <= PLACES["arguments"] else None


def port_symbols(program):
    """{plain decorated name: (address, size)} of a linked game; None for a name that several have"""
    found = {}
    text = subprocess.run(["nm", "-S", str(program)], capture_output=True, text=True, errors="replace").stdout
    for address, size, symbol in re.findall(r"^([0-9a-f]+) ([0-9a-f]+) [A-Za-z] (\?.*)$", text, re.M):
        name = same_code.plain(symbol.replace("~", "@"))
        found[name] = None if name in found else (int(address, 16), int(size, 16))
    return found


def variables_of(console, port, start):
    """Return the console address, port address and test size of each global variable
    the function or its callees use. Limit each size to the space in one test block.

    Return None if the function cannot run in isolation, uses too many variables
    or lacks a unique match in the port for any variable. Also reject an offset
    beyond the matched variable's last byte. An unnamed variable can look like
    an extension of the preceding named one."""
    used = console.works_on(start)
    if used is None or len(used) > PLACES["variables"]:
        return None
    found = []
    for variable, distance in sorted(used.items()):
        address, size = port.get(console.name[variable]) or (0, 0)
        if distance >= size:
            return None
        found.append((variable, address, min(size, PLACES["size"])))
    return found


def choose(console, port, every, only):
    """The functions that a test can call on both sides, with the variables that they use."""
    chosen, names = [], collections.Counter(console.name[start] for start in console.starts)
    for start in console.starts:
        name = console.name[start]
        kinds = signature(name) if port.get(name) and names[name] == 1 else None
        variables = variables_of(console, port, start) if kinds else None
        if variables is None:
            continue
        _, _, float_operations, stack_words_popped = console.facts[start]
        short = re.match(r"\?(\?[01]|\w+)@(?:(\w+)@@(?!Y))?", name)
        short = "::".join(filter(None, (short.group(2), short.group(1))))
        if stack_words_popped is not None and (short in only if only else float_operations > 1 or every):
            chosen.append(Function(short, start, port[name][0], kinds, variables, stack_words_popped,
                                   console.registers.taken_by(start)))
    return chosen


def table(console, chosen):
    """The C tables of functions and parts of the console's program for the temporary functions.h."""
    parts = ", ".join("{0x%x, 0x%x, 0x%x, %d}" % part for part in console.parts)
    lists, rows = [], []
    for i, f in enumerate(chosen):
        if f.variables:
            lists.append("static struct global const globals_%d[] = {%s};" % (
                i, ", ".join("{0x%x, 0x%x, %d}" % pair for pair in f.variables)))
        rows.append('\t{"%s", (void *)0x%x, 0x%x, "%s", \'%s\', \'%s\', %d, 0x%x, %s, %d},' % (
            f.name, f.port, f.start, f.kinds.arguments, f.kinds.result, f.kinds.convention, f.stack_words_popped, f.registers,
            "globals_%d" % i if f.variables else "NULL", len(f.variables)))
    return "#define CONSOLE_BASE 0x%xu\n#define CONSOLE_SIZE 0x%xu\nstatic struct part const parts[] = {%s};\n%s\n" \
        "static struct function const functions[] = {\n%s\n};\n" % (console.base, console.size, parts, "\n".join(lists), "\n".join(rows))


def answers(built, program, console, chosen, inputs, show):
    """Build and run the comparison. Return a dictionary of results and a list of diagnostic lines.

    Each function name maps to three numbers. The first counts changes in the hash
    of the port's result and the words it changed during the calling convention trials.
    The second counts differences on fresh inputs or gives a negative code from WHY_NOT.
    The third counts the fresh inputs the test had time to try."""
    with tempfile.TemporaryDirectory(prefix="console-code-") as folder:
        (Path(folder) / "functions.h").write_text(table(console, chosen))
        library = folder + "/test.so"
        made = game_tests.run(["clang", "--target=i686-linux-gnu", "-O2", "-msse2", "-mfpmath=sse", "-w", "-shared", "-Wl,-z,notext",
                               "-I" + folder, "port/compat/console_code/test.c", "-o", library, "-lm"])
        if made.returncode:
            sys.exit("the test does not compile:\n" + made.stderr[-3000:])
        done = subprocess.run([str(program), str(built), str(inputs)] + ["show"] * show, capture_output=True, text=True,
                              errors="replace", env=dict(os.environ, LD_PRELOAD=library))
    if done.returncode:
        sys.exit("the test ended with %d:\n%s" % (done.returncode, (done.stdout + done.stderr)[-1000:]))
    lines = done.stdout.splitlines()
    return {row[0]: tuple(map(int, row[1:])) for row in (line.split("\t") for line in lines) if len(row) == 4}, \
        [line[2:] for line in lines if line.startswith("# ")]


def known_differences():
    """{function: why} of console_code/known.txt"""
    known, why = {}, None
    for line in Path("port/compat/console_code/known.txt").read_text(encoding="utf-8").splitlines():
        if line.startswith("\t"):
            known[line.strip()] = why
        elif line and not line.startswith("#"):
            why = line
    return known


def report(chosen, found, args):
    """Print the differences and a summary. With --list, report every function.
    Return 1 if any unexpected difference appears or no functions are compared.
    Otherwise return 0."""
    compared, bad, without, reasons = 0, 0, collections.Counter(), known_differences()
    for name in sorted({f.name for f in chosen}):
        variety, differ, tried = found.get(name, (0, -4, 0))       # (one that crashed or went on forever said nothing)
        if differ < 0 or variety < MIN_OUTPUT_CHANGES:
            why = WHY_NOT.get(differ, "it gives nearly the same answer to every input")
            without[why] += 1
            if args.list:
                print("not compared: %s (%s)" % (name, why))
            continue
        compared += 1
        known = reasons.get(name)
        bad += bool(differ) and not known
        if differ:
            print("%s %s: %d of %d results otherwise%s" % ("known" if known else "FAIL ", name, differ, tried,
                                                           ": " + known if known else ""))
        elif known:
            print("ok    %s: as on the console now, take it out of known.txt" % name)
        elif args.list:
            print("ok    %s" % name)
    for why, count in without.most_common():
        print("not compared: %d functions, %s" % (count, why))
    print("the console's code: %d functions compared, %d differ and should not" % (compared, bad))
    return 1 if bad or not compared else 0


def console_names():
    """Translate old identifiers and global addresses to the names used by the port."""
    with open("docs/RENAMES.tsv", encoding="utf-8") as f:
        rows = [line.rstrip("\n").split("\t")[:3] for line in f][1:]
    with open("config/globals.csv", encoding="utf-8") as f:
        return same_code.Names(rows, same_code.variables(f.read()))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tag", required=True, help="the linked game, a folder of build/port")
    ap.add_argument("--inputs", type=int, default=5000, help="the most for each function (default 5,000)")
    ap.add_argument("--all", action="store_true", help="also the functions with no float arithmetic of their own")
    ap.add_argument("--list", action="store_true", help="name every function")
    ap.add_argument("--show", metavar="FUNCTION", nargs="+", default=[],
                    help="only these: how the console takes its arguments, what its records hold, the first differences")
    args = ap.parse_args()
    game_tests.Compiler()
    built, program = Path("build/halo2.exe"), Path("build/port") / args.tag / "image-run.elf"
    for path, maker in ((built, "tools/check.py"), (program, "port/link.py --compiler clang --tag %s --game-opt 2" % args.tag)):
        if not path.exists():
            print("%s is not there: %s makes it" % (path, maker))
            return 2
    newer = sum(source.stat().st_mtime > built.stat().st_mtime for source in Path("src").glob("*.cpp"))
    if newer:
        print("%s is older than %d source files. A function whose arguments have changed since is left out without a word; "
              "tools/check.py makes the program anew" % (built, newer))
    names = console_names()
    console = console_program.Console(built, names)
    chosen = choose(console, port_symbols(program), args.all, args.show)
    found, told = answers(built, program, console, chosen, args.inputs, bool(args.show))
    for f in chosen if args.show else ():
        first = f.kinds.arguments.count("P") + 1
        print("%s uses: %s" % (f.name, ", ".join("%s (block %d)" % (console.name[place], first + i)
                                                 for i, (place, _, _) in enumerate(f.variables)) or "no variable"))
    print("".join(line + "\n" for line in told), end="")
    return report(chosen, found, args)


if __name__ == "__main__":
    sys.exit(main())
