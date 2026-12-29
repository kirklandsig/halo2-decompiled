#!/usr/bin/env python3
"""port/probe.py: compiles each of the game's source files with another compiler than the console's and says how many it
reads.

    python3 port/probe.py                                       # GCC
    python3 port/probe.py --compiler clang --target msvc-elf    # the port's own compiler, for Linux
    python3 port/probe.py --compiler clang --objects            # makes objects, and lists what they need from outside

Nothing is linked and nothing is run. Each file has a log in build/port/TAG/, beside results.json (every file's status
and first error) and summary.txt (what is printed). The files that fail are grouped by the kind of their first error:

  inline assembly  an __asm block or line
  jump past an initialisation
                   a goto or a case that passes a variable's first value
  Microsoft language rule
                   another rule that Microsoft's compiler does not hold the source to
  layout           one of the game's own checks of a size or an offset
  keyword          a Microsoft keyword, declaration form or ending of a number
  undeclared name  a type, call, constant or header that neither the game declares nor the port: it belongs into
                   port/platform when it is of the console's libraries, and else into port/compat
  other            anything else

Start at main() to follow a probe. compile_file() runs the compiler on one file. first_error() classifies a failure.
With --objects, symbol_survey() lists the names the compiled files need from outside.

Other port tools use settings() and command() to compile game files. The section that starts with WINDOWS_START
also supplies the tools and settings for a Windows build on Linux."""

import argparse
import collections
import concurrent.futures
import functools
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import threading
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402  (where a file of the game lies)

# ---------------------------------------------------------------------------
# How a game file is compiled

# A header that nobody has written has an empty stand-in in build/port/shim, the last folder on the include path: one in
# port/platform goes before it.
SHIM_HEADERS = ("xtl.h", "xonline.h", "xhv.h")


GCC_FLAGS = ["-m32", "-msse", "-msse2", "-std=gnu++98", "-fsyntax-only", "-fms-extensions", "-fshort-wchar",
             "-malign-double", "-fpermissive", "-w", "-fmax-errors=50"]

# For the port's own C code: arithmetic in the SSE unit, as in the game's files. Without these a compiler for 32-bit PCs
# takes the old float unit. (On Linux it needs -mstackrealign besides, wherever the game calls it.)
HOST_FP_FLAGS = ["-msse2", "-mfpmath=sse"]

# clang for every target. port/compat/docs/compiler.md, "The compiler", has more on each.
CLANG_COMMON = [
    "-msse", "-msse2", "-std=gnu++98", "-fsyntax-only",
    "-fms-extensions", "-fms-compatibility", "-fasm-blocks",   # Microsoft's keywords, rules and __asm blocks
    "-Xclang", "-fno-wchar",                                   # wchar_t is unsigned short (compat/msvc.h)
    "-Wno-error=address-of-temporary",                         # which Microsoft's compiler allows
    "-Wno-c++11-narrowing",                                    # a case written 0x8007000e for a signed number
    "-fno-exceptions", "-fno-rtti",                            # the game uses neither
    "-fcheck-new",                                             # an object is made only where there was memory for it
    # what clang's optimiser takes for impossible, and the game does:
    "-fno-strict-aliasing",                                    # a float is read as a long
    "-fno-strict-overflow",                                    # a sum or an address wraps
    "-fno-delete-null-pointer-checks",                         # "this" is null
    "-fno-strict-return",                                      # a function ends with no return, at an __assume(0)
    "-fno-finite-loops",                                       # a loop waits for another thread
    "-fmax-type-align=4",                                      # a vector may be aligned to only 4 bytes
    "-fno-builtin-exp2",                                       # pow(2, x) stays pow, on Linux and on Windows
    "-fno-builtin-wcslen",                                     # Linux's own counts characters of 4 bytes
    "-w", "-ferror-limit=50", "-fno-color-diagnostics"]

CLANG_TARGETS = {
    # Microsoft's layout: a pointer to a member function has 4 bytes, as the game's checks of its sizes ask
    "msvc": ["--target=i686-pc-windows-msvc", "-fms-compatibility-version=13.10"],
    # the same in ELF objects, for a program on Linux
    "msvc-elf": ["--target=i686-pc-windows-msvc-elf", "-fms-compatibility-version=13.10"],
    # the layout of a PC's own 32-bit Linux programs, which is GCC's
    "linux": ["--target=i686-linux-gnu", "-fshort-wchar", "-malign-double"],
    # 32-bit ARM with Microsoft's layout. clang has no such target that writes ELF objects: arm_object has the second
    # step. __ELF__ tells the headers what the objects will be.
    "arm": ["--target=thumbv7-pc-windows-msvc", "-fms-compatibility-version=13.10", "-D__ELF__=1"],
    # 32-bit ARM Linux, but for a 16-bit wchar_t and a signed char
    "arm-linux": ["--target=armv7a-linux-gnueabihf", "-fshort-wchar", "-fsigned-char"],
    # 64-bit ARM code with pointers of 4 bytes, as the game's structures and map files have them. The second step is
    # compat/not_x86/arm64.py's
    "arm64-32": ["--target=thumbv7-pc-windows-msvc", "-fms-compatibility-version=13.10", "-D__ELF__=1",
                 "-DPORT_ARM64_32=1"],
    # 64-bit ARM with pointers of 8 bytes, to count what that breaks
    "arm64": ["--target=aarch64-pc-windows-msvc", "-fms-compatibility-version=13.10"],
}

ARM_TARGETS = ("arm", "arm-linux", "arm64", "arm64-32")
ARM_FLAGS = [
    "-ffp-contract=off",   # a product and a sum are two roundings, as in SSE
    "-fms-volatile"]       # a volatile access keeps its place among the thread's others, as on a PC
# The game keeps floats at addresses that are no multiple of 4. ARM's loads of floats and of several words stop the
# program there; told this, clang takes its loads of one word, which do not.
ARM_ALIGN = "-fmax-type-align=1"
ARM_ELF_TARGET = "armv7a-linux-gnueabihf"
ARM_ELF_FLAGS = [
    # The float unit, one number at a time: the vector unit takes the smallest floats for zero and wants some addresses
    # to be a multiple of 16.
    "-mfpu=vfpv3",
    # Every variable is reached by its own name alone: port/link/inside.py moves some names into another file's record.
    "-fno-pic", "-mno-global-merge",
    # a loop reads another thread's flag on every turn, as in port/link.py's GAME_OPT_FLAGS
    "-mllvm", "-enable-load-in-loop-pre=false"]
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


def settings(**own):
    """Return the options that command() uses for the port's Linux build.
    Each keyword argument replaces one default."""
    usual = dict(compiler="clang", target="msvc-elf", std="gnu++11", cc="fastcall", host_dirs=[], strip_asm=False,
                 tree=ROOT, compat="port/compat", platform="port/platform", as_written=False, plain_floats=False,
                 game_build=False, no_game_build=False)
    return argparse.Namespace(**dict(usual, **own))


def ensure_shims():
    shim = ROOT / "build" / "port" / "shim"
    shim.mkdir(parents=True, exist_ok=True)
    for header in SHIM_HEADERS:
        if not (shim / header).exists():
            (shim / header).write_text("")


@functools.lru_cache(maxsize=None)
def game_folders(tree):
    """The options that name the folders of a tree's headers and sources, read once for all files."""
    return ["-I" + folder for folder in source_tree.include_folders(tree)]


def includes(args):
    """Search the compiler and platform headers before the game's headers and empty stand-ins."""
    return ["-include", args.compat + "/msvc.h", "-I" + args.compat, "-I" + getattr(args, "platform", "port/platform"),
            *game_folders(getattr(args, "tree", ROOT)), "-Ibuild/port/shim"]


def with_std(flags, std):
    return [("-std=" + std) if std and flag.startswith("-std=") else flag for flag in flags]


def game_build(args):
    """Whether a file is compiled with GAME_BUILD=1, as tools/game_build.py builds the whole game: with the parts the
    source has for it, and without the checker's stand-ins. The port builds the whole game, so clang's command has it
    unless told not to; GCC's has it only when asked."""
    if getattr(args, "game_build", False):
        return True
    return args.compiler == "clang" and not getattr(args, "no_game_build", False)


def type_check_flags():
    """clang's checks of what it does otherwise than Microsoft's compiler, asked for in the environment so that
    port/link.py builds the whole game with them too: HALO2_PORT_TYPE_CHECKS is a list of these
    words, in which 1 stands for bool and call:
      bool    a bool that holds neither 0 nor 1
      call    a function called through a pointer of another type
      float   a float too large for the integer it becomes
      stack   a write past a function's variables, which are narrower here
    The runtime (compat/runtime/checks.h) reports them. They are given to the compiler itself, so that no library of
    clang's own is asked for."""
    wanted = [w for w in re.split(r"[,\s]+", os.environ.get("HALO2_PORT_TYPE_CHECKS", "")) if w and w != "0"]
    unknown = [w for w in wanted if w not in ("1", "bool", "call", "float", "stack")]
    if unknown:
        sys.exit("HALO2_PORT_TYPE_CHECKS: 1, or a list of bool, call, float and stack, not %s" % " ".join(unknown))
    checks = [check for word, check in (("bool", "bool"), ("call", "function")) if word in wanted or "1" in wanted]
    checks += ["float-cast-overflow"] if "float" in wanted else []
    flags = [flag for check in checks
             for flag in ("-Xclang", "-fsanitize=" + check, "-Xclang", "-fsanitize-recover=" + check)]
    return flags + (["-fstack-protector-all"] if "stack" in wanted else [])


def command(args, src, out_dir):
    """The compiler's command for one file, a syntax check. args: the options of this file, or settings()."""
    defines = ["-DGAME_BUILD=1"] if game_build(args) else []
    if args.compiler == "gcc":
        return ["g++"] + with_std(GCC_FLAGS, args.std) + defines + includes(args) + [src]
    extra = list(defines)
    if args.cc == "fastcall":
        # the console build's /Gr. clang applies it only with SSE2 on
        extra += ["-Xclang", "-fdefault-calling-conv=fastcall"]
    extra += type_check_flags()
    if args.target.startswith("msvc"):
        for folder in args.host_dirs:
            extra += ["-idirafter", folder]
    common = with_std(CLANG_COMMON, args.std)
    if args.target in ARM_TARGETS:
        common = [ARM_ALIGN if flag.startswith("-fmax-type-align=") else flag
                  for flag in common if not flag.startswith("-msse")] + ARM_FLAGS
        if not getattr(args, "as_written", False):
            extra += source_without_asm(out_dir)
        if getattr(args, "plain_floats", False):
            extra.append("-DPORT_PLAIN_FLOATS")  # console_floats.py reads it
    return float_unit(args) + ["clang++"] + CLANG_TARGETS[args.target] + common + includes(args) + extra + [src]


FLOAT_UNIT = []


def float_unit(args):
    """Return the command prefix that starts compat/float_unit.py before clang.
    It rounds the game's floats where the console does. Return an empty list
    if the target is outside the Microsoft x86 family, GAME_BUILD=1 is absent,
    or either strip_asm or plain_floats is set.

    With this prefix the program applies rounding only to optimized object builds of game files.
    It also adds -fno-file-reproducible if a macro prefix map is present
    and the flag is absent. The command includes a hash of
    the program and the files it reads so the build can tell when an old
    object needs to be rebuilt."""
    if not args.target.startswith("msvc") or not game_build(args) or getattr(args, "strip_asm", False) or \
            getattr(args, "plain_floats", False):
        return []
    if not FLOAT_UNIT:
        path = ROOT / "port" / "compat" / "float_unit.py"
        text = b"".join(part.read_bytes() for part in [path, path.with_name("float_order.py"), path.with_name("float_returns.txt"),
                                                       *sorted((path.parent / "float_rules").glob("*.py"))])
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


I32_UPPER_BOUND = "0x41E0000000000000"  # LLVM floating-point spelling of 2**31, the exclusive upper bound for signed i32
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
                 "%sfits = fcmp olt %s %s, %s" % (part, kind, value, I32_UPPER_BOUND),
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
    leave nothing in a logical shift), and the vector unit of 64-bit ARM takes a negative count
    for a shift the other way."""
    number = iter(range(1 << 30))

    def shift(m):
        space, begin, count, rest = m.groups()
        name = "%%port.count.%d" % next(number)
        return "%s%s = and i32 %s, 31\n%s%s%s%s" % (space, name, count, space, begin, name, rest)

    return SHIFT.sub(shift, code)


def pc_numbers(code):
    """Rewrite casts from float or double to 8-, 16- or 32-bit integers and
    32-bit shifts with variable counts in clang's intermediate code to give
    x86 results where C++ leaves them undefined."""
    return pc_shifts(pc_casts(code))


def port_module(name, path):
    """a Python file of the port, loaded from its place"""
    spec = importlib.util.spec_from_file_location(name, ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def arm_object(cmd, obj, env):
    """Compile one ARM object with Microsoft's class layout.
    The caller removes -fsyntax-only from the syntax check command and adds
    the optimization level. Return the compiler result from the first step
    if it fails, or from the second step otherwise.

    Clang 18 gives ARM classes Microsoft's layout only for Windows targets.
    Its ARM code generator stops with an internal error if asked to write
    ELF objects for those targets. The first step writes intermediate code
    in which class members already have fixed offsets. For 32-bit ARM Linux,
    replace the two target lines and compile that code into an ELF object.
    For arm64-32, arm64.py handles the second step."""
    floats = port_module("not_x86_console_floats", "port/compat/not_x86/console_floats.py").Floats(cmd)
    text = subprocess.run(cmd + floats.clang_flags + ["-emit-llvm", "-S", "-Xclang", "-disable-llvm-passes", "-o", "-"], cwd=ROOT, env=env,
                          capture_output=True, text=True, errors="surrogateescape")
    if text.returncode != 0:
        return text
    code = text.stdout
    level = [f for f in cmd if re.fullmatch(r"-O[0-3]", f)]
    if "-DPORT_ARM64_32=1" in cmd:
        status, messages = port_module("not_x86_arm64", "port/compat/not_x86/arm64.py").make_object(
            code, obj, level[-1][2:] if level else "0", lambda code: pc_numbers(floats(code)), env,
            sections="-ffunction-sections" in cmd)
        return subprocess.CompletedProcess(cmd, status, "", messages)
    for pattern, line in ARM_ELF_LINES:
        code, count = pattern.subn(line, code, count=1)
        if count != 1:
            sys.exit("--target arm --objects: clang's intermediate form has no line %s" % pattern.pattern)
    # each function says which processor the first step made it for, vector
    # unit included, and that would win over the second step's flags
    code = ARM_OWN_FEATURES.sub("", code)
    code = pc_numbers(floats(code))
    return subprocess.run(["clang", "--target=" + ARM_ELF_TARGET, "-w", "-Wno-override-module"] + ARM_ELF_FLAGS + level +
                          ["-x", "ir", "-c", "-o", str(obj), "-"], cwd=ROOT, env=env, input=code,
                          capture_output=True, text=True, errors="surrogateescape")


# ---------------------------------------------------------------------------
# The kind of a file's first error

ERROR_RE = re.compile(r"^(?P<file>[^:\n]+?):(?P<line>\d+):(?:\d+:)? (?:fatal )?error: (?P<msg>.*)$", re.M)
ASM_WORD = r"\b__?asm\b"
# each kind by what the compilers say; the first that fits is taken
KINDS = tuple((kind, re.compile(words)) for kind, words in (
    ("inline assembly", r"inline assembly"),
    ("jump past an initialisation", r"jump to (case )?label|crosses initiali[sz]ation|cannot jump from"),
    ("Microsoft language rule", r"cannot call constructor|ambiguating new declaration"),
    ("layout", r"negative size|size '-\d+' of array|static assertion failed"),
    ("keyword", r"invalid suffix|'__(?!m\d)\w+'"),
    ("undeclared name", r"does not name a type|not (been )?declared|unknown type name|undeclared identifier|"
                        r"no (type|member|template) named|No such file or directory|file not found"),
    ("other", r"")))


def source_lines(path, line):
    """A line of a file and the two before it."""
    return "\n".join((ROOT / path).read_text(errors="replace").splitlines()[max(0, line - 3):line])


def first_error(log):
    """The first error of a failing file's log: its kind, the name that is not declared, the message and its place."""
    m = ERROR_RE.search(log)
    if not m:
        return dict(kind="other", name="", error=(log.strip().splitlines() or ["(no message)"])[-1], where="")
    path, line, msg = m.group("file"), m.group("line"), m.group("msg").strip()
    # GCC takes __asm for a statement of its own, which goes on with a round bracket
    at_asm = msg.startswith("expected '(' before") and re.search(ASM_WORD, source_lines(path, int(line)))
    kind = "inline assembly" if at_asm else next(kind for kind, words in KINDS if words.search(msg))
    name = re.search(r"'(\w+)'|([\w/]+\.h)\b", msg) if kind == "undeclared name" else None
    return dict(kind=kind, name=name.group(1) or name.group(2) if name else "", error=msg, where="%s:%s" % (path, line))


# ---------------------------------------------------------------------------
# Compiling the files

QUOTED_OR_ASM = re.compile(r"""
    ( "(?:\\.|[^"\\\n])*"? | '(?:\\.|[^'\\\n])*'? )   # a text or a character in quotes, which stays
    | %(asm)s (?! [ \t]*\( )                             # an assembly statement (GCC's own has a round bracket):
      (?: \s*\{ [^}]* (?:\}|\Z)                         # a block,
        | (?: (?!%(asm)s) [^\n}] )* )                    # or the rest of the line, up to the next one
    """ % {"asm": ASM_WORD}, re.X)


def strip_ms_asm(text):
    """Preprocessed text with an empty statement in the place of each of Microsoft's assembly statements. The lines keep
    their numbers."""
    return QUOTED_OR_ASM.sub(lambda m: m.group(1) or ";" + "\n" * m.group().count("\n"), text)


def log_name(src):
    """A file's log name without its extension: its name for one of the game's sources,
    its path with / turned into __ for any other."""
    name = os.path.basename(src) if source_tree.is_source(src) else src
    return os.path.splitext(name)[0].replace(os.sep, "__")


def compile_file(args, src, out_dir):
    """Compile one file and return the compiler's exit status and messages.
    The log records the starting command and the messages. The ARM object
    and --strip-asm helpers run additional or modified commands."""
    stem = log_name(src)
    env = dict(os.environ, LC_ALL="C", LANG="C")
    cmd = command(args, src, out_dir)
    if args.objects:
        obj = out_dir / "obj" / (stem + ".o")
        obj.unlink(missing_ok=True)
        cmd = [word for word in cmd[:-1] if word != "-fsyntax-only"] + ["-O" + args.opt]
        if args.target in ("arm", "arm64-32"):
            cmd += [src]
            done = arm_object(cmd, obj, env)
        else:
            cmd += ["-c", "-o", str(obj), src]
            done = run_compiler(cmd, env)
    elif args.strip_asm:
        done = compile_without_asm(args, cmd, out_dir / (stem + ".ii"), env)
    else:
        done = run_compiler(cmd, env)
    (out_dir / (stem + ".log")).write_text(" ".join(cmd) + "\n" + done.stderr)
    return done.returncode, done.stderr


def run_compiler(cmd, env):
    return subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True, errors="replace")


def compile_without_asm(args, cmd, plain, env):
    """Preprocess the file, remove Microsoft's assembly statements and check
    the remaining C++ for syntax. Return the preprocessor result if it fails.
    Otherwise return the compiler result. The temporary file plain holds the
    stripped source and is removed after compilation."""
    limits = ("-fmax-errors", "-ferror-limit")
    done = run_compiler([word for word in cmd if word != "-fsyntax-only" and not word.startswith(limits)] + ["-E"], env)
    if done.returncode:
        return done
    plain.write_text(strip_ms_asm(done.stdout))
    flags = [word for word in cmd[1:-1] if word not in includes(args) and not word.startswith("-I")]
    done = run_compiler([cmd[0], *flags, "-x", "c++-cpp-output", str(plain)], env)
    plain.unlink()
    return done


# ---------------------------------------------------------------------------
# --objects: what the game's objects need from outside

def find_tool(*names):
    """The path of the first of these tools that is installed, or None."""
    return next(filter(None, map(shutil.which, names)), None)


def nm_tool():
    return find_tool("llvm-nm", "llvm-nm-18", "nm")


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


# the groups of the names; the last has the functions of a game file that did not compile, the C++ names of the platform
# layer and the libraries, and inline functions no object has a copy of (port/link.py makes units that keep those)
RUNTIME_GROUP = "port runtime"
HOST_GROUP = "host C library"
SUPPORT_GROUP = "compiler support"
CONSOLE_GROUP = "console library (C names)"
PLATFORM_GROUP = "platform layer's own port_ names"
CXX_GROUP = "C++ names (not compiled, platform, library, inline)"

# what the compiler itself calls for Microsoft's targets: the stack probe, 64-bit division, the mark of a file with
# floats, a pure virtual call
SUPPORT_RE = re.compile(r"^(_?_chkstk|__?alloca_probe|_?_all(div|rem|mul|shl|shr|dvrm)|_?_aull(div|rem|shr|dvrm)|"
                        r"_fltused|_purecall|__CxxFrameHandler\d*|__security_\w+|_tls_\w+|"
                        r"__tls_\w+|___?(div|mod|udiv|umod)di3|__x86\.\w+|_ftol\w*|__ftol\w*|"
                        r"_GLOBAL_OFFSET_TABLE_|\?\?_7type_info@@6B@|_Init_thread_\w+)$")
# the runtime has these for Linux alone; on Windows they are Microsoft's C library's
ELF_ONLY = {"_chkstk", "_alldiv", "_aulldiv", "_allrem", "_aullrem"}


def only_stubs(names, root=ROOT):
    """Of these outside names, the functions named before a round bracket in src/stubs/
    and nowhere in the port's C or C++ files or headers. The link leaves the stubs out
    and puts a stand-in in such a function's place, which stops the program
    at the first call. Comments and files whose names end in _test before
    the extension don't count."""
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


def object_names(tool, objects):
    """(the names the objects define, {each name they need: the files})"""
    defined, needed = set(), collections.defaultdict(set)
    for first in range(0, len(objects), 200):
        for line in subprocess.run([tool, "-A", *map(str, objects[first:first + 200])], capture_output=True, text=True,
                                   errors="replace").stdout.splitlines():
            head, _, rest = line.partition(": ")
            parts = rest.split()
            if len(parts) == 2 and parts[0] == "U":
                needed[parts[1]].add(Path(head).stem)
            elif len(parts) == 3 and parts[1] not in ("U", "w", "v"):
                defined.add(parts[2])
    return defined, needed


def runtime_names(compat):
    """names the compiler layer's runtime declares or defines, by its text"""
    files = [ROOT / compat / "msvc_runtime.c", *(ROOT / compat / "runtime").glob("*.h")]
    text = "\n".join(path.read_text() for path in files if path.exists())
    return set(re.findall(r"^\w[\w\s\*]*?\b(\w+)\(", text, re.M)) | set(re.findall(r"\.globl (\w+)", text)) | \
        set(re.findall(r'__asm__\("([^"]+)"\)', text))


def two_conventions(names, needed):
    """The console library's functions whose names have more than one spelling in the objects.
    The convention and the argument bytes can be part of the name (_f@8 __stdcall, @f@8 __fastcall, f __cdecl)."""
    spellings = collections.defaultdict(list)
    for name in names:
        m = re.match(r"^[_@]?([A-Za-z]\w*?)(@\d+)?$", name)
        if m:
            spellings[m.group(1)].append(name)
    return ["%s: %s" % (function, ", ".join("%s (%s)" % (name, ", ".join(sorted(needed[name])[:6]))
                                            for name in sorted(found)))
            for function, found in sorted(spellings.items()) if len(found) > 1]


def symbol_survey(args, out_dir):
    """The names the objects need that none of them defines, in groups by who has them: written to undefined.txt.
    Includes earlier objects still in obj/. Returns the summary's lines."""
    tool, objects = nm_tool(), sorted((out_dir / "obj").glob("*.o"))
    if not tool or not objects:
        return ["objects: no objects or no nm tool"]
    defined, needed = object_names(tool, objects)
    runtime, host = runtime_names(args.compat), host_library_names()
    # a Windows object has one more "_" before a C name
    windows = args.compiler == "clang" and args.target == "msvc"

    def group_of(name):
        plain = name[1:] if windows and name.startswith("_") else name
        if plain in runtime and not (windows and plain in ELF_ONLY):
            return RUNTIME_GROUP
        if plain.startswith("port_"):
            return PLATFORM_GROUP
        if SUPPORT_RE.match(plain):
            return SUPPORT_GROUP
        if plain in host or windows and plain == "_time32":   # Windows's name for the game's time (compat/time.h)
            return HOST_GROUP
        return CXX_GROUP if name.startswith(("?", "_Z")) else CONSOLE_GROUP

    groups = {group: [] for group in (RUNTIME_GROUP, HOST_GROUP, SUPPORT_GROUP, CONSOLE_GROUP, PLATFORM_GROUP, CXX_GROUP)}
    for name in sorted(set(needed) - defined):
        groups[group_of(name)].append(name)
    lines = ["objects: %d object files; %d external names no compiled game file defines"
             % (len(objects), sum(map(len, groups.values())))]
    groups["console library names called under two conventions"] = two_conventions(groups[CONSOLE_GROUP], needed)
    text = []
    for group, names in groups.items():
        lines.append("  %-52s %4d" % (group, len(names)))
        if names and group != CXX_GROUP:
            lines.append("      " + ", ".join(names[:60]) + (", ..." if len(names) > 60 else ""))
        text += ["## %s (%d)" % (group, len(names))]
        text += ["%s  (%d files)" % (name, len(needed[name])) if name in needed else name for name in names]
    (out_dir / "undefined.txt").write_text("\n".join(text) + "\n")
    alone = only_stubs(groups[CXX_GROUP])
    if alone:
        lines.append("  a body in src/stubs/ alone, so the program stops at a call: %s" % ", ".join(alone))
    return lines + ["  (every name, with the number of files using it: %s)" % os.path.relpath(out_dir / "undefined.txt", ROOT)]


# ---------------------------------------------------------------------------
# What a Windows build on Linux needs: the tests of several folders and port/link.py take it from here

# The program's start (port/runtime/windows): start.c is every Windows program's entry point, in the place of the static
# part of Microsoft's C library. Each of Windows's two C libraries has a part of its own to go with it.
WINDOWS_START = "port/runtime/windows/start.c"
WINDOWS_START_LIBRARY = {"msvcrt": "port/runtime/windows/start_msvcrt.c",
                         "ucrtbase": "port/runtime/windows/start_ucrtbase.c"}
WINDOWS_ENTRY = "port_windows_start"
WINDOWS_START_CC = ["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1", "-w"] + HOST_FP_FLAGS
# lld-link's flags for a Windows program, but for its entry point
WINDOWS_LINK_FLAGS = [
    "/NOLOGO", "/MACHINE:X86", "/SUBSYSTEM:CONSOLE",
    "/NODEFAULTLIB",        # the start above stands for the default library
    "/SAFESEH:NO",          # the game's objects have no table of safe exception handlers
    "/LARGEADDRESSAWARE",   # the game's physical memory and the graphics memory's views lie above 2 GB
    "/STACK:8388608",       # as much as a Linux program's; Windows gives 1 MB
    "/DEMANGLE:NO"]         # the map has the names as the objects have them
# The port's own C files. A file that needs the C library's or POSIX's headers is built with WINDOWS_HOST_HEADERS after
# port/platform on the include path: they lead to the runtime's host layer (host_windows.h).
WINDOWS_PORT_CC = ["clang", "--target=i686-pc-windows-msvc", "-std=c99", "-O1", "-w", "-msse2",
                   "-fms-extensions", "-Iport/platform"]
WINDOWS_HOST_HEADERS = "port/runtime/windows"

# where a Wine installation has its 32-bit Windows DLLs, of which only the lists of names are read
WINDOWS_DLL_DIRS = ("/usr/lib/i386-linux-gnu/wine/i386-windows", "/usr/lib/wine/i386-windows",
                    "/opt/wine-stable/lib/wine/i386-windows",
                    "/opt/wine-staging/lib/wine/i386-windows",
                    "/opt/wine-devel/lib/wine/i386-windows")
# the C libraries, of which a program takes one: the older one of the system's, and today's
WINDOWS_C_LIBRARIES = ("msvcrt", "ucrtbase")
# system DLLs for which windows_import_libraries makes plain import libraries
WINDOWS_SYSTEM_LIBRARIES = ("ntdll", "kernel32", "winmm")
# whose import libraries name each call with the size of its arguments (windows_decorated_libraries). One that no object
# asks for is not imported
WINDOWS_DECORATED_LIBRARIES = ("kernel32", "ntdll", "ws2_32", "winmm", "user32", "gdi32", "imm32")
# where a Wine installation keeps wine.inf, whose time a prefix's
# .update-timestamp records
WINE_INF = ("/usr/share/wine/wine.inf", "/usr/share/wine/wine/wine.inf",
            "/opt/wine-stable/share/wine/wine.inf", "/opt/wine-staging/share/wine/wine.inf",
            "/opt/wine-devel/share/wine/wine.inf")


def windows_start_objects(win, run):
    """builds the start-up's files in win: ({"start": object, "msvcrt": ...,
    "ucrtbase": ...}, None), or (None, the file that does not compile)"""
    objects = {}
    for key, src in [("start", WINDOWS_START)] + sorted(WINDOWS_START_LIBRARY.items()):
        obj = win / ("start_" + key + ".obj")
        if run(WINDOWS_START_CC + ["-c", src, "-o", str(obj)]).returncode:
            return None, src
        objects[key] = obj
    return objects, None


def load_runtime_test():
    """port/runtime/test.py as a module: its list of the Windows files, its compiler command and its maker of import
    libraries. Turns off bytecode writes for the process."""
    sys.dont_write_bytecode = True
    return port_module("port_runtime_test", "port/runtime/test.py")


def coff_names(tools, objects, run, step=200):
    """Return two collections for each object. The first maps names defined
    in code, initialized data, uninitialized data or read-only data to their
    nm type letters (T, D, B or R). The second holds names marked U.

    Read up to step objects per nm call. Starting nm takes far longer than
    reading one object's names. The -A option puts the object's path at
    the start of each line."""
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


def windows_tools():
    """the tools a Windows link needs, or None"""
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


def exported_names(tools, dll, run):
    """The names a DLL exports; nothing else of it is read."""
    return re.findall(r"^\s*Name: (\S+)$", run([tools["readobj"], "--coff-exports", dll]).stdout, re.M)


def import_library(tools, win, run, dll, exports, name, *flags):
    """NAME.lib in win, by which a program takes these names from DLL, made with llvm-dlltool; or None."""
    definition, lib = win / (name + ".def"), win / (name + ".lib")
    definition.write_text("LIBRARY %s.dll\nEXPORTS\n%s\n" % (dll, "\n".join(exports)))
    made = run([tools["dlltool"], "-m", "i386", *flags, "-d", str(definition), "-l", str(lib), "-D", dll + ".dll"])
    return None if made.returncode else lib


def windows_import_libraries(tools, dll_dir, win, run):
    """an import library for each C library and system DLL in dll_dir: {name: (its path, the COFF names it gives)}"""
    libs = {}
    for name in WINDOWS_C_LIBRARIES + WINDOWS_SYSTEM_LIBRARIES:
        dll = os.path.join(dll_dir, name + ".dll")
        if not os.path.exists(dll):
            continue
        exports = exported_names(tools, dll, run)
        lib = import_library(tools, win, run, name, exports, name)
        if lib:
            # the COFF names: one more leading underscore for a C name
            libs[name] = (lib, set(e if e.startswith("?") else "_" + e for e in exports))
    return libs


def windows_decorated_libraries(tools, dll_dir, win, run, objects):
    """Build import libraries for the DLLs in WINDOWS_DECORATED_LIBRARIES.
    For standard calls, the Windows SDK includes the argument size in the
    symbol name. For example, _Sleep@4 calls Sleep in the DLL.

    The port defines _Name@N for game calls that share a name with a DLL
    function. The runtime and startup code use __imp__Name@N to call the
    host function. In both forms N is the number of argument bytes.

    Return four items in order:
      the import libraries,
      a map from Name to N for definitions spelled _Name@N,
      a map from each such _Name@N to the name of its object file,
      a map from each shared name to the DLL that exports it."""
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
        exports = set(exported_names(tools, dll, run))
        decorated = dict((n, b) for n, b in list(own.items()) + list(imported.items()) if n in exports)
        lines = [("%s@%d" % (e, decorated[e])) if e in decorated else e for e in sorted(exports)]
        lib = import_library(tools, win, run, name, lines, name + ".decorated", "-k")
        if lib:
            system.append(lib)
        for n in own:
            if n in exports:
                namesakes[n] = name
    return system, own, owner, namesakes


def windows_runtime_command(args, obj):
    """the command that compiles the compiler layer's runtime (msvc_runtime.c in args.compat) for i686-pc-windows-msvc.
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


def wine_ready():
    """(the wine command, None), or (None, why not). Checks that the prefix
    exists and that its .update-timestamp records wine.inf's time or says
    disable. An update would run wineboot before the program, and other
    work on the host may use the same prefix."""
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


# ---------------------------------------------------------------------------

def expand_files(patterns):
    """the files that names and globs stand for, from the repository's root, each once"""
    files = {}
    for pattern in patterns:
        for path in sorted(ROOT.glob(pattern)):
            files[os.path.relpath(path, ROOT)] = True
    return list(files)


def options():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--tag", default="probe", help="the log folder under build/port (default: probe)")
    ap.add_argument("--jobs", type=int, default=8, help="files compiled at once (default: 8)")
    ap.add_argument("--files", nargs="+",
                    help="source files or globs, from the repository's root (default: every game file)")
    ap.add_argument("--compare", metavar="TAG", help="which files pass or fail otherwise than in that earlier run")
    ap.add_argument("--list", action="store_true", help="every failing file with its first error")
    ap.add_argument("--objects", action="store_true",
                    help="make objects, in build/port/TAG/obj, and list the names they need that none of them defines "
                         "(undefined.txt)")
    ap.add_argument("--opt", choices=("0", "1", "2"), default="1", help="with --objects: the optimisation level (default: 1)")
    how = ap.add_argument_group("the compiler")
    how.add_argument("--compiler", choices=("gcc", "clang"), default="gcc")
    how.add_argument("--target", choices=tuple(CLANG_TARGETS), default="msvc",
                     help="clang's target: Microsoft's layout for Windows (msvc) or in ELF objects (msvc-elf), the host's "
                          "layout (linux); 32-bit ARM with either layout (arm, arm-linux); 64-bit ARM code with pointers of "
                          "4 bytes (arm64-32) or of 8, to measure what breaks (arm64) (default: msvc)")
    how.add_argument("--std", help="the C++ standard (default: gnu++98 for GCC; gnu++11 for clang, which reads a __stdcall "
                                   "destructor defined outside its class only from C++11 on)")
    how.add_argument("--cc", choices=("cdecl", "fastcall"),
                     help="the calling convention of functions that name none (default: fastcall for clang, as the console "
                          "build has it; GCC has no option for it)")
    how.add_argument("--game-build", action="store_true", help="GCC: define GAME_BUILD=1, which clang's command has by itself")
    how.add_argument("--no-game-build", action="store_true", help="clang: leave it undefined, as the console's checker does")
    how.add_argument("--strip-asm", action="store_true",
                     help="take the __asm blocks out first, to see what else a file needs: GCC cannot read them")
    how.add_argument("--as-written", action="store_true",
                     help="an ARM target: leave the __asm blocks in, and not the calls of C bodies in their place")
    how.add_argument("--plain-floats", action="store_true",
                     help="a PC target: leave out port/compat/float_unit.py, which rounds floats where the console does")
    how.add_argument("--compat", default="port/compat", metavar="DIR", help="another compiler layer, to try a changed copy")
    how.add_argument("--platform", default="port/platform", metavar="DIR", help="another platform layer, the same way")
    args = ap.parse_args()
    clang, on_arm = args.compiler == "clang", args.compiler == "clang" and args.target in ARM_TARGETS
    if args.cc == "fastcall" and (not clang or on_arm):
        ap.error("--cc fastcall: %s" % ("an ARM processor has one calling convention" if clang else "GCC has no option for it"))
    if args.game_build and args.no_game_build:
        ap.error("--game-build and --no-game-build do not go together")
    if args.objects and args.strip_asm:
        ap.error("--objects and --strip-asm do not go together: stripped code means nothing")
    if args.objects and on_arm and args.target == "arm64":
        ap.error("--objects: the arm64 target is for the syntax check only")
    args.std = args.std or ("gnu++11" if clang else None)
    args.cc = args.cc or ("fastcall" if clang and not on_arm else "cdecl")
    args.host_dirs = []
    return args


def mode_name(args):
    """Describe the selected compiler and build options in the probe summary."""
    words = [args.compiler]
    if args.compiler == "clang":
        words.append(args.target)
    if args.std:
        words.append(args.std)
    words.append(args.cc)
    if args.strip_asm:
        words.append("--strip-asm")
    if game_build(args):
        words.append("GAME_BUILD=1")
    if args.objects:
        words.append("-O" + args.opt)
    if args.platform != "port/platform":
        words.append("platform " + args.platform)
    return " ".join(words)


def failure_lines(failing, every):
    """The failing files by the kind of their first error, with the names that come up most. every: list each file, also
    in a large group."""
    lines = []
    for kind, _ in KINDS:
        group = sorted(path for path, error in failing.items() if error["kind"] == kind)
        if not group:
            continue
        lines.append("  %-28s %4d" % (kind, len(group)))
        names = collections.Counter(failing[path]["name"] for path in group if failing[path]["name"])
        if names:
            top = sorted(names.items(), key=lambda one: (-one[1], one[0]))
            lines.append("      " + ", ".join("%s %d" % one for one in top[:25]) + (", ..." if len(top) > 25 else ""))
        if every or len(group) <= 30:
            lines += ["      %s: %s (%s)" % (Path(path).name, failing[path]["error"][:140], failing[path]["where"])
                      for path in group]
    return lines


def results_of(tag):
    """Return what an earlier run wrote of each file. Without it the probe ends, since a comparison with nothing would
    look like no change."""
    try:
        return json.loads((ROOT / "build" / "port" / tag / "results.json").read_text())
    except (OSError, ValueError):
        sys.exit("--compare %s: build/port/%s has no results of an earlier run" % (tag, tag))


def comparison_lines(tag, before, files, failing):
    lost = [path for path in files if path in failing and before.get(path, {}).get("status") == 0]
    gained = [path for path in files if path not in failing and before.get(path, {}).get("status")]
    return ["compare with %s: %d now pass that failed there, %d now fail that passed there" % (tag, len(gained), len(lost))] + \
        ["      now fails: %s: %s" % (path, failing[path]["error"][:140]) for path in sorted(lost)]


def main():
    args = options()
    files = expand_files(args.files) if args.files else source_tree.sources()
    if not files:
        sys.exit("no files match %s" % " ".join(args.files))
    before = results_of(args.compare) if args.compare else None
    ensure_shims()
    out_dir = ROOT / "build" / "port" / args.tag
    (out_dir / "obj" if args.objects else out_dir).mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max(1, args.jobs)) as pool:
        results = dict(zip(files, pool.map(lambda path: compile_file(args, path, out_dir), files)))
    failing = {path: first_error(messages) for path, (status, messages) in results.items() if status}
    lines = ["probe %s (%s): %d of %d files compile" % (args.tag, mode_name(args), len(files) - len(failing), len(files))]
    lines += failure_lines(failing, args.list)
    if args.compare:
        lines += comparison_lines(args.compare, before, files, failing)
    if args.objects:
        lines += symbol_survey(args, out_dir)
    if args.compiler == "gcc" and any(error["kind"] == "inline assembly" for error in failing.values()):
        lines.append("(GCC cannot read __asm blocks: --strip-asm shows what else those files need; --compiler clang reads them)")
    print("\n".join(lines))
    (out_dir / "summary.txt").write_text("\n".join(lines) + "\n")
    (out_dir / "results.json").write_text(json.dumps(
        {path: dict(failing.get(path, {}), status=1 if path in failing else 0) for path in files}, indent=1, sort_keys=True) + "\n")


if __name__ == "__main__":
    main()
