#!/usr/bin/env python3
"""port/compat/console_code_test.py: the port's functions beside the console's own code.

    python3 port/compat/console_code_test.py --tag TAG            # 20,000 inputs for each function
    python3 port/compat/console_code_test.py --tag TAG --list     # every function, and not only those that differ

tools/check.py leaves the game's source as the console's compiler makes it in build/halo2.exe, where every function has the
console's code. This test takes the functions out of it that work on nothing but their arguments (no variable of the game,
no other function but the C library's mathematics), calls each and the port's function of the same name on the same made-up
input, and compares what comes back and what they wrote, bit by bit. So it finds the last digit of a float that the port
rounds elsewhere than the console.

The port's functions come from the objects of a linked game, the player's kind:

    python3 port/link.py --compiler clang --tag TAG --game-opt 2

Where a difference is known, KNOWN says why. Needs clang with a 32-bit host C library and GNU's objdump, objcopy and nm.
The exit status is 0 when no other function differs, 1 when one does, 2 when one of the two builds is not there."""

import argparse
import bisect
import collections
import csv
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import game_tests
import same_code

KNOWN = {
    "actor_formation_place_member": "the console works the wedge's second distance out on the float unit and never rounds it",
    "axes_rotate_by_vector": "the console adds the three products in another order for the first of the two vectors",
    "exposure_histogram_measure_range": "made-up counts below nothing; for them the console returns a variable that nobody set",
    "point_to_segment_distance_squared": "the console adds the three products in another order",
    "polygon_clip_to_plane": "the console's loop is written out four times, and each copy adds in an order of its own",
    "quaternion_blend_spherical": "the console reads the angle back from memory, rounded, behind a branch",
    "quaternion_transform_invert": "the console adds up y and z in another order",
    "sound_evaluate_random_parameter": "the console makes an unsigned number a float with a branch, and stores a variable ahead of it",
    "sound_speaker_get_gain": "the console stores the direction, and so rounds it; clang keeps it in registers",
    "spherical_harmonics_evaluate_direction": "clang works out the roots of constants itself and rounds them; the console does not",
    "view_project_sphere": "the console reads the distance back from memory, rounded, behind a branch",
    "weapon_projectile_spread_direction": "the console takes the sine and the cosine of the angle before it is rounded",
}
WHY_NOT = {-1: "no way to call it found", -2: "more than one way to call it fits"}
MATHEMATICS = re.compile(r"__CI\w+|__ftol2?|_fmod")     # the C library's, as the console's compiler calls them
KINDS = {"M": "f", "X": "v", "C": "b", "D": "b", "E": "b", "F": "s", "G": "s", "H": "i", "I": "i", "J": "i", "K": "i"}
STEP = re.compile(r"(?:mul|add|sub|div|sqrt)ss|f(?:mul|add|sub|div|sqrt|sin|cos|patan|imul|iadd|idiv|isub)\w*")
INSTRUCTION = re.compile(r"\s*([0-9a-f]+):\t(\S+)\s*([^<]*)")


class Console:
    """The console's program: its functions by address, and their code."""

    def __init__(self, program, names):
        data = program.read_bytes()
        head, = struct.unpack_from("<I", data, 0x3c)
        count, = struct.unpack_from("<H", data, head + 6)
        size, = struct.unpack_from("<H", data, head + 20)
        self.base, self.size = (struct.unpack_from("<I", data, head + 24 + at)[0] for at in (28, 56))
        self.parts, self.constants = [], []              # (address, place in the file, size); where nothing is written
        for i in range(count):
            room, at, length, place = struct.unpack_from("<4I", data, head + 24 + size + 40 * i + 8)
            flags, = struct.unpack_from("<I", data, head + 24 + size + 40 * i + 36)
            self.parts.append((self.base + at, place, min(room, length)))
            if not flags & 0x80000000:
                self.constants.append(range(self.base + at, self.base + at + room))
        self.name, functions = {}, set()
        for name, address, function in re.findall(r"^ *[0-9a-f]{4}:[0-9a-f]{8} +(\S+) +([0-9a-f]{8}) (f?)",
                                                  program.with_suffix(".map").read_text(errors="replace"), re.M):
            self.name.setdefault(int(address, 16), same_code.plain(names.decorated(name)))
            if function:
                functions.add(int(address, 16))
        self.starts = sorted(functions)
        self.code = self.read_code(program)

    def read_code(self, program):
        code = collections.defaultdict(list)
        text = subprocess.run(["objdump", "-d", "-M", "intel", "--no-show-raw-insn", str(program)], capture_output=True,
                              text=True).stdout
        for line in text.splitlines():
            m = INSTRUCTION.match(line)
            if m:
                i = bisect.bisect_right(self.starts, int(m.group(1), 16)) - 1
                code[self.starts[max(i, 0)]].append((m.group(2), m.group(3).strip()))
        return code

    def taken_off(self, start):
        """How many arguments the function takes off the stack, if it works on nothing but its arguments; else None"""
        steps, ends = 0, set()
        for word, operands in self.code[start]:
            steps += bool(STEP.fullmatch(word))
            if word == "call":
                m = re.fullmatch(r"0x([0-9a-f]+)", operands)
                if not m or not MATHEMATICS.fullmatch(self.name.get(int(m.group(1), 16), "")):
                    return None
            elif word == "ret":
                ends.add(int(operands or "0", 16) // 4)
            for place in re.findall(r"\[?(?:ds:|[-+*])0x([0-9a-f]{6,8})\b", operands):
                if not any(int(place, 16) in part for part in self.constants):
                    return None
        return ends.pop() if steps > 1 and len(ends) == 1 else None


def signature(name):
    """(calling convention, result, arguments) of a decorated name: P a pointer, f a float, b a bool or a byte, s a short, i
    another whole number, v nothing. None for a name with anything else in it, such as a record handed over whole."""
    text = name[name.find("@@Y") + 3:]
    at, seen = 1, []

    def one():
        nonlocal at
        start, letter = at, text[at]
        at += 1
        if letter.isdigit():
            return seen[int(letter)]
        if letter in "PQRSA":
            if text[at] == "6":
                raise ValueError(name)
            at += 1
            pointed(text[at])
            kind = "P"
        elif letter == "_" and text[at] == "N":
            at += 1
            kind = "b"
        else:
            kind = KINDS.get(letter)
        if kind is None:
            raise ValueError(name)
        if at - start > 1:
            seen.append(kind)                            # (a digit after this stands for the same again)
        return kind

    def pointed(letter):
        nonlocal at
        if letter in "UTVW" and text[at + 1].isdigit():
            at += 3                                      # (a name that was there before)
        elif letter in "UTVW":
            at = text.index("*@@", at) + 3               # (same_code.plain left the name out)
        else:
            one()

    try:
        result, arguments = one(), []
        seen.clear()                                     # (the digits count from the first argument)
        while text[at] not in "@Z":
            arguments.append(one())
    except (ValueError, IndexError):
        return None
    return text[0], result, "".join(a for a in arguments if a != "v")


def port_functions(folder):
    """{plain decorated name: (object, its symbol)} of a linked game's objects"""
    found = {}
    objects = sorted(map(str, folder.glob("*.o")))
    for i in range(0, len(objects), 200):
        text = subprocess.run(["nm", "-A"] + objects[i:i + 200], capture_output=True, text=True, errors="replace").stdout
        for place, kind, symbol in re.findall(r"^(.*\.o):[0-9a-f]+ ([TW]) (\?.*)$", text, re.M):
            found.setdefault(same_code.plain(symbol), (place, symbol))
    return found


def program(console, chosen, folder):
    """Writes the table of functions, and links the test with the port's objects that have them."""
    rows = "".join('\t{"%s", port_%d, 0x%x, "%s", \'%s\', \'%s\', %d},\n' % (name, i, start, kinds[2], kinds[1], kinds[0], taken)
                   for i, (name, start, taken, kinds, _) in enumerate(chosen))
    (folder / "console_code.h").write_text(
        "#define CONSOLE_BASE 0x%xu\n#define CONSOLE_SIZE 0x%xu\nstatic struct part const parts[] = {%s};\n%s"
        "static struct function const functions[] = {\n%s};\n" % (
            console.base, console.size, ", ".join("{0x%x, 0x%x, 0x%x}" % p for p in console.parts),
            "".join('void port_%d() __asm__("%s");\n' % (i, c[4][1].replace("@", "~")) for i, c in enumerate(chosen)), rows))
    objects = []
    for place in sorted({c[4][0] for c in chosen}):
        objects.append(str(folder / Path(place).name))
        # (without the file's start-up code, which would run ahead of main and calls what is not here)
        subprocess.run(["objcopy", "--remove-section=.init_array", "--remove-section=.rel.init_array", place, objects[-1]], check=True)
        game_tests.rename(Path(objects[-1]))
    made = folder / "test"
    done = game_tests.run(
        game_tests.LINK + ["-msse2", "-mfpmath=sse", "-O1", "-Wl,-Ttext-segment=0x20000000", "-Wl,--allow-multiple-definition",
                           "-I" + str(folder), "port/compat/console_code_test.c"] + objects +
        [game_tests.library_calls(objects, folder / "calls.s"), "-o", str(made), "-lm"])
    if done.returncode:
        sys.exit("the test does not link:\n" + done.stderr[-2000:])
    return made


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tag", required=True, help="the linked game, a folder of build/port")
    ap.add_argument("--inputs", type=int, default=20000, help="for each function (default 20,000)")
    ap.add_argument("--list", action="store_true", help="name every function")
    ap.add_argument("--show", metavar="FUNCTION",
                    help="only this one: how the console takes its arguments, and the first differences")
    args = ap.parse_args()
    game_tests.Compiler()
    built, objects = Path("build/halo2.exe"), Path("build/port") / args.tag / "obj"
    for path, maker in ((built, "tools/check.py"), (objects, "port/link.py --compiler clang --tag %s --game-opt 2" % args.tag)):
        if not path.exists():
            print("%s is not there: %s makes it" % (path, maker))
            return 2
    with open("docs/RENAMES.tsv", encoding="utf-8") as f:
        rows = [line.rstrip("\n").split("\t")[:3] for line in f][1:]
    with open("config/globals.csv", encoding="utf-8") as f:
        names = same_code.Names(rows, [(row["address"], row["name"]) for row in csv.DictReader(f)])
    console, port, chosen = Console(built, names), port_functions(objects), []
    for start in console.starts:
        name = console.name[start]
        kinds = signature(name) if "@@Y" in name else None
        taken = console.taken_off(start) if kinds and name in port else None
        plain = re.match(r"\?(\w+)@", name)
        if taken is not None and 0 < len(kinds[2]) < 8 and args.show in (None, plain.group(1)):
            chosen.append((plain.group(1), start, taken, kinds, port[name]))
    with tempfile.TemporaryDirectory(prefix="console-code-") as folder:
        test = program(console, chosen, Path(folder))
        done = game_tests.run([str(test), str(built), str(args.inputs)] + ["show"] * bool(args.show))
    if done.returncode:
        sys.exit("the test ended with %d:\n%s" % (done.returncode, (done.stdout + done.stderr)[-1000:]))
    compared = bad = 0
    print("".join(line[2:] + "\n" for line in done.stdout.splitlines() if line.startswith("# ")), end="")
    found = {line.split("\t")[0]: line.split("\t")[1:] for line in done.stdout.splitlines() if "\t" in line}
    for name in sorted(c[0] for c in chosen):
        variety, differ = map(int, found.get(name, (0, -1)))      # (one that crashed or went on for ever said nothing)
        if differ < 0 or variety < 20:
            if args.list:
                print("not compared: %s (%s)" % (name, WHY_NOT.get(differ, "made-up input leads it nowhere")))
            continue
        compared += 1
        known = KNOWN.get(name)
        if differ:
            bad += not known
            print("%s %s: %d of %d results otherwise%s" % ("known" if known else "FAIL ", name, differ, args.inputs,
                                                           ": " + known if known else ""))
        elif known:
            print("ok    %s: as on the console now, take it out of KNOWN" % name)
        elif args.list:
            print("ok    %s" % name)
    print("the console's code: %d functions compared, %d differ and should not" % (compared, bad))
    return 1 if bad or not compared else 0


if __name__ == "__main__":
    sys.exit(main())
