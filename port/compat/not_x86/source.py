#!/usr/bin/env python3
"""port/compat/not_x86/source.py: the game's source as a processor that is not an x86 can compile it.

    python3 port/compat/not_x86/source.py OUT [--list]

The game's source holds some 130 blocks of x86 assembly, and it is kept as it was written. A compiler for another
processor refuses each block. So this program reads src/ and include/, puts C code in the place of each block
(mostly calls of port/compat/x86_in_c.h, which x86_in_c_test.py holds against the blocks), and writes the files
that changed to OUT. The compiler is told by OUT/overlay.yaml (clang's -ivfsoverlay) to read those in the place of the
source's own. Every #include finds them, and messages and __FILE__ name the original file.
Assembly replacements keep the original line breaks.

port/probe.py does this by itself for its ARM targets unless given --as-written.

CALLS is the first list. A block finds its call by its instructions alone, wherever it stands. Variables and labels
are numbered in the order in which they come, and the call takes them by their numbers. The source's own instruction
macros stand as MACRO. So a variable, a function or a file can be renamed or moved without changing CALLS. A block that
no line knows is an error that names its file and line: a new block, or one with another instruction, is never left out
silently. A line that no longer finds a block is an error too.

VOLATILE is the second list: members that another thread writes and that the game reads as plain memory. An x86 shows
one thread's writes to another in their order. ARM does so for a volatile member alone (with -fms-volatile, which
port/probe.py gives), so there the member is declared volatile, or read or written through a volatile pointer.

KINDS is the third: a call through a class whose declaration is not the function's, in a way that only an x86 lets
pass. It hands floats and whole numbers over on the stack alike; ARM has registers for each kind, and the function would
find other values in its own. And a function that returns a small class writes it where a hidden pointer says, which an
x86 function also returns as a number; ARM's does not. A record by value lies on the stack in an x86 whether its class
has a constructor for copies or not; on ARM the one goes as an address and the other in registers, so a caller and a
function whose classes differ in that do not understand each other.

These two lists have to name a file, and a pattern of the passage in it, with as few of its names as will do. When a
passage is not found, the error says what it was and why it matters.

--list prints every place, with what stands there instead. The exit status is 0 when all three lists match the source."""

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]

# (what it does, the block, the call). In the block and the call $1 is the first name in the block, $2 the second. A
# long block stands as its number of instructions and a checksum of them, which the errors print.
# The first word is also the name that port/compat/x86_in_c_test.py knows the line by. A float variable that a block reads
# goes to its call through x86_read (x86_in_c.h says why).
CALLS = [
    ("breakpoint", "int 3", "__debugbreak();"),
    # writes the processor's caches back for a graphics chip that reads memory by itself: nothing here to do
    ("write_back", "wbinvd", ";"),
    ("time_stamp", "rdtsc", "return x86_rdtsc();"),
    ("time_stamp", "rdtsc ; mov $1, eax", "$1 = (unsigned long)x86_rdtsc();"),
    ("time_stamp", "push ebx ; pop ebx ; rdtsc ; mov dword ptr $1, eax ; mov dword ptr $1 + 4, edx", "$1 = x86_rdtsc();"),
    # the console build's side of two functions that the port has in C already
    ("scale", "fld $1 ; fmul $2", "return (double)$1 * $2;"),
    ("round", "fld $1 ; fistp $2", "x87_fistp(&($2), x86_read($1));"),
    ("truncate", "movss xmm0, $1 ; cvttss2si eax, xmm0", "return x86_cvttss2si(x86_read($1));"),
    ("floor", "movss xmm0, $1 ; cvttss2si eax, xmm0 ; cvtsi2ss xmm1, eax ; cmpneqss xmm1, xmm0 ; cmpltss xmm0, $2 ; "
              "andps xmm0, xmm1 ; movmskps ecx, xmm0 ; sub eax, ecx", "return x86_floor(x86_read($1), x86_read($2));"),
    ("lowest_bit", "bsf ecx, $1 ; mov $2, ecx", "$2 = x86_bsf($1, 0);"),
    ("lowest_bit_or_none", "mov ecx, -1 ; bsf ecx, $1 ; mov $2, ecx", "$2 = x86_bsf($1, -1);"),
    ("highest_bit", "bsr eax, $1 ; mov $2, eax", "$2 = x86_bsr($1, $2);"),
    ("inverse_root", "PORT_RSQRTSS_XMM0_FROM($1) ; rsqrtss xmm0, $1 ; movss $2, xmm0", "x86_rsqrtss(&($2), x86_read($1));"),
    ("inverse", "rcpss xmm0, $1 ; movss $2, xmm0", "x86_rcpss(&($2), x86_read($1));"),
    ("inverse", "PORT_RCPSS_XMM0_FROM($1) ; movss $2, xmm0", "x86_rcpss(&($2), x86_read($1));"),
    ("pack_alpha", "fld $1 ; fld $2 ; fmulp st(1), st(0) ; fistp $3 ; shl $3, 24",
     "$3 = x86_pack_alpha(x86_read($1), x86_read($2));"),
    ("pack_color3", "20 instructions, 563b6552", "$3 = x86_pack_color3f((float const *)($1), x86_read($2));"),
    ("pack_alpha_and_color3", "25 instructions, becc0f46",
     "$4 = x86_pack_color3f((float const *)($1), x86_read($3)) | x86_pack_alpha(x86_read($2), x86_read($3));"),
    ("pack_color4", "25 instructions, c622f4cc", "$7 = x86_pack_color4f((float const *)($1), x86_read($2));"),
    ("color_between", "17 instructions, 0ced600b", "return x86_pixel32_interpolate(x86_read($4), $2, $1, x86_read($5));"),
    ("checksum", "30 instructions, c78040df", "return x86_checksum($3, $2);"),
    ("dot_product9", "21 instructions, bec73846", "x86_dot9(&($3), (float const *)($1), (float const *)($2));"),
    ("distance_squared", "15 instructions, ce349d60",
     "x86_distance_squared($1, (float const *)($2), (float const *)($3));"),
    ("transform_points", "39 instructions, 4c6d8c79",
     "x86_transform_points((float const *)($1), $2, (float const *)($4), (float *)($5));"
     " return (long)((unsigned char *)($5) - (unsigned char *)($4));"),
    # a function without a frame of its own, whose first two pointers come in registers: the names are its parameters'
    ("transform_product", "69 instructions, f1c6965e",
     "x86_transform_product((float const *)($1), (float const *)($2), (float *)($3)); return (long)($3);"),
    ("rotation_to_matrix", "75 instructions, 94b06308",
     "x86_orientation_to_matrix((float const *)($1), x86_read($3), x86_read($5), (float *)($2));"),
    ("rotation_between", "22 instructions, 789115c6",
     "x86_rotation_between((float const *)($1), (float const *)($2), x86_read($3), (float *)($4));"),
    ("rotation_load", "23 instructions, e80a418e", "x86_rotation_load($1, (float *)($2));"),
    ("rotation_load_macro", "22 instructions, 68238e1f", "x86_rotation_load($1, (float *)($2));"),
    ("rotation_blend_macro", "39 instructions, ef6af73f",
     "x86_rotation_blend($1, $2, x86_read($4), x86_read($5), (float *)($3));"),
    ("rotation_blend_shorter", "32 instructions, f61d2e75",
     "x86_rotation_blend_shorter((float *)($1), (float const *)($2), x86_read($3));"),
    ("rotation_product", "25 instructions, 6b541f20",
     "x86_rotation_product((float const *)($1), (float const *)($2), (float *)($4));"),
]
LONG = 10       # a block of more instructions than this stands as a checksum

# (the file, a pattern of the passage, what stands there instead, what the passage is)
VOLATILE = [
    ("src/game_time.cpp", r"^\tglobals->active = true;$", r"\t*(volatile bool *)&globals->active = true;",
     "the script thread reads the tick and scale after it sees that the level has started"),
    ("include/cache_copy_globals.h", r"^\tbool done;$", r"\tvolatile bool done;",
     "the member that says that the copy of a map has finished: the file thread sets it once the size and the bytes are there"),
    ("include/animation_cache.h", r"^\tbool done;$", r"\tvolatile bool done;",
     "the file thread has finished reading an animation"),
    ("src/geometry_cache_blocks.cpp", r"^\tbool done;$", r"\tvolatile bool done;",
     "the file thread has finished reading a geometry block"),
    ("src/texture_cache_bitmaps.cpp", r"^\tbool resident;$", r"\tvolatile bool resident;",
     "the file thread has finished reading the pixels"),
    # Keep the queue's signature, as sound_cache.cpp does. It passes the pointer straight on to the
    # worker, which takes it as volatile.
    ("src/animation_cache.cpp", r"NULL, &load->done,", r"NULL, (bool *)&load->done,", "the animation read"),
    ("src/geometry_cache_blocks.cpp", r"NULL, &cache_block->done,", r"NULL, (bool *)&cache_block->done,", "the geometry read"),
    ("src/texture_cache_bitmaps.cpp", r"NULL, &entry->resident,", r"NULL, (bool *)&entry->resident,", "the texture read"),
    ("src/sound_stream_codecs.cpp", r"if \((\w+)\[(\w+)\] != XMEDIAPACKET_STATUS_PENDING\)$",
     r"if (((volatile dword *)\1)[\2] != XMEDIAPACKET_STATUS_PENDING)",
     "the look at whether a music decoder's packet is still waiting: the sound's thread sets each when its bytes are there"),
]
KINDS = [
    ("src/havok_transform_shape_bounds.cpp", r"^(\tvirtual void \w+\(\w+ const \*\w+, )long( \w+, long \w+\) = 0;)$",
     r"\1float\2", "the bounds function of the shape under a placed one: its second argument, the tolerance, is a float in "
     "every class that has the function"),
    ("src/havok_transform_shape_bounds.cpp", r"^(\t\w+->\w+\(&\w+, )(\w+)(, \w+\);)$", r"\1*(float const *)&\2\3",
     "the call of that function, which hands the tolerance over as a whole number"),
    ("src/havok_tree_overlap.cpp", r"if \(\(\((\w+ \*)\)(\(\([^;\n]*->\w+\(\s*&(\w+), \w+, [^;\n]*\))\)->(\w+\(\)\))$",
     r"if (((\1)(\2, &\3))->\4", "the collision filter's answer: a small class, which the function writes where its first "
     "argument points, and which the source reads through the number the function returns"),
    # a record of one byte by value: two files give its class a copying constructor, and the compiler then hands over the
    # address of a copy. The files with the functions have none, and take the value itself
    ("src/havok_world_creation.cpp", r"^\s*(\w+)\(\1 const &(\w+)\) : (\w+)\(\2\.\3\) \{\}$", "",
     "the constructor for copies of the one-byte option of a physics world, which the functions that take it do not have"),
    ("src/havok_world_object_dispatch.cpp", r"^\s*(\w+)\(\1 const &(\w+)\) : (\w+)\(\2\.\3\) \{\}$", "",
     "the constructor for copies of the one-byte option of a physics world, which the functions that take it do not have"),
]

SKIPPED = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/', re.S)


def without_comments(text):
    """the text with its comments blanked, every character in its place"""
    return SKIPPED.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)) if m.group(0)[0] == "/" else m.group(0), text)


def blocks(code):
    """(start, end, [instructions]) of each run of assembly statements with nothing between them"""
    out, at, word, brace = [], 0, re.compile(r"\b_?_asm\b"), re.compile(r"\s*\{")
    while True:
        m = word.search(code, at)
        if not m:
            return out
        k = brace.match(code, m.end())
        if k:
            end = code.index("}", k.end())
            body = code[k.end():end]
            end += 1
        else:
            end = code.index("\n", m.end())
            other = word.search(code, m.end(), end)
            if other:
                end = other.start()
            body = code[m.end():end]
        lines = [" ".join(line.split()) for line in re.split(r"[\n;]|\\\n", body)]
        found = [line.rstrip("\\ ") for line in lines if line.rstrip("\\ ") and not line.startswith("#")]
        if out and not code[out[-1][1]:m.start()].strip(" \t\n\\"):
            out[-1] = (out[-1][0], end, out[-1][2] + found)
        else:
            out.append((m.start(), end, found))
        at = end


def function_around(code, at):
    """the name of the last function whose body begins before AT"""
    name = None
    for m in re.finditer(r"([~\w]+)\s*\([^;{}()]*(?:\([^()]*\)[^;{}()]*)*\)\s*(?:const\s*)?\{", code[:at]):
        if m.group(1) not in ("if", "while", "for", "switch"):
            name = m.group(1)
    return name


# what in an instruction is no name of the source's
OF_X86 = re.compile(r"(?:[dq]?word|xmmword|byte|ptr|st|e?[abcd]x|[abcd][lh]|e?[sd]i|e?[sb]p|x?mm\d)$")
OPERAND = re.compile(r"[A-Za-z_]\w*(?:\.[A-Za-z_]\w*)*|\d\w*")


def numbered(instructions):
    """(the block as CALLS has it, its names in their order). A macro of the source's own that stands for an
    instruction is MACRO. The port's (port/compat/msvc.h) keep their names"""
    names, lines = [], []

    def number(m):
        word = m.group(0)
        if OF_X86.match(word):
            return word
        if word[0].isdigit():
            return str(int(word, 0))
        if word not in names:
            names.append(word)
        return "$%d" % (names.index(word) + 1)

    for line in instructions:
        m = re.match(r"(\w+)(?![\w:])(.*)$", line)
        first, others = m.groups() if m else ("", line)
        if first[:1].isupper() and not first.startswith("PORT_"):
            first = "MACRO"
        lines.append(re.sub(r"\bst\b(?!\()", "st(0)", first + OPERAND.sub(number, others)))
    text = " ; ".join(lines)
    if len(lines) > LONG:
        text = "%d instructions, %s" % (len(lines), hashlib.sha1(text.encode()).hexdigest()[:8])
    return text, names


def with_names(call, names):
    """the call of a line of CALLS with the names of a block"""
    return re.sub(r"\$(\d+)", lambda m: names[int(m.group(1)) - 1], call)


def parameters(code, at):
    """Return the span of __declspec(naked) and the function's parameter names.
    Return None unless the block at AT starts the body of a function without its own stack frame."""
    m = re.search(r"(__declspec\(naked\))[^;{}()]*\(([^;{}()]*)\)\s*\{\s*$", code[:at])
    return m and (m.span(1), [re.findall(r"\w+", one)[-1] for one in m.group(2).split(",")])


class Unknown(Exception):
    """what this program has no call for, one line for each place"""


def changed(name, text, places=None, used=None):
    """Return the source file NAME with assembly, shared memory accesses and calling conventions adjusted.
    Append (file, line, function, replacement) to places and add matched CALLS patterns to used.
    Raise Unknown if a required passage fails to match exactly once or an assembly block has no replacement."""
    left, places, used = [], [] if places is None else places, set() if used is None else used

    def line_of(at):
        return text.count("\n", 0, at) + 1

    for file, pattern, new, what in VOLATILE + KINDS:
        if file != name:
            continue
        found = list(re.finditer(pattern, text, re.M))
        if len(found) != 1:
            left.append("%s: %s was not found%s. A processor that is not an x86 needs this passage changed (this program's "
                        "lists VOLATILE and KINDS say how). If the source has another name or form there now, correct the "
                        "pattern: %s" % (name, what, " once, but %d times" % len(found) if found else "", pattern))
            continue
        new = found[0].expand(new)
        places.append((name, line_of(found[0].start()), None, new.strip()))
        text = text[:found[0].start()] + new + text[found[0].end():]
    code, edits, calls = without_comments(text), [], {block: call for _, block, call in CALLS}
    for start, end, instructions in blocks(code):
        block, names = numbered(instructions)
        function = function_around(code, start)
        if block not in calls:
            left.append("%s:%d: no call is known for the assembly block here, in %s. It begins with \"%s\". If it is new, or an "
                        "instruction of it has changed, it needs a line in CALLS, where it stands as \"%s\"" % (
                            name, line_of(start), function, " ; ".join(instructions)[:100], block))
            continue
        naked = parameters(code, start)
        if naked:
            (a, b), names = naked
            edits.append((a, b, ""))
        used.add(block)
        call = with_names(calls[block], names)
        places.append((name, line_of(start), function, call))
        # in a macro each line but the last ends with a stroke, and the call stands on the first
        old = text[start:end]
        edits.append((start, end, call + "".join(" \\\n" if line.endswith("\\") else "\n"
                                                 for line in old.split("\n")[:-1])))
    for start, end, new in reversed(edits):
        text = text[:start] + new + text[end:]
    if left:
        raise Unknown("\n".join(left))
    return text


def write(out, root=ROOT, places=None):
    """the changed files and overlay.yaml in OUT, and the compiler's options that name them. Files that are right
    already are not touched, so that a build that looks at their dates makes nothing again"""
    root, out = Path(root), Path(out)
    names = {row[0]: row[3] for row in VOLATILE + KINDS}
    left, roots, used = [], [], set()

    def put(path, text):
        if not path.exists() or path.read_text(errors="surrogateescape") != text:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, errors="surrogateescape")

    for path in sorted([*root.glob("src/**/*.cpp"), *root.glob("src/**/*.h"), *root.glob("include/**/*.h")]):
        name, text = path.relative_to(root).as_posix(), path.read_text(errors="surrogateescape")
        names.pop(name, None)
        try:
            new = changed(name, text, places, used)
        except Unknown as unknown:
            left.append(str(unknown))
            continue
        if new != text:
            put(out / name, new)
            roots.append({"type": "file", "name": str(path), "external-contents": str((out / name).resolve())})
    left += ["%s is not there. It had %s. If the file has another name now (docs/RENAMES.tsv), correct it in VOLATILE or "
             "KINDS" % row for row in sorted(names.items())]
    if not left:
        left = ["the source has no block \"%s\" any more (%s): take its line out of CALLS" % (block, what)
                for what, block, _ in CALLS if block not in used]
    if left:
        raise Unknown("\n".join(left))
    put(out / "overlay.yaml", json.dumps({"version": 0, "use-external-names": False, "roots": roots}, indent=1) + "\n")
    return ["-ivfsoverlay", str((out / "overlay.yaml").resolve())]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out", help="the folder the changed files go to")
    ap.add_argument("--list", action="store_true", help="print every place and what stands there instead")
    args = ap.parse_args()
    places = []
    try:
        options = write(args.out, places=places)
    except Unknown as unknown:
        print(unknown)
        return 1
    if args.list:
        for file, line, function, call in places:
            print("%s:%d\t%s\t%s" % (file, line, function or "-", call))
    print("%d places in %d files; the compiler's options: %s" % (
        len(places), len({place[0] for place in places}), " ".join(options)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
