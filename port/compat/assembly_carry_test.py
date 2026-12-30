#!/usr/bin/env python3
"""Check that register values survive between the game's inline assembly blocks.

The game sometimes sets a register in one __asm block and reads it in the next.
Clang can insert instructions between the blocks that overwrite the register.

Find blocks in src/ and include/ that read a register before setting it. Compile the
affected files for Linux and Windows at -O0 and with the player's optimization flags.
In each assembly listing, trace the register back to its last write. Report a compiler
write, a label that interrupts the search, or a missing write.

    python3 port/compat/assembly_carry_test.py          # two seconds
    python3 port/compat/assembly_carry_test.py -v       # a line for each register checked

Requires clang. The search is first tried on PLANT, where it has to report a problem. The exit status is 1 if it does
not, if a file does not compile, if a register does not arrive or if there is none to check."""

import concurrent.futures
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import game_tests

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402

FILES_AT_ONCE = 6
ERROR_LETTERS = 1000        # how much of the end of a compiler's errors is printed

# The first block leaves its answer in ecx for the second. At -O2 clang uses ecx for the sum in the line between them, so the
# second block reads that sum.
PLANT = """int f(int *a, int b)
{
    int bit;
    __asm { bsf ecx, b }
    a[bit = b * 3] = a[b] + a[b + 1];
    __asm { mov bit, ecx }
    return bit;
}
"""

# The name of each register's part, with the name of the whole register
WHOLE = {part: whole for whole, parts in {"eax": "eax ax al ah", "ebx": "ebx bx bl bh", "ecx": "ecx cx cl ch",
                                          "edx": "edx dx dl dh", "esi": "esi si", "edi": "edi di"}.items()
         for part in parts.split()}
WHOLE.update({name + str(i): name + str(i) for name in ("xmm", "mm") for i in range(8)})
REGISTER = re.compile(r"\b(" + "|".join(sorted(WHOLE, key=len, reverse=True)) + r")\b", re.I)
# A called function may leave anything in these.
LOST_IN_A_CALL = {"eax", "ecx", "edx"} | {"xmm%d" % i for i in range(8)}
# Treat the first register operand as write-only for these instructions.
# movhlps, punpcklwd and punpckhwd keep some old bits that the game shifts out or ignores.
WRITES = re.compile(r"(mov(?!s$|sb|sd$)\w*|movsd|lea|pop|cvt\w+|r?sqrt\w+|rcp\w+|bs[fr]|set\w+|pshuf\w+|punpck[lh]wd)$")
# These read the registers that they name. What multiplication and division write besides is added at the end of effect().
READS = re.compile(r"(cmp|test|u?comis\w|j\w+|bt|prefetch\w*|f\w+|nop|ret|mul|div|idiv)$")


def effect(line):
    """Return the sets of registers that one instruction reads and writes, as the search treats them.
    Count a partial register as its whole register, and leave pushes out."""
    word, _, rest = line.strip().lower().partition(" ")
    operands = [operand.strip() for operand in rest.split(",")] if rest else []
    found = [{WHOLE[name] for name in REGISTER.findall(operand)} for operand in operands]
    if word == "call":
        return set(), set(LOST_IN_A_CALL)
    if word == "rdtsc":
        return set(), {"eax", "edx"}
    if word == "cdq":
        return {"eax"}, {"edx"}
    # Treat every push as a register save and ignore it.
    # The search does not check for a matching pop.
    if word == "push":
        return set(), set()
    reads, writes = set().union(*found[1:]), set()
    if found and ("[" in operands[0] or READS.match(word)):
        reads |= found[0]
    elif found:
        writes |= found[0]
        # Treat these instructions as independent of the old value when both operands are the same.
        # This assumes that a float subtracted from itself gives zero. A NaN or infinity breaks that assumption.
        same = len(operands) == 2 and operands[0] == operands[1] and re.match(r"(p?xor\w*|sub\w*|pcmpeq\w)$", word)
        if same:
            reads.clear()
        elif not WRITES.match(word):
            reads |= found[0]
    # With one operand, these work on eax, or on edx and eax together.
    if word in ("mul", "div", "idiv") or word == "imul" and len(operands) == 1:
        reads, writes = reads | {"eax"} | ({"edx"} if "div" in word else set()), {"eax", "edx"}
    return reads, writes


def unset(lines):
    """Return the registers a block reads before it has set them, in the order in which it needs them."""
    written, needed = set(), []
    for line in lines:
        reads, writes = effect(line)
        needed += [register for register in sorted(reads) if register not in written and register not in needed]
        written |= writes
    return needed


def blocks(text):
    """Return one instruction list per assembly block in the source.
    Group consecutive statements without braces as the compiler does.
    """
    text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", text.replace("\\\n", "\n"), flags=re.S)
    found, joins, end = [], False, 0    # joins is true if the previous block can take another unbraced statement.
    for statement in re.finditer(r"\b_?_asm\b\s*(\{([^}]*)\}|[^\n{]*)", text):
        in_braces = statement[2] is not None
        code = statement[2] if in_braces else statement[1]
        lines = [" ".join(line.split()) for line in code.replace(";", "\n").replace("__asm", "\n").split("\n")]
        lines = [line for line in lines if line and not line.startswith("#")]
        if joins and not in_braces and not text[end:statement.start()].strip():
            found[-1].extend(lines)
        else:
            found.append(lines)
        joins, end = not in_braces, statement.end()
    return found


def candidates():
    """Return the source files with a block that reads a register it has not set, or that include a header with one."""
    sources, headers = ({path: (ROOT / path).read_text(errors="replace") for path in paths}
                        for paths in (source_tree.sources(), source_tree.headers()))

    def with_one(texts):
        return [path for path, text in texts.items() if "_asm" in text and any(unset(block) for block in blocks(text))]

    chosen, names = set(with_one(sources)), [re.escape(Path(path).name) for path in with_one(headers)]
    if names:
        includes_one = re.compile(r'#include\s*"(%s)"' % "|".join(names))
        chosen |= {path for path, text in sources.items() if includes_one.search(text)}
    return [path for path in sources if path in chosen]


def functions(listing):
    """Return an assembly listing as {function: [(what, text)]}, in its order. what is "block" for an inline assembly block,
    whose text is a list of instructions, "label" for a place that a jump may lead to, and "own" for one of the compiler's
    own instructions."""
    found, rows, block = {}, [], None
    for line in listing.split("\n"):
        text = " ".join(line.split())
        if text in ("#APP", "# InlineAsm Start"):
            block = []
        elif text in ("#NO_APP", "# InlineAsm End"):
            rows.append(("block", block))
            block = None
        elif text and text[0] != "#":
            text = text.split("#")[0].strip()
            if block is not None:
                block.append(text)
            elif text.endswith(":") and not text.startswith((".L", "LBB")):
                rows = found.setdefault(text.strip('":'), [])
            elif text.endswith(":"):
                rows.append(("label", text))
            elif text[0] != ".":
                rows.append(("own", text))
    return found


def last_writer(register, before):
    """Search the rows before a block backward for the last write to a register.
    Return None if an inline assembly block wrote it last. Otherwise say in words what is wrong:
    a compiler write, a label that interrupts the search, or no write at all."""
    for what, text in reversed(before):
        if what == "label":
            return "another way through the function leads in between"
        for instruction in reversed(text if what == "block" else [text]):
            if register in effect(instruction)[1]:
                return None if what == "block" else "the compiler writes it in between: " + instruction
    return "nothing sets it"


def judge(listing):
    """Check each register that an assembly block reads before setting it.
    Return (function, register, problem) for each check. A problem of None means the value survived.
    Skip a block if it is the first row of the function: its registers can hold the arguments,
    as in matrix4x3_concatenate. Skip esi if an earlier
    compiler instruction sets it to esp as a pointer to the local variables."""
    checks = []
    for function, rows in functions(listing).items():
        for i, (what, block) in enumerate(rows):
            if what != "block" or not i:
                continue
            before = rows[:i]
            frame = ("own", "mov esi, esp") in before
            checks += [(function, register, last_writer(register, before))
                       for register in unset(block) if not (frame and register == "esi")]
    return checks


def listing_of(compiler, folder, source, target, flags):
    """Compile a source file to an assembly listing in Intel's syntax, on standard output.
    target takes the place of the Linux target in the game's compiler command, unless it is None."""
    command = [target if target and word.startswith("--target=") else word for word in compiler.command(source, folder)]
    return subprocess.run(command[:-1] + flags + ["-S", "-mllvm", "-x86-asm-syntax=intel", "-o", "-", command[-1]],
                          capture_output=True, text=True, errors="replace")


def finds_the_planted_problem(compiler, folder):
    """Whether PLANT compiles and the search reports a problem in it. Print what is wrong otherwise."""
    plant = Path(folder) / "plant.cpp"
    plant.write_text(PLANT)
    done = listing_of(compiler, folder, str(plant), None, compiler.levels["-O2"])
    if done.returncode:
        print("FAIL the check itself: its planted file does not compile\n%s" % done.stderr[-ERROR_LETTERS:])
        return False
    if not any(wrong for _, _, wrong in judge(done.stdout)):
        print("FAIL the check itself: it does not see a register that the compiler writes")
        return False
    return True


def report(build, listing, list_all):
    """Print the registers that do not arrive in one build of a file, or every one of them if asked.
    Return the numbers of registers checked and of those that do not arrive."""
    checks = judge(listing)
    for function, register, wrong in checks:
        if wrong or list_all:
            print("%s %s, %s: %s: %s" % ("FAIL" if wrong else "ok  ", build, function.split("@@")[0], register,
                                         wrong or "arrives as it was left"))
    return len(checks), sum(bool(wrong) for _, _, wrong in checks)


def main():
    compiler, list_all = game_tests.Compiler(), "-v" in sys.argv[1:]
    systems = (("Linux", None), ("Windows", "--target=i686-pc-windows-msvc"))
    uncompiled = failed = total = 0
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(FILES_AT_ONCE) as pool:
        if not finds_the_planted_problem(compiler, folder):
            return 1
        runs = [("%s, %s, %s" % (source, system, level), pool.submit(listing_of, compiler, folder, source, target, flags))
                for source in candidates() for system, target in systems for level, flags in compiler.levels.items()]
        for build, run in runs:
            done = run.result()
            if done.returncode:
                uncompiled += 1
                print("FAIL %s: does not compile\n%s" % (build, done.stderr[-ERROR_LETTERS:]))
                continue
            checked, wrong = report(build, done.stdout, list_all)
            total, failed = total + checked, failed + wrong
    print("registers that an assembly block takes over from the one before: %d of %d arrive as they were left, counted in "
          "each build%s" % (total - failed, total, "; %d builds do not compile" % uncompiled if uncompiled else ""))
    if not total:
        print("FAIL there is no such register: the search no longer finds the game's assembly blocks")
    return 1 if failed or uncompiled or not total else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
