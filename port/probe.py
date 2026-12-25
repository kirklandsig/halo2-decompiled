#!/usr/bin/env python3
"""Syntax-and-types probe for the native port.

Compiles every game source file (src/*.cpp) syntax-only with another
compiler than the console's, using the port's compiler layer (port/compat)
and platform layer (port/platform), then prints how many files compile and
groups the failing ones by the kind of their first error.

It needs only GCC (and, for --compiler clang, clang). It runs from any
worktree: paths are taken relative to the repository this script lives in.
One log per file goes to build/port/<tag>/, with results.json (every file's
status and first error) and summary.txt (what is printed).

--platform-from reads port/platform as other branches have it (the platform
lanes' work, before it is merged) with git show into build/port/<tag>/
platform and probes with that: an integration probe that checks nothing out
and never writes to port/platform.

Two other modes: --objects compiles to object code instead and lists the
external names the objects need (the port's runtime, the host's C library,
the console's libraries, compiler support, and any console library function
called under two calling conventions); --runtime builds the port's C
runtime test (port/compat/msvc_runtime_test.cpp) as a game file, links it
with the runtime and the host's C library, and runs it; it checks that the
runtime reports each __assume(0) place the test reaches once, and that
with HALO2_PORT_ASSUME_STOP the program stops at the first one (the test's
third mode); where the test's
operator delete is the runtime's (clang's msvc targets) it runs the test
once more in its second mode, which releases an object in a pool with
delete, and checks that the runtime refuses it with its message and stops
the program; then it prints
random floats in random formats through the runtime and compares each with
a model of Microsoft's rules for printing them (--print-cases), and random
integers, which it compares with the host's snprintf. With --target msvc
it builds the test as a Windows program instead (COFF objects, lld-link,
import libraries made from the export lists of Windows DLLs) and, with
--wine, runs it, its second mode and the two print checks under Wine.
--host-differences builds and runs port/compat/host_differences_test.c,
short tests of what the host's C library does where it could differ from
the console's (the order its own qsort leaves equal elements in, which the
game no longer meets; the math functions' last bits; the game's 53-bit
x87 precision). --windows-link (clang, msvc target) links the whole game as a
Windows program: the COFF objects with the port's own code built for Windows
(the compiler layer's runtime, the runtime's Windows files, the port's C++
files and every port C file that needs no host header; with --keep-units,
port/link.py's units for the inline functions other files call), with
lld-link, against import libraries made from Windows DLLs' export lists, in
which the game's namesakes of system calls are decorated as a Windows SDK's
are; it reports what the image lacks, by the port folder whose Linux build
defines it, and whether the port's objects define every namesake (none
imported). --windows-run SECONDS then runs it under Wine with a stand-in for
every missing name and reports where it stops; with --windows-interrupt
SECONDS the run has a terminal of its own and Ctrl+C is typed at it that
long after main began, and the report says whether the start-up's console
handler ended the program through exit. --narrow-params lists the places
where a parameter carries more than its type says, which only Microsoft's
compiler keeps (it uses the caller's whole stack slot): a bool, char or
short parameter read through its address as a 4-byte value, a 4-byte one
read as a narrow value, and, with --compiler clang, each cast between
function types that differ in such a parameter or in the result. --waits
lists the loops that only another thread can end and that read plain memory,
which clang's optimiser reads once, ahead of the loop.

With clang, the port's compiler, every file is compiled with GAME_BUILD=1,
as the whole game's build has it (--no-game-build leaves it out); GCC's
command is the coordinator's probe command, without it (--game-build adds
it).

Kinds of first error:
  platform layer   a type, call, constant or header of the console's
                   libraries (system services, Xbox Live, networking, sound,
                   graphics) that port/platform does not declare yet, an
                   error inside a platform header, or a game declaration or
                   call that disagrees with a platform header's declaration
  C library        a C library name or header the host's C library lacks,
                   or one the game gets only through a platform header
  SSE              the SSE or MMX vector types and intrinsics (port/compat)
  keyword          a Microsoft keyword, declaration form or literal suffix
  inline assembly  a Microsoft-style __asm block or line
  jump past an initialisation
                   a goto or case label that skips a variable's initialiser
  Microsoft language rule
                   another rule Microsoft's compiler relaxes: an explicit
                   constructor call, wchar_t as unsigned short, a pointer
                   compared with 0 by < or >, a calling convention on a
                   definition only, a function declared inline after its
                   definition
  layout           one of the game's own size or offset checks fails
  other            anything else
"""

import argparse
import bisect
import collections
import concurrent.futures
import decimal
import hashlib
import importlib.util
import random
import struct
import glob
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path
import threading

ROOT = Path(__file__).resolve().parent.parent

# Headers nobody has written yet: the probe gives each an
# empty stand-in in build/port/shim, which is last on the include path, so a
# real one in port/platform wins as soon as it exists.
SHIM_HEADERS = ("xtl.h", "xonline.h", "xhv.h")

INCLUDES = ["-include", "port/compat/msvc.h", "-Iport/compat",
            "-Iport/platform", "-Iinclude", "-Ibuild/port/shim"]

GCC_FLAGS = ["-m32", "-msse", "-msse2", "-std=gnu++98", "-fsyntax-only",
             "-fms-extensions", "-fshort-wchar", "-malign-double",
             "-fpermissive", "-w", "-fmax-errors=50"]

# The port's own C code (here the compiler layer's runtime, msvc_runtime.c;
# in port/link.py every port C file): float and
# double arithmetic in the SSE unit, as the game's own files do theirs
# (-msse2 above). clang's 32-bit targets and GCC's -m32 pick a processor
# with no SSE, so without these flags the port's C code computes on the x87.
# Code for the host's own ABI that the game's code calls needs
# -mstackrealign with them on Linux (below).
HOST_FP_FLAGS = ["-msse2", "-mfpmath=sse"]

# clang: three targets, all with Microsoft's extensions, asm blocks and
# wchar_t as unsigned short (-fno-wchar; see port/compat/msvc.h), the
# address of a temporary allowed, as Microsoft's compiler allows it, no
# exceptions or run-time type information (the game uses neither; the
# console build has no /GR), and a new-expression that tests the allocation
# for null before constructing, as the console's code does (-fcheck-new;
# without it clang drops the test and the game's own), and a narrowing
# constant accepted as C++98 accepts it (-Wno-c++11-narrowing: the game
# switches on an HRESULT with cases written as 0x8007000e, which clang's
# C++11 rejects as narrowing by default and Microsoft's compiler, of C++98's
# time, converts; online_storage.cpp). Five more flags take back what
# clang's optimiser assumes and Microsoft's compiler does not: that memory
# is only read by the type it was written with (-fno-strict-aliasing: the
# game reads a float as a long everywhere), that neither signed arithmetic
# nor an address ever wraps (-fno-strict-overflow; to clang 18 it is the same
# as -fwrapv, which other compilers take for numbers alone), that a pointer
# that is used, "this" among them, is never null
# (-fno-delete-null-pointer-checks: the game tests "this"), that a
# function's end is never reached without a return (-fno-strict-return: 15
# functions end in "default: __assume(0);", which the port goes on from), and
# that every loop ends (-fno-finite-loops: C++11's rule, by which a loop that
# waits for another thread may be dropped; C++98 has no such rule). The last
# of the line, -fmax-type-align=4, has an SSE vector read through a pointer
# with an instruction that takes any address: the game builds some in stack
# buffers that only the console's frames happen to align.
# One flag keeps the two hosts' programs at one function: -fno-builtin-exp2.
# clang writes pow(2.0, x) as a call of exp2 where it takes the target's C
# library to have one, which it does for the Linux program's objects and does
# not for the Windows program's: one source line of the game would ask two
# functions. With exp2 no builtin, both call pow; nothing else in an object
# changes (console_results_test.py, part 36).
# By default clang also gets the
# console build's fastcall default (--cc) and C++11 (--std); see main().
# "msvc" follows Microsoft's object layout: a pointer to a member function
# of a single-inheritance class is 4 bytes, as the game's size checks
# expect. "linux" is the host's 32-bit target, with GCC's layout.
# "msvc-elf" is msvc's layout in the host's object format (ELF), for a
# build that links on the host. port/compat has every C library header the
# game includes, so no host header is searched (--host-headers adds them
# after port/compat).
CLANG_COMMON = ["-msse", "-msse2", "-std=gnu++98", "-fsyntax-only",
                "-fms-extensions", "-fms-compatibility", "-fasm-blocks",
                "-Xclang", "-fno-wchar", "-Wno-error=address-of-temporary",
                "-Wno-c++11-narrowing",
                "-fno-exceptions", "-fno-rtti", "-fcheck-new",
                "-fno-strict-aliasing", "-fno-strict-overflow", "-fno-delete-null-pointer-checks",
                "-fno-strict-return", "-fno-finite-loops", "-fmax-type-align=4",
                "-fno-builtin-exp2",
                "-w", "-ferror-limit=50",
                "-fno-color-diagnostics"]
CLANG_TARGETS = {
    "msvc": ["--target=i686-pc-windows-msvc", "-fms-compatibility-version=13.10"],
    # the same layout in ELF objects, which the host's linker takes
    "msvc-elf": ["--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10"],
    "linux": ["--target=i686-linux-gnu", "-fshort-wchar", "-malign-double"],
    # 32-bit ARM with Microsoft's layout. clang has no such target that writes
    # ELF objects, so --objects takes a second step (arm_object below). The
    # headers are told what the objects will be: on an ELF host the game's
    # 16-bit text and its rand go to the port's own functions (port_crt.h).
    "arm": ["--target=thumbv7-pc-windows-msvc", "-fms-compatibility-version=13.10", "-D__ELF__=1"],
    # 32-bit ARM as the host's own programs have it: two of its defaults are
    # not the game's, a 32-bit wchar_t and a char without a sign
    "arm-linux": ["--target=armv7a-linux-gnueabihf", "-fshort-wchar", "-fsigned-char"],
    # 64-bit ARM code whose pointers have 4 bytes, as the game's structures
    # and map files need them. The first step is the target above; the second
    # is port/compat/not_x86/arm64.py's
    "arm64-32": ["--target=thumbv7-pc-windows-msvc", "-fms-compatibility-version=13.10", "-D__ELF__=1",
                 "-DPORT_ARM64_32=1"],
    # 64-bit ARM with a 32-bit long, Microsoft's rule there. For measuring
    # only: the game's structures hold pointers of 4 bytes
    "arm64": ["--target=aarch64-pc-windows-msvc", "-fms-compatibility-version=13.10"],
}

# The ARM targets. The two SSE flags of CLANG_COMMON mean nothing there, and
# neither do calling conventions: the processor has one, which clang uses
# whatever the source names. Two flags more than on the PC's processor: a
# product and a sum are two roundings, as in SSE (-ffp-contract=off; clang
# would join them in one instruction where the processor has it), and a
# volatile read or write keeps its place among the thread's others, as the
# PC's processor keeps it by itself (-fms-volatile). And no address is taken
# for a multiple of 4 because of its type (-fmax-type-align=1 in the place of
# the 4 above): the game keeps the state of an object's animations, floats
# too, at addresses that are not, and a 32-bit ARM processor's loads of floats
# and of several words at once stop the program there. Its loads of one word
# do not, and clang then uses those.
ARM_TARGETS = ("arm", "arm-linux", "arm64", "arm64-32")
ARM_FLAGS = ["-ffp-contract=off", "-fms-volatile"]
# The step from the first target's code to an object for 32-bit ARM Linux:
# clang's own intermediate form, with the target's two lines replaced.
ARM_ELF_TARGET = "armv7a-linux-gnueabihf"
# The second step's code does its arithmetic in the float unit, one number at
# a time. The vector unit (NEON) of a 32-bit ARM processor takes a number too
# small to be a full float for zero, which neither the console's processor nor
# the float unit does, and some of its loads and stores need an address that
# is a multiple of 16, which the game's vectors do not always have. The other
# two keep every variable reachable by its name alone. The link moves some
# names into another file's record (port/link/inside.py), and code that goes
# round the name would still write the file's own copy, which nobody reads:
# clang does that through a second, local name in code that may lie at any
# address (-fno-pic: a program's code does not), and at -O3 through one block
# for all the variables of a file (-mno-global-merge). The last is
# port/link.py's for an optimised game (GAME_OPT_FLAGS): the optimiser runs in
# this step, and reads a loop's plain flag from another thread once without it.
ARM_ELF_FLAGS = ["-mfpu=vfpv3", "-fno-pic", "-mno-global-merge", "-mllvm", "-enable-load-in-loop-pre=false"]
ARM_OWN_FEATURES = re.compile(r' "(?:target-features|target-cpu|tune-cpu)"="[^"]*"')
ARM_ELF_LINES = (
    (re.compile(r'^target triple = ".*"$', re.M), 'target triple = "armv7a-unknown-linux-gnueabihf"'),
    (re.compile(r'^target datalayout = "e-m:w-', re.M), 'target datalayout = "e-m:e-'))


def host_include_dirs():
    """The C and C++ library header directories g++ -m32 searches, without
    GCC's own (clang has its own copies of those)."""
    p = subprocess.run(["g++", "-m32", "-x", "c++", "-E", "-v", "-"], input="",
                       capture_output=True, text=True, env=dict(os.environ, LC_ALL="C"))
    dirs = []
    inside = False
    for line in p.stderr.splitlines():
        if line.startswith("#include <...> search starts here"):
            inside = True
        elif line.startswith("End of search list"):
            break
        elif inside:
            d = os.path.normpath(line.strip())
            if "/lib/gcc/" not in d and os.path.isdir(d):
                dirs.append(d)
    return dirs


KINDS = ("platform layer", "C library", "SSE", "keyword", "inline assembly",
         "jump past an initialisation", "Microsoft language rule", "layout",
         "other")

ERROR_RE = re.compile(
    r"^(?P<file>[^:\n]+?):(?P<line>\d+):(?:(?P<col>\d+):)? "
    r"(?:fatal )?error: (?P<msg>.*)$", re.M)
DRIVER_ERROR_RE = re.compile(r"^(?:\S+: )?(?:fatal )?error: (?P<msg>.*)$", re.M)

ASM_RE = re.compile(r"\b_?_asm\b(?!_)")

SSE_RE = re.compile(r"__m128|__m64|\bm128_|\bm64_|\b_mm_|\b_MM_|\b_m_")
KEYWORD_RE = re.compile(
    r"__declspec|__forceinline|__inline\b|__int(8|16|32|64)\b|__w64|__based|"
    r"__try|__except|__finally|__leave|__uuidof|__super|__if_(not_)?exists|"
    r"__noop|__assume|__(single|multiple|virtual)_inheritance|__ptr(32|64)|"
    r"__unaligned|__sptr|__uptr|__(std|c|fast|this)call|invalid suffix|"
    r"\bi64\b|\bui64\b|__alignof|_alignof")
MS_RULE_RE = re.compile(
    r"cannot call constructor .* directly|explicit constructor call|"
    r"ordered comparison (of|between) pointer (with integer|and) zero|"
    r"previously declared without calling convention|"
    r"inline declaration of .* follows non-inline definition|"
    r"ambiguating new declaration of .*\b(word|wchar_t)\b|"
    r"functions that differ only in their return type.*\b(word|wchar_t)\b")
LAYOUT_RE = re.compile(r"size '-1' of array|array with a negative size|"
                       r"static assertion failed")
JUMP_RE = re.compile(
    r"jump to (case )?label|crosses initiali[sz]ation|cannot jump from|"
    r"jump bypasses|enters scope of")
HEADER_RE = re.compile(r"(?:fatal error: )?['\"]?([\w./]+\.h|[\w./]+)['\"]?"
                       r"(?:: No such file or directory| file not found)")
NAME_RES = [re.compile(p) for p in (
    r"'(\w+)' does not name a type",
    r"'(\w+)' was not declared in this scope",
    r"'(\w+)' has not been declared",
    r"'(\w+)' is not a type",
    r"'(\w+)' is not a member of '(?:std|)'",
    r"'(\w+)' is not a member of",
    r"'(\w+)' not declared",
    r"there are no arguments to '(\w+)'",
    r"unknown type name '(\w+)'",
    r"use of undeclared identifier '(\w+)'",
    r"no type named '(\w+)'",
    r"no member named '(\w+)' in the global namespace",
    r"no template named '(\w+)'",
    r"'(\w+)' was not declared",
    r"incomplete type '(?:struct |class |union )?(\w+)'",
    r"expected .* before '(\w+)'",
    r"expected .* after '(\w+)'",
)]

# C library names (standard C and C++ library, and Microsoft's C library
# spellings that begin with an underscore and a lower-case letter).
C_LIBRARY_NAMES = set("""
abs acos asin atan atan2 atof atoi atol bsearch calloc ceil cos cosh div exit
exp fabs fclose feof fflush fgets floor fmod fopen fprintf fputs fread free
frexp fscanf fseek ftell fwrite getc getenv gmtime isalnum isalpha iscntrl
isdigit isgraph islower isprint ispunct isspace isupper iswalpha iswdigit
iswspace isxdigit labs ldexp ldiv localtime log log10 longjmp malloc mblen
mbstowcs memchr memcmp memcpy memmove memset mktime modf pow printf putc puts
qsort rand realloc remove rename rewind scanf setjmp sin sinh sprintf sqrt
srand sscanf strcat strchr strcmp strcoll strcpy strcspn strerror strftime
strlen strncat strncmp strncpy strpbrk strrchr strspn strstr strtod strtok
strtol strtoul swprintf tan tanh time tolower toupper towlower towupper
ungetc va_arg va_end va_list va_start vfprintf vprintf vsprintf vswprintf
wcscat wcschr wcscmp wcscpy wcslen wcsncat wcsncmp wcsncpy wcsrchr wcsstr
wcstol wmemcpy wmemset size_t ptrdiff_t wchar_t offsetof FLT_MAX FLT_MIN
FLT_EPSILON DBL_MAX INT_MAX INT_MIN UINT_MAX SHRT_MAX SHRT_MIN LONG_MAX
LONG_MIN NULL EOF FILE time_t tm clock clock_t
""".split())

C_LIBRARY_HEADERS = set("""
assert.h ctype.h errno.h float.h limits.h locale.h math.h new.h malloc.h
memory.h setjmp.h signal.h stdarg.h stddef.h stdio.h stdlib.h string.h time.h
wchar.h wctype.h search.h io.h direct.h
""".split())

CXX_WORDS = set("""
alignas alignof and asm auto bool break case catch char class const const_cast
continue default delete do double dynamic_cast else enum explicit export
extern false float for friend goto if inline int long mutable namespace new
operator private protected public register reinterpret_cast return short
signed sizeof static static_cast struct switch template this throw true try
typedef typeid typename union unsigned using virtual void volatile wchar_t
while NULL
""".split())

CXX_KEYWORDS = set("""
return else case new delete throw goto sizeof do typedef using namespace
operator if while for switch
""".split())


def game_definitions():
    """Names the game's own source defines (types, macros, enumerators,
    functions), so an undeclared name outside this set is a library name."""
    names = set()
    type_re = re.compile(r"\b(?:struct|class|union|enum)\s+(\w+)\s*(?:\{|:[^:])")
    define_re = re.compile(r"^\s*#\s*define\s+(\w+)", re.M)
    typedef_re = re.compile(r"\btypedef\b[^;{}]*?\(?\s*\*?\s*(\w+)\s*\)?"
                            r"\s*(?:\[[^\]]*\]\s*)?(?:\([^;]*\))?\s*;")
    enum_body_re = re.compile(r"\benum\b[^{;]*\{([^}]*)\}", re.S)
    func_re = re.compile(r"^[ \t]*(?:[\w:<>]+[\s\*&]+)+\**&?(\w+)\s*\(", re.M)
    for path in list(ROOT.glob("include/**/*.h")) + list(ROOT.glob("src/**/*.cpp")) \
            + list(ROOT.glob("src/**/*.h")):
        try:
            text = path.read_text(errors="replace")
        except OSError:
            continue
        text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
        text = re.sub(r"//[^\n]*", "", text)
        names.update(type_re.findall(text))
        names.update(define_re.findall(text))
        names.update(typedef_re.findall(text))
        for body in enum_body_re.findall(text):
            for item in body.split(","):
                m = re.match(r"\s*([A-Za-z_]\w*)", item)
                if m:
                    names.add(m.group(1))
        for m in func_re.finditer(text):
            first = m.group(0).split()[0] if m.group(0).split() else ""
            if first not in CXX_KEYWORDS:
                names.add(m.group(1))
    return names


def strip_ms_asm(text):
    """Replace every Microsoft-style asm statement in preprocessed text with an
    empty statement, keeping line breaks so locations stay right. Used only by
    --strip-asm, to see what else a file needs under GCC; GCC itself cannot
    compile these blocks."""
    out = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
            continue
        m = ASM_RE.match(text, i) if c == "_" and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")) else None
        if not m:
            out.append(c)
            i += 1
            continue
        j = m.end()
        while j < n and text[j] in " \t":
            j += 1
        if j < n and text[j] == "(":
            out.append(text[i:j])
            i = j
            continue
        b = j
        while b < n and text[b] in " \t\r\n":
            b += 1
        if b < n and text[b] == "{":
            j = b
            k = text.find("}", j)
            k = n if k < 0 else k + 1
        else:
            k = j
            while k < n and text[k] not in "\n}":
                if ASM_RE.match(text, k) and not (text[k - 1].isalnum() or text[k - 1] == "_"):
                    break
                k += 1
        out.append(";" + "\n" * text.count("\n", i, k))
        i = k
    return "".join(out)


def first_error(log):
    m = ERROR_RE.search(log)
    if m:
        return m.group("file"), int(m.group("line")), m.group("msg").strip(), m.start()
    m = DRIVER_ERROR_RE.search(log)
    if m:
        return None, 0, m.group("msg").strip(), m.start()
    return None, 0, log.strip().splitlines()[-1] if log.strip() else "(no message)", 0


def source_lines(path, line, before=2):
    try:
        lines = (ROOT / path).read_text(errors="replace").splitlines() \
            if not os.path.isabs(path) else Path(path).read_text(errors="replace").splitlines()
    except OSError:
        return ""
    lo = max(0, line - 1 - before)
    return "\n".join(lines[lo:line])


def name_kind(name, defined):
    """The kind of an undeclared name, or None when it is the game's own."""
    if SSE_RE.search(name):
        return "SSE"
    if KEYWORD_RE.search(name):
        return "keyword"
    if name in C_LIBRARY_NAMES or re.match(r"^_[a-z]\w*$", name):
        return "C library"
    if name not in defined and name not in CXX_WORDS and \
            not re.match(r"^(function|data|g|c|s|e|k)_", name):
        return "platform layer"
    return None


def declared_name(msg, line_text):
    """The function a declaration or call error is about: the name quoted in
    the message, or else the first name followed by ( on the line."""
    for quoted in re.findall(r"'([^']*)'", msg):
        m = re.search(r"(\w+)\s*\(", quoted) or re.match(r"^(\w+)$", quoted)
        if m and m.group(1) not in CXX_WORDS and not re.match(r"^_*(std|c|fast|this|vector)call$",
                                                             m.group(1)):
            return m.group(1)
    for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", line_text):
        if m.group(1) not in CXX_WORDS and not m.group(1).startswith("__"):
            return m.group(1)
    return ""


def platform_note(log, pos, platform):
    """True when the notes that follow the first error (up to the next
    error) point into the platform layer's folder: the game's own
    declaration or call disagrees with the platform layer's declaration."""
    nxt = ERROR_RE.search(log, pos + 1)
    notes = log[pos:nxt.start() if nxt else len(log)]
    prefix = re.escape(platform.rstrip("/") + "/")
    return re.search(r"^(?:\./)?%s[^:\n]+:\d+:(?:\d+:)? note:" % prefix, notes, re.M) is not None


def classify(log, defined, platform="port/platform"):
    """Return (kind, name, message, location) for a failing file's log."""
    path, line, msg, pos = first_error(log)
    where = "%s:%d" % (path, line) if path else ""
    src = source_lines(path, line) if path else ""
    last = src.splitlines()[-1] if src else ""
    if JUMP_RE.search(msg):
        return "jump past an initialisation", "", msg, where
    # a game declaration or call that disagrees with the platform layer's
    # declaration (a calling convention, a parameter type): the platform
    # layer's to settle, whatever the message's own kind
    in_platform = bool(path) and path.lstrip("./").startswith(platform.rstrip("/") + "/")
    if in_platform or (path and platform_note(log, pos, platform)):
        return "platform layer", declared_name(msg, last), msg, where
    hm = HEADER_RE.search(msg)
    if hm:
        header = hm.group(1)
        if os.path.basename(header) in C_LIBRARY_HEADERS or header in ("new", "algorithm"):
            return "C library", header, msg, where
        if header in ("mmintrin.h", "xmmintrin.h", "emmintrin.h"):
            return "SSE", header, msg, where
        return "platform layer", header, msg, where
    if ASM_RE.search(last) or \
            (ASM_RE.search(src) and re.search(r"before '\{'|'\{' token|asm", msg)) or \
            re.search(r"\basm\b|inline assembly", msg):
        return "inline assembly", "", msg, where
    if MS_RULE_RE.search(msg):
        return "Microsoft language rule", "", msg, where
    if LAYOUT_RE.search(msg):
        return "layout", "", msg, where
    if SSE_RE.search(msg):
        return "SSE", "", msg, where
    if KEYWORD_RE.search(msg):
        return "keyword", "", msg, where
    name = ""
    for rx in NAME_RES:
        nm = rx.search(msg)
        if nm:
            name = nm.group(1)
            break
    if name:
        kind = name_kind(name, defined)
        if kind:
            return kind, name, msg, where
    # A parse error at an unknown name ("expected class-name before '{'",
    # "expected initializer before 'f'"): the first library-style name on
    # the line (one with a capital letter that the game does not define).
    if re.search(r"^expected |^a type specifier is required|requires a type specifier", msg):
        lines = src.splitlines()[::-1]
        for ident in [i for text in lines for i in re.findall(r"\b[A-Za-z_]\w*\b", text)]:
            if re.search(r"[A-Z]", ident) and name_kind(ident, defined) == "platform layer":
                return "platform layer", ident, msg, where
    # GCC reports some unknown names second ("variable or field 'f' declared
    # void", then the unknown parameter type): use the next error's name.
    for m in list(ERROR_RE.finditer(log, pos))[1:3]:
        for rx in NAME_RES[:-2]:
            nm = rx.search(m.group("msg"))
            if nm:
                kind = name_kind(nm.group(1), defined)
                if kind:
                    return kind, nm.group(1), msg, where
                break
    if KEYWORD_RE.search(last):
        return "keyword", "", msg, where
    return "other", name, msg, where


def ensure_shims():
    shim = ROOT / "build" / "port" / "shim"
    shim.mkdir(parents=True, exist_ok=True)
    for h in SHIM_HEADERS:
        p = shim / h
        if not p.exists():
            p.write_text("")


def includes(args):
    """INCLUDES, with --compat's folder in place of port/compat and
    --platform's (or --platform-from's) in place of port/platform."""
    platform = getattr(args, "platform", "port/platform")
    return ["-include", args.compat + "/msvc.h", "-I" + args.compat, "-I" + platform] + \
        INCLUDES[4:]


def read_platform(refs, dest):
    """--platform-from: copy port/platform as each git branch or commit has
    it into dest (git show, read-only; nothing is checked out and
    port/platform is not touched). A header in a later ref replaces one of
    the same name from an earlier ref. Returns lines saying what came from
    where."""
    if dest.exists():
        for old in sorted(dest.rglob("*"), reverse=True):
            old.rmdir() if old.is_dir() else old.unlink()
    dest.mkdir(parents=True, exist_ok=True)
    origin, notes = {}, []
    for ref in refs:
        rev = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short", ref + "^{commit}"],
                             capture_output=True, text=True)
        if rev.returncode != 0:
            sys.exit("--platform-from: no branch or commit %s" % ref)
        listing = subprocess.run(["git", "-C", str(ROOT), "ls-tree", "-r", "--name-only", ref,
                                  "--", "port/platform"], capture_output=True, text=True)
        names = [n for n in listing.stdout.splitlines() if n.startswith("port/platform/")]
        for name in names:
            rel = name[len("port/platform/"):]
            data = subprocess.run(["git", "-C", str(ROOT), "show", "%s:%s" % (ref, name)],
                                  capture_output=True).stdout
            target = dest / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            if rel in origin:
                notes.append("  %s from %s replaces %s's" % (rel, ref, origin[rel]))
            target.write_bytes(data)
            origin[rel] = ref
        notes.append("platform layer from %s (%s): %d files" % (ref, rev.stdout.strip(), len(names)))
    return notes


def with_std(flags, std):
    """flags with its -std= option set to std (None keeps it)."""
    if not std:
        return flags
    return [("-std=" + std) if f.startswith("-std=") else f for f in flags]


def game_build(args):
    """Whether a file is compiled with GAME_BUILD=1, as tools/game_build.py
    compiles the whole game: drafts that do not match yet in, the checker's
    stand-ins for them out, and the few globals and class members whose
    form differs between the two builds (globals.cpp, havok_world_query_volumes.cpp,
    include/game_results_object.h) as the whole game has them. The port
    builds the whole game, so clang, the port's compiler, defines it unless
    told not to (--no-game-build, or no_game_build in the settings another
    script passes to command()); GCC's command stays the coordinator's
    probe command and defines it only with --game-build."""
    if getattr(args, "game_build", False):
        return True
    return args.compiler == "clang" and not getattr(args, "no_game_build", False)


def type_check_flags():
    """HALO2_PORT_TYPE_CHECKS in the environment (1 for the first two, or a
    list of "bool", "call", "float" and "stack"): clang's checks of things
    it does otherwise than Microsoft's compiler, a bool that holds neither 0
    nor 1 where it is read, a function called through a pointer of another
    type, a float converted to an integer that cannot hold it, and a write
    past a function's variables, whose stack slots are narrower here. The
    port's runtime (port/compat/msvc_runtime.c) reports each place of the
    first three once and the program goes on; the last ends it. An
    environment variable, so port/link.py, which takes its command from here,
    builds the whole game with them too. The first three are given to the
    compiler itself, so that no library of clang's own is asked for."""
    wanted = [w for w in re.split(r"[,\s]+", os.environ.get("HALO2_PORT_TYPE_CHECKS", "")) if w and w != "0"]
    names = {"bool": "bool", "call": "function", "float": "float-cast-overflow"}
    unknown = [w for w in wanted if w not in names and w not in ("1", "stack")]
    if unknown:
        sys.exit("HALO2_PORT_TYPE_CHECKS: 1, or a list of bool, call, float and stack, not %s" % " ".join(unknown))
    chosen = [names[n] for n in ("bool", "call") if n in wanted or "1" in wanted] + \
        [names["float"]] * ("float" in wanted)
    flags = [f for n in chosen for f in ("-Xclang", "-fsanitize=" + n, "-Xclang", "-fsanitize-recover=" + n)]
    return flags + (["-fstack-protector-all"] if "stack" in wanted else [])


def command(args, src, out_dir):
    defines = ["-DGAME_BUILD=1"] if game_build(args) else []
    if args.compiler == "gcc":
        return ["g++"] + with_std(GCC_FLAGS, args.std) + defines + includes(args) + [src]
    extra = list(defines)
    if args.cc == "fastcall":
        # the console build's /Gr: functions without a calling convention of
        # their own are __fastcall (clang applies it only with SSE2 on)
        extra += ["-Xclang", "-fdefault-calling-conv=fastcall"]
    extra += type_check_flags()
    if args.target.startswith("msvc"):
        for d in args.host_dirs:
            extra += ["-idirafter", d]
    common = with_std(CLANG_COMMON, args.std)
    if args.target in ARM_TARGETS:
        common = ["-fmax-type-align=1" if f.startswith("-fmax-type-align=") else f
                  for f in common if not f.startswith("-msse")] + ARM_FLAGS
        if not getattr(args, "as_written", False):
            extra += source_without_asm(out_dir)
    return float_unit(args) + ["clang++"] + CLANG_TARGETS[args.target] + common + \
        includes(args) + extra + [src]


FLOAT_UNIT = []


def float_unit(args):
    """The program that stands before clang and rounds the game's floats where
    the console does (compat/float_unit.py). It goes to work on an optimised
    object of a game file only, and runs clang as it is for anything else. A
    mark of its own text, float_order.py's with it, is part of the command, so
    that an object it made before a change is not taken for one of today."""
    if not args.target.startswith("msvc") or not game_build(args) or getattr(args, "strip_asm", False) or \
            getattr(args, "plain_floats", False):
        return []
    if not FLOAT_UNIT:
        path = ROOT / "port" / "compat" / "float_unit.py"
        text = path.read_bytes() + path.with_name("float_order.py").read_bytes()
        # (the program itself comes first where it may be run: port/link/reach.py asks a command's first word for clang's opt)
        FLOAT_UNIT[:] = ([] if os.access(path, os.X_OK) else [sys.executable]) + [
            str(path), "--version=" + hashlib.sha1(text).hexdigest()[:12]]
    return list(FLOAT_UNIT)


NOT_X86_SOURCE = {}  # the output folder: the compiler's options
NOT_X86_LOCK = threading.Lock()


def source_without_asm(out_dir):
    """The compiler's options for a processor that is not an x86: they make it
    read the C calls of port/compat/not_x86/source.py in the place of the
    source's assembly blocks. The changed files are written once for each
    output folder."""
    with NOT_X86_LOCK:
        if out_dir not in NOT_X86_SOURCE:
            source = port_module("not_x86_source", "port/compat/not_x86/source.py")
            try:
                NOT_X86_SOURCE[out_dir] = source.write(ROOT / out_dir / "not_x86", ROOT)
            except source.Unknown as unknown:
                sys.exit("port/compat/not_x86/source.py:\n%s" % unknown)
        return NOT_X86_SOURCE[out_dir]


CAST = re.compile(r"^(\s*)(%[-\w.$]+) = fpto(s|u)i (float|double) (\S+) to i(8|16|32)(,.*)?$", re.M)


def pc_casts(code):
    """clang's intermediate form with the casts of floats to integers as a PC
    does them. A number out of the integer's range has no answer in C++, and
    each processor gives its own: a PC 0x80000000, whose low part a narrow
    integer takes, and the low 32 bits of a whole number for an unsigned one
    (-1 becomes 0xffffffff); ARM the nearest integer that fits (-1 becomes 0).
    The game's code was written on the first kind."""
    used = set()

    def cast(m):
        space, name, sign, kind, value, bits, rest = m.groups()
        part = "%%port.%s." % name[1:].replace("-", ".")
        short = {"float": "f32", "double": "f64"}[kind]
        if sign == "u" and bits == "32":
            used.add("declare i64 @llvm.fptosi.sat.i64.%s(%s)" % (short, kind))
            return "%s%swhole = call i64 @llvm.fptosi.sat.i64.%s(%s %s)\n%s%s = trunc i64 %swhole to i32" % (
                space, part, short, kind, value, space, name, part)
        used.add("declare i32 @llvm.fptosi.sat.i32.%s(%s)" % (short, kind))
        last = name if bits == "32" else part + "wide"
        lines = ["%snear = call i32 @llvm.fptosi.sat.i32.%s(%s %s)" % (part, short, kind, value),
                 "%sfits = fcmp olt %s %s, 0x41E0000000000000" % (part, kind, value),
                 "%s = select i1 %sfits, i32 %snear, i32 -2147483648" % (last, part, part)]
        if bits != "32":
            lines.append("%s = trunc i32 %s to i%s" % (name, last, bits))
        return "\n".join(space + line for line in lines)

    code = CAST.sub(cast, code)
    return code + "".join("\n%s\n" % line for line in sorted(used) if line.split("(")[0] not in code)


SHIFT = re.compile(r"^(\s*)(%[-\w.$]+ = (?:shl|lshr|ashr) (?:nuw |nsw |exact )*i32 [^,\n]+, )(%[-\w.$]+)(.*)$", re.M)


def pc_shifts(code):
    """clang's intermediate form with the shifts of 32-bit numbers as a PC
    does them: an x86 takes the count's lowest five bits, so a shift by 32
    leaves the number as it is and one by -1 is one by 31. C++ gives no answer
    for these counts. 32-bit ARM takes eight bits of the count (32 and more
    leave nothing), and the vector unit of 64-bit ARM takes a negative count
    for a shift the other way."""
    number = iter(range(1 << 30))

    def shift(m):
        space, begin, count, rest = m.groups()
        name = "%%port.count.%d" % next(number)
        return "%s%s = and i32 %s, 31\n%s%s%s%s" % (space, name, count, space, begin, name, rest)

    return SHIFT.sub(shift, code)


def pc_numbers(code):
    """clang's intermediate form with the answers of a PC where C++ has none"""
    return pc_shifts(pc_casts(code))


def port_module(name, path):
    """a Python file of the port, loaded from its place"""
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def arm_object(cmd, obj, env):
    """An object for 32-bit ARM Linux with Microsoft's layout, from a syntax
    check's command (--target arm --objects). clang 18 lays classes out as
    Microsoft's compiler does on ARM only for Windows objects, and its ARM
    code generator stops with an internal error when asked for ELF ones
    there. Its intermediate form knows no classes any more, only offsets, so
    the first step writes that, the target's two lines are replaced, and the
    second step makes the object for Linux. For the target arm64-32 the second
    step is arm64.py's. Returns the compiler's exit code and messages, the
    first step's or the second's."""
    text = subprocess.run(cmd + ["-emit-llvm", "-S", "-Xclang", "-disable-llvm-passes", "-o", "-"], cwd=ROOT, env=env,
                          capture_output=True, text=True, errors="surrogateescape")
    if text.returncode != 0:
        return text
    code = text.stdout
    level = [f for f in cmd if re.fullmatch(r"-O[0-3]", f)]
    if "-DPORT_ARM64_32=1" in cmd:
        status, messages = port_module("not_x86_arm64", "port/compat/not_x86/arm64.py").make_object(
            code, obj, level[-1][2:] if level else "0", pc_numbers, env, sections="-ffunction-sections" in cmd)
        return subprocess.CompletedProcess(cmd, status, "", messages)
    for pattern, line in ARM_ELF_LINES:
        code, count = pattern.subn(line, code, count=1)
        if count != 1:
            sys.exit("--target arm --objects: clang's intermediate form has no line %s" % pattern.pattern)
    # each function says which processor the first step made it for, vector
    # unit included, and that would win over the second step's flags
    code = ARM_OWN_FEATURES.sub("", code)
    code = pc_numbers(code)
    return subprocess.run(["clang", "--target=" + ARM_ELF_TARGET, "-w", "-Wno-override-module"] + ARM_ELF_FLAGS + level +
                          ["-x", "ir", "-c", "-o", str(obj), "-"], cwd=ROOT, env=env, input=code,
                          capture_output=True, text=True, errors="surrogateescape")


def log_name(src):
    """A file's log name: its name without .cpp for files directly in src/,
    its path with / turned into __ for any other."""
    rel = os.path.relpath(src, "src")
    if rel.startswith("..") or os.sep in rel:
        rel = src
    return os.path.splitext(rel)[0].replace(os.sep, "__")


def run_one(args, src, out_dir):
    stem = log_name(src)
    log_path = out_dir / (stem + ".log")
    env = dict(os.environ, LC_ALL="C", LANG="C")
    cmd = command(args, src, out_dir)
    if args.objects:
        # object code instead of a syntax check, at the --opt level
        obj = out_dir / "obj" / (stem + ".o")
        cmd = [c for c in cmd if c != "-fsyntax-only"]
        if args.target in ("arm", "arm64-32"):
            cmd = cmd[:-1] + ["-O" + args.opt, cmd[-1]]
            obj.unlink(missing_ok=True)
            p = arm_object(cmd, obj, env)
            log_path.write_text(" ".join(cmd) + "\n" + p.stderr)
            return src, p.returncode, p.stderr
        cmd = cmd[:-1] + ["-O" + args.opt, "-c", "-o", str(obj), cmd[-1]]
    if args.strip_asm:
        pre = [c for c in cmd if c not in ("-fsyntax-only",)]
        pre = [c for c in pre if not c.startswith("-fmax-errors") and not c.startswith("-ferror-limit")]
        p = subprocess.run(pre + ["-E"], cwd=ROOT, env=env, capture_output=True, text=True,
                           errors="replace")
        if p.returncode != 0:
            log_path.write_text(" ".join(cmd) + "\n" + p.stderr)
            return src, p.returncode, p.stderr
        ii = out_dir / (stem + ".ii")
        ii.write_text(strip_ms_asm(p.stdout))
        inc = includes(args)
        flags = [c for c in cmd[1:-1] if c not in inc and not c.startswith("-I")]
        cmd2 = [cmd[0]] + flags + ["-x", "c++-cpp-output", str(ii)]
        p = subprocess.run(cmd2, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
        if not args.keep_ii:
            ii.unlink()
    else:
        p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
    log_path.write_text(" ".join(cmd) + "\n" + p.stderr)
    return src, p.returncode, p.stderr


def nm_tool():
    for tool in ("llvm-nm", "llvm-nm-18", "nm"):
        if subprocess.run(["sh", "-c", "command -v " + tool], capture_output=True).returncode == 0:
            return tool
    return None


def host_library_names():
    """The functions and data the host's 32-bit C and math libraries export."""
    names = set()
    tool = nm_tool()
    for lib in ("/lib/i386-linux-gnu/libc.so.6", "/lib/i386-linux-gnu/libm.so.6",
                "/usr/lib32/libc.so.6", "/usr/lib32/libm.so.6"):
        if tool and os.path.exists(lib):
            p = subprocess.run([tool, "-D", "--defined-only", lib], capture_output=True, text=True)
            for line in p.stdout.splitlines():
                parts = line.split()
                if parts:
                    names.add(parts[-1].split("@")[0])
    return names


# The survey's group of C++ names (Microsoft's or the host's mangling) that
# no compiled game file defines: the functions of a game file that did not
# compile, the platform layer's and the console libraries' C++ names (the
# voice engine, the graphics device's own functions, a library class), and
# game inline functions that no object keeps a copy of at this optimisation
# level (port/link.py keeps those through generated units).
CXX_GROUP = "C++ names (not compiled, platform, library, inline)"


def only_stubs(names, root=ROOT):
    """Of these outside names, the functions that have a body in src/stubs/
    and none in a C or C++ file of the port. The link leaves the stubs out
    and puts a stand-in in such a function's place, which stops the program
    at the first call. A comment or a test of the port's that names the
    function doesn't count as having one."""
    def text(folder, kinds):
        whole = "\n".join(p.read_text(errors="replace") for kind in kinds
                          for p in sorted((root / folder).rglob(kind))
                          if not p.stem.endswith("_test"))
        return re.sub(r"/\*.*?\*/|//[^\n]*", " ", whole, flags=re.S)
    stubs = set(re.findall(r"\b(\w+)\s*\(", text("src/stubs", ("*.cpp",))))
    port = set(re.findall(r"\w+", text("port", ("*.c", "*.cpp", "*.h"))))
    found = []
    for name in names:
        m = re.match(r"\?(\w+)@", name)
        if m and m.group(1) in stubs and m.group(1) not in port:
            found.append(m.group(1))
    return found


def symbol_survey(args, out_dir):
    """--objects: the external symbols the compiled game files need that no
    compiled game file defines, grouped: the port's runtime (port/compat),
    the host's C library, compiler support (names the compiler itself
    calls), the console's libraries by their C names, the platform layer's
    own port_ names, and C++ names (CXX_GROUP). Written to undefined.txt;
    returns the summary lines."""
    tool = nm_tool()
    objects = sorted((out_dir / "obj").glob("*.o"))
    if not tool or not objects:
        return ["objects: no objects or no nm tool"]
    defined, undefined = set(), {}
    for chunk in range(0, len(objects), 200):
        group = [str(o) for o in objects[chunk:chunk + 200]]
        p = subprocess.run([tool, "-A"] + group, capture_output=True, text=True, errors="replace")
        for line in p.stdout.splitlines():
            head, _, rest = line.partition(": ")
            parts = rest.split()
            if len(parts) == 2 and parts[0] == "U":
                undefined.setdefault(parts[1], set()).add(Path(head).stem)
            elif len(parts) == 3 and parts[1] not in ("U", "w", "v"):
                defined.add(parts[2])
    runtime = set()
    rt = ROOT / args.compat / "msvc_runtime.c"
    if rt.exists():
        text = rt.read_text()
        # msvc_runtime.c includes these private definitions in the same object.
        for header in (rt.parent / "runtime").glob("*.h"):
            text += "\n" + header.read_text()
        runtime = set(re.findall(r"^\w[\w\s\*]*?\b(\w+)\(", text, re.M)) | \
            set(re.findall(r"\.globl (\w+)", text)) | \
            set(re.findall(r'__asm__\("([^"]+)"\)', text))
    host = host_library_names()
    groups = {"port runtime": [], "host C library": [], "compiler support": [],
              "console library (C names)": [],
              "platform layer's own port_ names": [],
              CXX_GROUP: []}
    # names the compiler itself calls on the msvc targets (stack probes,
    # 64-bit division, the floating-point marker, pure virtual calls, ...)
    support_re = re.compile(r"^(_?_chkstk|__?alloca_probe|_?_all(div|rem|mul|shl|shr|dvrm)|_?_aull(div|rem|shr|dvrm)|"
                            r"_fltused|_purecall|__CxxFrameHandler\d*|__security_\w+|_tls_\w+|"
                            r"__tls_\w+|___?(div|mod|udiv|umod)di3|__x86\.\w+|_ftol\w*|__ftol\w*|"
                            r"_GLOBAL_OFFSET_TABLE_|\?\?_7type_info@@6B@|_Init_thread_\w+|atexit|"
                            r"memcpy|memset|memmove)$")
    # COFF objects (the msvc target) spell a C name with one more leading
    # underscore (_strlen, _Sleep@4); the groups are found by the C name,
    # and the list keeps the object's own
    coff = args.compiler == "clang" and args.target == "msvc"

    def c_name(name):
        return name[1:] if coff and name.startswith("_") else name

    # the runtime builds these for an ELF host only; a Windows build takes
    # them from Microsoft's C library
    elf_only = {"_chkstk", "_alldiv", "_aulldiv", "_allrem", "_aullrem"}
    for name in sorted(undefined):
        if name in defined:
            continue
        c = c_name(name)
        if c in runtime and not (coff and c in elf_only):
            groups["port runtime"].append(name)
        elif c.startswith("port_"):
            groups["platform layer's own port_ names"].append(name)
        elif support_re.match(c) and c not in ("memcpy", "memset", "memmove", "atexit"):
            groups["compiler support"].append(name)
        elif c in host or (coff and c == "_time32"):
            # (_time32: the Windows C library's name for the game's time,
            # port/compat/time.h)
            groups["host C library"].append(name)
        elif name.startswith("?") or name.startswith("_Z"):
            groups[CXX_GROUP].append(name)
        else:
            groups["console library (C names)"].append(name)
    lines = ["objects: %d object files; %d external names no compiled game file defines"
             % (len(objects), sum(len(v) for v in groups.values()))]
    # A console library function that some files call under one calling
    # convention and others under another (Microsoft's targets put the
    # convention into a C name: _f@8 is __stdcall, @f@8 __fastcall, f
    # __cdecl): its declarations disagree, which no single file shows, and
    # one implementation cannot serve both names.
    bases = {}
    for name in groups["console library (C names)"]:
        m = re.match(r"^[_@]?([A-Za-z]\w*?)(@\d+)?$", name)
        if m:
            bases.setdefault(m.group(1), []).append(name)
    clashes = sorted((b, n) for b, n in bases.items() if len(n) > 1)
    groups["console library names called under two conventions"] = \
        ["%s: %s" % (b, ", ".join("%s (%s)" % (x, ", ".join(sorted(undefined[x])[:6]))
                                  for x in sorted(n))) for b, n in clashes]
    text = []
    for kind, names in groups.items():
        lines.append("  %-52s %4d" % (kind, len(names)))
        if names and kind != CXX_GROUP:
            lines.append("      " + ", ".join(names[:60]) + (", ..." if len(names) > 60 else ""))
        text.append("## %s (%d)" % (kind, len(names)))
        text.extend("%s  (%d files)" % (n, len(undefined[n])) if n in undefined else n
                    for n in names)
    (out_dir / "undefined.txt").write_text("\n".join(text) + "\n")
    alone = only_stubs(groups[CXX_GROUP])
    if alone:
        lines.append("  a body in src/stubs/ alone, so the program stops at a call: %s" % ", ".join(alone))
    lines.append("  (every name, with the number of files using it: %s)"
                 % os.path.relpath(out_dir / "undefined.txt", ROOT))
    return lines


# ---------------------------------------------------------------------------
# The float print check (--runtime): a model of how Microsoft's C library of
# the console's compiler generation prints a double (port/compat/
# msvc_runtime.c describes the rules), written apart from the runtime's C
# code, and a harness that prints through the runtime.

PRINT_HARNESS = r"""
/* reads lines of a format and a double's bits in hex (an underscore in the
   format stands for a space) and prints each through _vsnprintf */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
int _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments);
static int print(char *buffer, size_t count, const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = _vsnprintf(buffer, count, format, arguments);
	va_end(arguments);
	return result;
}
int main(void)
{
	char format[64], text[2048];
	unsigned long long bits;
	while (scanf("%63s %llx", format, &bits) == 2) {
		double value;
		char *c;
		for (c = format; *c; c++)
			if (*c == '_')
				*c = ' ';
		memcpy(&value, &bits, sizeof(value));
		print(text, sizeof(text), format, value);
		printf("%s\n", text);
	}
	return 0;
}
"""

PRINT_FORMATS = ("%f", "%e", "%g", "%E", "%G", "%#g", "%5.3f", "%.1f", "%.2f", "%.3f",
                 "%.0f", "%.3e", "%.0e", "%.10g", "%.17g", "%.20f", "%.1g", "%+08.2f",
                 "%-10.3e", "% g", "%#.0e", "%.25e", "%#.0f", "%012.4f")


def model_digits(bits):
    """Microsoft's first step: sign, up to 17 digits rounded half up from the
    exact value (or the digit string of infinity or a NaN), and the number
    of digits before the point"""
    negative = bits >> 63
    exponent = (bits >> 52) & 0x7ff
    mantissa = bits & ((1 << 52) - 1)
    if exponent == 0x7ff:
        if not mantissa:
            return negative, "1#INF", 1
        if negative and mantissa == 1 << 51:
            return negative, "1#IND", 1
        return negative, "1#QNAN" if mantissa & (1 << 51) else "1#SNAN", 1
    if not exponent and not mantissa:
        return negative, "0", 1
    exact = abs(decimal.Decimal(struct.unpack("<d", struct.pack("<Q", bits))[0]))
    digits = "".join(map(str, exact.as_tuple().digits)).lstrip("0")
    point = exact.adjusted() + 1
    if len(digits) > 17:
        head = digits[:17]
        if digits[17] >= "5":
            head = str(int(head) + 1)
            if len(head) > 17:
                head, point = head[:17], point + 1
        digits = head
    return negative, digits.rstrip("0") or "0", point


def model_round(digits, point, count):
    """the second step: count digits, rounded half up on the next one (the
    letters of infinity and NaN included)"""
    n = max(count, 0)
    out = ["0"] + [digits[i] if i < len(digits) else "0" for i in range(n)]
    if 0 <= count < len(digits) and digits[count] >= "5":
        i = n
        while out[i] == "9":
            out[i] = "0"
            i -= 1
        out[i] = chr(ord(out[i]) + 1)
    if out[0] == "1":
        return "".join(out), point + 1
    return "".join(out[1:]), point


def model_print(fmt, bits):
    """one conversion as Microsoft's library prints it"""
    flags, width, precision, conversion = re.fullmatch(
        r"%([-+ #0]*)(\d*)(?:\.(\d+))?([eEfgG])", fmt).groups()
    precision = 6 if precision is None else int(precision)
    alternate = "#" in flags
    negative, digits, point = model_digits(bits)

    def at(text, i):
        return text[i] if 0 <= i < len(text) else "0"

    def fixed(text, point, decimals):
        out = "".join(at(text, i) for i in range(point)) if point > 0 else "0"
        if decimals > 0 or alternate:
            out += "."
        return out + "".join(at(text, point + i) for i in range(decimals))

    def scientific(text, exponent, decimals, upper):
        out = at(text, 0) + ("." if decimals > 0 or alternate else "")
        out += "".join(at(text, 1 + i) for i in range(decimals))
        return out + ("E" if upper else "e") + ("-" if exponent < 0 else "+") + "%03d" % abs(exponent)

    if conversion == "f":
        text, p = model_round(digits, point, precision + point)
        body = fixed(text, p, precision)
    elif conversion in "eE":
        text, p = model_round(digits, point, precision + 1)
        body = scientific(text, p - 1 if digits[0] != "0" else 0, precision, conversion == "E")
    else:
        precision = precision or 1
        text, p = model_round(digits, point, precision)
        exponent = p - 1
        if exponent < -4 or exponent >= precision:
            body = scientific(text, exponent, precision - 1, conversion == "G")
        else:
            body = fixed(text, p, precision - 1 - exponent)
        if not alternate and "." in body:
            head, tail = body.split(".", 1)
            fraction = re.match(r"[^eE]*", tail).group(0)
            rest = tail[len(fraction):]
            fraction = fraction.rstrip("0")
            body = head + ("." + fraction if fraction else "") + rest
    sign = "-" if negative else "+" if "+" in flags else " " if " " in flags else ""
    out = sign + body
    width = int(width) if width else 0
    if len(out) < width:
        if "-" in flags:
            out += " " * (width - len(out))
        elif "0" in flags:
            out = sign + "0" * (width - len(out)) + body
        else:
            out = " " * (width - len(out)) + out
    return out


def print_cases(count, seed=254):
    """random doubles of several kinds (no signalling NaN: a 32-bit host
    passes a double through the x87 unit, which makes it quiet)"""
    rng = random.Random(seed)

    def bits_of(value):
        return struct.unpack("<Q", struct.pack("<d", value))[0]

    special = (0, 1 << 63, 1, 0x7ff0000000000000, 0xfff0000000000000, 0x7ff8000000000000,
               0xfff8000000000000, 0xfff8000000000001, 0x7fefffffffffffff, 0x000fffffffffffff,
               bits_of(0.995), bits_of(9.9999995), bits_of(0.5), bits_of(1.25), bits_of(2.5))
    cases = []
    for _ in range(count):
        kind = rng.random()
        if kind < 0.25:
            bits = rng.getrandbits(64)
            if (bits >> 52) & 0x7ff == 0x7ff and bits & ((1 << 52) - 1):
                bits |= 1 << 51
        elif kind < 0.5:
            bits = bits_of(rng.randint(-10 ** 6, 10 ** 6) / rng.choice((1, 2, 4, 8, 16, 10, 100, 1000, 1024)))
        elif kind < 0.7:
            bits = bits_of(rng.uniform(-1, 1) * 10 ** rng.randint(-30, 30))
        elif kind < 0.8:
            bits = bits_of(float(rng.randint(0, 2 ** 63)))
        elif kind < 0.9:
            bits = rng.choice(special)
        else:
            bits = bits_of(round(rng.uniform(0, 100), rng.randint(0, 4)) +
                           rng.choice((0, 0.5, 0.05, 0.005, 0.0005)))
        cases.append((rng.choice(PRINT_FORMATS), bits))
    return cases


def run_print_check(args, out_dir, compiler, runtime_obj, env, log):
    """prints --print-cases random floats through the runtime and compares
    each with model_print; returns the exit status"""
    harness_src = out_dir / "print_harness.c"
    harness = str(out_dir / "print_harness")
    harness_src.write_text(PRINT_HARNESS.lstrip())
    cmd = compiler + [str(harness_src), runtime_obj, "-o", harness]
    p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
    log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
    if p.returncode != 0:
        print("--runtime: the print check's harness failed to build (exit %d)" % p.returncode)
        print((p.stdout + p.stderr).strip()[-3000:])
        return p.returncode
    cases = print_cases(args.print_cases)
    feed = "".join("%s %x\n" % (fmt.replace(" ", "_"), bits) for fmt, bits in cases)
    p = subprocess.run([harness], input=feed, env=env, capture_output=True, text=True, errors="replace")
    got = p.stdout.split("\n")
    wrong = []
    for i, (fmt, bits) in enumerate(cases):
        want = model_print(fmt, bits)
        have = got[i] if i < len(got) else "(no output)"
        if have != want:
            wrong.append("  %s of %016x: printed %r, the model has %r" % (fmt, bits, have, want))
    (out_dir / "print_check.txt").write_text(
        "%d cases, %d differ\n" % (len(cases), len(wrong)) + "\n".join(wrong) + "\n")
    print("%d of %d random float prints agree with the model of Microsoft's rules"
          % (len(cases) - len(wrong), len(cases)))
    for line in wrong[:10]:
        print(line)
    return 1 if wrong or p.returncode else 0


INTEGER_HARNESS = r"""
/* reads lines of an integer format and a 64-bit value in hex (an
   underscore in the format stands for a space), prints each through the
   runtime's _vsnprintf and through the host's snprintf with the same
   conversion in C99's spelling, and writes the two texts on one line,
   separated by a tab */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
int _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments);
static int print(char *buffer, size_t count, const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = _vsnprintf(buffer, count, format, arguments);
	va_end(arguments);
	return result;
}
int main(void)
{
	char format[64], host[80], ours[1024], theirs[1024];
	unsigned long long bits;
	while (scanf("%63s %llx", format, &bits) == 2) {
		size_t length = strlen(format), i = 0, j = 0;
		char conversion = format[length - 1];
		int wide = 0, precision = 0;
		for (i = 0; i < length; i++)
			if (format[i] == '_')
				format[i] = ' ';
		/* Microsoft's sizes in C99's spelling: I64 is ll, I32 and I none */
		for (i = 0; i < length; i++) {
			if (format[i] == '.')
				precision = 1;
			if (format[i] == 'I') {
				if (format[i + 1] == '6' && format[i + 2] == '4') {
					host[j++] = 'l';
					host[j++] = 'l';
					wide = 1;
					i += 2;
				} else if (format[i + 1] == '3' && format[i + 2] == '2') {
					i += 2;
				}
				continue;
			}
			if (format[i] == 'l' && format[i + 1] == 'l')
				wide = 1;
			/* %p: a %X of precision 8 unless the format gives one */
			if (format[i] == 'p') {
				if (!precision) {
					host[j++] = '.';
					host[j++] = '8';
				}
				host[j++] = 'X';
				continue;
			}
			host[j++] = format[i];
		}
		host[j] = 0;
		if (conversion == 'p') {
			print(ours, sizeof(ours), format, (void *)(size_t)(unsigned int)bits);
			snprintf(theirs, sizeof(theirs), host, (unsigned int)bits);
		} else if (wide) {
			print(ours, sizeof(ours), format, (long long)bits);
			snprintf(theirs, sizeof(theirs), host, (long long)bits);
		} else {
			print(ours, sizeof(ours), format, (int)(unsigned int)bits);
			snprintf(theirs, sizeof(theirs), host, (int)(unsigned int)bits);
		}
		printf("%s\t%s\n", ours, theirs);
	}
	return 0;
}
"""


def integer_cases(count, seed=258):
    """random integer conversions: flags, width, precision, Microsoft's and
    C99's sizes, and values near the edges of each size"""
    rng = random.Random(seed)
    edges = (0, 1, 7, 8, 9, 10, 15, 16, 0x7f, 0x80, 0xff, 0x7fff, 0x8000, 0xffff,
             0x7fffffff, 0x80000000, 0xffffffff, 0x100000000, 0x7fffffffffffffff,
             0x8000000000000000, 0xffffffffffffffff, 0xfffffffffffffffe)
    cases = []
    for _ in range(count):
        flags = "".join(rng.sample("-+ #0", rng.randint(0, 3)))
        width = "" if rng.random() < 0.4 else str(rng.randint(0, 30))
        r = rng.random()
        precision = "" if r < 0.4 else "." if r < 0.5 else "." + str(rng.randint(0, 30))
        conversion = rng.choice("diouxXdxp")
        size = "" if conversion == "p" else rng.choice(("", "", "h", "l", "I", "I32", "I64", "ll"))
        kind = rng.random()
        if kind < 0.3:
            value = rng.choice(edges)
        elif kind < 0.5:
            value = rng.randint(-1000, 1000) & 0xffffffffffffffff
        elif kind < 0.75:
            value = rng.getrandbits(32)
        else:
            value = rng.getrandbits(64)
        cases.append(("%" + flags + width + precision + size + conversion, value))
    return cases


def integer_prints(out_dir, compiler, runtime_obj, env, log, cases):
    """builds the integer harness on the host with the runtime object and
    prints the cases through both: [(the runtime's text, the host's)], or
    None when the harness does not build (it is reported)"""
    harness_src = out_dir / "integer_harness.c"
    harness = str(out_dir / "integer_harness")
    harness_src.write_text(INTEGER_HARNESS.lstrip())
    cmd = compiler + [str(harness_src), runtime_obj, "-o", harness]
    p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
    log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
    if p.returncode != 0:
        print("--runtime: the integer check's harness failed to build (exit %d)" % p.returncode)
        print((p.stdout + p.stderr).strip()[-3000:])
        return None
    feed = "".join("%s %x\n" % (fmt.replace(" ", "_"), value) for fmt, value in cases)
    p = subprocess.run([harness], input=feed, env=env, capture_output=True, text=True, errors="replace")
    got = p.stdout.split("\n")
    return [tuple((got[i] if i < len(got) else "(no output)\t").partition("\t")[::2])
            for i in range(len(cases))]


def run_integer_check(args, out_dir, compiler, runtime_obj, env, log):
    """prints --print-cases random integers through the runtime's _vsnprintf
    and through the host's snprintf, which follows the C standard's rules
    as the runtime does for integers, and compares the two; returns the
    exit status"""
    cases = integer_cases(args.print_cases)
    prints = integer_prints(out_dir, compiler, runtime_obj, env, log, cases)
    if prints is None:
        return 1
    wrong = []
    for (fmt, value), (ours, theirs) in zip(cases, prints):
        if ours != theirs:
            wrong.append("  %s of %x: the runtime printed %r, the host %r" % (fmt, value, ours, theirs))
    (out_dir / "integer_check.txt").write_text(
        "%d cases, %d differ\n" % (len(cases), len(wrong)) + "\n".join(wrong) + "\n")
    print("%d of %d random integer prints agree with the host's snprintf"
          % (len(cases) - len(wrong), len(cases)))
    for line in wrong[:10]:
        print(line)
    return 1 if wrong else 0


# The runtime test's second mode (msvc_runtime_test.cpp): with this in the
# environment the test releases an object that lies in a pool with delete,
# which the runtime's operator delete must refuse.
POOL_OBJECT_MODE = {"PORT_RUNTIME_TEST": "delete-pool-object"}
REFUSAL_RE = re.compile(r"port runtime: operator delete of 0x([0-9A-F]{8}), called from "
                        r"0x([0-9A-F]{8}): operator new did not return this address")


def refusal_check(returncode, stdout, stderr):
    """What the test's second mode did: (passed, a line to print). It
    passes when the runtime's message names the address the test printed
    first, the program ended with a failure status (abort: a signal on an
    ELF host, status 3 from a Windows C library) and operator delete did
    not return."""
    text = (stdout + "\n" + stderr).replace("\r", "")
    address = (stdout.replace("\r", "").split("\n") or [""])[0].strip()
    m = REFUSAL_RE.search(text)
    if "operator delete returned" in text or returncode == 0:
        why = "operator delete took the pool's address and returned"
    elif not m:
        why = "the program stopped without the runtime's message"
    elif m.group(1) != address:
        why = "the message names 0x%s, the object is at 0x%s" % (m.group(1), address)
    else:
        return True, ("operator delete refuses an object in a pool: the message names its address "
                      "(0x%s) and the call (0x%s), and the program stops there (exit %d)"
                      % (m.group(1), m.group(2), returncode))
    return False, "FAIL operator delete of an object in a pool: %s (exit %d)" % (why, returncode)


# The runtime test's third mode: with HALO2_PORT_ASSUME_STOP set, the first
# __assume(0) the program reaches (port/compat/msvc.h) is reported and ends
# it. The first run's report lines are checked too: one for each place the
# test says it reached.
ASSUME_MODE = {"PORT_RUNTIME_TEST": "assume-stop", "HALO2_PORT_ASSUME_STOP": "1"}
ASSUME_RE = re.compile(r"port runtime: __assume\(0\) reached at (\S+):(\d+) \((\w+)\): [^\n]*")


def assume_report_check(stdout, stderr):
    """The first run: each __assume(0) place reached reported once, by file,
    line and function, the program going on: (passed, a line to print)."""
    said = re.search(r"__assume\(0\) places reached: (\d+)", stdout)
    lines = [m for m in ASSUME_RE.finditer(stderr.replace("\r", "")) if "goes on with the next" in m.group(0)]
    places = {(m.group(1), m.group(2)) for m in lines}
    names = sorted({m.group(3) for m in lines})
    if said and lines and len(lines) == len(places) == int(said.group(1)) and \
            all(p[0].endswith("msvc_runtime_test.cpp") for p in places):
        return True, ("__assume(0) reached: %d places, each reported once (%s), and the program goes on"
                      % (len(places), ", ".join("%s line %s" % (m.group(3), m.group(2)) for m in lines)))
    return False, ("FAIL __assume(0) reports: the test reached %s places, the runtime wrote %d lines for %d (%s)"
                   % (said.group(1) if said else "no count of", len(lines), len(places), ", ".join(names)))


def assume_stop_check(returncode, stdout, stderr):
    """The third mode: the place reported and the program ended there:
    (passed, a line to print)."""
    text = (stdout + "\n" + stderr).replace("\r", "")
    m = ASSUME_RE.search(text)
    if "__assume(0) returned" in text or returncode == 0:
        why = "the program went on past the place"
    elif not m or "Stopping" not in m.group(0):
        why = "the program stopped without the runtime's message"
    else:
        return True, ("__assume(0) with HALO2_PORT_ASSUME_STOP: the program stops at the place "
                      "(%s, line %s; exit %d)" % (m.group(3), m.group(2), returncode))
    return False, "FAIL __assume(0) with HALO2_PORT_ASSUME_STOP: %s (exit %d)" % (why, returncode)


# The runtime test's fourth and fifth modes, in a second build of the test
# with clang's checks (type_check_flags): bools that hold 2 and 3 are read and
# functions are called through a pointer of another type; a function's frame
# is written past its variables.
TYPE_MODE = {"PORT_RUNTIME_TEST": "type-checks"}
STACK_MODE = {"PORT_RUNTIME_TEST": "stack-check"}
STACK_RE = re.compile(r"port runtime: a write past the variables of the function at 0x([0-9a-f]{8}): its stack frame "
                      r"held 0x([0-9a-f]{8}) in place of 0x([0-9a-f]{8})|\*\*\* stack smashing detected \*\*\*")
BOOL_READ_RE = re.compile(r"port runtime: bool read at (\S+):(\d+) holds 0x([0-9a-f]{2}): true on the console(, false)?")
FLOAT_CAST_RE = re.compile(r"port runtime: float to integer at (\S+):(\d+) of (\S+) to (\d+) bits: 0x([0-9a-f]+) in "
                           r"the console's x87 code, 0x([0-9a-f]+) here", re.M)
CALL_TYPE_RE = re.compile(r"port runtime: call at (\S+):(\d+) of 0x([0-9a-f]{8}) through '?([^\r\n]*?)'?\r?$", re.M)


def type_test_command(args, test_src, out_dir):
    """The test's compile command with every check, whatever the caller's
    environment asks for."""
    before = os.environ.get("HALO2_PORT_TYPE_CHECKS")
    os.environ["HALO2_PORT_TYPE_CHECKS"] = "1,float,stack"
    try:
        return command(args, test_src, out_dir)
    finally:
        if before is None:
            del os.environ["HALO2_PORT_TYPE_CHECKS"]
        else:
            os.environ["HALO2_PORT_TYPE_CHECKS"] = before


def type_report_check(returncode, stdout, stderr):
    """The fourth mode: each bool place reported once with what it holds (the
    one that holds 5 and then 4 once for each), the two functions of another
    type once each (and the one of the pointer's own type not), the two
    conversions that meet a value past 32 bits once each, with the first such
    value (and the byte's not, whose 0 is the same either way), and the reads
    and calls give what they give without the checks: (passed, a line to
    print)."""
    reads = [(m.group(3), bool(m.group(4))) for m in BOOL_READ_RE.finditer(stderr)]
    calls = [(m.group(1), m.group(2), m.group(3)) for m in CALL_TYPE_RE.finditer(stderr)]
    floats = [m.group(3, 4, 5, 6) for m in FLOAT_CAST_RE.finditer(stderr)]
    said = "type checks: reads 0110111010, sum 21, bool reports 4, call reports 2, float reports 2" in stdout
    if returncode == 0 and said and sorted(reads) == [("02", True), ("03", False), ("04", True), ("05", False)] and \
            len(calls) == len(set(calls)) == 2 and len({c[:2] for c in calls}) == 1 and \
            sorted(floats) == [("1e+030", "32", "0", "80000000"), ("3e+009", "32", "b2d05e00", "80000000")]:
        return True, ("type checks: bools that hold 2, 3, and 5 and then 4 reported once each, two functions "
                      "called through another type (line %s) once each, two floats that 32 bits cannot hold once "
                      "each, and the program goes on" % calls[0][1])
    return False, ("FAIL type checks: %d bool reads, %d calls and %d floats reported (exit %d): %s"
                   % (len(reads), len(calls), len(floats), returncode, stdout.strip()[-200:]))


def stack_report_check(returncode, stdout, stderr):
    """The fifth mode: the write inside the variables goes unreported, the one
    past them ends the program with the runtime's message (the C library's
    own for the linux target): (passed, a line to print)."""
    if returncode and "stack check: inside 0" in stdout and "returned" not in stdout and STACK_RE.search(stderr):
        return True, "stack check: a write past a function's variables is reported and ends the program there"
    return False, "FAIL stack check (exit %d): %s" % (returncode, (stdout + stderr).strip()[-200:])


def run_runtime_test(args):
    """--runtime: build port/compat/msvc_runtime_test.cpp as a game file is
    built in this mode (object code, not syntax only), the port's runtime
    (msvc_runtime.c) for the host's own 32-bit ABI, link them with the host's
    C library and run the test; where the test's operator delete is the
    runtime's (clang's msvc targets), run its second mode too (refusal_check);
    then the float print check (--print-cases). Returns the exit status."""
    out_dir = ROOT / "build" / "port" / args.tag
    out_dir.mkdir(parents=True, exist_ok=True)
    compat = args.compat
    test_src = compat + "/msvc_runtime_test.cpp"
    runtime_src = compat + "/msvc_runtime.c"
    env = dict(os.environ, LC_ALL="C", LANG="C")
    # the runtime as the link builds a port C file: float arithmetic in the
    # SSE unit (HOST_FP_FLAGS), and the stack realigned on entry
    # to each function (-mstackrealign, as the runtime's RUNTIME_CC has it):
    # the game's code keeps the stack 4-byte aligned, as Microsoft's ABI
    # does, and the SSE code keeps some locals at 16 bytes with aligned
    # moves (without it the msvc-elf test faults in the float print)
    if args.compiler == "gcc":
        runtime_cmd = ["gcc", "-m32", "-std=c99", "-O1"] + HOST_FP_FLAGS + ["-mstackrealign", "-c", runtime_src]
        game = command(args, test_src, out_dir)
        link_cmd = ["g++", "-m32"]
    else:
        if args.target == "msvc":
            # COFF objects: a Windows program, linked with lld-link
            return run_windows_runtime_test(args)
        runtime_cmd = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1"] + HOST_FP_FLAGS + ["-mstackrealign", "-c",
                                                                                         runtime_src]
        game = command(args, test_src, out_dir)
        # the msvc targets' code is not position-independent
        link_cmd = ["clang++", "--target=i686-linux-gnu", "-no-pie"]
    game = [c for c in game if c != "-fsyntax-only" and not c.startswith("-fmax-errors")
            and not c.startswith("-ferror-limit")]
    game = game[:-1] + ["-O" + args.opt, "-c", game[-1]]
    runtime_obj = str(out_dir / "msvc_runtime.o")
    test_obj = str(out_dir / "msvc_runtime_test.o")
    exe = str(out_dir / "msvc_runtime_test")
    steps = [("runtime", runtime_cmd + ["-o", runtime_obj]),
             ("test", game + ["-o", test_obj]),
             ("link", link_cmd + [test_obj, runtime_obj, "-o", exe]),
             ("run", [exe])]
    log = []
    status = 0
    built = False
    for name, cmd in steps:
        p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        built = built or name == "runtime" and p.returncode == 0
        if p.returncode != 0:
            status = p.returncode
            print("--runtime: %s step failed (exit %d)" % (name, p.returncode))
            print((p.stdout + p.stderr).strip()[-3000:])
            break
        if name == "run":
            print(p.stdout.strip())
            passed, line = assume_report_check(p.stdout, p.stderr)
            print(line)
            status = status or (0 if passed else 1)
            q = subprocess.run(cmd, cwd=ROOT, env=dict(env, **ASSUME_MODE), capture_output=True,
                               text=True, errors="replace")
            log.append("$ %s %s\n" % (" ".join("%s=%s" % kv for kv in ASSUME_MODE.items()),
                                       " ".join(cmd)) + q.stdout + q.stderr)
            passed, line = assume_stop_check(q.returncode, q.stdout, q.stderr)
            print(line)
            status = status or (0 if passed else 1)
            if args.compiler == "clang" and args.target == "msvc-elf":
                # the test's operator delete is the runtime's here
                q = subprocess.run(cmd, cwd=ROOT, env=dict(env, **POOL_OBJECT_MODE), capture_output=True,
                                   text=True, errors="replace")
                log.append("$ %s %s\n" % (" ".join("%s=%s" % kv for kv in POOL_OBJECT_MODE.items()),
                                           " ".join(cmd)) + q.stdout + q.stderr)
                passed, line = refusal_check(q.returncode, q.stdout, q.stderr)
                print(line)
                status = status or (0 if passed else 1)
            if args.compiler == "clang":
                # the fourth mode: the test again, built with clang's checks
                checked = exe + "_checks"
                build = type_test_command(args, test_src, out_dir)
                build = [c for c in build if c != "-fsyntax-only" and not c.startswith("-ferror-limit")]
                build = build[:-1] + ["-O" + args.opt, "-c", build[-1], "-o", checked + ".o"]
                for cmd, more in ((build, {}), (link_cmd + [checked + ".o", runtime_obj, "-o", checked], {}),
                                  ([checked], TYPE_MODE)):
                    q = subprocess.run(cmd, cwd=ROOT, env=dict(env, **more), capture_output=True, text=True,
                                       errors="replace")
                    log.append("$ " + " ".join(cmd) + "\n" + q.stdout + q.stderr)
                    if q.returncode:
                        break
                built_checks = q.args == [checked]
                passed, line = type_report_check(q.returncode, q.stdout, q.stderr)
                print(line)
                status = status or (0 if passed else 1)
                if built_checks:
                    q = subprocess.run([checked], cwd=ROOT, env=dict(env, **STACK_MODE), capture_output=True,
                                       text=True, errors="replace")
                    log.append("$ PORT_RUNTIME_TEST=stack-check " + checked + "\n" + q.stdout + q.stderr)
                    passed, line = stack_report_check(q.returncode, q.stdout, q.stderr)
                    print(line)
                    status = status or (0 if passed else 1)
    # the print check needs only the runtime, so it runs whatever the test did
    if built and args.print_cases > 0:
        status = run_print_check(args, out_dir, runtime_cmd[:runtime_cmd.index("-c")],
                                 runtime_obj, env, log) or status
        status = run_integer_check(args, out_dir, runtime_cmd[:runtime_cmd.index("-c")],
                                   runtime_obj, env, log) or status
    (out_dir / "runtime.log").write_text("\n".join(log))
    return status


def run_host_differences(args):
    """--host-differences: build port/compat/host_differences_test.c as host
    code (gcc -m32, or clang for the host's i686-linux-gnu target, with the
    math library) and run it; its output goes to
    build/port/<tag>/host_differences.txt. Returns the exit status."""
    out_dir = ROOT / "build" / "port" / args.tag
    out_dir.mkdir(parents=True, exist_ok=True)
    src = args.compat + "/host_differences_test.c"
    exe = str(out_dir / "host_differences_test")
    if args.compiler == "gcc":
        build = ["gcc", "-m32"]
    else:
        build = ["clang", "--target=i686-linux-gnu"]
    build += ["-std=c99", "-O1", src, "-lm", "-o", exe]
    env = dict(os.environ, LC_ALL="C", LANG="C")
    log = []
    for cmd in (build, [exe]):
        p = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout + p.stderr)
        if p.returncode != 0:
            print("--host-differences: %s failed (exit %d)" % (cmd[0], p.returncode))
            print((p.stdout + p.stderr).strip()[-3000:])
            (out_dir / "host_differences.txt").write_text("\n".join(log))
            return p.returncode
    print(p.stdout.strip())
    (out_dir / "host_differences.txt").write_text("\n".join(log))
    return 0


# ---------------------------------------------------------------------------
# The Windows link of the whole game (--windows-link, after --objects with
# the msvc target).

# The port's Windows start-up (port/runtime/windows): start.c is every
# Windows image's entry point (WINDOWS_ENTRY) in place of the static part of
# Microsoft's C library, which a Linux host does not have: it sets the crash
# report (status 3) and the system timer's 1 ms period, has the C library
# DLL make the arguments, runs the C++ initializers, calls main (a main
# under the plain symbol "main", as port/link/start.cpp gives it, too) and
# gives glibc's on_exit, with the status exit was called with. With
# HALO2_PORT_WINDOWS_SECONDS it says when it calls main and ends the
# program after that many seconds (the probe never stops a Wine process).
# Each C library DLL has a part of its own that goes with it:
# start_msvcrt.c, and start_ucrtbase.c, which also holds the five C calls
# the game makes by name that ucrtbase.dll does not export (atexit,
# printf, fscanf, sprintf, vsprintf). port/runtime/test.py builds and
# tests the same files (its start-up test runs every mode with both DLLs).
WINDOWS_START = "port/runtime/windows/start.c"
WINDOWS_START_LIBRARY = {"msvcrt": "port/runtime/windows/start_msvcrt.c",
                         "ucrtbase": "port/runtime/windows/start_ucrtbase.c"}
WINDOWS_ENTRY = "port_windows_start"
WINDOWS_START_CC = ["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1", "-w"] + HOST_FP_FLAGS
# lld-link's flags for the whole game's Windows image, the entry point
# (/ENTRY:WINDOWS_ENTRY) apart: a 32-bit console program; no default
# library (the start-up above stands in for the static part of Microsoft's
# C library); no table of safe exception handlers (the game's objects
# have none); addresses above 2 GB allowed (the game's physical memory at
# 0x80061000 and the graphics memory's twin views lie there); an 8 MB
# main thread stack, a Linux main thread's by default (Windows's default
# is 1 MB); the map's names as the objects have them. windows_link() uses
# this list, and port/link.py's Windows mode reads it from here
WINDOWS_LINK_FLAGS = ["/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE", "/NODEFAULTLIB", "/SAFESEH:NO",
                      "/LARGEADDRESSAWARE", "/STACK:8388608", "/DEMANGLE:NO"]


def windows_start_objects(win, run):
    """builds the start-up's files in win: {"start": object, "msvcrt": ...,
    "ucrtbase": ...}, or (None, the file that does not compile)"""
    objects = {}
    for key, src in [("start", WINDOWS_START)] + sorted(WINDOWS_START_LIBRARY.items()):
        obj = win / ("start_" + key + ".obj")
        if run(WINDOWS_START_CC + ["-c", src, "-o", str(obj)]).returncode:
            return None, src
        objects[key] = obj
    return objects, None


# the port's own C files on Windows: built as the runtime's are, with only
# the compiler's own headers and the platform layer. A file that includes
# the host's C library headers (or POSIX's) is then built once more with
# the runtime's stand-in headers first on the include path
# (port/runtime/windows: each leads to the runtime's host layer,
# host_windows.h, whose calls host_windows.c defines); a file that fails
# that too has no Windows build yet
WINDOWS_PORT_CC = ["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1", "-w", "-msse2",
                   "-fms-extensions", "-Iport/platform"]
WINDOWS_HOST_HEADERS = "port/runtime/windows"
# a zero-filled stand-in for each missing global, this large (the probe
# does not size them; port/link.py does)
WINDOWS_DATA_STAND_IN = 65536


def load_runtime_test():
    """port/runtime/test.py as a module (its Windows file list, compiler
    command and import library maker), or None"""
    path = ROOT / "port" / "runtime" / "test.py"
    if not path.exists():
        return None
    import importlib.util
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location("port_runtime_test", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def port_own_sources():
    """every source file of the port's own code (port/<folder>/*.c and
    *.cpp, tests left out), as port/link.py takes them"""
    files = []
    for pat in ("port/*/*.c", "port/*/*.cpp"):
        for path in sorted(glob.glob(str(ROOT / pat))):
            rel = os.path.relpath(path, ROOT)
            base = os.path.basename(rel)
            if "_test." in base or "_test_" in base:
                continue
            files.append(rel)
    return files


def folder_linux_command(folder):
    """the C command a port folder builds its host code with on Linux (its
    Python files' RUNTIME_CC list, as port/link.py reads it), or clang for
    i686-linux-gnu"""
    import ast
    for py in sorted(glob.glob(str(ROOT / folder / "*.py"))):
        try:
            tree = ast.parse(Path(py).read_text(errors="replace"))
        except (OSError, SyntaxError, ValueError):
            continue
        for node in tree.body:
            if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "RUNTIME_CC"
                                                    for t in node.targets):
                try:
                    flags = ast.literal_eval(node.value)
                except ValueError:
                    continue
                if isinstance(flags, list) and flags and flags[0] in ("clang", "gcc"):
                    return [f for f in flags if not f.startswith("-W") and f != "-g"] + ["-w"]
    return ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-w", "-Iport/platform"]


def coff_names(tools, objects, run, step=200):
    """{object: (its defined names, {name: nm type letter}; its undefined
    names)}. One start of nm reads up to step objects (-A puts each line's
    object in front of it): starting it takes far longer than reading an
    object's names."""
    names = dict((obj, ({}, set())) for obj in objects)
    by_path = dict((str(obj), obj) for obj in names)
    paths = list(by_path)
    for i in range(0, len(paths), step):
        for line in run([tools["nm"], "-A"] + paths[i:i + step]).stdout.splitlines():
            path, colon, rest = line.partition(": ")
            while colon and path not in by_path:     # a folder's name with a colon in it
                more, colon, rest = rest.partition(": ")
                path += ": " + more
            if not colon:
                continue
            defined, undefined = names[by_path[path]]
            parts = rest.split(None, 2)
            if len(parts) == 3 and parts[1] in "TDBR":
                defined[parts[2]] = parts[1]
            elif len(parts) == 2 and parts[0] == "U":
                undefined.add(parts[1])
    return names


def read_link_map(map_file):
    """lld-link's map (Microsoft's form): [(address, name, object)] sorted,
    and {name: object}"""
    rows, owner = [], {}
    if not map_file.exists():
        return rows, owner
    for line in map_file.read_text(errors="replace").splitlines():
        parts = line.split()
        if len(parts) >= 4 and re.match(r"^[0-9a-f]{4}:[0-9a-f]{8}$", parts[0]) and \
                re.match(r"^[0-9a-f]{8,16}$", parts[2]):
            rows.append((int(parts[2], 16), parts[1], parts[-1]))
            owner.setdefault(parts[1], parts[-1])
    rows.sort()
    return rows, owner


def pe_image_size(image):
    """a Windows image's size in memory (its PE header's SizeOfImage), or 0"""
    try:
        data = image.read_bytes()[:4096]
        nt = struct.unpack_from("<I", data, 0x3c)[0]
        return struct.unpack_from("<I", data, nt + 80)[0]
    except (OSError, struct.error):
        return 0


def where_in_map(rows, address):
    """the map's name that contains an address, with the offset (a C++
    name demangled)"""
    best = None
    for a, name, obj in rows:
        if a > address:
            break
        best = (a, name, obj)
    if not best:
        return "0x%08x (outside the image's names)" % address
    name = best[1]
    und = find_tool("llvm-undname", "llvm-undname-18") if name.startswith("?") else None
    if und:
        out = subprocess.run([und, name], capture_output=True, text=True).stdout.split("\n")
        if len(out) > 1 and out[1].strip():
            name = out[1].strip()
    return "%s+0x%x (%s)" % (name, address - best[0], best[2])

# where a Wine installation keeps its 32-bit Windows DLLs; only their export
# tables are read, to make import libraries
WINDOWS_DLL_DIRS = ("/usr/lib/i386-linux-gnu/wine/i386-windows", "/usr/lib/wine/i386-windows",
                    "/opt/wine-stable/lib/wine/i386-windows",
                    "/opt/wine-staging/lib/wine/i386-windows",
                    "/opt/wine-devel/lib/wine/i386-windows")
# the C libraries tried one at a time: the older system library and today's
WINDOWS_C_LIBRARIES = ("msvcrt", "ucrtbase")
# linked every time: they stand in for the static part of Microsoft's C
# library (the stack probe, the 64-bit helpers, the floating-point marker)
WINDOWS_SYSTEM_LIBRARIES = ("ntdll", "kernel32", "winmm")
# the system DLLs whose import libraries name the standard calls with their
# argument bytes (windows_decorated_libraries): kernel32 and ws2_32 hold the
# game's namesakes, the runtime and the start-up import from kernel32,
# ntdll and winmm (the timer period), and the window from user32, gdi32 and
# imm32. A library whose calls no object asks for is not imported
WINDOWS_DECORATED_LIBRARIES = ("kernel32", "ntdll", "ws2_32", "winmm", "user32", "gdi32", "imm32")
# the COFF names of those helpers (their beginnings): ntdll.dll's are meant
WINDOWS_NTDLL_HELPERS = ("__all", "__aull", "__chkstk", "__alloca_probe", "__ftol")


def find_tool(*names):
    for name in names:
        path = shutil.which(name)
        if path:
            return path
    return None


def windows_tools():
    """the LLVM tools a Windows link needs, or None"""
    tools = {"lld": find_tool("lld-link", "lld-link-18"),
             "readobj": find_tool("llvm-readobj", "llvm-readobj-18"),
             "dlltool": find_tool("llvm-dlltool", "llvm-dlltool-18"),
             "nm": nm_tool()}
    return tools if all(tools.values()) else None


def windows_dll_dir(args):
    """the folder of 32-bit Windows DLLs whose export lists make the import
    libraries (--windows-dlls, or a Wine installation's), or None"""
    dll_dir = getattr(args, "windows_dlls", None) or \
        next((d for d in WINDOWS_DLL_DIRS if os.path.isdir(d)), None)
    return dll_dir if dll_dir and os.path.isdir(dll_dir) else None


def windows_import_libraries(tools, dll_dir, win, run):
    """an import library for each C library and system DLL in dll_dir, made
    with llvm-dlltool from the DLL's export list (only the export table is
    read): {name: (library path, the COFF names it gives)}"""
    libs = {}
    for name in WINDOWS_C_LIBRARIES + WINDOWS_SYSTEM_LIBRARIES:
        dll = os.path.join(dll_dir, name + ".dll")
        if not os.path.exists(dll):
            continue
        exports = re.findall(r"^\s*Name: (\S+)$", run([tools["readobj"], "--coff-exports", dll]).stdout,
                             re.M)
        definition = win / (name + ".def")
        definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(exports)))
        lib = win / (name + ".lib")
        if run([tools["dlltool"], "-m", "i386", "-d", str(definition), "-l", str(lib),
                "-D", name + ".dll"]).returncode == 0:
            # the COFF names: one more leading underscore for a C name
            libs[name] = (lib, set(e if e.startswith("?") else "_" + e for e in exports))
    return libs


def windows_decorated_libraries(tools, dll_dir, win, run, objects):
    """import libraries for the system DLLs (WINDOWS_DECORATED_LIBRARIES)
    in which every standard call the objects define (_Name@N: the game's
    namesakes, which the port's own objects give) or import (__imp__Name@N:
    the host calls of the runtime and of the start-up) carries its argument
    bytes, as a Windows SDK's import library gives them (_Sleep@4); the
    DLL's own name stays Sleep. Returns (the libraries, {name: bytes} for
    the names defined, {symbol: the object defining it}, {name: the DLL}
    for the namesakes)."""
    own, owner, imported = {}, {}, {}
    for obj, (defined, undefined) in coff_names(tools, objects, run).items():
        for s in defined:
            m = re.match(r"^_(\w+)@(\d+)$", s)
            if m:
                own[m.group(1)] = int(m.group(2))
                owner[s] = obj.name
        for s in undefined:
            m = re.match(r"^__imp__(\w+)@(\d+)$", s)
            if m:
                imported[m.group(1)] = int(m.group(2))
    system, namesakes = [], {}
    for name in WINDOWS_DECORATED_LIBRARIES:
        dll = os.path.join(dll_dir, name + ".dll")
        if not os.path.exists(dll):
            continue
        exports = set(re.findall(r"^\s*Name: (\S+)$", run([tools["readobj"], "--coff-exports", dll]).stdout, re.M))
        decorated = dict((n, b) for n, b in list(own.items()) + list(imported.items()) if n in exports)
        lines = [("%s@%d" % (e, decorated[e])) if e in decorated else e for e in sorted(exports)]
        definition = win / (name + ".decorated.def")
        definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (name, "\n".join(lines)))
        lib = win / (name + ".decorated.lib")
        if run([tools["dlltool"], "-m", "i386", "-k", "-d", str(definition), "-l", str(lib),
                "-D", name + ".dll"]).returncode == 0:
            system.append(lib)
        for n in own:
            if n in exports:
                namesakes[n] = name
    return system, own, owner, namesakes


def windows_runtime_command(args, obj):
    """the command that compiles the port's runtime for i686-pc-windows-msvc.
    On Windows the runtime calls only plain C functions (no header's form
    of stderr, no thread-local storage: those parts are for an ELF host),
    whose declarations are the same in every C library's headers for 32-bit
    x86, so the host's headers stand in for Windows's. Float arithmetic in
    the SSE unit (HOST_FP_FLAGS), as on Linux."""
    cmd = ["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1"] + HOST_FP_FLAGS + ["-c",
           args.compat + "/msvc_runtime.c", "-o", str(obj)]
    for d in host_include_dirs():
        cmd += ["-idirafter", d]
    return cmd


def keep_unit_prefix_map(unit):
    """[] or one more -fmacro-prefix-map for a keep unit of port/link.py's.
    A unit includes its game file by the absolute path of the tree link.py
    ran in. Made in another tree (a scratch tree whose src is a link to
    this worktree's), its __FILE__ strings name that tree, so their
    constants' names differ from the game object's and the unit is not
    used ("lacks N of its file's names"). Mapping that tree's root away,
    as this worktree's own is, gives the game object's strings again."""
    try:
        text = unit.read_text(errors="replace")
    except OSError:
        return []
    m = re.search(r'^\s*#\s*include\s+"(/[^"]*)/src/%s\.cpp"' % re.escape(unit.stem), text, re.M)
    if not m or m.group(1) == str(ROOT):
        return []
    return ["-fmacro-prefix-map=%s/=" % m.group(1)]


def windows_link(args, out_dir):
    """--windows-link: the whole game linked as a Windows program. The msvc
    target's COFF objects (out_dir/obj) are linked with lld-link with the
    port's own code built for Windows: the compiler layer's runtime
    (msvc_runtime.c, the host's C headers standing in for Windows's), the
    runtime's Windows files (port/runtime/test.py's WINDOWS_RUNTIME: files,
    threads, clocks, memory, the console calls, input and the scripted
    gamepad, over host_windows.c), every other port C++ file as a game
    object (port/link/start.cpp, port/online) and every other port C file
    that builds with only the compiler's own headers (the rest need the
    host's C library headers and have no Windows build yet; each is listed
    with the first header it misses). With --keep-units, the inline
    functions other files call come from port/link.py's generated units
    (build/port/<link tag>/keep/*.cpp), compiled for the msvc target, each
    replacing its file's object when it defines every name the file's own
    did, as port/link.py does on Linux.

    Import libraries come from the export lists of Wine's 32-bit DLLs (only
    the export tables are read): once for each Windows C library (msvcrt,
    then ucrtbase), with kernel32, ntdll and ws2_32 beside it, in which the
    names the port's objects define that a system DLL also exports (the
    game's 46 namesakes) carry their argument bytes as a Windows SDK's
    import library gives them (_Sleep@4), so the system library does offer
    each one; the port's objects come first on the link line, and the map
    must show each namesake defined by the port's object and none imported.
    Missing names are allowed (/FORCE:UNRESOLVED) and listed by the port
    folder whose Linux build defines them.

    With --windows-run SECONDS, the msvcrt image is linked once more with a
    stand-in for every missing function (it writes its name and its
    caller, and ends the program) and a zero-filled one for every missing
    global, and run under Wine (only in a prefix that needs no update), with
    HALO2_PORT_ROOT a fresh folder; the program ends itself after SECONDS.
    The run's drives are deleted after it. Returns the summary lines; the
    maps, logs and lists go to out_dir/windows."""
    tools = windows_tools()
    if not tools:
        return ["windows link: needs lld-link, llvm-readobj, llvm-dlltool and llvm-nm"]
    lld = tools["lld"]
    dll_dir = windows_dll_dir(args)
    if not dll_dir:
        return ["windows link: no folder of 32-bit Windows DLLs found (--windows-dlls DIR)"]
    win = out_dir / "windows"
    if win.exists():
        shutil.rmtree(win)
    win.mkdir()
    port_dir = win / "port"
    port_dir.mkdir()
    env = dict(os.environ, LC_ALL="C", LANG="C")
    log = []

    def run(cmd, **kw):
        p = subprocess.run(cmd, cwd=ROOT, env=kw.pop("env", env), capture_output=True, text=True,
                           errors="replace", **kw)
        log.append("$ " + " ".join(str(c) for c in cmd) + "\n" + p.stdout + p.stderr)
        return p

    def done(lines):
        (win / "windows_link.log").write_text("\n".join(log))
        return lines

    rt = load_runtime_test()
    runtime_files = ["port/runtime/" + f for f in (rt.WINDOWS_RUNTIME if rt else [])]
    runtime_cc = list(rt.WINDOWS_CC) if rt else list(WINDOWS_PORT_CC)
    game_cxx = [c for c in command(args, "-", out_dir)[:-1] if c != "-fsyntax-only"] + ["-O" + args.opt]

    # 1. the port's own code for Windows
    def obj_of(src):
        return port_dir / (src.replace("/", "__").rsplit(".", 1)[0] + ".obj")

    # --windows-source PORTFILE=FILE: FILE built in PORTFILE's place (a
    # scratch form of somebody else's file, measured without changing it);
    # its own folder's headers stay reachable through -I
    scratch_sources = {}
    for pair in getattr(args, "windows_source", None) or []:
        port_file, _, scratch = pair.partition("=")
        if not scratch or not (ROOT / port_file).exists() or not os.path.exists(scratch):
            return ["windows link: --windows-source wants PORTFILE=FILE, both existing (%s)" % pair]
        scratch_sources[port_file] = scratch

    def source_args(src):
        if src not in scratch_sources:
            return ["-c", src]
        return ["-I" + os.path.dirname(src), "-c", scratch_sources[src]]

    jobs = []                                   # (source, object, command, kind)
    compat_obj = port_dir / "port__compat__msvc_runtime.obj"
    jobs.append(("port/compat/msvc_runtime.c", compat_obj, windows_runtime_command(args, compat_obj), "compat"))
    for src in runtime_files:
        jobs.append((src, obj_of(src), runtime_cc + ["-c", src, "-o", str(obj_of(src))], "runtime"))
    not_windows = []
    for src in port_own_sources():
        if src == "port/compat/msvc_runtime.c" or src in runtime_files:
            continue
        if src.startswith("port/runtime/"):
            not_windows.append((src, "a Linux backend (not in the runtime's Windows list)"))
            continue
        if src.endswith(".cpp"):
            jobs.append((src, obj_of(src), game_cxx + source_args(src) + ["-o", str(obj_of(src))], "c++"))
        else:
            jobs.append((src, obj_of(src), WINDOWS_PORT_CC + source_args(src) + ["-o", str(obj_of(src))], "c"))
    with concurrent.futures.ThreadPoolExecutor(max(1, args.jobs)) as pool:
        results = list(pool.map(lambda j: (j, run(j[2])), jobs))
        # a C file that lacks a C or POSIX header: once more over the
        # runtime's stand-in headers
        if (ROOT / WINDOWS_HOST_HEADERS).is_dir():
            again = [(src, obj, WINDOWS_PORT_CC + ["-I" + WINDOWS_HOST_HEADERS] + source_args(src) + ["-o", str(obj)],
                      "c-host")
                     for (src, obj, cmd, kind), p in results
                     if kind == "c" and p.returncode != 0 and re.search(r"'[\w./]+' file not found", p.stderr)]
            second = dict((j[0], (j, run_p)) for j, run_p in pool.map(lambda j: (j, run(j[2])), again))
            results = [second.get(j[0], (j, p)) for j, p in results]
    port_objects, built, kind_of = [], {}, {}
    for (src, obj, cmd, kind), p in results:
        if p.returncode == 0:
            port_objects.append(obj)
            built[src] = kind
            kind_of[obj] = kind
            continue
        if kind in ("compat", "runtime"):
            return done(["windows link: %s does not compile for i686-pc-windows-msvc (%s)"
                         % (src, os.path.relpath(win / "windows_link.log", ROOT))])
        header = re.search(r"'([\w./]+)' file not found", p.stderr)
        m = re.search(r"error: (.*)", p.stderr)
        not_windows.append((src, ("needs <%s>" % header.group(1)) if header else
                            ("does not compile: " + (m.group(1)[:120] if m else "?"))))
    # the runtime's objects first, then the other port objects
    order = {"runtime": 0, "compat": 1, "c": 2, "c-host": 2, "c++": 3}
    port_objects.sort(key=lambda o: (order[kind_of[o]], o.name))

    # 2. the game's objects, with port/link.py's keep units in place of their files' objects
    objects = sorted((out_dir / "obj").glob("*.o"))
    kept_lines = []
    keep_dir = getattr(args, "keep_units", None)
    if keep_dir:
        kdir = Path(keep_dir) if os.path.isabs(keep_dir) else ROOT / keep_dir
        if (kdir / "keep").is_dir():
            kdir = kdir / "keep"
        units = sorted(kdir.glob("*.cpp"))
        kout = win / "keep"
        kout.mkdir()
        kcmd = game_cxx + ["-fmacro-prefix-map=%s/=" % ROOT, "-fno-file-reproducible"]

        def keep_one(unit):
            obj = kout / (unit.stem + ".o")
            return unit, obj, run(kcmd + keep_unit_prefix_map(unit) + ["-c", "-o", str(obj), str(unit)])
        with concurrent.futures.ThreadPoolExecutor(max(1, args.jobs)) as pool:
            kres = list(pool.map(keep_one, units))
        by_stem = dict((o.stem, o) for o in objects)
        names = coff_names(tools, [o for unit, obj, p in kres if p.returncode == 0 and unit.stem in by_stem
                                   for o in (by_stem[unit.stem], obj)], run)
        replaced, refused = 0, []
        for unit, obj, p in kres:
            own = by_stem.get(unit.stem)
            if p.returncode != 0 or own is None:
                refused.append(unit.name + (" (does not compile)" if p.returncode else " (no such game object)"))
                continue
            lacks = set(names[own][0]) - set(names[obj][0])
            if lacks:
                refused.append(unit.name + " (lacks %d of its file's names)" % len(lacks))
                continue
            objects[objects.index(own)] = obj
            replaced += 1
        kept_lines.append("  keep units from %s: %d of %d compiled for the msvc target and used in place of "
                          "their files' objects%s" % (os.path.relpath(kdir, ROOT), replaced, len(units),
                                                      "; not used: " + ", ".join(refused) if refused else ""))

    # 3. the start-up (port/runtime/windows: start.c and the part for each C
    # library DLL)
    start_objects, bad = windows_start_objects(win, run)
    if not start_objects:
        return done(["windows link: the start-up's %s does not compile" % bad])

    # 4. the names the port's objects define, and the import libraries:
    # each namesake decorated in its system library, and each call the
    # runtime and the start-up import
    c_libraries = windows_import_libraries(tools, dll_dir, win, run)
    system, own, owner, namesakes = windows_decorated_libraries(
        tools, dll_dir, win, run, list(port_objects) + list(start_objects.values()))
    if not any(n in c_libraries for n in WINDOWS_C_LIBRARIES):
        return done(["windows link: no C library DLL (%s) in %s" % (", ".join(WINDOWS_C_LIBRARIES), dll_dir)])

    # the folders whose Linux build defines a name (for the port files with
    # no Windows build): {COFF name: (folder, kind)}
    linux_names = {}
    ldir = win / "linux"
    ldir.mkdir()
    for src, why in not_windows:
        if not src.endswith(".c"):
            continue
        obj = ldir / (src.replace("/", "__")[:-2] + ".o")
        if run(folder_linux_command(os.path.dirname(src)) + ["-c", src, "-o", str(obj)]).returncode:
            continue
        for line in run([tools["nm"], "--defined-only", str(obj)]).stdout.splitlines():
            parts = line.split()
            if len(parts) == 3 and parts[1].isupper():
                kind = "function" if parts[1] == "T" else "data"
                name = parts[2]
                coff = name if name.startswith(("_", "?", "@")) and "@" in name else "_" + name
                for n in {coff, name}:
                    linux_names.setdefault(n, (os.path.dirname(src), kind))

    # the port's objects come first in every link: of a name both one of
    # them and a game object define, the first definition is the one
    # /FORCE:MULTIPLE keeps (see "overridden" below)
    always = []

    def link(c_library, image, extra=()):
        response = win / (image.stem + ".rsp")
        starts = [start_objects["start"], start_objects[c_library]]
        response.write_text("\n".join('"%s"' % o for o in list(port_objects) + objects + starts) + "\n")
        return run([lld] + WINDOWS_LINK_FLAGS + ["/ENTRY:" + WINDOWS_ENTRY,
                    "/MAP:" + str(image.with_suffix(".map")), "/OUT:" + str(image)] + always + list(extra) +
                   ["@" + str(response), str(c_libraries[c_library][0])] + [str(l) for l in system])

    def defined_twice(text):
        found = {}
        for m in re.finditer(r"duplicate symbol: (.*)\n((?:>>> .*\n?)*)", text):
            found.setdefault(m.group(1).strip(), set()).update(re.findall(r">>> defined at (\S+)", m.group(2)))
        return found

    lines = ["windows link of the whole game (lld-link; import libraries from the DLLs in %s, the namesakes "
             "decorated; %d game objects):" % (dll_dir, len(objects))]
    for port_file, scratch in sorted(scratch_sources.items()):
        lines.append("  %s built from %s in its place (--windows-source)%s"
                     % (port_file, scratch, "" if port_file in built else ": it does not build"))
    counts = collections.Counter(built.values())
    lines.append("  the port's own code for Windows: %d files (compiler layer %d, runtime %d, C++ %d, other C %d: %s)"
                 % (len(built), counts["compat"], counts["runtime"], counts["c++"], counts["c"],
                    ", ".join(sorted(s for s, k in built.items() if k == "c")) or "none"))
    host_built = collections.Counter(os.path.dirname(s) for s, k in built.items() if k == "c-host")
    if host_built:
        lines.append("    of them over the runtime's stand-in headers (%s), their source unchanged: %d (%s)"
                     % (WINDOWS_HOST_HEADERS, counts["c-host"],
                        ", ".join("%s %d" % kv for kv in sorted(host_built.items()))))
    by_folder = collections.defaultdict(list)
    for src, why in not_windows:
        by_folder[os.path.dirname(src)].append((src, why))
    for folder in sorted(by_folder):
        whys = collections.Counter(w for s, w in by_folder[folder])
        lines.append("  no Windows build yet: %s, %d files (%s)" % (
            folder, len(by_folder[folder]), "; ".join("%s %d" % kv for kv in sorted(whys.items(), key=lambda kv: -kv[1]))))
    lines += kept_lines
    missing_by_library = {}
    for name in WINDOWS_C_LIBRARIES:
        if name not in c_libraries:
            continue
        image = win / (name + ".exe")
        p = link(name, image, ["/FORCE:UNRESOLVED"])
        text = p.stdout + p.stderr
        # a name one of the port's files defines and one game file defines
        # too (a class's method table the library folder lays out itself):
        # the Linux link takes the port's strong definition over the game
        # file's weak one. Here the game file's is a pick-any definition and
        # the link stops on the pair, so it is linked once more with the
        # first definition kept, which is the port's; any other pair of
        # definitions stays an error
        port_dir = str(win / "port") + os.sep
        twice = defined_twice(text)
        overridden = sorted(n for n, where in twice.items()
                            if len(where) == 2 and sum(w.startswith(port_dir) for w in where) == 1)
        if overridden and len(overridden) == len(twice) and not always:
            always.append("/FORCE:MULTIPLE")
            p = link(name, image, ["/FORCE:UNRESOLVED"])
            text = p.stdout + p.stderr
        if always:
            twice = defined_twice(text)
            overridden = sorted(n for n, where in twice.items()
                                if len(where) == 2 and sum(w.startswith(port_dir) for w in where) == 1)
        else:
            overridden = []
        missing = {}
        for m in re.finditer(r"undefined symbol: (.*)\n((?:>>> .*\n?)*)", text):
            missing[m.group(1).strip()] = set(
                Path(r.split(":(")[0]).name for r in re.findall(r">>> referenced by (\S+)", m.group(2)))
        duplicates = sorted(set(twice) - set(overridden))
        _, source = read_link_map(image.with_suffix(".map"))
        wrong = sorted(n for n in namesakes
                       if source.get("_%s@%d" % (n, own[n])) != owner.get("_%s@%d" % (n, own[n])))
        pulled = sorted(n for n in namesakes if "__imp__%s@%d" % (n, own[n]) in source)
        # C library calls the link found only in ntdll.dll's export list
        # (its small C library part): a C library DLL that lacks one leaves
        # it there, where it is not the same call (under Wine, ntdll.dll's
        # _vscprintf crashed). The stack probe and the 64-bit helpers are
        # meant to come from there.
        c_names = set().union(*(names for _, names in c_libraries.values()))
        from_ntdll = sorted(n[len("__imp_"):] for n, where in source.items()
                            if n.startswith("__imp_") and "ntdll" in where and n[len("__imp_"):] in c_names
                            and not n[len("__imp_"):].startswith(WINDOWS_NTDLL_HELPERS))
        # the missing names by the folder whose Linux build defines them
        demangled = {}
        cxx = [n for n in missing if n.startswith("?")]
        if cxx:
            und = find_tool("llvm-undname", "llvm-undname-18")
            if und:
                out = run([und] + cxx).stdout.split("\n")
                for i in range(0, len(out) - 1, 3):
                    if out[i].strip() in missing:
                        demangled[out[i].strip()] = out[i + 1].strip()
        groups = collections.defaultdict(list)
        for n in sorted(missing):
            folder = linux_names.get(n, (None,))[0]
            if folder:
                key = "%s's (no Windows build yet)" % folder
            elif all(r.endswith(".obj") for r in missing[n]):
                key = "for the port's Windows code (no Windows definition)"
            elif keep_dir:
                key = "defined nowhere in the port"
            else:
                key = "defined nowhere (game inline functions among them: no --keep-units)"
            groups[key].append(n)
        missing_by_library[name] = (missing, groups, demangled)
        (win / (name + ".missing.txt")).write_text("".join(
            "%s\t%s\t%s\t%s\n" % (n, demangled.get(n, ""), next(k for k, v in groups.items() if n in v),
                                  ", ".join(sorted(missing[n])[:8])) for n in sorted(missing)))
        lines.append("  %-9s %s; %d names missing, %d duplicate definitions; namesakes: %d of %d defined by the "
                     "port's objects%s, imported: %s"
                     % (name, "links" if image.exists() else "no image", len(missing), len(duplicates),
                        len(namesakes) - len(wrong), len(namesakes),
                        " (not: %s)" % ", ".join(wrong) if wrong else "", ", ".join(pulled) or "none"))
        if from_ntdll:
            lines.append("      C library calls taken from ntdll.dll instead (not the C library's own): %d (%s)"
                         % (len(from_ntdll), ", ".join(n[1:] for n in from_ntdll)))
        for key in sorted(groups, key=lambda k: -len(groups[k])):
            names = groups[key]
            shown = [demangled.get(n, n) if n.startswith("?") else n for n in names]
            lines.append("      %-52s %4d  %s%s" % (key, len(names), ", ".join(shown[:12]),
                                                     ", ..." if len(shown) > 12 else ""))
        if duplicates:
            lines.append("      duplicates: " + ", ".join(duplicates[:20]))
        if overridden:
            kept = sorted(n for n in overridden if source.get(n, "").startswith("port__"))
            lines.append("      defined by a port file and by a game file too, the port's kept (as the Linux link "
                         "keeps it): %d of %d (%s)" % (len(kept), len(overridden), ", ".join(overridden[:8])))
    lines.append("  (maps, logs and missing names: %s)" % os.path.relpath(win, ROOT))

    # 5. the run under Wine, with stand-ins
    seconds = getattr(args, "windows_run", None)
    run_library = getattr(args, "windows_run_library", None) or "msvcrt"
    if seconds and run_library in missing_by_library:
        lines += windows_game_run(args, win, run, link, missing_by_library[run_library], linux_names, seconds,
                                  run_library)
    elif seconds:
        lines.append("  windows run: no %s.dll image to run" % run_library)
    return done(lines)


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def windows_game_run(args, win, run, link, missing_info, linux_names, seconds, library="msvcrt"):
    """--windows-run: the image with one C library (msvcrt, or another with
    --windows-run-library) again with a stand-in for every
    missing name (stand_ins.c: a function writes its name and caller and
    ends the program; a global is WINDOWS_DATA_STAND_IN zero bytes), run
    under Wine until it stops or ends itself after the given seconds"""
    missing, _, demangled = missing_info
    lines = []
    functions, data = [], []
    for n in sorted(missing):
        kind = linux_names.get(n, (None, None))[1]
        if kind is None:
            if n.startswith("?"):
                kind = "function" if "(" in demangled.get(n, "(") else "data"
            elif re.match(r"^[_@]\w+@\d+$", n):
                kind = "function"
            else:
                kind = "function"
        (functions if kind == "function" else data).append(n)
    text = ["/* port/probe.py --windows-run: a stand-in for every name the Windows",
            "   image lacks (generated): a function writes its name and its caller's",
            "   address and ends the program with status 4 */",
            "int __cdecl _write(int handle, const void *data, unsigned int size);",
            "__declspec(dllimport) void __stdcall ExitProcess(unsigned int status);",
            "extern char __ImageBase[];",
            "static const char *const port_windows_missing_names[] = {"]
    text += ["\t%s," % c_string(demangled.get(n, n)) for n in functions] + ["\t0", "};"]
    # written in pieces, with no C library print (ucrtbase.dll has no
    # _snprintf of its own)
    text += ["static void port_windows_say(const char *text)", "{",
             "\tunsigned int length = 0;", "\twhile (text[length])", "\t\tlength++;",
             "\t_write(2, text, length);", "}",
             "static void port_windows_say_hex(unsigned long value)", "{",
             "\tchar text[11];", "\tint i;", "\ttext[0] = '0';", "\ttext[1] = 'x';",
             "\tfor (i = 0; i < 8; i++)",
             '\t\ttext[2 + i] = "0123456789abcdef"[(value >> (28 - 4 * i)) & 15];',
             "\ttext[10] = 0;", "\tport_windows_say(text);", "}",
             "static void __cdecl port_windows_missing(int index, void *caller)", "{",
             '\tport_windows_say("port windows: missing: ");',
             "\tport_windows_say(port_windows_missing_names[index]);",
             '\tport_windows_say(" called from ");',
             "\tport_windows_say_hex((unsigned long)caller);",
             '\tport_windows_say(" (image base ");',
             "\tport_windows_say_hex((unsigned long)__ImageBase);",
             '\tport_windows_say(")\\n");',
             "\tExitProcess(4);", "}"]
    interrupt = getattr(args, "windows_interrupt", None)
    if interrupt:
        # for a run in which Ctrl+C is typed: an exit-time function that
        # says it runs, registered 2 s after the program's start by a
        # thread of its own, so after main has registered the port's end
        # of a run (port/link/start.cpp), as the port's own exit-time
        # functions are (the motor stop, the sound output, the recorder).
        # One registered before main would come after that end, which
        # ends the process, and never run
        text += ["int __cdecl atexit(void (__cdecl *function)(void));",
                 "unsigned long __cdecl _beginthread(void (__cdecl *routine)(void *), unsigned int stack_size, "
                 "void *argument);",
                 "__declspec(dllimport) unsigned long __stdcall SleepEx(unsigned long milliseconds, int alertable);",
                 "static void __cdecl port_windows_exit_note(void)", "{",
                 '\tport_windows_say("port windows: an exit-time function runs\\n");', "}",
                 "static void __cdecl port_windows_exit_note_later(void *unused)", "{",
                 "\t(void)unused;", "\tSleepEx(2000, 0);", "\tatexit(port_windows_exit_note);", "}",
                 "__attribute__((constructor)) static void port_windows_exit_note_start(void)", "{",
                 "\t_beginthread(port_windows_exit_note_later, 0, 0);", "}"]
    for i, n in enumerate(functions):
        text.append("__attribute__((noinline, used)) void port_missing_%d(void) __asm__(%s);" % (i, c_string(n)))
        text.append("void port_missing_%d(void) { port_windows_missing(%d, __builtin_return_address(0)); }" % (i, i))
    for i, n in enumerate(data):
        text.append("__attribute__((used, aligned(16))) char port_missing_data_%d[%d] __asm__(%s);"
                    % (i, WINDOWS_DATA_STAND_IN, c_string(n)))
    src, obj = win / "stand_ins.c", win / "stand_ins.obj"
    src.write_text("\n".join(text) + "\n")
    if run(["clang", "--target=i686-pc-windows-msvc", "-O1", "-w", "-c", str(src), "-o", str(obj)]).returncode:
        return ["  windows run: the stand-ins do not compile (%s)" % os.path.relpath(src, ROOT)]
    image = win / "game-run.exe"
    p = link(library, image, [str(obj)])
    if p.returncode != 0 or not image.exists():
        return ["  windows run: the image with stand-ins does not link: " +
                (p.stdout + p.stderr).strip().splitlines()[-1][:200]]
    wine, why_not = wine_ready()
    if not wine:
        return ["  windows run: %d stand-ins (%d functions, %d globals); not run (%s)"
                % (len(functions) + len(data), len(functions), len(data), why_not)]
    root = win / "run-root"
    if root.exists():
        shutil.rmtree(root)
    root.mkdir()
    run_env = dict(os.environ, WINEDEBUG="-all", LC_ALL="C", HALO2_PORT_ROOT="Z:" + str(root),
                   HALO2_PORT_WINDOWS_SECONDS=str(int(seconds)))
    for name in list(run_env):
        # the user's own folders (game data on d:, a gamepad script) as Wine sees them
        if (name.startswith("HALO2_PORT_DRIVE_") or name in ("HALO2_PORT_GAMEPAD_SCRIPT", "HALO2_PORT_FRAME_FILE")) \
                and run_env[name].startswith("/"):
            run_env[name] = "Z:" + run_env[name]
    import time
    t0 = time.time()
    # with the host's address randomisation off, as port/runtime/test.py
    # runs its memory test: Wine's own host side (its Linux libraries and
    # mappings) shares the program's 32-bit space, and with randomisation
    # on, something of it sat in the graphics memory's write-combined
    # range (0xf3140000 up) when the game mapped it in 16 runs of 312
    # (2026-12-13; 0 of 40 with it off). The game then wrote through the
    # missing view and crashed.
    interrupted = None
    if interrupt:
        # the same run with a terminal of its own for the standard input
        # (so Wine gives the program a console), and Ctrl+C typed at it
        # that many seconds after the start-up has called main
        runtime_test = load_runtime_test()
        text_out, code, typed = runtime_test.run_under_wine_terminal(
            [wine, str(image)], [], win / "game-run.out", "port windows: start-up done; calling main", 1,
            timeout=seconds + 120, delay=interrupt, before_start=runtime_test.no_randomisation, env=run_env)
        output = text_out + Path(str(win / "game-run.out") + ".err").read_text(errors="replace").replace("\r", "")
        interrupted = typed
    else:
        q = run([wine, str(image)], env=run_env, preexec_fn=load_runtime_test().no_randomisation)
        output, code = (q.stdout + q.stderr).replace("\r", ""), q.returncode
    took = time.time() - t0
    (win / "game-run.log").write_text(output)
    rows, _ = read_link_map(image.with_suffix(".map"))
    stop = None
    m = re.search(r"port windows: missing: (.*) called from 0x([0-9a-f]+) \(image base 0x([0-9a-f]+)\)", output)
    if m:
        caller = int(m.group(2), 16) - int(m.group(3), 16) + 0x400000
        stop = "stopped at the missing %s, called from %s" % (m.group(1), where_in_map(rows, caller))
    m = re.search(r"port windows: crash: exception 0x([0-9a-f]+) at 0x([0-9a-f]+) \(image base 0x([0-9a-f]+)\)"
                  r"(?:; (reading|writing) 0x([0-9a-f]+))?(?:; stack: ([0-9a-fx ]+))?", output)
    if m and not stop:
        base = int(m.group(3), 16)
        address = int(m.group(2), 16) - base + 0x400000
        inside = 0x400000 <= address < 0x400000 + pe_image_size(image)
        stop = "crashed (exception 0x%s) %s%s" % (
            m.group(1), ("in " + where_in_map(rows, address)) if inside else
            "at 0x%s, outside the image (in a system DLL)" % m.group(2),
            ", %s 0x%s" % (m.group(4), m.group(5)) if m.group(4) else "")
        if m.group(6):
            stop += "; the image's addresses on the stack, most recent first: " + ", ".join(
                where_in_map(rows, int(w, 16) - base + 0x400000) for w in m.group(6).split()[:6])
        # the threads' places the start-up writes after the crash line
        places = windows_thread_places(output, rows, image)
        if places:
            stop += "; " + places
    if not stop and "still running after" in output:
        stop = "still running after %d s (it ended itself)" % int(seconds)
        places = windows_thread_places(output, rows, image)
        if places:
            stop += "; " + places
    if not stop and interrupted is not None:
        # the console handler's status is 0xc000013a; the host sees its
        # lowest byte
        handled = "port windows: Ctrl+C; the program ends through exit" in output
        noted = "port windows: an exit-time function runs" in output
        stop = ("Ctrl+C typed %s after main began (%d typed): the start-up's handler %s, an exit-time function "
                "registered after main began %s, and the status is %s"
                % ("%g s" % interrupt, interrupted, "said so" if handled else "did NOT say so",
                   "ran" if noted else "did NOT run",
                   "the handler's (0xc000013a, of which the host sees 58)" if code == 0x3a else "%s, not the handler's" % code))
    if not stop:
        stop = "ended with status %s" % code
    started = "start-up done; calling main" in output
    drives = []
    for d in sorted(root.iterdir()) if root.exists() else []:
        files = [f for f in d.rglob("*") if f.is_file()]
        drives.append("%s: %d files" % (d.name, len(files)))
    shutil.rmtree(root)
    lines.append("  windows run under Wine (%s.dll; %d stand-ins: %d functions, %d globals; %.2f s, exit %s): %s%s; "
                 "the drives after the run: %s (deleted); output: %s"
                 % (library, len(functions) + len(data), len(functions), len(data), took, code,
                    "" if started else "(the start-up did not finish) ", stop, ", ".join(drives) or "none",
                    os.path.relpath(win / "game-run.log", ROOT)))
    # the graphics device's frame file, when HALO2_PORT_FRAME_FILE asked for
    # one (the newest frame presented, at most once a second; 32-bit BMP)
    frame_path = os.environ.get("HALO2_PORT_FRAME_FILE")
    if frame_path:
        lines.append("  " + frame_file_summary(frame_path))
    return lines


# the start-up's lines at its time limit and at a crash
# (port/runtime/windows/start.c, port_threads_places): when, their count,
# then one line a thread, then the line that ends the list. A run may hold
# lists written on request too, each under a line of its own
WINDOWS_THREADS_HEAD_RE = re.compile(r"port windows: the threads at the (time limit|crash): (\d+) ")
WINDOWS_THREADS_END = "port windows: the threads' places end"
WINDOWS_THREADS_REQUEST_RE = re.compile(r"^port windows: the threads at request \d+: ", re.M)
WINDOWS_THREAD_PLACE_RE = re.compile(r"^port windows: thread 0x[0-9a-f]{8}( \(the main thread\))? at 0x([0-9a-f]{8}) "
                                     r"\(image base 0x([0-9a-f]{8})\)", re.M)


def windows_thread_places(output, rows, image):
    """a few words on the threads' places a Windows run wrote at its time
    limit or at a crash: how many, how many of them in the image's code,
    and the main thread's function (port/link.py names each one's stack
    words); None when the run wrote none. The lines read are that one
    list's, from its first line to its last: the lists a run wrote on
    request (HALO2_PORT_WINDOWS_PLACES_FILE) are counted, not read"""
    requests = len(WINDOWS_THREADS_REQUEST_RE.findall(output))
    asked = "%d list%s written on request" % (requests, "" if requests == 1 else "s")
    head = WINDOWS_THREADS_HEAD_RE.search(output)
    if not head:
        return "the threads' places: " + asked if requests else None
    size = pe_image_size(image)
    places = []
    end = output.find(WINDOWS_THREADS_END, head.end())
    for main, at, base in WINDOWS_THREAD_PLACE_RE.findall(output[head.start():end if end >= 0 else len(output)]):
        address = int(at, 16) - int(base, 16) + 0x400000
        places.append((bool(main), address, 0x400000 <= address < 0x400000 + size))
    text = "the threads' places at the %s: %s listed, %d read, %d in the image's code" % (
        "limit" if head.group(1) == "time limit" else "crash", head.group(2), len(places),
        sum(1 for p in places if p[2]))
    for main, address, inside in places:
        if main:
            text += ", the main thread %s" % ("in " + where_in_map(rows, address) if inside
                                              else "outside the image (in a system DLL)")
    if requests:
        text += "; besides, " + asked
    return text


def frame_file_summary(path):
    """a line on a frame file the graphics device wrote: its size, and how
    many of its pixels are not black and how many colours there are"""
    if not os.path.exists(path):
        return "frame file %s: not written (no frame presented)" % path
    data = open(path, "rb").read()
    if len(data) < 54 or data[:2] != b"BM":
        return "frame file %s: %d bytes, not a BMP" % (path, len(data))
    offset, width, height = struct.unpack_from("<I", data, 10)[0], struct.unpack_from("<i", data, 18)[0], \
        abs(struct.unpack_from("<i", data, 22)[0])
    pixels = data[offset:offset + width * height * 4]
    words = struct.unpack("<%dI" % (len(pixels) // 4), pixels[:len(pixels) // 4 * 4])
    lit = sum(1 for w in words if w & 0xffffff)
    return "frame file %s: %d x %d, %d pixels not black, %d colours" % (path, width, height, lit,
                                                                       len(set(w & 0xffffff for w in words)))


# ---------------------------------------------------------------------------
# The runtime test as a Windows program (--runtime --target msvc).

WINDOWS_PRINT_HARNESS = r"""
/* port/probe.py --runtime --target msvc: reads lines of a kind (f for a
   double, i for an integer), a format (an underscore stands for a space)
   and the value's bits in hex, prints each value through the runtime's
   _vsnprintf and writes the text on a line of its own. It uses the C
   library's low-level _read and _write, which need no header's form of
   stdin and stdout. */
#include <stdarg.h>
#include <stddef.h>
int __cdecl _read(int handle, void *data, unsigned int count);
int __cdecl _write(int handle, const void *data, unsigned int count);
int __cdecl _vsnprintf(char *buffer, size_t count, const char *format, va_list arguments);

static int print(char *buffer, size_t count, const char *format, ...)
{
	va_list arguments;
	int result;
	va_start(arguments, format);
	result = _vsnprintf(buffer, count, format, arguments);
	va_end(arguments);
	return result;
}

static char input[1 << 16];
static int input_length, input_next;

/* the next line, without its end, or 0 at the end of the input */
static char *next_line(char *line, int size)
{
	int length = 0;
	for (;;) {
		char c;
		if (input_next == input_length) {
			input_length = _read(0, input, sizeof(input));
			input_next = 0;
			if (input_length <= 0)
				return length ? (line[length] = 0, line) : 0;
		}
		c = input[input_next++];
		if (c == '\n') {
			line[length] = 0;
			return line;
		}
		if (c != '\r' && length < size - 1)
			line[length++] = c;
	}
}

int __cdecl main(void)
{
	static char line[256], text[2048];
	while (next_line(line, sizeof(line))) {
		char *format = line + 2, *hex = format;
		unsigned long long bits = 0;
		int length;
		while (*hex && *hex != ' ')
			hex++;
		if (*hex)
			*hex++ = 0;
		for (; *hex; hex++)
			bits = bits * 16 + (unsigned)(*hex <= '9' ? *hex - '0' : (*hex | 0x20) - 'a' + 10);
		for (length = 0; format[length]; length++)
			if (format[length] == '_')
				format[length] = ' ';
		if (line[0] == 'f') {
			double value;
			unsigned char *from = (unsigned char *)&bits, *to = (unsigned char *)&value;
			for (length = 0; length < 8; length++)
				to[length] = from[length];
			print(text, sizeof(text), format, value);
		} else {
			/* the argument's size, as the format gives it: I64 or ll take 64
			   bits, %p and every other size an int's 32 */
			int wide = 0, i;
			for (i = 0; format[i]; i++)
				if ((format[i] == 'I' && format[i + 1] == '6' && format[i + 2] == '4') ||
				    (format[i] == 'l' && format[i + 1] == 'l'))
					wide = 1;
			if (wide)
				print(text, sizeof(text), format, (long long)bits);
			else
				print(text, sizeof(text), format, (int)(unsigned int)bits);
		}
		for (length = 0; text[length]; length++)
			;
		text[length++] = '\n';
		_write(1, text, (unsigned int)length);
	}
	return 0;
}
"""

# where a Wine installation keeps wine.inf, whose time a prefix's
# .update-timestamp records
WINE_INF = ("/usr/share/wine/wine.inf", "/usr/share/wine/wine/wine.inf",
            "/opt/wine-stable/share/wine/wine.inf", "/opt/wine-staging/share/wine/wine.inf",
            "/opt/wine-devel/share/wine/wine.inf")


def wine_ready():
    """(the wine command, None), or (None, why not). The probe runs a
    program under Wine only in a prefix that exists and that Wine will not
    update first: a prefix whose .update-timestamp differs from wine.inf's
    time makes Wine run wineboot before the program, which the probe never
    starts (other work on the host may use the same prefix). It never stops
    a Wine process either: a program that does not finish is waited for."""
    wine = find_tool("wine")
    if not wine:
        return None, "no wine on PATH"
    prefix = os.environ.get("WINEPREFIX") or os.path.expanduser("~/.wine")
    if not os.path.isdir(os.path.join(prefix, "drive_c")):
        return None, "no Wine prefix at %s (the probe does not create one)" % prefix
    stamp = os.path.join(prefix, ".update-timestamp")
    inf = next((f for f in WINE_INF if os.path.exists(f)), None)
    if not os.path.exists(stamp) or not inf:
        return None, "cannot tell whether the prefix at %s is up to date" % prefix
    recorded = (open(stamp).read().split() or [""])[0]
    if recorded != "disable" and recorded != str(int(os.stat(inf).st_mtime)):
        return None, ("the prefix at %s needs an update, which would run wineboot; the probe "
                      "does not start it" % prefix)
    return wine, None


def run_windows_runtime_test(args):
    """--runtime --target msvc: the runtime test as a Windows program. The
    test is compiled as a game file is for the msvc target (COFF), the
    runtime for i686-pc-windows-msvc (windows_runtime_command), and both
    are linked with lld-link and the port's Windows start-up
    (port/runtime/windows: start.c and each C library DLL's part), once
    with each Windows C library, from import libraries made from the
    DLLs' export lists (ntdll.dll's standing in for the static part of
    Microsoft's library: the stack probe, the 64-bit helpers). With --wine
    each program that links runs under Wine (wine_ready), then once more in
    the test's second mode (refusal_check), and then the
    float and integer print checks run through the runtime in a Windows
    program: floats against the model, integers against the host's
    snprintf. Returns the exit status."""
    out_dir = ROOT / "build" / "port" / args.tag
    win = out_dir / "windows"
    win.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ, LC_ALL="C", LANG="C")
    log = []

    def run(cmd, **extra):
        p = subprocess.run(cmd, cwd=ROOT, env=extra.pop("env", env), capture_output=True, text=True,
                           errors="replace", **extra)
        log.append("$ " + " ".join(cmd) + "\n" + p.stdout[-20000:] + p.stderr[-20000:])
        return p

    def done(status):
        (out_dir / "runtime.log").write_text("\n".join(log))
        return status

    tools = windows_tools()
    dll_dir = windows_dll_dir(args)
    if not tools or not dll_dir:
        print("--runtime --target msvc: needs lld-link, llvm-readobj, llvm-dlltool, llvm-nm and "
              "a folder of 32-bit Windows DLLs (--windows-dlls)")
        return 2
    libs = windows_import_libraries(tools, dll_dir, win, run)

    runtime = win / "msvc_runtime.obj"
    test_obj = win / "msvc_runtime_test.obj"
    game = [c for c in command(args, args.compat + "/msvc_runtime_test.cpp", out_dir)
            if c != "-fsyntax-only" and not c.startswith("-ferror-limit")]
    game = game[:-1] + ["-O" + args.opt, "-c", game[-1], "-o", str(test_obj)]
    for name, cmd in (("runtime", windows_runtime_command(args, runtime)), ("test", game)):
        p = run(cmd)
        if p.returncode != 0:
            print("--runtime --target msvc: the %s does not compile (exit %d)" % (name, p.returncode))
            print((p.stdout + p.stderr).strip()[-3000:])
            return done(p.returncode)
    start_objects, bad = windows_start_objects(win, run)
    if not start_objects:
        print("--runtime --target msvc: the start-up's %s does not compile" % bad)
        return done(1)
    # the system DLLs' import libraries with the start-up's calls named as
    # a Windows SDK's are (the test itself imports none)
    system, _, _, _ = windows_decorated_libraries(tools, dll_dir, win, run, list(start_objects.values()))
    system = [str(l) for l in system]

    def link(objects, image, library):
        objects = list(objects) + [start_objects["start"], start_objects[library]]
        p = run([tools["lld"], "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE",
                 "/ENTRY:" + WINDOWS_ENTRY, "/NODEFAULTLIB", "/SAFESEH:NO",
                 "/MAP:" + str(image.with_suffix(".map")), "/OUT:" + str(image)] +
                [str(o) for o in objects] + [str(libs[library][0])] + system)
        missing = sorted(set(re.findall(r"undefined symbol: (.*)", p.stdout + p.stderr)))
        return p.returncode == 0 and image.exists(), missing

    wine, why_not = wine_ready() if args.wine else (None, "give --wine to run them")
    wine_env = dict(env, WINEDEBUG="-all")
    status = 0
    linked = []
    print("windows runtime test (clang COFF objects, lld-link, import libraries from the DLLs "
          "in %s):" % dll_dir)
    for library in WINDOWS_C_LIBRARIES:
        if library not in libs:
            continue
        image = win / ("msvc_runtime_test_%s.exe" % library)
        if image.exists():
            image.unlink()
        ok, missing = link([test_obj, runtime], image, library)
        if not ok:
            print("  %-9s does not link: %s missing" % (library, ", ".join(missing) or "(see the log)"))
            continue
        linked.append(library)
        if not wine:
            print("  %-9s links" % library)
            continue
        p = run([wine, str(image)], env=wine_env)
        out = p.stdout.replace("\r", "").strip()
        print("  %-9s links; under Wine (exit %d): %s" % (library, p.returncode,
                                                          out.replace("\n", "\n            ")))
        status = status or p.returncode
        passed, line = assume_report_check(p.stdout, p.stderr)
        print("  %-9s under Wine: %s" % (library, line))
        status = status or (0 if passed else 1)
        q = run([wine, str(image)], env=dict(wine_env, **ASSUME_MODE))
        passed, line = assume_stop_check(q.returncode, q.stdout, q.stderr)
        print("  %-9s under Wine: %s" % (library, line))
        status = status or (0 if passed else 1)
        # the test's second mode: an object in a pool released with delete
        q = run([wine, str(image)], env=dict(wine_env, **POOL_OBJECT_MODE))
        passed, line = refusal_check(q.returncode, q.stdout, q.stderr)
        print("  %-9s under Wine: %s" % (library, line))
        status = status or (0 if passed else 1)
        # the fourth mode: the test again, built with clang's checks
        checked = win / "msvc_runtime_test_checks.obj"
        build = [c for c in type_test_command(args, args.compat + "/msvc_runtime_test.cpp", out_dir)
                 if c != "-fsyntax-only" and not c.startswith("-ferror-limit")]
        p = run(build[:-1] + ["-O" + args.opt, "-c", build[-1], "-o", str(checked)])
        image = win / ("msvc_runtime_test_checks_%s.exe" % library)
        if p.returncode != 0 or not link([checked, runtime], image, library)[0]:
            print("  %-9s the test with clang's checks does not build" % library)
            status = 1
            continue
        q = run([wine, str(image)], env=dict(wine_env, **TYPE_MODE))
        passed, line = type_report_check(q.returncode, q.stdout, q.stderr)
        print("  %-9s under Wine: %s" % (library, line))
        status = status or (0 if passed else 1)
        q = run([wine, str(image)], env=dict(wine_env, **STACK_MODE))
        passed, line = stack_report_check(q.returncode, q.stdout, q.stderr)
        print("  %-9s under Wine: %s" % (library, line))
        status = status or (0 if passed else 1)
    if not wine:
        print("  (not run: %s)" % why_not)
        return done(status if linked else 1)
    if not linked:
        return done(1)

    # the print checks through the runtime in a Windows program; the host
    # builds the runtime too, for the integers' expected text
    if args.print_cases > 0:
        harness_src, harness = win / "print_harness.c", win / "print_harness.obj"
        harness_src.write_text(WINDOWS_PRINT_HARNESS.lstrip())
        p = run(["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1"] + HOST_FP_FLAGS + ["-c",
                 str(harness_src), "-o", str(harness)])
        host_runtime = str(win / "msvc_runtime_host.o")
        q = run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1"] + HOST_FP_FLAGS + ["-c",
                 args.compat + "/msvc_runtime.c", "-o", host_runtime])
        if p.returncode != 0 or q.returncode != 0:
            print("--runtime --target msvc: the print checks' harness does not build")
            return done(1)
        floats = print_cases(args.print_cases)
        integers = integer_cases(args.print_cases)
        host = integer_prints(win, ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1"] + HOST_FP_FLAGS,
                              host_runtime, env, log, integers)
        if host is None:
            return done(1)
        feed = "".join("f %s %x\n" % (f.replace(" ", "_"), b) for f, b in floats) + \
            "".join("i %s %x\n" % (f.replace(" ", "_"), v) for f, v in integers)
        for library in linked:
            image = win / ("print_harness_%s.exe" % library)
            ok, missing = link([harness, runtime], image, library)
            if not ok:
                print("  %-9s print checks: the harness does not link (%s)" % (library, ", ".join(missing)))
                status = 1
                continue
            p = run([wine, str(image)], env=wine_env, input=feed)
            got = p.stdout.replace("\r", "").split("\n")
            wrong_f = [i for i, (f, b) in enumerate(floats)
                       if (got[i] if i < len(got) else None) != model_print(f, b)]
            base = len(floats)
            wrong_i = [i for i in range(len(integers))
                       if (got[base + i] if base + i < len(got) else None) != host[i][1]]
            lines = ["  %s of %016x: printed %r, the model has %r"
                     % (floats[i][0], floats[i][1], got[i] if i < len(got) else None,
                        model_print(*floats[i])) for i in wrong_f] + \
                    ["  %s of %x: printed %r, the host %r"
                     % (integers[i][0], integers[i][1],
                        got[base + i] if base + i < len(got) else None, host[i][1]) for i in wrong_i]
            (win / ("print_check_%s.txt" % library)).write_text(
                "%d float and %d integer cases, %d and %d differ\n"
                % (len(floats), len(integers), len(wrong_f), len(wrong_i)) + "\n".join(lines) + "\n")
            print("  %-9s print checks under Wine (exit %d): %d of %d random float prints agree with "
                  "the model, %d of %d random integer prints with the host's snprintf"
                  % (library, p.returncode, len(floats) - len(wrong_f), len(floats),
                     len(integers) - len(wrong_i), len(integers)))
            for line in lines[:10]:
                print(line)
            status = status or (1 if wrong_f or wrong_i or p.returncode else 0)
    return done(status)


# --narrow-params: places where a parameter carries more than its type says. On the console every parameter
# has a 4-byte stack slot and Microsoft's compiler uses that slot for it, so a bool parameter's address, or a
# call that hands the parameter on, gives all four bytes the caller pushed; clang and GCC keep a copy of the
# narrow value, and the other bytes are whatever lies beside it (README, "Parameters that carry more than
# their type"). Two text scans of each function whose body opens with a line of its own that is only "{": a
# narrow parameter (bool, char, short) read through its address as 4 bytes, and a 4-byte parameter read
# through its address as a narrow value. With --compiler clang also clang's own warning of a cast between
# function types: the casts where a parameter or the result is narrow on one side and 4 bytes on the other,
# so that a call through the pointer hands on fewer bytes than the function reads, or the other way round.
NARROW_TYPES = {"bool": 1, "char": 1, "signed char": 1, "unsigned char": 1, "byte": 1,
                "short": 2, "unsigned short": 2, "word": 2, "wchar_t": 2}
NARROW_ALTERNATIVES = "|".join(re.escape(t) for t in sorted(NARROW_TYPES, key=len, reverse=True))
NARROW_PARAM_RE = re.compile(r"^(?:const\s+)?(%s)\s+(\w+)$" % NARROW_ALTERNATIVES)
WIDE_PARAM_RE = re.compile(r"^(?:const\s+)?((?:unsigned\s+)?(?:long|int)|dword|[\w ]+?\s*(?:const\s*)?\*+)"
                           r"\s*(?:const\s+)?(\w+)$")
WIDE_READ_RE = re.compile(r"\*\s*\(\s*(?:(?:const|volatile)\s+)*(?:(?:unsigned\s+)?(?:long|int)|dword|real|float|\w+\s*\*)"
                          r"\s*(?:(?:const|volatile)\s*)*\*\s*\)\s*&\s*(\w+)\b(?!\s*(?:\[|\.|->))")
NARROW_READ_RE = re.compile(r"\*\s*\(\s*(?:(?:const|volatile)\s+)*(?:%s)\s*(?:(?:const|volatile)\s*)*\*\s*\)\s*&\s*(\w+)\b"
                            r"(?!\s*(?:\[|\.|->))" % NARROW_ALTERNATIVES)
SIGNATURE_RE = re.compile(r"([~\w:]+)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*(?:const\s*)?$")


def parameter_reads(path):
    """(narrow parameters read as 4 bytes, 4-byte parameters read narrow)
    through their address in path, each [(line, function, type, parameter,
    text)]."""
    lines = (ROOT / path).read_text(errors="replace").split("\n")
    as_wide, as_narrow = [], []
    i = 0
    while i < len(lines):
        if lines[i].rstrip() != "{":
            i += 1
            continue
        j, sig = i - 1, []
        while j >= 0 and lines[j].strip() and not lines[j].rstrip().endswith((";", "}")) \
                and not lines[j].lstrip().startswith(("//", "/*", "*", "#")):
            sig.insert(0, lines[j].strip())
            j -= 1
        k = i + 1
        while k < len(lines) and lines[k].rstrip() != "}":
            k += 1
        m = SIGNATURE_RE.search(" ".join(sig))
        narrow, wide = {}, {}
        for p in m.group(2).split(",") if m else []:
            for pattern, found in ((NARROW_PARAM_RE, narrow), (WIDE_PARAM_RE, wide)):
                pm = pattern.match(p.strip())
                if pm:
                    found[pm.group(2)] = pm.group(1).strip()
        for n in range(i + 1, k):
            code = re.sub(r"//.*", "", lines[n])
            for pattern, params, hits in ((WIDE_READ_RE, narrow, as_wide), (NARROW_READ_RE, wide, as_narrow)):
                for rm in pattern.finditer(code):
                    if rm.group(1) in params:
                        hits.append((n + 1, m.group(1), params[rm.group(1)], rm.group(1), lines[n].strip()))
        i = k + 1
    return as_wide, as_narrow


CAST_RE = re.compile(r"^(\S+?:\d+):\d+: warning: cast from '([^']*)'(?: \(aka '([^']*)'\))? to '([^']*)'"
                     r"(?: \(aka '([^']*)'\))? converts to incompatible function type", re.M)


def function_type(text):
    """(result, [parameters]) of a function pointer type as clang prints it
    ("short (*)(long, bool) __attribute__((stdcall))"), or None."""
    text = re.sub(r"\s*__attribute__\(\(\w+\)\)\s*$", "", text)
    m = re.match(r"^(.*?)\s*\((?:\w+::)?\*(?:const)?\)\((.*)\)\s*(?:const)?$", text)
    if not m:
        return None
    params, depth, cur = [], 0, ""
    for c in m.group(2):
        depth += (c == "(") - (c == ")")
        if c == "," and depth == 0:
            params.append(cur.strip())
            cur = ""
        else:
            cur += c
    if cur.strip() and cur.strip() != "void":
        params.append(cur.strip())
    return m.group(1).strip(), params


def narrow_width(kind):
    """A type's size when it is a narrow one (1 or 2), 0 for void, else 4:
    anything else passed in one stack slot or in EAX."""
    kind = re.sub(r"\b(?:const|volatile)\b", "", kind).strip()
    return 0 if kind == "void" else NARROW_TYPES.get(kind, 4)


def cast_differences(old, new):
    """What differs in width between two function types, as text; None when
    they take another number of parameters (a pointer kept in a field of
    another type, cast back before the call)."""
    if len(old[1]) != len(new[1]):
        return None
    diffs = ["parameter %d %s as %s" % (n + 1, a, b) for n, (a, b) in enumerate(zip(old[1], new[1]))
             if narrow_width(a) != narrow_width(b)]
    # a result nobody reads (void on the new side) does no harm
    if narrow_width(new[0]) and narrow_width(old[0]) != narrow_width(new[0]):
        diffs.append("result %s as %s" % (old[0], new[0]))
    return diffs


def undecorated_type(text):
    """(convention, result, [parameters]) of a function as llvm-undname
    prints it ("short __stdcall name(long, struct s *)"), or None. A member
    function's object is its first parameter."""
    m = re.match(r"^(?:(?:public|protected|private): )?(static |virtual )?(.*?)\s*(__\w+) ([^(]*?)\((.*)\)"
                 r"(?:const)?\s*$", text.strip())
    if not m:
        return None
    params, depth, cur = [], 0, ""
    for c in m.group(5):
        depth += (c in "(<") - (c in ")>")
        if c == "," and depth == 0:
            params.append(cur.strip())
            cur = ""
        else:
            cur += c
    if cur.strip() and cur.strip() != "void":
        params.append(cur.strip())
    if re.match(r"^\w+: ", text.strip()) and (m.group(1) or "").strip() != "static":
        params.insert(0, "the object")
    return m.group(3).strip("_"), m.group(2).strip(), params


def run_call_types(args):
    """--call-types: the log of a run built with HALO2_PORT_TYPE_CHECKS (or
    several logs of one program, such as a host's and a client's, joined by
    commas), its call reports named from the image's symbols and reduced to
    the ones that can matter: another number of parameters, another calling
    convention, or a parameter or result that is narrow on one side only.
    With --list every place of such a call is listed too, with all its
    functions. Then the bools, the places where __assume(0) was reached, and
    the stack check's report, its function named from the image."""
    if not args.image:
        sys.exit("--call-types goes with --image IMAGE (the program the log is from)")
    und, nm = find_tool("llvm-undname", "llvm-undname-18"), nm_tool()
    if not und or not nm:
        sys.exit("--call-types needs nm and llvm-undname")
    log = "\n".join(Path(f).read_text(errors="replace") for f in args.call_types.split(",")).replace("\r", "")
    calls = sorted(set((m.group(1), int(m.group(2)), int(m.group(3), 16), m.group(4))
                       for m in CALL_TYPE_RE.finditer(log)))
    names = {}
    for line in subprocess.run([nm, args.image], capture_output=True, text=True).stdout.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] in "tTwW":
            # port/link.py writes a Microsoft name's "@" as "~" in its images
            name = parts[2].replace("~", "@") if parts[2].startswith("?") else parts[2]
            names.setdefault(int(parts[0], 16), name)
    # a stack check report gives an address inside the function: the nearest name at or below it
    starts = sorted(names)
    stacks = []
    for m in STACK_RE.finditer(log):
        if not m.group(1):
            stacks.append(None)   # the host library's own report, without an address
            continue
        address = int(m.group(1), 16)
        i = bisect.bisect_right(starts, address) - 1
        stacks.append((address, starts[i] if i >= 0 else None))
    microsoft = sorted(set([names[c[2]] for c in calls if names.get(c[2], "").startswith("?")] +
                           [names[s[1]] for s in stacks if s and s[1] is not None and names[s[1]].startswith("?")]))
    out = subprocess.run([und], input="\n".join(microsoft) + "\n", capture_output=True, text=True).stdout
    plain = dict(b.split("\n")[:2] for b in out.split("\n\n") if "\n" in b.strip("\n"))
    rows, harmless, unnamed = {}, 0, 0
    for where, line, address, through in calls:
        own = undecorated_type(plain.get(names.get(address, ""), ""))
        pointer = function_type(through)
        if not own or not pointer:
            unnamed += 1
            continue
        conv = re.search(r"__attribute__\(\((\w+)\)\)\s*$", through)
        conv = conv.group(1) if conv else "cdecl"
        diffs = []
        if conv != own[0] and (own[2] or pointer[1]):
            # with no parameter at all every convention makes the same call
            diffs.append("%s called as %s" % (own[0], conv))
        widths = cast_differences((own[1], own[2]), pointer)
        if widths is None:
            diffs.append("%d parameters called with %d" % (len(own[2]), len(pointer[1])))
        diffs += widths or []
        if diffs:
            rows.setdefault((where, line, "; ".join(diffs)), []).append(plain[names[address]])
        else:
            harmless += 1
    lines = ["calls through a pointer of another type: %d pairs of place and function; %d differ in names "
             "only, %d not named, %d differ in what is handed over (%d rows):"
             % (len(calls), harmless, unnamed, sum(len(v) for v in rows.values()), len(rows))]
    for (where, line, what), functions in sorted(rows.items()):
        lines.append("  %s:%d %s: %s%s" % (where, line, what, functions[0],
                                           " and %d more" % (len(functions) - 1) if len(functions) > 1 else ""))
    if args.list:
        every = {}
        for where, line, address, through in calls:
            name = names.get(address, "0x%08x" % address)
            every.setdefault((where, line, through), set()).add(plain.get(name, name))
        lines.append("every place of such a call (--list): %d" % len(every))
        for (where, line, through), functions in sorted(every.items()):
            lines.append("  %s:%d through %s: %s" % (where, line, through, "; ".join(sorted(functions))))
    reads = sorted(set((m.group(1), int(m.group(2)), m.group(3), bool(m.group(4))) for m in BOOL_READ_RE.finditer(log)))
    lines.append("bools read that hold neither 0 nor 1: %d places" % len(reads))
    for where, line, value, false in reads:
        lines.append("  %s:%d holds 0x%s: %s" % (where, line, value, "true on the console, false here" if false
                                                 else "true in both"))
    assumes = sorted(set((m.group(1), int(m.group(2)), m.group(3)) for m in ASSUME_RE.finditer(log)))
    lines.append("__assume(0) reached: %d places" % len(assumes))
    for where, line, function in assumes:
        lines.append("  %s:%d in %s" % (where, line, function))
    lines.append("writes past a function's variables (the stack check, which ends the program): %d" % len(stacks))
    for s in stacks:
        if s is None:
            lines.append("  the host library's report, without an address")
        elif s[1] is None:
            lines.append("  at 0x%08x, outside the image's named code" % s[0])
        else:
            lines.append("  in %s (+0x%x)" % (plain.get(names[s[1]], names[s[1]]), s[0] - s[1]))
    print("\n".join(lines))
    return 0


def run_narrow_params(args):
    files = expand_files(args.files)
    if not files:
        sys.exit("no files match %s" % " ".join(args.files))
    out_dir = ROOT / "build" / "port" / args.tag
    out_dir.mkdir(parents=True, exist_ok=True)
    lines = []
    reads = [(f, parameter_reads(f)) for f in files]
    for side, title in ((0, "narrow parameters read through their address as 4 bytes"),
                        (1, "4-byte parameters read through their address as a narrow value")):
        found = [(f,) + h for f, r in reads for h in r[side]]
        lines.append("%s: %d place%s in %d of %d files" % (title, len(found), "" if len(found) == 1 else "s",
                                                           len(set(h[0] for h in found)), len(files)))
        for f, line, func, kind, name, text in found:
            lines.append("  %s:%d %s, %s %s: %s" % (f, line, func, kind, name, text[:120]))
    failed = 0
    if args.compiler == "clang":
        env = dict(os.environ, LC_ALL="C", LANG="C")

        def casts(src):
            cmd = [c for c in command(args, src, out_dir) if c != "-w"]
            p = subprocess.run(cmd[:-1] + ["-Wno-everything", "-Wcast-function-type-strict", cmd[-1]], cwd=ROOT,
                               env=env, capture_output=True, text=True, errors="replace")
            return p.returncode, CAST_RE.findall(p.stderr)

        with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
            results = list(pool.map(casts, files))
        failed = sum(1 for rc, _ in results if rc)
        seen = sorted(set(c for _, found in results for c in found),
                      key=lambda c: (c[0].rsplit(":", 1)[0], int(c[0].rsplit(":", 1)[1]), c))
        rows, other, unread = [], 0, 0
        for where, old, old_aka, new, new_aka in seen:
            a, b = function_type(old_aka or old), function_type(new_aka or new)
            diffs = cast_differences(a, b) if a and b else None
            if not (a and b):
                unread += 1
            elif diffs is None:
                other += 1
            elif diffs:
                rows.append("  %s %s" % (where, "; ".join(diffs)))
        lines.append("casts between function types: %d (%d to or from a type with another number of parameters%s); "
                     "a parameter or the result narrow on one side only: %d"
                     % (len(seen), other, ", %d not read" % unread if unread else "", len(rows)))
        lines += rows
        if failed:
            lines.append("%d of %d files do not compile: their casts are not listed" % (failed, len(files)))
    text = "\n".join(lines)
    print(text)
    (out_dir / "narrow-params.txt").write_text(text + "\n")
    return 1 if failed else 0


# --waits: loops that only another thread can end and that wait by reading plain memory. clang's optimiser reads
# such memory once, ahead of the loop, and the loop never ends; Microsoft's compiler reads it on every turn. Found
# in clang's own intermediate code before its optimiser runs (locals in registers and small functions expanded by
# LLVM's opt): a cycle without a call that may write memory, without a volatile access or an atomic one, whose exits
# depend on loads alone, not on a value the cycle changes, and that writes nothing its loads could read. msvc.h
# declares the ones that are real with PORT_WAITS, which keeps clang from optimising the function.
WAITS_READ = {
    "simulation_world_dispose": "an empty last view leaves the count as it is, so the console's loop would not end either",
    "online_tasks_dispose_all": "it frees the tasks itself; with a count of tasks and none in use the console's loop "
                                "would not end either",
}
IR_NAME = r'%(?:"[^"]+"|[-\w$.]+)'
IR_GLOBAL_RE = re.compile(r'^(?:getelementptr inbounds \(.*)?@(?:"[^"]+"|[\w$.?@]+)')
IR_HARMLESS_CALL_RE = re.compile(r"@llvm\.(?:dbg|lifetime|assume|fabs|sqrt|ctpop|umin|umax|smin|smax|abs)")


def strong_components(nodes, succ):
    """The sets of nodes that lie on a common cycle."""
    index, low, stack, on, found = {}, {}, [], set(), []
    for root in nodes:
        if root in index:
            continue
        index[root] = low[root] = len(index)
        stack.append(root)
        on.add(root)
        work = [(root, iter(succ[root]))]
        while work:
            v, rest = work[-1]
            for w in rest:
                if w not in nodes:
                    continue
                if w not in index:
                    index[w] = low[w] = len(index)
                    stack.append(w)
                    on.add(w)
                    work.append((w, iter(succ[w])))
                    break
                if w in on:
                    low[v] = min(low[v], index[w])
            else:
                work.pop()
                if work:
                    low[work[-1][0]] = min(low[work[-1][0]], low[v])
                if low[v] == index[v]:
                    part = set()
                    while v not in part:
                        part.add(stack.pop())
                    on -= part
                    if len(part) > 1 or v in succ[v]:
                        found.append(part)
    return found


def waits_in_function(lines, readers):
    """The waits of one function (its lines of intermediate code): for each
    the instructions its exits read memory with. readers: the functions that
    write no memory, so a call of one does not end a cycle."""
    blocks, name = {"": []}, ""
    for line in lines[1:-1]:
        m = re.match(r'^("[^"]+"|[-\w$.]+):', line)
        if m:
            name = m.group(1)
            blocks[name] = []
        elif blocks[name] and blocks[name][-1].startswith("switch ") and "]" not in blocks[name][-1]:
            blocks[name][-1] += " " + line.strip()
        elif line.strip():
            blocks[name].append(line.strip())

    def ends_cycle(text):
        if re.search(r"\b(?:volatile|atomicrmw|cmpxchg|fence)\b|\b(?:load|store) atomic\b", text):
            return True
        m = re.search(r'\bcall\b[^@]*?(@(?:"[^"]+"|[\w$.?@]+))?\(', text)
        return bool(m) and not IR_HARMLESS_CALL_RE.search(text) and (m.group(1) or "") not in readers

    succ = {b: re.findall(r'label %("[^"]+"|[-\w$.]+)', code[-1]) if code else [] for b, code in blocks.items()}
    defs = {}
    for b, code in blocks.items():
        for text in code:
            m = re.match(r"(%s) = (.*)" % IR_NAME, text)
            if m:
                defs[m.group(1)] = (b, m.group(2))
    found = []

    def visit(nodes):
        for part in strong_components(nodes, succ):
            # what a loop keeps from turn to turn enters at its head; a value put together elsewhere in it (an
            # inner loop's count) starts anew
            heads = [b for b in part if any(b in succ[o] for o in blocks if o not in part)]
            loads, changed, leaves, pending, seen = [], False, False, [], set()
            for b in part:
                if any(s not in part for s in succ[b]):
                    leaves = True
                    m = re.match(r"(?:br i1|switch i\d+) (%s)" % IR_NAME, blocks[b][-1])
                    pending += [m.group(1)] if m else []
            while pending:
                v = pending.pop()
                if v in seen or v not in defs or defs[v][0] not in part:
                    continue
                seen.add(v)
                text = defs[v][1]
                changed = changed or text.startswith("phi") and defs[v][0] in heads
                called = re.search(r'\bcall\b[^@]*(@(?:"[^"]+"|[\w$.?@]+))\(', text)
                if text.startswith("load") or called and called.group(1) in readers:
                    loads.append(text)
                pending += re.findall(IR_NAME, text)
            at = [re.search(r"ptr (.*?), align", t).group(1) if t.startswith("load") else "" for t in loads]
            for b in part:
                for text in blocks[b]:
                    m = re.match(r"store .*?, ptr (.*?), align", text) if text.startswith("store") else None
                    if m and defs.get(m.group(1), ("", ""))[1].startswith("alloca") and m.group(1) not in at:
                        continue # a local of its own
                    if m and not (IR_GLOBAL_RE.match(m.group(1)) and m.group(1) not in at
                                  and all(IR_GLOBAL_RE.match(a) for a in at)):
                        changed = True
            if leaves and loads and not changed:
                found.append(loads)
                continue
            # a wait may lie inside a loop that does other work
            if len(part) > 1 and heads:
                visit(part - {heads[0]})

    visit({b for b, code in blocks.items() if not any(ends_cycle(t) for t in code)})
    return found


def file_waits(args, src, out_dir, opt):
    """(error or "", [(function, line, unoptimised)], the functions msvc.h
    keeps unoptimised) of one file."""
    env = dict(os.environ, LC_ALL="C", LANG="C")
    cmd = [c for c in command(args, src, out_dir) if c != "-fsyntax-only"]
    p = subprocess.run(cmd[:-1] + ["-O1", "-Xclang", "-disable-llvm-passes", "-gline-tables-only", "-S",
                                   "-emit-llvm", cmd[-1], "-o", "-"],
                       cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")
    if p.returncode:
        return "does not compile", [], []

    def attributes(text):
        groups = dict(re.findall(r"^attributes (#\d+) = \{(.*)\}", text, re.M))
        heads = re.findall(r'^define .*?(@(?:"[^"]+"|[\w$.?@]+))\(.*?\) .*?(#\d+)', text, re.M)
        return {name: groups.get(group, "") for name, group in heads}

    kept = {n for n, a in attributes(p.stdout).items() if "optnone" in a}
    # opt leaves a function with the attribute alone, so it is taken off here
    plain = re.sub(r"^(attributes .*?)\boptnone\b", r"\1", p.stdout, flags=re.M)
    plain = re.sub(r"^(attributes .*?)\bnoinline\b", r"\1", plain, flags=re.M)
    p = subprocess.run([opt, "-S", "-passes=function(sroa,simplifycfg),cgscc(inline,function-attrs),"
                        "function(sroa,simplifycfg,instsimplify)"],
                       cwd=ROOT, env=env, input=plain, capture_output=True, text=True, errors="replace")
    if p.returncode:
        return "opt: " + p.stderr.strip()[:200], [], []
    readers = {n for n, a in attributes(p.stdout).items()
               if "memory(" in a and "write" not in re.search(r"memory\(([^)]*)", a).group(1)}
    places = dict(re.findall(r"^(!\d+) = (?:distinct )?!DILocation\(line: (\d+)", p.stdout, re.M))
    found, current = [], None
    for line in p.stdout.split("\n"):
        if line.startswith("define "):
            current = [line]
        elif current is not None:
            current.append(line)
            if line == "}":
                name = re.search(r'(@(?:"[^"]+"|[\w$.?@]+))\(', current[0]).group(1)
                for loads in waits_in_function(current, readers):
                    at = sorted(int(places[m]) for t in loads for m in re.findall(r"!dbg (!\d+)", t)
                                if int(places.get(m, "0")))
                    found.append((name, at[0] if at else 0, name in kept))
                current = None
    return "", found, sorted(kept)


def run_waits(args):
    """--waits: 0 when every wait on plain memory is one msvc.h declares with
    PORT_WAITS or one read and found harmless (WAITS_READ)."""
    opt = find_tool("opt", "opt-18")
    if args.compiler != "clang" or not opt:
        sys.exit("--waits needs --compiler clang and LLVM's opt")
    files = expand_files(args.files)
    if not files:
        sys.exit("no files match %s" % " ".join(args.files))
    out_dir = ROOT / "build" / "port" / args.tag
    out_dir.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        results = list(zip(files, pool.map(lambda f: file_waits(args, f, out_dir, opt), files)))
    rows, open_waits = [], 0
    for f, (_, found, _) in results:
        for name, line, kept in found:
            short = re.sub(r'^@"?\??|@@.*|"$', "", name)
            m = re.match(r"_Z(\d+)", short)
            short = short[m.end():m.end() + int(m.group(1))] if m else short
            why = "kept unoptimised (msvc.h)" if kept else WAITS_READ.get(short)
            open_waits += why is None
            rows.append("  %s:%d %s: %s" % (f, line, short, why or "NOT LISTED: an optimised build may never leave it"))
    waiting = {name for _, (_, found, _) in results for name, _, _ in found}
    idle = sorted({n for _, (_, _, kept) in results for n in kept} - waiting)
    errors = [(f, r[0]) for f, r in results if r[0]]
    lines = ["loops that wait on plain memory: %d in %d files, %d not listed; %d files not read"
             % (len(rows), len(files), open_waits, len(errors))] + rows
    lines += ["  kept unoptimised without such a loop: %s" % n for n in idle]
    lines += ["  %s: %s" % e for e in errors]
    text = "\n".join(lines)
    print(text)
    (out_dir / "waits.txt").write_text(text + "\n")
    return 1 if open_waits or errors else 0


def expand_files(patterns):
    files = []
    for pat in patterns:
        hits = sorted(glob.glob(str(ROOT / pat))) if not os.path.isabs(pat) else sorted(glob.glob(pat))
        if not hits and (ROOT / pat).exists():
            hits = [str(ROOT / pat)]
        for h in hits:
            rel = os.path.relpath(h, ROOT)
            if rel not in files:
                files.append(rel)
    return files


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="probe", help="log directory under build/port (default: probe)")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once (default: 8)")
    ap.add_argument("--files", nargs="+", default=["src/*.cpp"],
                    help="source files or globs, relative to the repository (default: src/*.cpp)")
    ap.add_argument("--compiler", choices=("gcc", "clang"), default="gcc")
    ap.add_argument("--target", choices=tuple(CLANG_TARGETS), default="msvc",
                    help="clang's target: msvc (Microsoft's layout), msvc-elf (the same in "
                         "ELF objects), linux (the host's layout), arm (32-bit ARM with "
                         "Microsoft's layout; its --objects are for ARM Linux), arm-linux "
                         "(32-bit ARM with the host's layout), arm64-32 (64-bit ARM code with "
                         "pointers of 4 bytes and Microsoft's layout; its --objects are for ARM "
                         "Linux) or arm64 (pointers of 8 bytes, to measure what breaks) "
                         "(default: msvc)")
    ap.add_argument("--as-written", action="store_true",
                    help="with an ARM target: read the game's source as it is, its assembly blocks too, which no "
                         "ARM compiler takes (without it port/compat/not_x86/source.py puts calls of C bodies in "
                         "their place)")
    ap.add_argument("--plain-floats", action="store_true",
                    help="with a PC target: compile without port/compat/float_unit.py, so that floats are rounded as "
                         "the C++ rules say, as they are in the ARM targets' code")
    ap.add_argument("--std", metavar="STD",
                    help="the C++ standard (default: gnu++98 for GCC, as the probe's command "
                         "has it; gnu++11 for clang, which reads a __stdcall destructor "
                         "defined outside its class only from C++11 on)")
    ap.add_argument("--cc", choices=("cdecl", "fastcall"),
                    help="the calling convention of functions that name none: fastcall, as "
                         "the console build compiles every game file (/Gr), or cdecl, the "
                         "compilers' own default (default: fastcall for clang; GCC has no "
                         "option for it, so cdecl)")
    ap.add_argument("--host-headers", action="store_true",
                    help="clang msvc targets: search the host's C and C++ library headers "
                         "after port/compat (not needed: port/compat has every C library "
                         "header the game includes)")
    ap.add_argument("--strip-asm", action="store_true",
                    help="preprocess, drop Microsoft-style asm statements, then compile: "
                         "shows what else a file needs (GCC cannot compile those blocks)")
    ap.add_argument("--compat", default="port/compat", metavar="DIR",
                    help="the compiler layer's folder, relative to the repository, to try "
                         "a changed copy (default: port/compat)")
    ap.add_argument("--platform", default="port/platform", metavar="DIR",
                    help="the platform layer's folder, relative to the repository, to try "
                         "headers that are not in port/platform yet (default: port/platform)")
    ap.add_argument("--platform-from", nargs="+", metavar="REF",
                    help="probe with port/platform as these git branches or commits have it: "
                         "each one's port/platform is read with git show (nothing is checked "
                         "out or written to port/platform) into build/port/<tag>/platform, a "
                         "later REF's header replacing an earlier one's of the same name, and "
                         "used in place of port/platform: the platform lanes' work together, "
                         "before it is merged")
    ap.add_argument("--game-build", action="store_true",
                    help="define GAME_BUILD=1 with GCC too (clang, the port's compiler, "
                         "defines it by default: the port builds the whole game, as "
                         "tools/game_build.py does, with drafts that do not match yet in and "
                         "the checker's stand-ins for them out)")
    ap.add_argument("--no-game-build", action="store_true",
                    help="clang: leave GAME_BUILD undefined, as the checker's build has it")
    ap.add_argument("--keep-ii", action="store_true", help="with --strip-asm, keep the stripped files")
    ap.add_argument("--compare", metavar="TAG",
                    help="list files that passed in an earlier run's results but fail now")
    ap.add_argument("--list", action="store_true", help="list every failing file with its first error "
                    "(with --call-types: every place of a call through a pointer of another type)")
    ap.add_argument("--objects", action="store_true",
                    help="compile to object code (at --opt) in build/port/<tag>/obj instead of "
                         "a syntax check, and list the external names the objects need that no "
                         "game object defines (undefined.txt)")
    ap.add_argument("--opt", choices=("0", "1", "2"), default="1",
                    help="with --objects or --runtime: the optimisation level, -O0 to -O2 "
                         "(default: 1; port/link.py builds the game at 0)")
    ap.add_argument("--windows-link", action="store_true",
                    help="clang msvc target: compile every file to COFF objects (--objects, at "
                         "-O0 unless --opt says otherwise, as port/link.py builds), then link "
                         "the whole game with the port's own code built for Windows (the "
                         "compiler layer's runtime, the runtime's Windows files, the port's C++ "
                         "files and every port C file that needs no host header) with lld-link, "
                         "once with each 32-bit Windows C library (import libraries from the "
                         "DLLs' export lists, --windows-dlls, the game's namesakes of system "
                         "calls decorated), and report what the image lacks, by the port folder "
                         "that defines it on Linux, and whether the port's objects define every "
                         "namesake")
    ap.add_argument("--keep-units", metavar="TAG_OR_DIR",
                    help="with --windows-link: port/link.py's generated units for the inline "
                         "functions other files call (build/port/<TAG>/keep), compiled for the "
                         "msvc target and used in place of their files' objects")
    ap.add_argument("--windows-run", type=float, metavar="SECONDS",
                    help="with --windows-link: link the msvcrt image again with a stand-in for "
                         "every missing name and run it under Wine (a prefix that needs no "
                         "update) with a fresh HALO2_PORT_ROOT; the program ends itself after "
                         "SECONDS; report where it stopped")
    ap.add_argument("--windows-interrupt", type=float, metavar="SECONDS",
                    help="with --windows-run: the run has a terminal of its own, and Ctrl+C is typed "
                         "at it SECONDS after the start-up has called main; report whether the "
                         "start-up's console handler ended the program through exit")
    ap.add_argument("--windows-run-library", choices=("msvcrt", "ucrtbase"), default="msvcrt",
                    help="with --windows-run: the C library DLL of the image that runs (default: msvcrt)")
    ap.add_argument("--windows-source", action="append", metavar="PORTFILE=FILE",
                    help="with --windows-link: build FILE in place of the port's PORTFILE (its "
                         "folder still on the include path), to measure a scratch Windows form of "
                         "a file without changing it; repeatable")
    ap.add_argument("--windows-dlls", metavar="DIR",
                    help="with --windows-link or --runtime --target msvc: a folder of 32-bit Windows DLLs whose export "
                         "lists stand in for Microsoft's import libraries (default: a Wine "
                         "installation's i386-windows folder)")
    ap.add_argument("--host-differences", action="store_true",
                    help="instead of the probe: build port/compat/host_differences_test.c for "
                         "the host's own 32-bit ABI (gcc -m32, or clang for i686-linux-gnu) and "
                         "run it: the host's own qsort with equal elements (the game's is the "
                         "port's), the math functions' last bits, and the game's 53-bit x87 "
                         "precision")
    ap.add_argument("--runtime", action="store_true",
                    help="instead of the probe: build port/compat/msvc_runtime_test.cpp as a game "
                         "file in this mode, link it with the port's runtime and the host's C "
                         "library, and run it, its reports of each __assume(0) it reaches checked "
                         "and once more stopping at the first; on clang's msvc targets run it once more in "
                         "its second mode (an object in a pool released with delete, which the "
                         "runtime must refuse); then check its float printing against a model "
                         "of Microsoft's rules and its integer printing against the host's "
                         "snprintf (--print-cases). With --target msvc: a Windows program, "
                         "linked with lld-link against each Windows C library DLL, run under "
                         "Wine with --wine")
    ap.add_argument("--wine", action="store_true",
                    help="with --runtime --target msvc: run the Windows test programs under "
                         "Wine, in a prefix that exists and needs no update (the probe never "
                         "starts wineboot and never stops a Wine process)")
    ap.add_argument("--print-cases", type=int, default=20000, metavar="N",
                    help="with --runtime: random floats and integers printed through the "
                         "runtime and compared with the model and the host's snprintf "
                         "(default: 20000 each; 0 skips the checks)")
    ap.add_argument("--narrow-params", action="store_true",
                    help="instead of the probe: list the places where a parameter carries more than "
                         "its type says (read through its address in another width; with --compiler "
                         "clang also cast between function types that differ in width), in "
                         "build/port/<tag>/narrow-params.txt; without --compiler clang no compiler "
                         "is run")
    ap.add_argument("--waits", action="store_true",
                    help="instead of the probe: list the loops that only another thread can end and "
                         "that read plain memory, which clang's optimiser reads once, ahead of the "
                         "loop; exit 1 for one that is not listed in msvc.h (with --compiler clang; "
                         "needs LLVM's opt)")
    ap.add_argument("--call-types", metavar="LOG[,LOG...]",
                    help="instead of the probe: the reports of a run whose program was built with "
                         "HALO2_PORT_TYPE_CHECKS (LOG, its standard error, or several logs of one program "
                         "joined by commas), the functions named from --image: the calls whose widths, "
                         "conventions or parameter counts differ (with --list every place of a call), the "
                         "bools, the places where __assume(0) was reached and the stack check's report")
    ap.add_argument("--image", help="with --call-types: the program the log is from (an ELF image)")
    args = ap.parse_args()

    if args.std is None and args.compiler == "clang":
        args.std = "gnu++11"
    if args.compiler == "clang" and args.target in ARM_TARGETS:
        if args.cc == "fastcall":
            sys.exit("--cc fastcall: an ARM processor has one calling convention")
        args.cc = "cdecl"
    if args.cc is None:
        args.cc = "fastcall" if args.compiler == "clang" else "cdecl"
    if args.game_build and args.no_game_build:
        sys.exit("--game-build and --no-game-build do not go together")
    if args.cc == "fastcall" and args.compiler != "clang":
        sys.exit("--cc fastcall needs --compiler clang: GCC has no option that makes "
                 "__fastcall the default")
    ensure_shims()
    args.host_dirs = host_include_dirs() if args.compiler == "clang" and args.host_headers else []
    if args.narrow_params:
        sys.exit(run_narrow_params(args))
    if args.call_types:
        sys.exit(run_call_types(args))
    if args.waits:
        sys.exit(run_waits(args))
    if args.runtime:
        sys.exit(run_runtime_test(args))
    if args.host_differences:
        sys.exit(run_host_differences(args))
    if (args.keep_units or args.windows_run) and not args.windows_link:
        sys.exit("--keep-units and --windows-run go with --windows-link")
    if args.windows_interrupt and not args.windows_run:
        sys.exit("--windows-interrupt goes with --windows-run")
    if args.keep_units and not os.path.isabs(args.keep_units) and not (ROOT / args.keep_units).exists():
        args.keep_units = os.path.join("build", "port", args.keep_units)
    if args.windows_link:
        if args.compiler != "clang" or args.target != "msvc":
            sys.exit("--windows-link needs --compiler clang --target msvc (COFF objects)")
        args.objects = True
        if not any(a == "--opt" or a.startswith("--opt=") for a in sys.argv[1:]):
            args.opt = "0"
    if args.objects and args.strip_asm:
        sys.exit("--objects and --strip-asm do not go together: stripped code means nothing")
    if args.objects and args.compiler == "clang" and args.target == "arm64":
        sys.exit("--objects: the arm64 target is for the syntax check only")
    out_dir = ROOT / "build" / "port" / args.tag
    out_dir.mkdir(parents=True, exist_ok=True)
    platform_notes = []
    if args.platform_from:
        platform_notes = read_platform(args.platform_from, out_dir / "platform")
        args.platform = os.path.relpath(out_dir / "platform", ROOT)
    if args.objects:
        (out_dir / "obj").mkdir(exist_ok=True)
    files = expand_files(args.files)
    if not files:
        sys.exit("no files match %s" % " ".join(args.files))

    results = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        for src, rc, log in pool.map(lambda f: run_one(args, f, out_dir), files):
            results[src] = {"status": rc, "log": log}

    defined = game_definitions()
    failing = {}
    for src, r in results.items():
        if r["status"] == 0:
            continue
        kind, name, msg, where = classify(r["log"], defined, args.platform)
        failing[src] = {"kind": kind, "name": name, "msg": msg, "where": where}

    passed = len(files) - len(failing)
    mode = args.compiler + ("" if args.compiler == "gcc" else " " + args.target) + \
        (" " + args.std if args.std else "") + " " + args.cc + \
        (" host headers" if args.host_dirs else "") + (" --strip-asm" if args.strip_asm else "") + \
        (" GAME_BUILD=1" if game_build(args) else "") + \
        (" -O" + args.opt if args.objects else "") + \
        (" platform from " + " ".join(args.platform_from) if args.platform_from else
         " platform " + args.platform if args.platform != "port/platform" else "")
    lines = platform_notes + \
        ["probe %s (%s): %d of %d files compile" % (args.tag, mode, passed, len(files))]
    for kind in KINDS:
        group = sorted(f for f, v in failing.items() if v["kind"] == kind)
        if not group:
            continue
        lines.append("  %-28s %4d" % (kind, len(group)))
        names = {}
        for f in group:
            n = failing[f]["name"]
            if n:
                names[n] = names.get(n, 0) + 1
        if names:
            top = sorted(names.items(), key=lambda kv: (-kv[1], kv[0]))
            lines.append("      " + ", ".join("%s %d" % kv for kv in top[:25]) +
                         (", ..." if len(top) > 25 else ""))
        if args.list or len(group) <= 30:
            for f in group:
                v = failing[f]
                lines.append("      %s: %s (%s)" % (Path(f).name, v["msg"][:140], v["where"]))
    if args.compare:
        old_path = ROOT / "build" / "port" / args.compare / "results.json"
        try:
            old = json.loads(old_path.read_text())
        except (OSError, ValueError):
            lines.append("compare: no results in %s" % old_path)
        else:
            lost = sorted(f for f in files if f in old and old[f]["status"] == 0 and f in failing)
            gained = sorted(f for f in files if f in old and old[f]["status"] != 0 and f not in failing)
            lines.append("compare with %s: %d now pass that failed there, %d now fail that passed there"
                         % (args.compare, len(gained), len(lost)))
            for f in lost:
                lines.append("      now fails: %s: %s" % (f, failing[f]["msg"][:140]))
    if args.objects:
        lines.extend(symbol_survey(args, out_dir))
    if args.windows_link:
        lines.extend(windows_link(args, out_dir))
    if args.compiler == "gcc" and not args.strip_asm and \
            any(v["kind"] == "inline assembly" for v in failing.values()):
        lines.append("(GCC cannot read Microsoft asm blocks: --strip-asm shows what else "
                     "those files need; --compiler clang reads them)")
    text = "\n".join(lines)
    print(text)
    (out_dir / "summary.txt").write_text(text + "\n")
    out = {}
    for src in files:
        r = results[src]
        out[src] = {"status": 0 if r["status"] == 0 else 1}
        if src in failing:
            out[src].update(failing[src])
    (out_dir / "results.json").write_text(json.dumps(out, indent=1, sort_keys=True) + "\n")


if __name__ == "__main__":
    main()
