#!/usr/bin/env python3
"""Compare the results and memory changes of game functions on ARM and a PC.

Start at main to see how the programs share a list of functions. Program.calls builds the code that calls them.
Program.answers reads the records from same_answers.c. compare classifies the differences and writes the reports.

    python3 port/compat/not_x86/same_answers.py [--kinds arm,arm64-32] [--trials 10] [--jobs 6] [--only TEXT]
    python3 port/compat/not_x86/same_answers.py --show NAME TRIAL      # the first row with that name in every program

The game functions common to the programs that we can call with numbers and addresses get the same made-up values on
a PC and on each kind of ARM (same_answers.c says how). We compare the recorded result and the count and checksum of
the words changed in trial memory. No game data and no platform layer. A trial that crashes on both sides, times out
or leaves no record on either side counts as "no answer".

For arm64-32 the calls come from ordinary 64-bit C++ code, so each is also a call from the port's side to the game's.

The summary counts each function with at least one trial we can compare.
When its trials fall into different categories, the last category in this list wins.
  equal            every comparable result, change count and checksum agrees with the PC's
  sign of no number  all that differs is the sign or the bits of a NaN
  last places      floats differ by at most 16 steps, or double results by at most one part in a million
  division by zero  a PC stops with SIGFPE and ARM gives an answer
  made up          a difference that otherwise falls under "other" also gives a different answer or no record on the
                   second PC program. That program uses another optimization level and reverses the file order.
                   The inputs may lead it past a table's end, to an unset variable or to a bool that is neither 0 nor 1
  other            any remaining difference, including some calls that crash on one side alone. Inspect these one by one
Floats are rounded where the console does it, as in the game (../float_unit.py, console_floats.py); with --plain-floats at
each step, in every program.

All that are not equal are in build/port/same-answers/differ-KIND.tsv.

Needs what README.md beside this file names. The programs run in the emulators there, --jobs of them at once, about a
minute for each kind. The exit status is 0 when no function is in "other"."""

import argparse
import collections
import concurrent.futures
import importlib.util
import math
import os
import random
import re
import signal
import struct
import subprocess
import sys
import time
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[3]
HERE = "port/compat/not_x86"
OUT = ROOT / "build" / "port" / "same-answers"
sys.dont_write_bytecode = True
ENV = dict(os.environ, LC_ALL="C", LANG="C")
# write_answer in same_answers.c follows each header with up to KEPT changed words.
HEADER = struct.Struct("<7I")
CHANGE = struct.Struct("<3I")  # byte offset, new word, original word
KEPT = 200
FLOAT_STEP_LIMIT = 16
DOUBLE_TOLERANCE = 1e-6
ARM64_ROOT, ARM_ROOT = "/usr/aarch64-linux-gnu", "/usr/arm-linux-gnueabihf"


def cross(triple, gcc="13"):
    """clang's arguments for a program of another processor with Debian's and Ubuntu's cross libraries."""
    return ["-fuse-ld=lld", "-B/usr/lib/gcc-cross/%s/%s" % (triple, gcc), "-L/usr/lib/gcc-cross/%s/%s" % (triple, gcc),
            "-L/usr/%s/lib" % triple]


# the probe's target; the port's own C files; what a link needs more; what starts the program
PC = ("msvc-elf", ["--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-mstackrealign"], ["-fuse-ld=lld"], [])
KINDS = {
    "pc": PC,
    "pc-other": PC,
    "arm": ("arm", ["--target=arm-linux-gnueabihf", "-mfpu=vfpv3", "-fsigned-char", "-isystem", ARM_ROOT + "/include"],
            cross("arm-linux-gnueabihf"), ["qemu-arm", "-L", ARM_ROOT]),
    "arm64-32": ("arm64-32", ["--target=aarch64-linux-gnu", "-fsigned-char", "-isystem", ARM64_ROOT + "/include"],
                 cross("aarch64-linux-gnu"), ["qemu-aarch64", "-L", ARM64_ROOT]),
}


def one_processor():
    """Return a taskset command prefix that runs an emulator on one available host CPU.
    With several threads, QEMU 8.2 can let a read pass a preceding write that ARM requires it to follow.
    A thread then misses its call and about one game start in five stalls. One CPU preserves the order."""
    return ["taskset", "-c", str(random.choice(sorted(os.sched_getaffinity(0))))]


# the C functions that a call may reach: they work on their values alone. Every other one is missing in these programs
C_LIBRARY = set("""acos asin atan atan2 atoi calloc ceil ceilf cos exp exp2 fabs fabsf floor floorf fmod free log log10
malloc memchr memcmp memcpy memmove memset bcmp pow realloc sin sqrt strcat strchr strcmp strcpy strlen strncat strncmp
strncpy strpbrk strrchr strspn sqrtf strstr tan""".split())
# a function of the port's C runtime that is missing too: with a made-up name it would make a file
REACHES_OUT = {"port_fopen"}
# what the compiler itself calls, a division on 32-bit ARM for one
COMPILER = re.compile(r"__(?:aeabi_\w+|\w*(?:div|mod|mul|shl|shr|float|fix)\w*[sdt][if][34]?)$")
# a value's type in a C++ name: its letter, and how the calls spell it
TYPES = {"float": "f", "double": "d", "__int64": "l", "unsigned __int64": "l", "bool": "1", "char": "c", "signed char": "c",
         "unsigned char": "b", "short": "s", "unsigned short": "h", "wchar_t": "h", "int": "i", "unsigned int": "i",
         "long": "i", "unsigned long": "i", "void": "v"}
SPELLED = {"f": "float", "d": "double", "l": "long long", "1": "bool", "c": "signed char", "b": "unsigned char", "s": "short",
           "h": "unsigned short", "i": "int", "p": "void *", "v": "void"}
CONVENTIONS = re.compile(r"\b__(?:fastcall|cdecl|thiscall|stdcall|vectorcall)\b ?")


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def parts(text):
    """the types of a list, split at the commas outside brackets"""
    out, depth, start = [], 0, 0
    for at, c in enumerate(text):
        depth += (c in "(<") - (c in ")>")
        if c == "," and depth == 0:
            out.append(text[start:at])
            start = at + 1
    return [part.strip() for part in out + [text[start:]]]


def letter(kind):
    kind = re.sub(r"\b(?:const|volatile) ?", "", kind).strip()
    kind = re.sub(r" ?\bconst\b", "", kind).strip()
    if kind.endswith(("*", "&")) or "(__" in kind or "(*" in kind:
        return "p"
    if kind.startswith("enum "):
        return "i"
    return TYPES.get(kind)


def signature(text):
    """Return the calling convention, result code, argument codes and name from a readable C++ declaration.
    Include the object pointer for a member call. Return None for a declaration we cannot call, including
    a record passed by value, a variable argument list or more than 14 explicit arguments."""
    m = re.match(r"(?:\[thunk\]: )?(?:(public|private|protected): )?(static |virtual )?(.*?)\b__(fastcall|cdecl|thiscall|stdcall) "
                 r"(.*)$", text)
    if not m or text.startswith("[thunk]") or "`" in text:
        return None
    _, how, result, convention, rest = m.groups()
    # the values are the last list of brackets of the line
    rest = re.sub(r"\)(?: const| volatile)*$", ")", rest)
    if not rest.endswith(")"):
        return None
    depth = 0
    for at in range(len(rest) - 1, -1, -1):
        depth += (rest[at] == ")") - (rest[at] == "(")
        if depth == 0:
            break
    name, values = rest[:at], rest[at + 1:-1]
    if "(" in name or "operator new" in name or "operator delete" in name:
        return None
    member = convention == "thiscall" or (m.group(1) and (how or "").strip() != "static")
    kinds = [] if values == "void" else [letter(value) for value in parts(values)]
    result = result.strip()
    if not result:  # a constructor hands its object back; what a destructor leaves is nothing to read
        kind = "v"
        if "::" not in name:
            return None
    else:
        kind = letter(result)
    if kind is None or None in kinds or "v" in kinds or len(kinds) > 14:
        return None
    return convention, kind, ["p"] * bool(member) + kinds, name


def plain_names(names, undname):
    """{the linker's name: its plain form} of C++ names"""
    done = subprocess.run([undname], input="\n".join(names) + "\n", capture_output=True, text=True, env=ENV)
    lines = [line for line in done.stdout.split("\n") if line]
    out, at = {}, 0
    for name in names:
        while at < len(lines) and lines[at] != name:
            at += 1
        if at + 1 < len(lines) and lines[at + 1] != "error: Invalid mangled name":
            out[name] = lines[at + 1]
    return out


class Answer(NamedTuple):
    status: int
    result: tuple
    changed: int
    checksum: int
    after: dict
    before: dict

    def summary(self):
        """Return the fields compared for equality, even when only some changes were saved."""
        return self.status, self.result, self.changed, self.checksum


class Program:
    def __init__(self, kind, args, link):
        self.kind, self.args, self.link = kind, args, link
        self.target, self.cc, self.link_words, self.start = KINDS[kind]
        # clang joins a product and a sum in one instruction where the processor has it, and that rounds once
        self.cc = self.cc + ["-ffp-contract=off"]
        self.out = OUT / kind
        for name in ("objects", "answers", "empty"):
            (self.out / name).mkdir(parents=True, exist_ok=True)

    def run(self, cmd):
        done = subprocess.run([str(word) for word in cmd], cwd=ROOT, env=ENV, capture_output=True, text=True)
        if done.returncode:
            sys.exit("%s:\n%s" % (" ".join(map(str, cmd))[:300], (done.stdout + done.stderr)[-3000:]))
        return done.stdout

    def objects(self):
        """the game's objects of a probe run, made now unless --objects names one"""
        tag = self.args.objects.get(self.kind)
        if not tag:
            tag = "same-answers-" + self.kind
            print(self.run([sys.executable, "port/probe.py", "--compiler", "clang", "--target", self.target, "--objects",
                            "--opt", "1" if self.kind == "pc-other" else "2", "--tag", tag, "--jobs", self.args.jobs] +
                           ["--plain-floats"] * self.args.plain_floats).split("\n")[0])
        self.files = sorted((ROOT / "build" / "port" / tag / "obj").glob("*.o"))
        if not self.files:
            sys.exit("no objects in build/port/%s" % tag)
        if self.kind == "pc-other":
            self.files.reverse()  # other neighbors for some variables: a read past a table's end may find something else

    def names(self, pool):
        nm = self.link.tool("llvm-nm")
        self.own = self.out / "runtime.o"
        self.run(["clang"] + self.cc + ["-std=gnu99", "-O1", "-w", "-c", "port/compat/msvc_runtime.c", "-o", self.own])
        chunks = [self.files[i::16] for i in range(16)]

        def read(files):
            found = {}
            for line in self.run([nm, "-P", "-A"] + files).splitlines():
                path, rest = line.split(": ", 1)
                word = rest.split()
                found.setdefault(path, []).append((word[0], word[1]))
            return found
        self.table = {}
        for found in pool.map(read, chunks):
            self.table.update(found)
        self.runtime = {line.split()[0] for line in self.run([nm, "-P", "--defined-only", self.own]).splitlines()}
        self.table[str(self.own)] = [(name, "T") for name in self.runtime if "@" in name]
        self.defined = {name for names in self.table.values() for name, kind in names if kind in "TDBRVWC"} | self.runtime
        self.used = {name for names in self.table.values() for name, kind in names if kind == "U"}
        self.functions = sorted({name for names in self.table.values() for name, kind in names
                                 if kind in "TW" and name.startswith("?")})

    def is_missing(self, name):
        """Return true for symbols that need a stand-in, including calls that could touch real files."""
        return name in REACHES_OUT or (name not in self.defined and name not in C_LIBRARY and not COMPILER.match(name))

    def new_name(self, name):
        prefix = "missing~" if self.is_missing(name) else ""
        return prefix + name.replace("@", "~")

    def copies(self, pool):
        """Return copies of the game and runtime objects with names the linker accepts.
        Give missing symbols separate names so they stay distinct from C library symbols.
        Move the game constructors to game_starts so the test program can run them itself."""
        objcopy = self.link.tool("llvm-objcopy")

        def copy(path):
            names = self.table.get(str(path), [])
            pairs = self.out / "objects" / (path.stem + ".names")
            renames = []
            for name in sorted({n for n, _ in names}):
                renamed = self.new_name(name)
                if renamed != name:
                    renames.append("%s %s\n" % (name, renamed))
            pairs.write_text("".join(renames))
            new = self.out / "objects" / path.name
            self.run([objcopy, "--redefine-syms=%s" % pairs, "--rename-section=.init_array=game_starts",
                      "--rename-section=.ctors=game_starts", path, new])
            pairs.unlink()
            return new
        return list(pool.map(copy, self.files + [self.own]))

    def make_caller(self, number, names, signature):
        """Generate a declaration and a wrapper that reads arguments and saves results as 32-bit words."""
        how, result, kinds, _ = signature
        convention = "__" + how + " " if self.target == "msvc-elf" else ""
        spelled = ", ".join(SPELLED[k] for k in kinds) or "void"
        # console_floats.py explains why ARM functions return a float as a double.
        back = "double" if result == "f" and self.target != "msvc-elf" else SPELLED[result]
        declaration = 'extern "C" %s %sg%d(%s) __asm__("%s");' % (
            back, convention, number, spelled, self.new_name(names[self.kind]))

        at, values = 0, []
        for kind in kinds:
            if kind in "dl":
                reader = "real8" if kind == "d" else "whole8"
                values.append("%s(in + %d)" % (reader, at))
                at += 2
            else:
                word = "in[%d]" % at
                if kind == "f":
                    values.append("real4(%s)" % word)
                elif kind == "p":
                    values.append("address(%s)" % word)
                else:
                    values.append("(%s)%s" % (SPELLED[kind], word))
                at += 1

        call = "g%d(%s)" % (number, ", ".join(values))
        body = {
            "v": call + ";",
            "f": "union { float f; unsigned u; } v; v.f = (float)%s; out[0] = v.u;" % call,
            "d": "union { double d; unsigned u[2]; } v; v.d = %s; out[0] = v.u[0]; out[1] = v.u[1];" % call,
            "l": "unsigned long long v = %s; out[0] = (unsigned)v; out[1] = (unsigned)(v >> 32);" % call,
            "p": "out[0] = (unsigned)(__UINTPTR_TYPE__)%s;" % call,
        }.get(result, "out[0] = (unsigned)%s;" % call)
        wrapper = 'extern "C" void c%d(const unsigned *in, unsigned *out) { %s }' % (number, body)
        return declaration, wrapper

    def calls(self, rows, pool):
        """Build and return the object files that call the game functions and record their answers.
        Use the target's C++ compiler for the calls. Build the function table and the test driver too.
        Supply a trap for missing functions and zeroed storage for missing data."""
        cc = ["clang++"] + (["--target=i686-pc-windows-msvc-elf", "-msse2"] if self.target == "msvc-elf" else self.cc)
        size, jobs = 1500, []
        for first in range(0, len(rows), size):
            lines = []
            for number, (names, signature) in enumerate(rows[first:first + size], first):
                lines.extend(self.make_caller(number, names, signature))
            jobs.append((self.out / ("calls%d" % (first // size)), lines))
        head = """typedef __UINTPTR_TYPE__ whole;
static inline void *address(unsigned u) { return (void *)(whole)u; }
static inline float real4(unsigned u) { union { unsigned u; float f; } v; v.u = u; return v.f; }
static inline double real8(const unsigned *u) { union { unsigned u[2]; double d; } v; v.u[0] = u[0]; v.u[1] = u[1]; return v.d; }
static inline long long whole8(const unsigned *u) { return (long long)((unsigned long long)u[1] << 32 | u[0]); }
"""

        def build(job):
            path, lines = job
            path.with_suffix(".cpp").write_text(head + "\n".join(lines) + "\n")
            self.run(cc + ["-O1", "-w", "-c", path.with_suffix(".cpp"), "-o", path.with_suffix(".o")])
            return path.with_suffix(".o")
        built = list(pool.map(build, jobs))
        table = self.out / "table.c"
        table.write_text("#include <stdint.h>\nstruct row { void (*call)(const uint32_t *, uint32_t *); const char *kinds; };\n" + "".join(
            "extern void c%d(const uint32_t *, uint32_t *);\n" % n for n in range(len(rows))) +
            "const struct row rows[] = {\n" + "".join('\t{ c%d, "%s" },\n' % (n, "".join(row[1][2])) for n, row in enumerate(rows)) +
            "};\nconst int row_count = %d;\n" % len(rows))
        # what is missing: a call of it stops, a variable of that name is zeros
        lines = []
        for name in sorted(self.used):
            if not self.is_missing(name):
                continue
            data = re.match(r"\?[^@]+(?:@[^@]+)*@@[0-3]", name) or re.match(r"\?\?_[7C8R]", name)
            symbol = self.new_name(name)
            lines.append('.globl "%s"\n.set "%s", missing_%s' % (symbol, symbol, "data" if data else "code"))
        stop = {"msvc-elf": "ud2", "arm": "udf #0", "arm64-32": "brk #1"}[self.target]
        (self.out / "missing.s").write_text(".text\n.balign 16\nmissing_code: %s\n.bss\n.balign 16\nmissing_data: .zero 65536\n%s\n" % (
            stop, "\n".join(lines)))
        c = ["clang"] + self.cc + ["-std=gnu99", "-O1", "-w", "-c"]
        for source, name in ((HERE + "/same_answers.c", "caller.o"), (table, "table.o"), (self.out / "missing.s", "missing.o")):
            self.run(([w for w in c if not w.startswith("-std")] if name == "missing.o" else c) + [source, "-o", self.out / name])
            built.append(self.out / name)
        return built

    def build(self, rows, pool):
        built = self.copies(pool) + self.calls(rows, pool)
        (self.out / "objects.rsp").write_text("\n".join(map(str, built)) + "\n")
        self.program = self.out / "same-answers"
        self.run(["clang"] + [w for w in self.cc if w.startswith("--target") or w.startswith("-mfpu")] + self.link_words +
                 ["-no-pie", "-pthread", "-Wl,--image-base=0x50000000", "-Wl,-z,separate-code", "-Wl,--allow-multiple-definition",
                  "-Wl,--no-demangle", "-Wl,--error-limit=20", "@%s" % (self.out / "objects.rsp"), "-lm", "-o", self.program])

    def play(self, pool):
        """Run the trials in parallel and save each part's answers in a separate file.
    Remove the old answers first so the reader sees only this run."""
        env = dict(ENV, HALO2_PORT_RECIPROCAL="table")
        jobs = self.args.jobs

        def run_shard(shard):
            out = self.out / "answers" / ("%d" % shard)
            done = subprocess.run(["timeout", "-k", "5", "300"] + self.start + [str(self.program), str(out), str(shard), str(jobs),
                                   str(self.args.trials)], env=env, cwd=self.out / "empty", capture_output=True, text=True)
            if done.returncode:
                sys.exit("%s, part %d: status %d\n%s" % (self.kind, shard, done.returncode, done.stderr[-800:]))
            return done.stderr
        for old in (self.out / "answers").iterdir():
            old.unlink()
        began = time.monotonic()
        said = list(pool.map(run_shard, range(jobs)))[0]
        said = " ".join(line for line in said.splitlines() if "starting values" in line)
        print("%s: %s, %d s" % (self.kind, said, time.monotonic() - began), flush=True)

    def answers(self):
        """Read the answers by function number and trial, including each saved memory change."""
        answers = {}
        for part in (self.out / "answers").iterdir():
            data, at = part.read_bytes(), 0
            while at < len(data):
                row, trial, status, r0, r1, changed, checksum = HEADER.unpack_from(data, at)
                at += HEADER.size
                after, before = {}, {}
                for _ in range(min(changed, KEPT)):
                    offset, new, old = CHANGE.unpack_from(data, at)
                    at += CHANGE.size
                    after[offset] = new
                    before[offset] = old
                answers[row, trial] = Answer(status, (r0, r1), changed, checksum, after, before)
        return answers


def steps(a, b):
    """how many float steps from one to the other, or None when one is NaN, zero or below the normal range"""
    def place(u):
        return -(u & 0x7fffffff) if u >> 31 else u
    if not all(0x00800000 <= u & 0x7fffffff <= 0x7f800000 for u in (a, b)):
        return None
    return abs(place(a) - place(b))


def no_number(u):
    return (u & 0x7fffffff) > 0x7f800000


def kind_of_difference(pc, arm, result):
    """Classify a difference in the return value or the words changed by one call."""
    if pc.status != arm.status:
        return "division by zero" if pc.status == signal.SIGFPE else "other"
    if max(pc.changed, arm.changed) > KEPT:
        return "other"  # past the words written down one by one
    # A word changed on only one side kept its original value on the other.
    original = {**pc.before, **arm.before}
    values = []
    for offset, old in original.items():
        a, b = pc.after.get(offset, old), arm.after.get(offset, old)
        if a != b:
            values.append((a, b))
    kinds = set()
    if pc.result != arm.result:
        if result == "f":
            values.append((pc.result[0], arm.result[0]))
        elif result == "d":
            a, b = (struct.unpack("<d", struct.pack("<II", *side.result))[0] for side in (pc, arm))
            if math.isnan(a) and math.isnan(b):
                kinds.add("sign of no number")
            elif abs(a - b) <= DOUBLE_TOLERANCE * max(abs(a), abs(b)):
                kinds.add("last places")
            else:
                return "other"
        else:
            return "other"
    for a, b in values:
        if no_number(a) and no_number(b):
            kinds.add("sign of no number")
            continue
        distance = steps(a, b)
        if distance is None or distance > FLOAT_STEP_LIMIT:
            return "other"
        kinds.add("last places")
    return "last places" if "last places" in kinds else "sign of no number"


def compare(kinds, programs, names, trials):
    """Write the summaries and difference lists. Return 1 if any function falls under 'other'."""
    answers = {program.kind: program.answers() for program in programs}
    results = [row.split("\t")[2] for row in (OUT / "rows.tsv").read_text().splitlines()]
    bad = 0
    for kind in kinds[2:]:
        count, calls, listed = collections.Counter(), collections.Counter(), []
        order = ("equal", "sign of no number", "last places", "division by zero", "made up", "other")
        for number, key in enumerate(names):
            worst, first, any_answer = "equal", None, False
            crash = False
            for trial in range(trials):
                pc, arm, control = (answers[k].get((number, trial)) for k in ("pc", kind, "pc-other"))
                # The crash column covers even skipped trials. A missing record has no signal.
                if (pc.status if pc else 0) != (arm.status if arm else 0):
                    crash = True
                if pc is None or arm is None or signal.SIGVTALRM in (pc.status, arm.status) or (pc.status and arm.status):
                    continue
                any_answer = True
                category = "equal" if pc.summary() == arm.summary() else kind_of_difference(pc, arm, results[number])
                if category == "other" and (control is None or control.summary() != pc.summary()):
                    category = "made up"
                calls[category] += 1
                if order.index(category) > order.index(worst):
                    worst, first = category, trial
            if any_answer:
                count[worst] += 1
                if worst != "equal":
                    listed.append("%s\t%d\t%s\t%s\n" % (worst, first, key, "crash" if crash else ""))
        (OUT / ("differ-%s.tsv" % kind)).write_text("".join(sorted(listed)))
        total = sum(count.values())
        print("%s: %d of %d functions answer, %d calls: %s" % (kind, total, len(names), sum(calls.values()), ", ".join(
            "%s %d" % (word, count[word]) for word in order)))
        bad += count["other"]
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--kinds", default="arm,arm64-32", help="the kinds of ARM, with commas (arm,arm64-32)")
    ap.add_argument("--trials", type=int, default=10, help="calls of each function (10; 250 at most)")
    ap.add_argument("--jobs", type=int, default=6, help="files compiled and parts run at once (6)")
    ap.add_argument("--objects", action="append", default=[], metavar="KIND=TAG", help="the objects of a probe run that is there "
                    "already: at -O2 for pc, arm and arm64-32, at -O1 for pc-other")
    ap.add_argument("--plain-floats", action="store_true", help="every program without the console's roundings")
    ap.add_argument("--only", metavar="TEXT", help="only functions whose plain name has TEXT in it")
    ap.add_argument("--again", action="store_true", help="only compare the answers of the last run once more")
    ap.add_argument("--show", nargs=2, metavar=("NAME", "TRIAL"), help="one call in each program built last")
    args = ap.parse_args()
    args.objects = dict(pair.split("=", 1) for pair in args.objects)
    os.chdir(ROOT)
    kinds = ["pc", "pc-other"] + args.kinds.split(",")
    link = load("link_arm", HERE + "/link_arm.py")
    if args.show:
        rows = (OUT / "rows.tsv").read_text().splitlines()
        number = next((n for n, row in enumerate(rows) if row.split("\t")[0] == args.show[0]), None)
        if number is None:
            sys.exit("no such function in build/port/same-answers/rows.tsv")
        for kind in kinds:
            program = str(OUT / kind / "same-answers")
            done = subprocess.run(KINDS[kind][3] + [program, "-", "0", "1", "1", str(number), args.show[1]], capture_output=True,
                                  text=True, env=dict(ENV, HALO2_PORT_RECIPROCAL="table"), timeout=60,
                                  cwd=OUT / kind / "empty")
            print("== %s\n%s" % (kind, done.stdout), end="")
            stop = re.search(r"stopped at (\w+), called from (\w+)", done.stdout)
            if stop:
                table = sorted((int(word[2], 16), word[0]) for word in (line.split() for line in subprocess.run(
                    [link.tool("llvm-nm"), "-P", program], capture_output=True, text=True).stdout.splitlines()) if len(word) > 2)
                for place in stop.groups():
                    name = [row for row in table if row[0] <= int(place, 16)][-1:]
                    print("  %s: %s" % (place, name and "%s+%x" % (name[0][1], int(place, 16) - name[0][0]) or "?"))
        return 0
    programs = [Program(kind, args, link) for kind in kinds]
    if args.again:
        names = [row.split("\t")[1] for row in (OUT / "rows.tsv").read_text().splitlines()]
        return compare(kinds, programs, names, args.trials)
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        keys = {}
        for program in programs:
            program.objects()
            program.names(pool)
            for name, text in plain_names(program.functions, link.tool("llvm-undname")).items():
                keys.setdefault(program.kind, {})[CONVENTIONS.sub("", text)] = (name, text)
        shared = sorted(set.intersection(*(set(keys[kind]) for kind in kinds)))
        rows, names = [], []
        for key in shared:
            how = signature(keys["pc"][key][1])
            if how and (not args.only or args.only in key):
                rows.append(({kind: keys[kind][key][0] for kind in kinds}, how))
                names.append(key)
        print("%d functions that every program has; %d can be called with numbers and addresses" % (len(shared), len(rows)))
        (OUT / "rows.tsv").write_text("".join("%s\t%s\t%s\n" % (how[3], key, how[1]) for (_, how), key in zip(rows, names)))
        for program in programs:
            program.build(rows, pool)
        for program in programs:
            program.play(pool)
    return compare(kinds, programs, names, args.trials)


if __name__ == "__main__":
    sys.exit(main())
