#!/usr/bin/env python3
"""port/compat/not_x86/arm64.py: the game's code as 64-bit ARM code whose pointers have 32 bits.

    python3 port/probe.py --compiler clang --target arm64-32 --objects      # calls this for every file
    python3 port/compat/not_x86/arm64.py FILE.ll [--opt 2] [-o FILE.o]       # one file of clang's intermediate form

The game's records and map files hold addresses of 4 bytes, so its code has to keep them, and a phone of today runs
64-bit programs only. Both go together: an address below 4 GB fits in 4 bytes, and the processor's 64-bit registers take
it with zeros above. So the game's objects are 64-bit code that keeps an address in 4 bytes wherever it lies in memory,
and everything they can point to has to fit in one 4 GB window, at zero on Linux and higher on macOS.

clang has no such target for Linux, so an object takes four steps:

1. clang writes its intermediate form for 32-bit ARM with Microsoft's layout (port/probe.py's target "arm"): sizes,
   offsets and pointers of 4 bytes are settled there.
2. This program gives that form the new processor's name and layout and changes the five things that the two processors
   do in different ways (convert, below).
3. opt and llc, LLVM's own optimiser and code writer, make assembly text of it. clang itself refuses the layout, though
   the code writer behind it has it.
4. clang makes an ordinary 64-bit object of the text. Straight from llc it would be an object of the 32-bit kind
   (ELFCLASS32), which lld does not link. The text says ".word NAME" for an address in 4 bytes, and a 64-bit object has a
   relocation for that too (R_AARCH64_ABS32), which the linker refuses if the address does not fit.

What a 64-bit C function and a function of the game see of each other is in docs/arm64.md."""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

TRIPLE = "aarch64-unknown-linux-gnu_ilp32"
LAYOUT = "e-m:e-p:32:32-i8:8:32-i16:16:32-i64:64-i128:128-n32:64-S128"
# what port/probe.py's ARM_ELF_FLAGS are for the 32-bit objects: no second name for a variable that the link may move into
# another file's record, and a loop's plain flag read again each time
OPT_FLAGS = ["-enable-load-in-loop-pre=false"]
LLC_FLAGS = ["-relocation-model=static", "-aarch64-enable-global-merge=false"]
OBJECT = ["clang", "--target=aarch64-linux-gnu", "-c", "-x", "assembler"]

NAME = r'(?:"[^"]*"|[-\w$.]+)'
ATOMIC_LOAD = re.compile(r"^(\s*)(%s = )load atomic volatile (.*?) acquire, (align \d+.*)$" % ("%" + NAME), re.M)
ATOMIC_STORE = re.compile(r"^(\s*)store atomic volatile (.*?) release, (align \d+.*)$", re.M)
FUNCTION = re.compile(r"^define [^\n]*\{\n.*?^\}\n", re.M | re.S)
VARIADIC_CALL = re.compile(r"^(\s*(?:%s = )?)(?:tail |notail )?(call [^\n]*?)\((?:([^()]*), )?\.\.\.\) ([@%%]%s)\((.*)\)([^()]*)$"
                           % ("%" + NAME, NAME), re.M)
VARIADIC_DECLARED = re.compile(r"^(declare [^\n]*?)(@%s)\((.*?)(?:, )?\.\.\.\)" % NAME, re.M)
VARIADIC_C = re.compile(r"^(?:define|declare) [^@\n]*@([-\w$.]+)\([^\n]*\.\.\.\)", re.M)
SIZES = {"i32": (4, 4), "ptr": (4, 4), "i64": (8, 8), "double": (8, 8)}
# what begins the name of a C function of any number of values: it takes the values' address (see variadic)
OUTSIDE = "port_values_"


def split_values(text):
    """the values of a call, split at the commas that stand outside brackets and names"""
    parts, depth, quoted, start = [], 0, False, 0
    for at, c in enumerate(text):
        if c == '"':
            quoted = not quoted
        elif quoted:
            continue
        elif c in "([{<":
            depth += 1
        elif c in ")]}>":
            depth -= 1
        elif c == "," and depth == 0:
            parts.append(text[start:at].strip())
            start = at + 1
    return parts + [text[start:].strip()] if text.strip() else []


def values_type(value):
    """Return one variadic argument's type, size in bytes, alignment in bytes and value.
    Strip the argument attributes from the value."""
    m = re.match(r"(\[\d+ x i(?:32|64)\]|\w+) (.*)$", value)
    kind, rest = m.groups()
    array = re.match(r"\[(\d+) x i(32|64)\]", kind)
    if array:
        each = int(array.group(2)) // 8
        size, alignment = int(array.group(1)) * each, each
    elif kind in SIZES:
        size, alignment = SIZES[kind]
    else:
        raise ValueError("a value of type %s in a variadic call" % kind)
    value = re.sub(r"^(?:(?:noundef|nonnull|zeroext|signext|align \d+|dereferenceable(?:_or_null)?\(\d+\)) )*", "", rest)
    return kind, size, alignment, value


def variadic(function):
    """Rewrites variadic definitions and calls to pass the extra arguments through one final pointer.
    Native 64-bit ARM passes arguments in registers and uses a five-field argument list. The game's 32-bit
    code already reads through one pointer, so the caller packs the arguments in its own frame in that layout.
    Words take 4 bytes. Doubles and 64-bit integers take 8 bytes at multiples of 8. Both sides use this
    convention, including the port's C functions with the OUTSIDE prefix."""
    if "musttail call" in function:
        # a table's stand-in for a member function: it hands all registers on as they came
        return function
    head, body = function.split("\n", 1)
    if re.search(r"\.\.\.\)", head):
        head = re.sub(r"(, )?\.\.\.\)", lambda m: (m.group(1) or "") + "ptr noundef %port.values)", head, count=1)
        body = re.sub(r"call void @llvm\.va_start(?:\.p0)?\(ptr ([^)]*)\)[^\n]*", r"store ptr %port.values, ptr \1, align 4", body)
        body = re.sub(r"^\s*call void @llvm\.va_end(?:\.p0)?\([^\n]*\n", "", body, flags=re.M)
    allocations = []

    def call(m):
        result, begin, fixed, name, values, end = m.groups()
        fixed = split_values(fixed or "")
        values = split_values(values)
        area = "%%port.values.%d" % len(allocations)
        lines, offset = [], 0
        for number, value in enumerate(values[len(fixed):]):
            kind, size, alignment, argument_value = values_type(value)
            offset = (offset + alignment - 1) & -alignment
            lines.append("  %s.%d = getelementptr i8, ptr %s, i32 %d" % (area, number, area, offset))
            lines.append("  store %s %s, ptr %s.%d, align %d" % (kind, argument_value, area, number, alignment))
            offset += size
        allocations.append("  %s = alloca [%d x i64], align 8\n" % (area, max(1, (offset + 7) // 8)))
        return "\n".join(lines + ["%s(%s) %s(%s)%s" % (
            result + begin, ", ".join(fixed + ["ptr"]), name,
            ", ".join(values[:len(fixed)] + ["ptr noundef " + area]), end)])

    body = VARIADIC_CALL.sub(call, body)
    label = re.match(r"%s:[^\n]*\n" % NAME, body)       # the first block's, where clang keeps the names
    start = label.end() if label else 0
    return head + "\n" + body[:start] + "".join(allocations) + body[start:]


def convert(code, numbers=lambda code: code):
    """Convert clang's 32-bit ARM intermediate form to 64-bit ARM code with 32-bit pointers.
    Return the rewritten text after passing it through numbers. port/probe.py supplies
    that function to apply the console's rounding rules and pc_numbers.

    1. Set the new processor and data layout. Remove the 32-bit ARM calling convention.
       Mark symbols as local to the program (dso_local) so LLVM can use their addresses directly.
       Otherwise LLVM reads them from the global offset table, whose entries are 8 bytes in a 64-bit program.
       Optional symbols can still use the table. make_object adjusts those loads.
    2. A volatile access that keeps its place (-fms-volatile) becomes a plain access and a fence. The processor's own
       instructions for it (ldar, stlr) stop the program at an address that is not a multiple of the value's size, and
       the game keeps such values at such addresses.
    3. Variable arguments (variadic, above).
    4. A record returned through a hidden pointer keeps that pointer first, as on an x86 and on 32-bit ARM.
       64-bit ARM has a register of its own for that pointer (x8), and the game has calls that name the hidden pointer
       as an ordinary argument, as an x86 lets them.
    5. A narrow value, a bool or a short, arrives with nothing said about the register's other bits, as 64-bit C code
       hands it over. So the side that receives one widens it itself; the side that hands it over still does too."""
    for pattern, line in ((r'^target triple = ".*"$', 'target triple = "%s"' % TRIPLE),
                          (r'^target datalayout = ".*"$', 'target datalayout = "%s"' % LAYOUT)):
        code, count = re.subn(pattern, lambda m: line, code, count=1, flags=re.M)
        if count != 1:
            raise ValueError("clang's intermediate form has no line %s" % pattern)
    code = re.sub(r' "(?:target-features|target-cpu|tune-cpu)"="[^"]*"', "", code)
    code = re.sub(r"\barm_aapcs_vfpcc ", "", code)
    code = re.sub(r"^(@%s = (?:external |linkonce_odr |weak_odr |extern_weak )?)(?=(?:unnamed_addr |local_unnamed_addr )?"
                  r"(?:global|constant) )(?!dso_local )" % NAME, r"\1dso_local ", code, flags=re.M)
    code = re.sub(r"^(?:define|declare) (?![^@]*\b(?:dso_local|internal|private) )(?:linkonce_odr |weak_odr |extern_weak )?",
                  r"\g<0>dso_local ", code, flags=re.M)
    code = ATOMIC_LOAD.sub(r"\1\2load volatile \3, \4\n\1fence acquire", code)
    code = ATOMIC_STORE.sub(r"\1fence release\n\1store volatile \2, \3", code)
    code = re.sub(r"\bsret\((?:%[-\w$.]+|%\"[^\"]*\"|[^()]*)\) ", "", code)
    code = re.sub(r"^define [^\n]*", lambda m: narrow_parameters(m.group(0)), code, flags=re.M)
    # (the optimiser takes a call's result for widened when the function's declaration says so, too)
    code = re.sub(r"^declare [^@\n]*", lambda m: re.sub(r"\b(?:zeroext|signext) ", "", m.group(0)), code, flags=re.M)
    code = re.sub(r"^(\s*(?:%s = )?(?:tail |musttail |notail )?call )((?:noundef |nonnull |zeroext |signext )+)" % ("%" + NAME),
                  lambda m: m.group(1) + re.sub(r"(?:zeroext|signext) ", "", m.group(2)), code, flags=re.M)
    # C functions of any number of values get a name of their own: the host's of that name look for registers. (A table's
    # stand-in for a member function is variadic too, and nobody else sees it as one)
    names = {m.group(1) for m in VARIADIC_C.finditer(code)}
    code = FUNCTION.sub(lambda m: variadic(m.group(0)) if "..." in m.group(0) else m.group(0), code)
    code = VARIADIC_DECLARED.sub(lambda m: "%s%s(%sptr noundef)" % (
        m[1], m[2], m[3] + ", " if m[3] else ""), code)
    if names:
        code = re.sub(r"@(%s)(?![-\w$.])" % "|".join(map(re.escape, sorted(names))), r"@%s\1" % OUTSIDE, code)
    return numbers(code)


def narrow_parameters(line):
    """Remove zeroext and signext from the parameters in a function definition.
    Keep these attributes on the return type."""
    m = re.match(r"(define .*?@%s\()(.*)$" % NAME, line)
    return m.group(1) + re.sub(r"\b(?:zeroext|signext) ", "", m.group(2))


def tool(name):
    """an LLVM tool by its plain name or with the version Debian adds"""
    for found in [shutil.which(name)] + sorted(map(str, Path("/usr/lib").glob("llvm-*/bin/" + name)), reverse=True):
        if found:
            return found
    sys.exit("arm64.py: no %s found (Debian and Ubuntu: the package llvm)" % name)


# Each tuple lists the argument registers that pass a size_t to the named host functions.
# The host reads all 64 bits. The game can leave the high half of a truncated value
# in the register, even in a tail call. Moving a 32-bit register to itself clears
# the high half of its 64-bit register.
SIZE_REGISTERS = {
    (0,): b'malloc "??2@YAPAXI@Z" "??_U@YAPAXI@Z"',
    (0, 1): b"calloc",
    (1,): b"_vsnprintf _vsnwprintf",
    (1, 2): b"fread fwrite port_qsort",
    (2,): b"memcpy port_memcpy memmove memset memcmp bcmp strncpy strncmp _strnicmp port_wcsncpy port_wcsncat port_wcsncmp",
}
SIZE_MOVES = {name: b"".join(b"\tmov\tw%d, w%d\n" % (i, i) for i in registers)
              for registers, names in SIZE_REGISTERS.items() for name in names.split()}
SIZE_CALL = re.compile(rb"^\tbl?\t(" + b"|".join(map(re.escape, SIZE_MOVES)) + rb")(?=\s|$)", re.M)


def make_object(code, obj, level="2", numbers=lambda code: code, env=None, keep=None, sections=False):
    """Build the object file obj from clang's 32-bit ARM intermediate text.
    Convert the text, optimize it with opt, generate assembly with llc and assemble it with clang.
    If keep names a file, save the assembly there before running clang.
    Return the exit code and messages of the first step that fails or of the last step on success."""
    env = dict(env or os.environ, LC_ALL="C")
    text = convert(code, numbers)
    steps = [[tool("opt"), "-passes=default<O%s>" % level] + OPT_FLAGS + ["-o", "-", "-"],
             [tool("llc"), "-O" + level] + LLC_FLAGS + ["-o", "-", "-"],
             OBJECT + ["-o", str(obj), "-"]]
    # macOS keeps the low 4 GB closed, so there the pass of port/macos adds a base where memory is reached
    bias = env.get("HALO2_PORT_ARM64_BIAS")
    if bias:
        text = text.replace(LAYOUT, LAYOUT.replace("p:32:32-", "p:32:32-p272:64:64-"))
        steps[0][1:2] = ["-load-pass-plugin=" + bias, "-passes=default<O%s>,guest-bias" % level]
        # (its own last tidying of the control flow makes switch tables, whose loads would miss the pass)
        steps[1][1:1] = ["-mattr=+reserve-x18", "-aarch64-enable-atomic-cfg-tidy=false"]
    # Android keeps its shadow call stack in x18. This also applies
    # to the game's leaf functions, even though llc targets ILP32.
    if env.get("PORT_ARM64_RESERVE_X18"):
        steps[1].insert(1, "-mattr=+reserve-x18")
    if sections:
        steps[1][1:1] = ["-function-sections", "-data-sections"]
    data, messages = text.encode("utf-8", "surrogateescape"), ""
    for step in steps:
        if step is steps[-1]:
            # An optional (extern_weak) symbol may resolve to zero. Even with dso_local, LLVM reads it
            # through the global offset table. Linux uses eight-byte slots and relocations there,
            # including for addresses below 4 GB.
            if b":got_lo12:" in data:
                data = re.sub(rb"(\bldr\s+)w(\d+,\s*\[x\d+,\s*:got_lo12:)", rb"\1x\2", data)
            data = SIZE_CALL.sub(lambda m: SIZE_MOVES[m[1]] + m[0], data)
            if keep:
                Path(keep).write_bytes(data)
        done = subprocess.run(step, input=data, capture_output=True, env=env)
        messages = done.stderr.decode("utf-8", "replace")
        if done.returncode:
            return done.returncode, "%s: %s" % (Path(step[0]).name, messages)
        data = done.stdout
    return 0, messages


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file", help="clang's intermediate form of a file, as port/probe.py's target arm has it")
    ap.add_argument("--opt", default="2", choices=("0", "1", "2", "3"))
    ap.add_argument("-o", dest="obj", help="the object (FILE.o)")
    ap.add_argument("--text", help="keep the assembly text in this file")
    args = ap.parse_args()
    status, messages = make_object(Path(args.file).read_text(errors="surrogateescape"),
                                   args.obj or os.path.splitext(args.file)[0] + ".o", args.opt, keep=args.text)
    sys.stderr.write(messages)
    return status


if __name__ == "__main__":
    sys.exit(main())
