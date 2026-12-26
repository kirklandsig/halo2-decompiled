#!/usr/bin/env python3
"""Runs the game's assembly blocks beside their C++ replacements
(port/compat/x86_in_c.h) on 32-bit x86 and compares answers bit for bit.
The sampled tests accept two NaNs as equal.

Read assembly blocks from the game source and their replacements from
port/compat/not_x86/source.py. Match blocks by instruction sequence so a
renamed variable still matches. Give both forms the local names expected
by the wrappers in x86_in_c_test_blocks.h.

Every entry in source.py's CALLS must have a test in BLOCKS or a reason
for its omission in ELSEWHERE.

A second program compares the portable vector operations in
port/compat/not_x86/emmintrin.h with x86 instructions.

    python3 port/compat/x86_in_c_test.py [--inputs N] [--every] [--arm]

--inputs: how many trials each test group gets (default 1000000).
--every: test all 2^32 float bit patterns for the five single-input operations
in the optimised x86 build. This takes several minutes on six threads.
--arm: also run both programs for 32-bit ARM and compare the checksums of
their portable results with the x86 checksums.

Needs clang and a 32-bit C library. No game data is required.
--arm also needs lld and an ARM C library. On other processors it uses qemu-arm."""

import argparse
import collections
import concurrent.futures
import importlib.util
import platform
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
OUT = ROOT / "build" / "port" / "x86-in-c"
TEST = "port/compat/x86_in_c_test.cpp"
VECTORS = "port/compat/vectors_test.c"

# Each wrapper maps to a CALLS name, its zero-based occurrence among entries
# with that name, and the wrapper's local names for $1, $2 and so on.
BLOCKS = {
    "real_to_long": ("round", 0, "value result"),
    "real_truncate": ("truncate", 0, "value"),
    "floor_to_long": ("floor", 0, "value zero"),
    "first_bit": ("lowest_bit", 0, "mask result"),
    "first_bit_or_none": ("lowest_bit_or_none", 0, "mask result"),
    "highest_bit": ("highest_bit", 0, "value result"),
    "inverse_sqrt": ("inverse_root", 0, "value result"),
    "reciprocal": ("inverse", 0, "value result"),
    "pack_alpha": ("pack_alpha", 0, "alpha scale pixel"),
    "pack_color3f": ("pack_color3", 0, "color scale pixel"),
    "pack_alpha3f": ("pack_alpha_and_color3", 0, "color alpha scale pixel"),
    "pack_color4f": ("pack_color4", 0, "color scale b g r a pixel"),
    "pixel32": ("color_between", 0, "first second zero t scale rounding"),
    "checksum": ("checksum", 0, "seed count buffer no_seed done next"),
    "dot9": ("dot_product9", 0, "a b result"),
    "squared_distance": ("distance_squared", 0, "result a b"),
    "points": ("transform_points", 0, "matrix count done source destination again"),
    "product": ("transform_product", 0, "a b result"),
    "to_matrix": ("rotation_to_matrix", 0, "rotation matrix epsilon big one done sign"),
    "between": ("rotation_between", 0, "a b t result"),
    "load": ("rotation_load", 0, "packed result"),
    "load_macro": ("rotation_load_macro", 0, "packed result"),
    "blend_macro": ("rotation_blend_macro", 0, "a b result t0 t1"),
    "shorter": ("rotation_blend_shorter", 0, "destination source fraction sign"),
    "multiply": ("rotation_product", 0, "a b sign result"),
}
# the lines that are not tried here, and why
ELSEWHERE = {
    ("breakpoint", 0): "stops the program",
    ("write_back", 0): "nothing to do on another processor",
    ("time_stamp", 0): "port/runtime/time_stamp_test.cpp",
    ("time_stamp", 1): "port/runtime/time_stamp_test.cpp",
    ("time_stamp", 2): "port/runtime/time_stamp_test.cpp",
    ("scale", 0): "a product in plain C",
    ("inverse", 1): "port/compat/reciprocal_test.py: the block is the port's own macro",
}


# a program for 32-bit ARM Linux, as the port's own C files are built for it (port/compat/not_x86/README.md)
ARM_CC = ["--target=arm-linux-gnueabihf", "-fuse-ld=lld", "-mfpu=vfpv3", "-fsigned-char"]
ARM_ROOT = "/usr/arm-linux-gnueabihf"


def arm_run():
    """The words in front of an ARM program: none on an ARM PC, the emulator with the ARM C library on another."""
    if platform.machine().startswith(("arm", "aarch64")):
        return []
    emulator = shutil.which("qemu-arm") or shutil.which("qemu-arm-static")
    if not emulator or not Path(ARM_ROOT, "lib", "libc.so.6").exists():
        sys.exit("--arm: needs qemu-arm and the ARM C library in %s (Debian and Ubuntu: qemu-user, libc6-dev-armhf-cross, "
                 "libstdc++-13-dev-armhf-cross)" % ARM_ROOT)
    return [emulator, "-L", ARM_ROOT]


def source_program():
    spec = importlib.util.spec_from_file_location("not_x86_source", ROOT / "port" / "compat" / "not_x86" / "source.py")
    source = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(source)
    return source


def lines_of_calls(source):
    """Index (block, replacement) pairs by (name, occurrence).
    Check that BLOCKS and ELSEWHERE together cover exactly the entries in CALLS.
    """
    lines, count = {}, collections.Counter()
    for word, block, call in source.CALLS:
        lines[word, count[word]] = block, call
        count[word] += 1
    known = {row[:2] for row in BLOCKS.values()} | set(ELSEWHERE)
    wrong = ["port/compat/not_x86/source.py has a line \"%s\" (number %d of that name) in CALLS that this test does not try. "
             "Add it to BLOCKS, or to ELSEWHERE with the reason" % (word, i + 1) for word, i in lines if (word, i) not in known]
    wrong += ["this test tries the line \"%s\" (number %d of that name) of CALLS, and port/compat/not_x86/source.py has no such "
              "line any more" % (word, i + 1) for word, i in sorted(known) if (word, i) not in lines]
    if wrong:
        sys.exit("\n".join(wrong))
    return lines


def source_blocks(source):
    """Find the first occurrence of each numbered assembly block.
    Store its path, file text without comments, block text, instructions and operand names.
    """
    found = {}
    for path in sorted([*ROOT.glob("src/**/*.cpp"), *ROOT.glob("src/**/*.h"), *ROOT.glob("include/**/*.h")]):
        code = source.without_comments(path.read_text(errors="surrogateescape"))
        for start, end, instructions in source.blocks(code):
            block, names = source.numbered(instructions)
            found.setdefault(block, (path.relative_to(ROOT).as_posix(), code, code[start:end], instructions, names))
    return found


def names_do_not_matter(source, found):
    """Check that source.py recognizes highest_bit after an operand rename but rejects a changed instruction.
    Return any failures to update the call or report an unknown block.
    """
    file, _, text, instructions, names = found[next(block for word, block, _ in source.CALLS if word == "highest_bit")]
    whole, faults = (ROOT / file).read_text(errors="surrogateescape"), []
    renamed = source.OPERAND.sub(lambda m: "other_" + m.group(0) if m.group(0) in names else m.group(0), whole)
    try:
        if "other_" + names[0] not in source.changed(file, renamed):
            faults.append("a renamed variable is not in the call")
    except source.Unknown as unknown:
        faults.append("a renamed variable is an error: %s" % unknown)
    try:
        source.changed(file, whole.replace(instructions[0], instructions[0].replace("bsr", "bsf")))
        faults.append("a block with another instruction is no error")
    except source.Unknown as unknown:
        if "no call is known for the assembly block here" not in str(unknown):
            faults.append("a block with another instruction is not told in plain words: %s" % unknown)
    return faults


def block_text(source, found, names):
    """Return the assembly with the wrapper's operand names and the macro definitions it needs."""
    file, code, text, instructions, source_names = found
    renames = dict(zip(source_names, names))
    lines = [line if line.lstrip().startswith("#") else
             source.OPERAND.sub(lambda m: renames.get(m.group(0), m.group(0)), line)
             for line in re.sub(r"\\[ \t]*$", "", text, flags=re.M).split("\n")]
    before = []
    for macro in sorted({m.group(0) for m in (re.match(r"[A-Z]\w*", line) for line in instructions) if m}):
        if macro.startswith("PORT_"):
            continue
        choice = re.search(r"^#if[^\n]*\n(?:#define %s\b[^\n]*\n|#else[^\n]*\n)+#endif" % macro, code, re.M)
        if not choice:
            sys.exit("%s: a block has the macro %s for an instruction, and its definition (an #if with two #define lines) "
                     "is not where this test looks for it, in the same file" % (file, macro))
        before.append("#undef %s\n%s\n" % (macro, choice.group(0)))
    return "/* %s */\n%s%s\n" % (file, "".join(before), "\n".join(lines))


def write_blocks(source, found):
    """for x86_in_c_test_blocks.h: a file with each block of BLOCKS, and one with the call that stands for it"""
    lines = lines_of_calls(source)
    for name, (word, which, names) in BLOCKS.items():
        (block, call), names = lines[word, which], names.split()
        if block not in found:
            sys.exit("the game's source has no block \"%s\" (%s) any more: its instructions have changed, or the block is gone. "
                     "Correct its line in port/compat/not_x86/source.py's CALLS" % (block, word))
        source_names = found[block][4]
        if source_names and len(source_names) != len(names):
            sys.exit("BLOCKS gives \"%s\" %d names, and its block has %d" % (name, len(names), len(source_names)))
        (OUT / (name + ".inc")).write_text(block_text(source, found[block], names))
        (OUT / (name + ".call")).write_text(source.with_names(call, names) + "\n")


def build_and_run(kind, level, processor, inputs, every, arm):
    """Build and run the bodies or vectors test. Return (exit code, ordinary output lines, checksum lines)."""
    program = OUT / ("%s-%s-O%s" % (kind, processor, level))
    cmd = ["clang++", "-std=gnu++11", "-fms-extensions", "-fms-compatibility", "-fno-strict-aliasing", "-fwrapv",
           "-U__OPTIMIZE__", "-iquote", str(OUT), TEST, "-lpthread"] if kind == "bodies" else \
        ["clang", "-std=gnu99", "-frounding-math", VECTORS]
    cmd += ["-O" + level, "-ffp-contract=off", "-w", "-lm", "-o", str(program)]
    cmd += ARM_CC if processor == "arm" else ["--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-mstackrealign"] + \
        (["-fasm-blocks"] if kind == "bodies" else ["-mssse3"])
    built = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    if built.returncode:
        return built.returncode, built.stderr.splitlines(), []
    more = ["sums"] if kind == "vectors" else ["every"] * (every and level == "2" and processor == "pc")
    ran = subprocess.run((arm if processor == "arm" else []) + [str(program), str(inputs)] + more, capture_output=True, text=True)
    lines = (ran.stdout + ran.stderr).splitlines()
    return ran.returncode, [x for x in lines if not x.startswith("  sum ")], [x for x in lines if x.startswith("  sum ")]


def as_the_pc(level, kind, ended):
    """Report whether the ARM run succeeded and matched the x86 checksums.
    Skip xmmintrin.h because only the x86 build runs that test.
    """
    code, lines, sums = ended[kind, level, "arm"]
    pc = [x for x in ended[kind, level, "pc"][2] if x.split()[1] != "xmmintrin.h"]
    other = [x for x, y in zip(sums, pc) if x != y]
    good = code == 0 and pc and len(sums) == len(pc) and not other
    print("-O%s on ARM: %s" % (level, "%d of %d sums are the PC's (%s)" % (len(pc), len(pc), kind) if good else
                               "FAILED (status %d, %d sums of %d)" % (code, len(sums), len(pc))))
    if not good:
        print("\n".join(lines[:30] + other))
    return good


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--inputs", type=int, default=1000000)
    ap.add_argument("--every", action="store_true")
    ap.add_argument("--arm", action="store_true")
    args = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    source = source_program()
    found = source_blocks(source)
    write_blocks(source, found)
    arm = arm_run() if args.arm else None

    faults = names_do_not_matter(source, found)
    print("names in the source: %s" % ("; ".join(faults) or "may change, an instruction may not"))
    failed = bool(faults)
    names = {"bodies": "every body answers as its block", "vectors": "every vector call as its instruction"}
    jobs = [(kind, level, processor) for kind in names for level in ("0", "2") for processor in ["pc"] + ["arm"] * args.arm]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        ended = dict(zip(jobs, pool.map(lambda job: build_and_run(*job, args.inputs, args.every, arm), jobs)))
    for (kind, level, processor), (code, lines, _) in ended.items():
        if processor == "arm":
            failed |= not as_the_pc(level, kind, ended)
            continue
        print("-O%s: %s" % (level, names[kind] if code == 0 else "FAILED (status %d)" % code))
        print("\n".join(lines))
        failed |= code != 0
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
