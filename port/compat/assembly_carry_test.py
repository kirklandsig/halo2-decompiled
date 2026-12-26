#!/usr/bin/env python3
"""Check that register values survive between the game's inline assembly blocks.

The game sometimes sets a register in one __asm block and reads it in the next.
Clang can insert instructions between the blocks that overwrite the register.

Find blocks in src/ and include/ that read a register before setting it. Compile the
affected files for Linux and Windows at -O0 and with the player's optimisation flags.
In each assembly listing, trace the register back to its last write. Report a compiler
write, a label that interrupts the search, or a missing write.

    python3 port/compat/assembly_carry_test.py          # two seconds
    python3 port/compat/assembly_carry_test.py -v       # a line for each register checked

Requires Clang. The first test checks that the search detects an overwrite in PLANT."""

import concurrent.futures
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import game_tests

ROOT = Path(__file__).resolve().parents[2]
PLANT = """int f(int *a, int b)
{
    int bit;
    __asm { bsf ecx, b }
    a[bit = b * 3] = a[b] + a[b + 1];
    __asm { mov bit, ecx }
    return bit;
}
"""

FULL = {part: whole for whole, parts in {"eax": "eax ax al ah", "ebx": "ebx bx bl bh", "ecx": "ecx cx cl ch",
                                         "edx": "edx dx dl dh", "esi": "esi si", "edi": "edi di"}.items()
        for part in parts.split()}
FULL.update({name + str(i): name + str(i) for name in ("xmm", "mm") for i in range(8)})
REGISTER = re.compile(r"\b(" + "|".join(sorted(FULL, key=len, reverse=True)) + r")\b", re.I)
# Treat the first register operand as write-only for these instructions.
# movhlps, punpcklwd and punpckhwd keep some old bits that the game shifts out or ignores.
WRITES = re.compile(r"(mov(?!s$|sb|sd$)\w*|movsd|lea|pop|cvt\w+|r?sqrt\w+|rcp\w+|bs[fr]|set\w+|pshuf\w+|punpck[lh]wd)$")
READS = re.compile(r"(cmp|test|u?comis\w|j\w+|bt|prefetch\w*|f\w+|nop|ret|mul|div|idiv)$")


def effect(line):
    """(registers an instruction reads, registers it writes)."""
    word, _, rest = line.strip().lower().partition(" ")
    operands = [o.strip() for o in rest.split(",")] if rest else []
    found = [{FULL[name] for name in REGISTER.findall(o)} for o in operands]
    if word == "call":
        return set(), {"eax", "ecx", "edx"} | {"xmm%d" % i for i in range(8)}
    # Ignore a push that saves a register for a later pop.
    if word in ("rdtsc", "cdq", "push"):
        return ({"eax"} if word == "cdq" else set()), (
            {"eax", "edx"} if word == "rdtsc" else {"edx"} if word == "cdq" else set())
    reads, writes = set().union(*found[1:]) if found else set(), set()
    if found and ("[" in operands[0] or READS.match(word)):
        reads |= found[0]
    elif found:
        writes |= found[0]
        # With identical operands, these instructions produce a result independent of the old value.
        same = len(operands) == 2 and operands[0] == operands[1] and re.match(r"(p?xor\w*|sub\w*|pcmpeq\w)$", word)
        reads = set() if same else reads if WRITES.match(word) else reads | found[0]
    if word in ("mul", "div", "idiv") or word == "imul" and len(operands) == 1:
        reads, writes = reads | {"eax"} | ({"edx"} if "div" in word else set()), {"eax", "edx"}
    return reads, writes


def unset(lines):
    """The registers a block reads before it has set them."""
    done, need = set(), []
    for line in lines:
        reads, writes = effect(line)
        need += [r for r in sorted(reads) if r not in done and r not in need]
        done |= writes
    return need


def blocks(text):
    """Return one instruction list per assembly block in the source.
    Group consecutive unbraced statements as the compiler does.
    """
    text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", text.replace("\\\n", "\n"), flags=re.S)
    got, at = [], 0
    for found in re.finditer(r"\b_?_asm\b\s*(\{([^}]*)\}|[^\n{]*)", text):
        lines = (found[2] if found[2] is not None else found[1]).replace(";", "\n").replace("__asm", "\n").split("\n")
        lines = [" ".join(l.split()) for l in lines if l.strip() and not l.strip().startswith("#")]
        if found[2] is None and got and not got[-1][1] and not text[at:found.start()].strip():
            got[-1][0].extend(lines)
        else:
            got.append((lines, found[2] is not None))
        at = found.end()
    return [lines for lines, _ in got]


def candidates():
    """The source files with a block that reads a register it has not set, or that include a header with one."""
    own, headers = set(), set()
    for path in sorted(list(ROOT.glob("src/*.cpp")) + list(ROOT.glob("include/*.h"))):
        text = path.read_text(errors="replace")
        if "_asm" in text and any(unset(b) for b in blocks(text)):
            (own if path.suffix == ".cpp" else headers).add(path)
    names = re.compile(r'#include\s*"(%s)"' % "|".join(re.escape(h.name) for h in headers)) if headers else None
    if names:
        own |= {p for p in ROOT.glob("src/*.cpp") if names.search(p.read_text(errors="replace"))}
    return sorted(str(p.relative_to(ROOT)) for p in own)


def judge(listing):
    """Trace each register read before its first write in an inline assembly block.
    Return (function, register, problem, block text) for each check.
    The problem is None if the last write comes from an earlier assembly block.
    """
    # before holds (inside inline assembly, instruction or label) in function order.
    got, function, before, block = [], "", [], None
    for line in listing.split("\n"):
        text = " ".join(line.split())
        if text in ("#APP", "# InlineAsm Start"):
            block = []
        elif text in ("#NO_APP", "# InlineAsm End"):
            for register in unset(block):
                # Exclude the compiler's frame pointer and registers taken as function arguments at entry.
                frame = register == "esi" and any(t == "mov esi, esp" for _, t in before)
                if frame or not before:
                    continue
                wrong = "nothing sets it"
                for of_block, instruction in reversed(before):
                    if instruction.endswith(":"):
                        wrong = "another way through the function leads in between"
                        break
                    if register in effect(instruction)[1]:
                        wrong = None if of_block else "the compiler writes it in between: " + instruction
                        break
                got.append((function, register, wrong, "; ".join(block)))
            before += [(True, l) for l in block]
            block = None
        elif not text or text[0] == "#":
            continue
        elif block is not None:
            block.append(text.split("#")[0].strip())
        elif text.split("#")[0].strip().endswith(":"):
            text = text.split("#")[0].strip()
            if text.startswith((".L", "LBB")):
                before.append((False, text))
            else:
                function, before = text.strip('":'), []
        elif text[0] != ".":
            before.append((False, text.split("#")[0].strip()))
    return got


def main():
    compiler = game_tests.Compiler()
    systems = (("Linux", None), ("Windows", "--target=i686-pc-windows-msvc"))
    uncompiled = failed = total = 0
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(6) as pool:
        def compiled(source, target, flags):
            command = [target if target and c.startswith("--target=") else c for c in compiler.command(source, folder)]
            return subprocess.run(command[:-1] + flags +
                                  ["-S", "-mllvm", "-x86-asm-syntax=intel", "-o", "-", command[-1]],
                                  capture_output=True, text=True, errors="replace")
        plant = Path(folder) / "plant.cpp"
        plant.write_text(PLANT)
        if not any(wrong for _, _, wrong, _ in judge(compiled(str(plant), None, compiler.levels["-O2"]).stdout)):
            print("FAIL the check itself: it does not see a register that the compiler writes")
            return 1
        runs = [(source, system, level, pool.submit(compiled, source, target, flags)) for source in candidates()
                for system, target in systems for level, flags in compiler.levels.items()]
        for source, system, level, run in runs:
            done = run.result()
            if done.returncode:
                uncompiled += 1
                print("FAIL %s, %s, %s: does not compile\n%s" % (source, system, level, done.stderr[-1000:]))
                continue
            for function, register, wrong, block in judge(done.stdout):
                total += 1
                failed += bool(wrong)
                if wrong or "-v" in sys.argv[1:]:
                    print("%s %s, %s, %s, %s: %s: %s" %
                          ("FAIL" if wrong else "ok  ", source, system, level, function.split("@@")[0],
                           register, wrong or "arrives as it was left"))
    print("registers that an assembly block takes over from the one before: %d of %d arrive as they were left, counted in "
          "each build%s" % (total - failed, total, "; %d builds do not compile" % uncompiled if uncompiled else ""))
    return 1 if failed or uncompiled or not total else 0


if __name__ == "__main__":
    sys.exit(main())
