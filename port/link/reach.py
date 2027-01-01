#!/usr/bin/env python3
"""Find reads and writes outside a variable's bounds, even across source files.
For example, a caller passes the address of a 6-byte local to a function that
writes 8 bytes, or a cast lets a function read a global as a larger type.

The link checks this because the compiler decides what follows a short
variable. The game's own compiler may have left padding there, and so may an
unoptimized build, while the next build puts the return address or a saved
register there (port/link/docs/program.md, "An optimized game build").

Start at main. It sends each file to text_form, which compiles it to LLVM
text with its own flags. A separate File reads each version of that text.
One uses mem2reg to turn local memory operations into register operations.
The other uses a different set of passes that can unroll small loops.

Program combines the files for each version. For each pointer parameter,
Program.reach finds the range of bytes read and written at fixed offsets,
including accesses through calls. Program.rows compares those ranges with
the sizes of locals, by-value parameters and globals. A reported access
may lie on a path no caller takes.

If all files only read a global pointer, use its initial value to identify
the variable accessed through it.

What it cannot see: an offset computed at run time, any other pointer read
back from memory, calls through pointers, inline assembly, and host library
functions other than the block copies and fills the compiler knows.

With --names FILE, also compare how files pass arguments and return values
for the same function. Two files can use the same Microsoft symbol name
but disagree about a structure's layout. A caller might reserve 1 byte for
a 4-byte result or expect a register where the callee uses a pointer.

FILE lists each distinct conflicting signature or oversized declaration
of a global, together with the files that use it (see `disagreements`).

Usage: python3 port/link/reach.py [--jobs N] [--names FILE] COMMANDS
COMMANDS: a file with one JSON pair a line, [source, [the compile command,
with no -c, -o or source]]; port/link.py --reach writes it. Needs clang and
the matching version of opt. Standard output has nine tab-separated columns:
kind, access, file, function, variable, size, reached, at and calls.
Size and reached are in bytes. A negative reached is the first offset
accessed before the variable. A positive reached is one past the last
byte accessed. If both bounds are exceeded, the offset with the larger
absolute value wins. The last two columns give the access site and call chain.
"""
import argparse
import collections
import concurrent.futures
import json
import os
import re
import subprocess
import sys

# (-O2, since at -O1 clang disables loop unrolling by default)
IR_FLAGS = ["-O2", "-Xclang", "-disable-llvm-passes", "-fno-discard-value-names", "-gline-tables-only",
            "-S", "-emit-llvm", "-o", "-"]
INSTCOMBINE = "instcombine<no-verify-fixpoint>"
PASSES = (
    "function(mem2reg)",
    "function(sroa,early-cse,%s,simplifycfg,loop-simplify,lcssa,loop(loop-rotate),%s,simplifycfg,"
    "loop-simplify,lcssa,loop(indvars,loop-unroll-full),sroa,early-cse,%s,simplifycfg)" % ((INSTCOMBINE,) * 3),
)
MAX_POINTERS = 16       # a pointer that may be more places than this is left alone
NAME = r'(?:"(?:[^"\\]|\\.)*"|[-\w$.]+)'


# ------------------------------------------------------------ types

def align_up(size, alignment):
    """Round a byte count up to the next multiple of alignment, keeping exact multiples."""
    return (size + alignment - 1) // alignment * alignment


class Types:
    """The sizes and alignments of a module's types, from its text."""

    def __init__(self, layout, named):
        self.named = named          # name -> its definition's text
        self.cache = {}
        self.align = {"i1": 1, "i8": 1, "i16": 2, "i32": 4, "i64": 4, "float": 4, "double": 4,
                      "x86_fp80": 4, "ptr": 4, "half": 2}
        m = re.search(r"(?:^|-)i64:(\d+)", layout)
        if m:
            self.align["i64"] = self.align["double"] = int(m.group(1)) // 8
        m = re.search(r"(?:^|-)f64:(\d+)", layout)
        if m:
            self.align["double"] = int(m.group(1)) // 8
        m = re.search(r"(?:^|-)f80:(\d+)", layout)
        if m:
            self.align["x86_fp80"] = int(m.group(1)) // 8

    @staticmethod
    def end_of_type(text, at=0):
        """The end of the type that starts at `at`."""
        depth, i = 0, at
        if text.startswith("%", at):
            return re.compile("%" + NAME).match(text, at).end()
        while i < len(text):
            c = text[i]
            if c in "[{<(":
                depth += 1
            elif c in "]}>)":
                depth -= 1
                if depth == 0:
                    return i + 1
            elif depth == 0 and c in ", ":
                return i
            i += 1
        return i

    def parts(self, body):
        """The member types of a struct body."""
        out, i = [], 0
        while i < len(body):
            if body[i] in " ,":
                i += 1
                continue
            j = self.end_of_type(body, i)
            out.append(body[i:j])
            i = j
        return out

    def lay_out_struct(self, body, packed):
        """Lay out members in order, including padding between members and at the end."""
        offset, struct_alignment, members = 0, 1, []
        for member in self.parts(body):
            member_layout = self.info(member)
            if not member_layout:
                return None
            member_alignment = 1 if packed else member_layout[1]
            offset = align_up(offset, member_alignment)
            members.append((offset, member))
            offset += member_layout[0]
            struct_alignment = max(struct_alignment, member_alignment)
        return align_up(offset, struct_alignment), struct_alignment, ("struct", members)

    def lay_out_sequence(self, element, count, is_vector):
        """Lay out an array, which is aligned as its elements are, or a vector, which is aligned to its whole size.
        Return None if the element's size is unknown."""
        element_layout = self.info(element)
        if not element_layout:
            return None
        stride, alignment, _ = element_layout
        size = stride * count
        return size, size if is_vector else alignment, ("array", element, stride)

    def info(self, t):
        """Return (size, alignment, form) for type t, or None if its size is unknown.
        Size and alignment are in bytes. Size includes padding, so it gives the
        distance between successive elements of an array of this type.
        The form is ("array", element, stride) for arrays and vectors,
        ("struct", [(offset, type)]) for structs, and None for scalar types."""
        t = t.strip()
        if t in self.cache:
            return self.cache[t]
        self.cache[t] = None
        layout = None
        if t.startswith("%"):
            body = self.named.get(t[1:])
            layout = self.info(body) if body else None
        elif t.startswith("<{") or t.startswith("{"):
            packed = t.startswith("<")
            layout = self.lay_out_struct(t[2:-2] if packed else t[1:-1], packed)
        elif t.startswith("["):
            match = re.match(r"\[(\d+) x ", t)
            layout = self.lay_out_sequence(t[match.end():-1], int(match.group(1)), is_vector=False)
        elif t.startswith("<"):
            match = re.match(r"<(\d+) x ", t)      # (a vector of no fixed length has no known size)
            if match:
                layout = self.lay_out_sequence(t[match.end():-1], int(match.group(1)), is_vector=True)
        elif t in self.align:
            size = {"i1": 1, "i8": 1, "i16": 2, "half": 2, "i32": 4, "float": 4, "ptr": 4, "i64": 8, "double": 8}.get(t)
            if t == "x86_fp80":
                size = align_up(10, self.align[t])
            layout = (size, self.align[t], None)
        else:
            m = re.match(r"i(\d+)$", t)
            if m:
                size = (int(m.group(1)) + 7) // 8
                alignment = min(4, 1 << max(0, size - 1).bit_length())
                layout = (align_up(size, alignment), alignment, None)
        self.cache[t] = layout
        return layout

    def size(self, t):
        layout = self.info(t)
        return layout[0] if layout else None

    def offset(self, t, indices):
        """The byte offset of a getelementptr's fixed indices, or None."""
        layout = self.info(t)
        if not layout:
            return None
        size, _, form = layout
        total = indices[0] * size
        for index in indices[1:]:
            if not form:
                return None
            if form[0] == "array":
                _, element, stride = form
                total += index * stride
            else:
                _, members = form
                if not 0 <= index < len(members):
                    return None
                member_offset, element = members[index]
                total += member_offset
            layout = self.info(element)
            if not layout:
                return None
            _, _, form = layout
        return total


# ------------------------------------------------------------ one file

DEFINE = re.compile(r"define (.*?)@(%s)\((.*)\)(.*)\{$" % NAME)
GLOBAL = re.compile(r"@(%s) = (.*)$" % NAME)
TYPE = re.compile(r"%%(%s) = type (.*)$" % NAME)
RESULT = re.compile(r"  %%(%s) = (.*)$" % NAME)
LOCATION = re.compile(r"!(\d+) = (?:distinct )?!DILocation\(line: (\d+)(?:, .*?scope: !(\d+))?")
DEBUG_FILE = re.compile(r'!(\d+) = (?:distinct )?!DIFile\(filename: "([^"]*)", directory: "([^"]*)"')
SCOPE = re.compile(r"!(\d+) = (?:distinct )?!DI(?:Subprogram|LexicalBlock|LexicalBlockFile)\(")
CALL = re.compile(r"(?:tail |musttail |notail )?(?:call|invoke) (.*?)@(%s)\((.*)\)" % NAME)
# Use the byte count for LLVM's block operations and port_memcpy_forward
# in port/compat/string.h. This avoids counting its word and byte loops separately.
BLOCK = re.compile(r"llvm\.mem(cpy|move|set)\.|\?port_mem(cpy)_forward@@")
BYVAL_TYPE = re.compile(r"\bbyval\((.*?)\)(?: |$)")
NAMED = re.compile("@(%s)" % NAME)
READ_POINTER = re.compile("load (?:volatile )?ptr, ptr @(%s)(?:,|$)" % NAME)
READ_GLOBAL = re.compile("load [^@]*, ptr @(%s)(?:,|$)" % NAME)
STEP = re.compile(r"getelementptr (?:(?:inbounds|nuw|nusw) )*")       # the words say that the sum does not wrap round
KIND = re.compile(r"(.*?)\b(global|constant) (.*)$")


def unquote(n):
    if n.startswith('"'):
        n = n[1:-1]
    return n[3:] if n.startswith("\\01") else n


def split_args(text):
    out, depth, start, quoted = [], 0, 0, False
    for i, c in enumerate(text):
        if c == '"':
            quoted = not quoted
        elif quoted:
            continue
        elif c in "([{<":
            depth += 1
        elif c in ")]}>":
            depth -= 1
        elif c == "," and depth == 0:
            out.append(text[start:i].strip())
            start = i + 1
    if text[start:].strip():
        out.append(text[start:].strip())
    return out


def read_locations(lines, source):
    """Map debug locations to file:line. A block can inherit its file from the enclosing scope."""
    files, scopes, locations = {}, {}, []
    for line in lines:
        if not line.startswith("!"):
            continue
        if match := LOCATION.match(line):
            locations.append(match.groups())
        elif match := DEBUG_FILE.match(line):
            number, name, directory = match.groups()
            if name:
                path = os.path.join(directory, name)
                files[number] = path if os.path.isabs(source) else os.path.relpath(path)
        elif match := SCOPE.match(line):
            parent = re.search(r"\bfile: !(\d+)", line) or re.search(r"\bscope: !(\d+)", line)
            if parent:
                scopes[match.group(1)] = parent.group(1)
    places = {}
    for number, line, scope in locations:
        while scope in scopes:
            scope = scopes[scope]
        places[number] = "%s:%s" % (files.get(scope, source), line)
    return places


def read_types(lines):
    """Read an LLVM module's named types and target layout for size and alignment calculations."""
    named, layout = {}, ""
    for line in lines:
        if line.startswith("%"):
            match = TYPE.match(line)
            if match:
                named[match.group(1)] = match.group(2)
        elif line.startswith("target datalayout"):
            layout = line.split('"')[1]
    return Types(layout, named)


Global = collections.namedtuple("Global", "name internal defined value size")


def read_global(line, types):
    """Read a global declaration or definition. Keep the original spelling of its name and typed value."""
    match = GLOBAL.match(line)
    kind = KIND.match(match.group(2)) if match else None
    if not kind:
        return None
    linkage, _, value = kind.groups()
    internal = bool(re.search(r"\b(internal|private)\b", linkage))
    defined = not re.search(r"\b(external|extern_weak)\b", linkage)
    size = types.size(value[:types.end_of_type(value)])
    return Global(match.group(1), internal, defined, value, size)


# The base of a pointer identifies the storage to which its offset is relative.
LOCAL_BASE = "a"       # a local variable or a parameter copied into the function
PARAMETER_BASE = "p"   # a pointer passed by the caller
GLOBAL_BASE = "g"      # the address of a global
LOADED_POINTER = "s"   # the value read from a global pointer


class Function:
    """Collect a function's variables, pointer values, accesses and calls.
    variables maps names to (kind, size in bytes). values maps names to possible (base, byte offset) pairs.
    A base pairs one of the four kinds above with the variable's name, or with the argument index for PARAMETER_BASE.
    accesses lists (base, first offset, offset past the last byte, "read" or "write", place in the source).
    calls lists (base, byte offset, called function, argument index, place in the source)."""

    def __init__(self, variables, values):
        self.variables, self.values, self.accesses, self.calls = variables, values, [], []


class File:
    """What one file's text form says: its variables, and each function's
    accesses at fixed offsets and its calls with pointers to them."""

    def __init__(self, source, text):
        self.source = source
        lines = text.split("\n")
        self.types = read_types(lines)
        self.locations = read_locations(lines, source)
        self.globals = {}           # name -> (size, linkage word)
        self.functions = {}         # name -> (internal, variables, accesses, calls)
        self.starts = {}            # a global that is one pointer -> its start value: ((base, offset),)
        self.loose = set()          # globals named in another way than to read them: these may change
        body, head = None, None
        for line in lines:
            if body is not None:
                if line == "}":
                    self.function(head, body)
                    body = None
                else:
                    body.append(line)
            elif line.startswith("define "):
                head = DEFINE.match(re.sub(r" !dbg !\d+", "", line))
                body = [] if head else None
            elif line.startswith("@"):
                self.variable(line)

    def variable(self, line):
        variable = read_global(line, self.types)
        if not variable or not variable.defined:
            return
        name = unquote(variable.name)
        if variable.size is not None:
            self.globals[name] = (variable.size, "internal" if variable.internal else "shared")
        self.loose.update(unquote(n) for n in NAMED.findall(variable.value))
        if variable.value.startswith("ptr "):
            held = self.pointer(split_args(variable.value)[0][4:], {})
            if held:
                self.starts[name] = held

    def where(self, line):
        m = re.search(r"!dbg !(\d+)", line)
        return self.locations.get(m.group(1), self.source + ":?") if m else self.source

    def pointer(self, text, values):
        """The (base, offset) pairs an operand may be."""
        text = text.strip()
        if text.startswith("%"):
            return values.get(text[1:], ())
        if text.startswith("@"):
            m = re.match("@(%s)$" % NAME, text)
            return (((GLOBAL_BASE, unquote(m.group(1))), 0),) if m else ()
        m = re.match(STEP.pattern + r"\((.*)\)$", text)
        return self.step(split_args(m.group(1)), values) if m else ()

    def step(self, parts, values):
        """Given getelementptr operands [type, "ptr base", "i32 index", ...],
        return possible (base, byte offset) pairs, or () if the offset or base is unknown."""
        base = self.pointer(parts[1].split(" ", 1)[1], values)
        if not base:
            return ()
        indices = []
        for p in parts[2:]:
            m = re.match(r"i\d+ (-?\d+)$", p)
            if not m:
                return ()
            indices.append(int(m.group(1)))
        off = self.types.offset(parts[0], indices)
        return tuple((b, o + off) for b, o in base) if off is not None else ()

    def function(self, head, body):
        internal = bool(re.search(r"\b(internal|private)\b", head.group(1)))
        function = Function(*self.parameters(split_args(head.group(3))))
        for line in body:
            m = RESULT.match(line)
            result, op = (m.group(1), m.group(2)) if m else (None, line.strip())
            if op.startswith("alloca "):
                self.local(op[len("alloca "):], result, function)
            else:
                self.instruction(re.sub(r", !.*$", "", op), result, line, function)
        self.functions[unquote(head.group(2))] = (internal, function.variables, function.accesses, function.calls)

    def parameters(self, args):
        """Return (variables, values). Sized by-value parameters are locals in variables.
        values tracks their addresses and the other pointer parameters."""
        variables, values = {}, {}
        for i, a in enumerate(args):
            m = re.match(r"ptr\b(.*) %%(%s)$" % NAME, a)
            if not m:
                continue
            by_value = BYVAL_TYPE.search(m.group(1))
            if not by_value:
                values[m.group(2)] = (((PARAMETER_BASE, i), 0),)
                continue
            size = self.types.size(by_value.group(1))
            if size is not None:
                variables[m.group(2)] = ("parameter", size)
                values[m.group(2)] = (((LOCAL_BASE, m.group(2)), 0),)
        return variables, values

    def local(self, text, result, function):
        """An alloca: a variable of the function's own."""
        text = text[len("inalloca "):] if text.startswith("inalloca ") else text
        end = self.types.end_of_type(text)
        size, count = self.types.size(text[:end]), re.match(r", i32 (\S+?)(?:,|$)", text[end:])
        if count and size is not None:
            size = size * int(count.group(1)) if count.group(1).isdigit() else None
        if size is not None:
            function.variables[result] = ("local", size)
            function.values[result] = (((LOCAL_BASE, result), 0),)

    def instruction(self, op, result, line, function):
        read = READ_POINTER.match(op)
        if read:
            function.values[result] = (((LOADED_POINTER, unquote(read.group(1))), 0),)
        elif "@" in op and not READ_GLOBAL.match(op):
            self.loose.update(unquote(n) for n in NAMED.findall(op))

        def touch(operand, size, access):
            if size:
                for base, off in self.pointer(operand, function.values):
                    function.accesses.append((base, off, off + size, access, self.where(line)))

        if op.startswith("getelementptr "):
            function.values[result] = self.step(split_args(STEP.sub("", op, count=1)), function.values)
        elif op.startswith("phi ptr "):
            function.values[result] = self.any_of(re.findall(r"\[ (.*?), %%%s \]" % NAME, op), function.values)
        elif op.startswith("select "):
            parts = split_args(op)
            if len(parts) == 3 and parts[1].startswith("ptr "):
                function.values[result] = self.any_of([parts[1][4:], parts[2][4:]], function.values)
        elif op.startswith(("load ", "store ")):
            kind, text = re.match(r"(load|store) (?:atomic )?(?:volatile )?(.*)$", op).groups()
            end = self.types.end_of_type(text)
            place = split_args(text[end + 1:])[0] if kind == "load" else split_args(text[end:])[1]
            touch(place.split(" ", 1)[1], self.bytes_of(text[:end]), "read" if kind == "load" else "write")
        elif "call " in op or op.startswith("invoke "):
            m = CALL.match(op)
            if m:
                self.call(unquote(m.group(2)), split_args(m.group(3)), function.values, touch, function.calls, line)

    def any_of(self, operands, values):
        """Return the distinct addresses we can find for this pointer.
        An operand whose address is unknown contributes nothing. Keep the
        addresses from the other operands. Return an empty tuple if there
        are more than MAX_POINTERS distinct addresses."""
        found = set().union(*[self.pointer(operand, values) for operand in operands])
        return tuple(found) if len(found) <= MAX_POINTERS else ()

    def bytes_of(self, t):
        """Count the bytes touched, excluding alignment padding after an integer or x87 long double."""
        if t.startswith("i") and t[1:].isdigit():
            return (int(t[1:]) + 7) // 8
        return 10 if t == "x86_fp80" else self.types.size(t)

    @staticmethod
    def operand(arg):
        """An argument's value, without its type and attributes."""
        at = arg.find("getelementptr")
        return arg[at:] if at >= 0 else arg.rsplit(" ", 1)[1]

    def call(self, callee, args, values, touch, calls, line):
        block = BLOCK.match(callee)
        if block:
            n = re.match(r"i\d+ (?:inreg )?(?:noundef )?(\d+)$", args[2])
            if n:
                touch(self.operand(args[0]), int(n.group(1)), "write")
                if block.group(1) != "set":
                    touch(self.operand(args[1]), int(n.group(1)), "read")
            return
        if callee.startswith("llvm."):
            return
        for i, a in enumerate(args):
            if not a.startswith("ptr"):
                continue
            by_value = BYVAL_TYPE.search(a)
            operand = self.operand(a)
            if by_value:
                touch(operand, self.types.size(by_value.group(1)), "read")
                continue
            for base, off in self.pointer(operand, values):
                calls.append((base, off, callee, i, self.where(line)))


# ------------------------------------------------------------ what a name means to each file

SHARED = re.compile(r"(declare|define) (.*?)@(%s)\((.*)$" % NAME)
BY_VALUE = re.compile(r"\b(byval|sret|inalloca)\(")
PASSED = re.compile(r"(?:void|ptr|half|float|double|x86_fp80|i\d+|signext|zeroext|inreg|\.\.\.|x86_\w+cc|[\[{<%].*)$")
UNTOLD = ("void", ())       # what clang writes for a function whose types the file leaves incomplete
IN_REGISTERS = re.compile(r"(?:signext |zeroext )?(?:ptr|i\d+)$")


def passed(text, types):
    """How a parameter or a result is passed: its type with the words that
    count (signext, zeroext, inreg, the calling convention), or for one passed
    in memory the way and its size ("sret 4", "byval 12")."""
    m = BY_VALUE.search(text)
    if m:
        t = text[m.end():]
        size = types.size(t[:types.end_of_type(t)] if t[0] in "%[{<" else re.match(r"\w*", t).group(0))
        return "%s %s" % (m.group(1), size)
    words, depth, start = [], 0, 0
    for i, c in enumerate(text + " "):
        depth += (c in "[{<(") - (c in "]}>)")
        if c == " " and depth == 0:
            words.append(text[start:i])
            start = i + 1
    words = [w for w in words if PASSED.match(w)]
    # (a value's own name follows its type: "ptr %this")
    typed = [i for i, w in enumerate(words) if not re.match(r"signext|zeroext|inreg|x86_\w+cc", w)][:1]
    return " ".join(w for i, w in enumerate(words) if not w.startswith("%") or i in typed)


def closed(text):
    """The text up to the parenthesis that closes the one before it."""
    depth, quoted = 1, False
    for i, c in enumerate(text):
        if c == '"':
            quoted = not quoted
        elif not quoted:
            depth += (c == "(") - (c == ")")
            if depth == 0:
                return text[:i]
    return text


def shared_names(text):
    """What one file's text form says of the names other files see:
    ({function: (whether it is defined here, (its result, its parameters))},
    {global: (whether it is defined here, its size)})."""
    lines = text.split("\n")
    types = read_types(lines)
    heads, globs = [], []
    for line in lines:
        if line.startswith(("declare ", "define ")):
            heads.append(line)
        elif line.startswith("@"):
            globs.append(line)
    functions, variables = {}, {}
    for line in heads:
        m = SHARED.match(line)
        if not m or re.search(r"\b(internal|private)\b", m.group(2)) or m.group(3).startswith("llvm."):
            continue
        functions[unquote(m.group(3))] = (m.group(1) == "define", (
            passed(m.group(2).strip(), types), tuple(passed(a, types) for a in split_args(closed(m.group(4))))))
    for line in globs:
        variable = read_global(line, types)
        if not variable or variable.internal or variable.name.startswith("llvm."):
            continue
        if variable.size:
            variables[unquote(variable.name)] = (variable.defined, variable.size)
    return functions, variables


def stack_bytes(signature):
    """Estimate stack bytes and list the arguments marked inreg.
    Count all other arguments as stack arguments regardless of the calling convention."""
    total, registers = 0, []
    for p in signature[1]:
        if "inreg" in p.split():
            registers.append(p)
            continue
        m = re.match(r"(?:byval|inalloca) (\d+)$", p)
        n = int(m.group(1)) if m else {"double": 8, "i64": 8, "x86_fp80": 12}.get(p.split(" ")[-1], 4)
        total += align_up(n, 4)
    return total, registers


def same_call(name, defined, other):
    """Can a caller using other call a function with signature defined?
    Accept UNTOLD for Microsoft names. Allow ignored pointer and integer results.
    If either signature uses inalloca, compare total stack bytes and register
    arguments. One file may construct an argument on the stack where another
    copies it by value."""
    if defined == other or (name.startswith("?") and UNTOLD in (defined, other)):
        return True
    a, b = defined[0].split(" "), other[0].split(" ")
    result = [" ".join(w for w in x if not w.endswith("cc")) for x in (a, b)]
    if [w for w in a if w.endswith("cc")] != [w for w in b if w.endswith("cc")]:
        return False
    if result[0] != result[1] and not (result[1] == "void" and IN_REGISTERS.match(result[0])):
        return False
    if any(p.startswith("inalloca") for x in (defined, other) for p in x[1]):
        return stack_bytes(defined) == stack_bytes(other)
    return defined[1] == other[1]


def disagreements(files):
    """Return the conflicting function signatures and oversized declarations of globals.
    Pass (source, shared_names result) pairs in link order.

    Compare each function signature with the first definition. If no file
    defines the function, use the first declaration instead.
    Report a global only when a declaration is larger than the first definition.
    A smaller declaration can describe the first part of the variable.
    The check for duplicate definitions reports them in duplicates.tsv.

    Each row gives the kind of conflict, the name, the reference file,
    its signature or size, the conflicting signature or size, and the list
    of files that use the conflicting one."""
    first_function, global_definition = {}, {}
    for source, (functions, variables) in files:
        for name, (defined, signature) in functions.items():
            if defined:
                first_function.setdefault(name, (source, signature))
        for name, (defined, size) in variables.items():
            if defined:
                global_definition.setdefault(name, (source, size))

    others, rows = {}, []
    for source, (functions, variables) in files:
        for name, (_, signature) in functions.items():
            # With no definition in any file, compare against the first declaration.
            _, reference = first_function.setdefault(name, (source, signature))
            if not same_call(name, reference, signature):
                others.setdefault(("signature", name, signature), []).append(source)
        for name, (defined, size) in variables.items():
            if not defined and name in global_definition and size > global_definition[name][1]:
                others.setdefault(("global", name, size), []).append(source)

    def format_signature_or_size(value):
        if isinstance(value, int):
            return "%d bytes" % value
        result, parameters = value
        return "%s (%s)" % (result, ", ".join(parameters))

    for (kind, name, conflicting_value), sources in others.items():
        source, reference = first_function[name] if kind == "signature" else global_definition[name]
        rows.append((kind, name, source, format_signature_or_size(reference),
                     format_signature_or_size(conflicting_value), sources))
    return sorted(rows)


def text_form(job):
    """Compile one source file and analyze both versions of its LLVM text.
    Return (source, forms, "", names). Each entry in forms holds the globals,
    functions, starts and loose names of one File, in PASSES order.
    names is the result of shared_names on the compiler's original text,
    or None if the caller does not request names.
    If the compiler or opt fails, return (source, None, an error, None)."""
    source, command, opt, names = job
    p = subprocess.run(command + IR_FLAGS + [source], capture_output=True)
    if p.returncode:
        return source, None, p.stderr.decode("utf-8", "replace").strip()[:300], None
    out = []
    for passes in PASSES:
        q = subprocess.run([opt, "-S", "-passes=" + passes, "-o", "-", "-"], input=p.stdout, capture_output=True)
        if q.returncode:
            return source, None, q.stderr.decode("utf-8", "replace").strip()[:300], None
        f = File(source, q.stdout.decode("utf-8", "replace"))
        out.append((f.globals, f.functions, f.starts, f.loose))
    # (read from the input to the passes above, which drop and add words of a declaration)
    return source, out, "", shared_names(p.stdout.decode("utf-8", "replace")) if names else None


# ------------------------------------------------------------ the whole program

def keep_farthest(rows, key, row):
    """Keep the first row with the largest absolute offset for this key."""
    if key in rows:
        _, reached, _, _ = row
        _, previous, _, _ = rows[key]
        if abs(reached) <= abs(previous):
            return
    rows[key] = row


class Program:
    """Every file's functions together: how far each parameter's fixed
    offsets reach, through the calls, one answer each for reads and writes.
    forms lists (source, (globals, functions, starts, loose)) with these four fields of each File.

    shared maps a function's name to (source, accesses, calls) of its first definition.
    own holds the same for functions private to a file, by (source, name).
    sizes maps a shared global's name to (size, source) of its largest definition.
    own_sizes maps (source, name) of a private global to its size.
    held has the pointers that keep their start value. It maps (source, name), with None as the
    source of a shared pointer, to (source, the (base, offset) pairs the pointer starts with)."""

    def __init__(self, forms):
        self.shared, self.own, self.sizes, self.own_sizes = {}, {}, {}, {}
        loose, self.held = set(), {}
        for source, (globs, functions, starts, named) in forms:
            own = set(n for n, (_, linkage) in globs.items() if linkage == "internal")
            loose.update((source if n in own else None, n) for n in named)
            for n, held in starts.items():
                self.held[(source if n in own else None, n)] = (source, held)
            for n, (size, linkage) in globs.items():
                if linkage == "internal":
                    self.own_sizes[(source, n)] = size
                elif size > self.sizes.get(n, (-1, ""))[0]:
                    self.sizes[n] = (size, source)
            for n, (internal, _, accesses, calls) in functions.items():
                if internal:
                    self.own[(source, n)] = (source, accesses, calls)
                else:
                    self.shared.setdefault(n, (source, accesses, calls))
        # the pointers that keep their start value: no file does more with their name than read it
        self.held = dict((k, v) for k, v in self.held.items() if k not in loose)
        self.memo = {}

    def find(self, source, name):
        """Return the key and definition, preferring a private one, or (None, None) if absent."""
        key = (source, name)
        if key in self.own:
            return key, self.own[key]
        if name in self.shared:
            return (None, name), self.shared[name]
        return None, None

    def reach(self, source, name, index):
        """Return the byte ranges reached through one pointer parameter.
        Each key, "read" or "write", maps to a pair of (offset, where, calls)
        tuples. The first offset is the lowest byte accessed. The second is
        one past the highest byte accessed. Both are relative to the pointer.
        A missing function or a call back to a parameter still being checked
        contributes no ranges."""
        key, definition = self.find(source, name)
        if not definition:
            return {}
        if (key, index) in self.memo:
            return self.memo[(key, index)]
        self.memo[(key, index)] = {}        # a call cycle adds nothing on its way round
        defined_in, accesses, calls = definition
        ranges = self.gather(defined_in, accesses, calls, (PARAMETER_BASE, index))
        self.memo[(key, index)] = ranges
        return ranges

    def gather(self, source, accesses, calls, base):
        """Find the lowest start and highest exclusive end for reads and writes relative to base.
        Add each argument's offset to the callee's bounds and keep the call chain for each bound."""
        ranges = {}

        def add(access, first, last):
            a, b = ranges.get(access, (first, last))
            ranges[access] = (min(a, first, key=lambda x: x[0]), max(b, last, key=lambda x: x[0]))

        for b, off, end, access, where in accesses:
            if b == base:
                add(access, (off, where, ()), (end, where, ()))
        for b, off, callee, index, where in calls:
            if b != base:
                continue
            for access, (first, last) in self.reach(source, callee, index).items():
                step = ((callee, where),)
                add(access, (first[0] + off, first[1], step + first[2]), (last[0] + off, last[1], step + last[2]))
        return ranges

    def global_size(self, source, name):
        """Return size and file, preferring a private global, or (None, "") if absent."""
        if (source, name) in self.own_sizes:
            return self.own_sizes[source, name], source
        return self.sizes.get(name, (None, ""))

    def rows(self, forms):
        """Collect the worst out-of-bounds access of each kind for each variable and function.
        Return a dictionary. Its keys are (kind of variable, "read" or "write", file that holds the
        variable, function, variable). Its values are (size, reached, place of the access, calls).
        reached is a negative offset before the variable or the offset past the last byte accessed.
        calls lists (called function, place of the call) pairs from the function to the access."""
        out = {}
        for source, (_, functions, _, _) in forms:
            for n, (_, variables, accesses, calls) in functions.items():
                for variable, (kind, size) in variables.items():
                    ranges = self.gather(source, accesses, calls, (LOCAL_BASE, variable))
                    self.judge(out, kind, source, n, variable, size, ranges)
                bases = [use[0] for use in accesses + calls]
                for base in {b for b in bases if b[0] == GLOBAL_BASE}:
                    _, name = base
                    size, home = self.global_size(source, name)
                    if size is not None:
                        ranges = self.gather(source, accesses, calls, base)
                        self.judge(out, "global", home, n, name, size, ranges)
                for base in {b for b in bases if b[0] == LOADED_POINTER}:
                    self.through(out, source, n, accesses, calls, base)
        return out

    def through(self, out, source, n, accesses, calls, base):
        """Judges what function n reaches through the global pointer of base,
        when that pointer keeps its start value."""
        at, held = self.held.get((source, base[1])) or self.held.get((None, base[1])) or (None, ())
        for (_, g), start in held:
            size, home = self.global_size(at, g)
            if size is not None:
                reached = self.gather(source, accesses, calls, base)
                moved = {
                    access: tuple((offset + start, where, steps) for offset, where, steps in bounds)
                    for access, bounds in reached.items()
                }
                self.judge(out, "global", home, n, g, size, moved)

    @staticmethod
    def judge(out, kind, home, function, variable, size, ranges):
        """Keep the out-of-bounds offset of greatest magnitude separately for reads and writes."""
        for access, (first, last) in ranges.items():
            key = (kind, access, home, function, variable)
            if first[0] < 0:
                keep_farthest(out, key, (size, *first))
            if last[0] > size:
                keep_farthest(out, key, (size, *last))


def main():
    ap = argparse.ArgumentParser(description="Find variables reached outside their bounds through their address.")
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--names", metavar="FILE", help="write the names the files disagree about to FILE")
    ap.add_argument("commands")
    args = ap.parse_args()
    sys.setrecursionlimit(20000)
    with open(args.commands) as commands:
        work = [json.loads(line) for line in commands if line.strip()]
    opt = {}
    for _, command in work:
        if command[0] not in opt:
            p = subprocess.run([command[0], "-print-prog-name=opt"], capture_output=True, text=True)
            opt[command[0]] = p.stdout.strip() or "opt"
    forms, failed, shared = [], [], []
    with concurrent.futures.ProcessPoolExecutor(max(1, args.jobs)) as ex:
        for source, parts, error, names in ex.map(
                text_form, [(s, c, opt[c[0]], bool(args.names)) for s, c in work], chunksize=4):
            if parts is None:
                failed.append((source, error))
            else:
                forms.append((source, parts))
                shared.append((source, names))
    if args.names:
        function_counts = collections.Counter(n for _, (functions, _) in shared for n in functions)
        global_counts = collections.Counter(n for _, (_, variables) in shared for n in variables)
        with open(args.names, "w") as f:
            f.write("%d functions and %d globals named by two or more of %d files\n" % (
                sum(n > 1 for n in function_counts.values()),
                sum(n > 1 for n in global_counts.values()), len(shared)))
            for row in disagreements(shared):
                f.write("\t".join(row[:5] + (", ".join(row[5]),)) + "\n")
    rows, variable_count, named = {}, 0, set()
    for i in range(len(PASSES)):
        form = [(s, parts[i]) for s, parts in forms]
        program = Program(form)
        if i == 0:
            print("%d pointers that keep their start value" % len(program.held), file=sys.stderr)
            variable_count = sum(len(variables) for _, (_, functions, _, _) in form
                                 for _, variables, _, _ in functions.values())
            named = {(source if linkage == "internal" else "", name)
                     for source, (globs, _, _, _) in form for name, (_, linkage) in globs.items()}
        for key, row in program.rows(form).items():
            keep_farthest(rows, key, row)
    print("kind\taccess\tfile\tfunction\tvariable\tsize\treached\tat\tcalls")
    for (kind, access, home, function, variable), (size, reached_to, where, steps) in sorted(rows.items()):
        calls = " <- ".join("%s (called at %s)" % s for s in reversed(steps))
        print("\t".join((kind, access, home, function, variable, str(size), str(reached_to), where, calls or "its own code")))
    print("%d files read, %d not; %d locals and by-value parameters, %d globals; %d rows" % (
        len(forms), len(failed), variable_count, len(named), len(rows)), file=sys.stderr)
    for source, error in failed[:20]:
        print("not read: %s: %s" % (source, error), file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
