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
with the runtime and the host's C library, and runs it; then it prints
random floats in random formats through the runtime and compares each with
a model of Microsoft's rules for printing them (--print-cases).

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
import concurrent.futures
import decimal
import random
import struct
import glob
import json
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Headers the platform lanes have not written yet: the probe gives each an
# empty stand-in in build/port/shim, which is last on the include path, so a
# real one in port/platform wins as soon as it exists.
SHIM_HEADERS = ("xtl.h", "xonline.h", "xhv.h")

INCLUDES = ["-include", "port/compat/msvc.h", "-Iport/compat",
            "-Iport/platform", "-Iinclude", "-Ibuild/port/shim"]

GCC_FLAGS = ["-m32", "-msse", "-msse2", "-std=gnu++98", "-fsyntax-only",
             "-fms-extensions", "-fshort-wchar", "-malign-double",
             "-fpermissive", "-w", "-fmax-errors=50"]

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
# time, converts; unknown_0b3d30.cpp). By default clang also gets the
# console build's fastcall default (--cc) and C++11 (--std); see main(). "msvc" follows
# Microsoft's object layout: a pointer to a member function of a
# single-inheritance class is 4 bytes, as the game's size checks expect.
# "linux" is the host's 32-bit target, with GCC's layout. "msvc-elf" is
# msvc's layout in the host's object format (ELF), for a build that links on
# the host. port/compat has every C library header the game includes, so no
# host header is searched (--host-headers adds them after port/compat).
CLANG_COMMON = ["-msse", "-msse2", "-std=gnu++98", "-fsyntax-only",
                "-fms-extensions", "-fms-compatibility", "-fasm-blocks",
                "-Xclang", "-fno-wchar", "-Wno-error=address-of-temporary",
                "-Wno-c++11-narrowing",
                "-fno-exceptions", "-fno-rtti", "-fcheck-new",
                "-w", "-ferror-limit=50",
                "-fno-color-diagnostics"]
CLANG_TARGETS = {
    "msvc": ["--target=i686-pc-windows-msvc", "-fms-compatibility-version=13.10"],
    # the same layout in ELF objects, which the host's linker takes
    "msvc-elf": ["--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10"],
    "linux": ["--target=i686-linux-gnu", "-fshort-wchar", "-malign-double"],
}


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
    form differs between the two builds (globals.cpp, unknown_30e4b0.cpp,
    include/game_results_object.h) as the whole game has them. The port
    builds the whole game, so clang, the port's compiler, defines it unless
    told not to (--no-game-build, or no_game_build in the settings another
    script passes to command()); GCC's command stays the coordinator's
    probe command and defines it only with --game-build."""
    if getattr(args, "game_build", False):
        return True
    return args.compiler == "clang" and not getattr(args, "no_game_build", False)


def command(args, src, out_dir):
    defines = ["-DGAME_BUILD=1"] if game_build(args) else []
    if args.compiler == "gcc":
        return ["g++"] + with_std(GCC_FLAGS, args.std) + defines + includes(args) + [src]
    extra = list(defines)
    if args.cc == "fastcall":
        # the console build's /Gr: functions without a calling convention of
        # their own are __fastcall (clang applies it only with SSE2 on)
        extra += ["-Xclang", "-fdefault-calling-conv=fastcall"]
    if args.target.startswith("msvc"):
        for d in args.host_dirs:
            extra += ["-idirafter", d]
    return ["clang++"] + CLANG_TARGETS[args.target] + with_std(CLANG_COMMON, args.std) + \
        includes(args) + extra + [src]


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


def symbol_survey(args, out_dir):
    """--objects: the external symbols the compiled game files need that no
    compiled game file defines, grouped: the port's runtime (port/compat),
    the host's C library, the console's libraries or a game file that does
    not compile yet, and compiler support (names the compiler itself calls).
    Written to undefined.txt; returns the summary lines."""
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
        runtime = set(re.findall(r"^\w[\w\s\*]*?\b(\w+)\(", text, re.M)) | \
            set(re.findall(r"\.globl (\w+)", text)) | \
            set(re.findall(r'__asm__\("([^"]+)"\)', text))
    host = host_library_names()
    groups = {"port runtime": [], "host C library": [], "compiler support": [],
              "console library (C names)": [],
              "platform layer's own port_ names": [],
              "game C++ functions this run did not compile": []}
    # names the compiler itself calls on the msvc targets (stack probes,
    # 64-bit division, the floating-point marker, pure virtual calls, ...)
    support_re = re.compile(r"^(_?_chkstk|__?alloca_probe|_?_all(div|rem|mul|shl|shr|dvrm)|_?_aull(div|rem|shr|dvrm)|"
                            r"_fltused|_purecall|__CxxFrameHandler\d*|__security_\w+|_tls_\w+|"
                            r"__tls_\w+|___?(div|mod|udiv|umod)di3|__x86\.\w+|_ftol\w*|__ftol\w*|"
                            r"_GLOBAL_OFFSET_TABLE_|\?\?_7type_info@@6B@|_Init_thread_\w+|atexit|"
                            r"memcpy|memset|memmove)$")
    for name in sorted(undefined):
        if name in defined:
            continue
        if name in runtime:
            groups["port runtime"].append(name)
        elif name.startswith("port_"):
            groups["platform layer's own port_ names"].append(name)
        elif support_re.match(name) and name not in ("memcpy", "memset", "memmove", "atexit"):
            groups["compiler support"].append(name)
        elif name in host:
            groups["host C library"].append(name)
        elif name.startswith("?") or name.startswith("_Z"):
            groups["game C++ functions this run did not compile"].append(name)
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
        if names and not kind.startswith("game"):
            lines.append("      " + ", ".join(names[:60]) + (", ..." if len(names) > 60 else ""))
        text.append("## %s (%d)" % (kind, len(names)))
        text.extend("%s  (%d files)" % (n, len(undefined[n])) if n in undefined else n
                    for n in names)
    (out_dir / "undefined.txt").write_text("\n".join(text) + "\n")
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


def run_runtime_test(args):
    """--runtime: build port/compat/msvc_runtime_test.cpp as a game file is
    built in this mode (object code, not syntax only), the port's runtime
    (msvc_runtime.c) for the host's own 32-bit ABI, link them with the host's
    C library and run the test, then the float print check (--print-cases).
    Returns the exit status."""
    out_dir = ROOT / "build" / "port" / args.tag
    out_dir.mkdir(parents=True, exist_ok=True)
    compat = args.compat
    test_src = compat + "/msvc_runtime_test.cpp"
    runtime_src = compat + "/msvc_runtime.c"
    env = dict(os.environ, LC_ALL="C", LANG="C")
    if args.compiler == "gcc":
        runtime_cmd = ["gcc", "-m32", "-std=c99", "-O1", "-c", runtime_src]
        game = command(args, test_src, out_dir)
        link_cmd = ["g++", "-m32"]
    else:
        if args.target == "msvc":
            print("--runtime: the msvc target makes COFF objects, which link only with a "
                  "Windows linker and C library; use --target msvc-elf on this host")
            return 2
        runtime_cmd = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-c", runtime_src]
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
    # the print check needs only the runtime, so it runs whatever the test did
    if built and args.print_cases > 0:
        status = run_print_check(args, out_dir, runtime_cmd[:runtime_cmd.index("-c")],
                                 runtime_obj, env, log) or status
    (out_dir / "runtime.log").write_text("\n".join(log))
    return status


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
                         "ELF objects) or linux (the host's layout) (default: msvc)")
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
    ap.add_argument("--list", action="store_true", help="list every failing file with its first error")
    ap.add_argument("--objects", action="store_true",
                    help="compile to object code (at --opt) in build/port/<tag>/obj instead of "
                         "a syntax check, and list the external names the objects need that no "
                         "game object defines (undefined.txt)")
    ap.add_argument("--opt", choices=("0", "1", "2"), default="1",
                    help="with --objects or --runtime: the optimisation level, -O0 to -O2 "
                         "(default: 1; port/link.py builds the game at 0)")
    ap.add_argument("--runtime", action="store_true",
                    help="instead of the probe: build port/compat/msvc_runtime_test.cpp as a game "
                         "file in this mode, link it with the port's runtime and the host's C "
                         "library, and run it; then check its float printing against a model "
                         "of Microsoft's rules (--print-cases)")
    ap.add_argument("--print-cases", type=int, default=20000, metavar="N",
                    help="with --runtime: random floats printed through the runtime and "
                         "compared with the model (default: 20000; 0 skips the check)")
    args = ap.parse_args()

    if args.std is None and args.compiler == "clang":
        args.std = "gnu++11"
    if args.cc is None:
        args.cc = "fastcall" if args.compiler == "clang" else "cdecl"
    if args.game_build and args.no_game_build:
        sys.exit("--game-build and --no-game-build do not go together")
    if args.cc == "fastcall" and args.compiler != "clang":
        sys.exit("--cc fastcall needs --compiler clang: GCC has no option that makes "
                 "__fastcall the default")
    ensure_shims()
    args.host_dirs = host_include_dirs() if args.compiler == "clang" and args.host_headers else []
    if args.runtime:
        sys.exit(run_runtime_test(args))
    if args.objects and args.strip_asm:
        sys.exit("--objects and --strip-asm do not go together: stripped code means nothing")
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
