"""Build compiler commands for game files from port/probe.py and for port C files from their folders."""

import argparse
import ast
import functools
import glob
import re
from pathlib import Path

from .common import ROOT, load_file, run

# What a GCC link adds to the probe's command for its objects: the port's code generation flags, which clang's command has
# (port/probe.py's CLANG_COMMON), and no stack protector, which a PC's GCC may turn on by itself and the console's compiler
# never had. They change the object code, not what compiles.
GCC_OBJECT_FLAGS = ["-fcheck-new", "-fno-rtti", "-fno-exceptions", "-fno-stack-protector"]

# --game-opt LEVEL limits optimizations that conflict with the game's use of pointer aliasing,
# signed wraparound, offsets from null pointers and deliberate endless loops.
# Clang also allows missing returns and keeps repeated reads in waits for another thread.
# GCC can turn such a wait into an endless loop. See port/linker/tests/code_lists.py.
# The final flag keeps frame pointers so a fault report can name the callers.
# See port/link/docs/program.md, "An optimized game build".
GAME_OPT_FLAGS = {
    "clang": ["-fno-strict-aliasing", "-fwrapv", "-fno-delete-null-pointer-checks", "-fno-strict-return",
              "-fno-finite-loops", "-mllvm", "-enable-load-in-loop-pre=false", "-fno-omit-frame-pointer"],
    "gcc": ["-fno-strict-aliasing", "-fwrapv", "-fno-delete-null-pointer-checks", "-fno-finite-loops",
            "-fno-omit-frame-pointer"],
}

# System link is part of the game, so a link builds port/online's network code; without this macro every call is answered as
# a console with no network cable answers it (--no-online-native).
ONLINE_NATIVE_DEFINE = "-DPORT_ONLINE_NATIVE"


# ---- a game file's command

def load_probe():
    """port/probe.py as a module: a new one for each caller, since the tests change some of its settings."""
    return load_file(ROOT / "port" / "probe.py", "port_probe")


def link_options_for_probe(args):
    """Translate link options into probe arguments, supplying the probe's defaults for C++ and calling convention."""
    clang = args.compiler == "clang"
    return argparse.Namespace(**dict(vars(args), std="gnu++11" if clang else None, cc="fastcall" if clang else "cdecl",
                                     compat="port/compat", strip_asm=False, objects=False, host_dirs=[]))


def base_command(args, probe):
    """The probe's syntax-only command for this compiler, without the file, and in words where its flags come from."""
    settings, marker = link_options_for_probe(args), "@FILE@"
    command = [word for word in probe.command(settings, marker, ROOT / "build" / "port") if word != marker]
    if "-fsyntax-only" not in command:
        command.insert(1, "-fsyntax-only")
    return command, "port/probe.py command()%s%s, %s default" % (
        "" if args.compiler == "gcc" else ", clang target %s" % args.target,
        ", %s" % settings.std if settings.std else "", settings.cc)


def game_command(args, probe):
    """base_command with this link's own choices: the game build, --game-opt, --define and --flag. The Windows program's game
    objects are built by the same call with the target changed."""
    command, source = base_command(args, probe)
    if args.no_game_build:
        command = [word for word in command if word != "-DGAME_BUILD=1"]
        source += ", without GAME_BUILD (the checker's build)"
    elif args.game_build:
        if "-DGAME_BUILD=1" not in command:
            command += ["-DGAME_BUILD=1"]
        source += ", GAME_BUILD=1"
    elif "-DGAME_BUILD=1" in command:
        source += ", GAME_BUILD=1 (the probe's default)"
    if getattr(args, "game_opt", None):
        added = ["-O" + args.game_opt] + GAME_OPT_FLAGS[args.compiler]
        command += added
        source += ", optimized (--game-opt %s: %s)" % (args.game_opt, " ".join(added))
    defines = ["-D" + define for define in args.define]
    command += defines + list(args.flag)
    if args.flag:
        source += ", with " + " ".join(args.flag)
    if defines:
        source += ", with " + " ".join(defines)
    return command, source


def object_flags(args, compile_cmd):
    """Return the GCC_OBJECT_FLAGS missing from compile_cmd, or an empty list for clang."""
    return [flag for flag in GCC_OBJECT_FLAGS if flag not in compile_cmd] if args.compiler == "gcc" else []


def microsoft_names(args):
    """Whether the objects carry Microsoft names and make Microsoft's member call: clang with one of its msvc targets."""
    return args.compiler == "clang" and "msvc" in (args.target or "")


def compiler_version(name):
    """What a compiler says it is: "Ubuntu clang version 18.1.3 (1ubuntu1)"."""
    return run([name, "--version"]).stdout.split("\n")[0].strip() or name


CONVENTIONS_KEPT = {}


def conventions_kept(compile_cmd):
    """Check whether __stdcall or __fastcall survives preprocessing with this command's headers.
    Assume the conventions survive if the probe fails or its markers are missing."""
    key = tuple(compile_cmd)
    if key not in CONVENTIONS_KEPT:
        p = run(list(compile_cmd) + ["-E", "-P", "-x", "c++", "-"],
                input="port_link_conv __stdcall __fastcall port_link_conv\n")
        m = re.findall(r"port_link_conv(.*?)port_link_conv", p.stdout)
        CONVENTIONS_KEPT[key] = p.returncode != 0 or not m or m[-1].strip() != ""
    return CONVENTIONS_KEPT[key]


def cdecl_default_of(compile_cmd):
    """Whether stand-ins for Linux names can assume the caller removes the arguments from the stack.
    Linux names omit the calling convention, so this requires cdecl throughout."""
    return not any("default-calling-conv" in c or c == "-mrtd" for c in compile_cmd) and \
        not conventions_kept(compile_cmd)


# ---- a port C file's command

# For a folder that names no command of its own: the PC's 32-bit C calls, the stack realigned on entry (the game keeps it
# 4-byte aligned, and a PC's code may count on 16), and the platform layer's headers, against which a file checks its calls.
PORT_C_FLAGS = ["-std=c99", "-O1", "-w", "-mstackrealign", "-Iport/platform"]


@functools.lru_cache(maxsize=None)
def folder_c_words(folder):
    """folder_c_command's words, read once a folder (a tuple, or None)."""
    for py in sorted(glob.glob(str(ROOT / folder / "*.py"))):
        try:
            text = Path(py).read_text(errors="replace")
            tree = ast.parse(text) if "RUNTIME_CC" in text else None    # most of these files are long and have no such list
        except (OSError, SyntaxError, ValueError):
            continue
        for node in tree.body if tree is not None else ():
            if not isinstance(node, ast.Assign) or not any(
                    isinstance(t, ast.Name) and t.id == "RUNTIME_CC" for t in node.targets):
                continue
            try:
                flags = ast.literal_eval(node.value)
            except ValueError:
                continue
            if not (isinstance(flags, list) and flags and all(isinstance(f, str) for f in flags)):
                continue
            if flags[0] not in ("clang", "gcc"):
                return None
            target = [f for f in flags[1:] if f.startswith(("--target", "-m32"))] or ["-m32"]
            return tuple(flags[:1] + target +
                         [f for f in flags[1:] if not f.startswith(("--target", "-m32", "-W"))] + ["-w"])
    return None


def folder_c_command(folder):
    """Returns the folder's C compile command with warnings disabled, or None if no suitable command is found.
    Reads a literal RUNTIME_CC list from the folder's Python files without running them.
    Keeps the folder's compiler regardless of --compiler. Its C code may depend on that compiler."""
    words = folder_c_words(folder)
    return None if words is None else list(words)


# The Linux program lies at a fixed address (-no-pie). A Linux compiler builds code that may lie anywhere unless it is told
# not to, and keeps a register for that, one of the seven a 32-bit program has.
NO_PIC_FLAG = "-fno-pic"
PIC_WORD = re.compile(r"-f(no-)?(pic|PIC|pie|PIE)")


def with_no_pic(cmd):
    """A port C command for the Linux program with NO_PIC_FLAG at its end, unless it says itself which code it wants."""
    return list(cmd) if any(PIC_WORD.fullmatch(f) for f in cmd) else list(cmd) + [NO_PIC_FLAG]


def with_port_opt(cmd, level):
    """A port C command with its optimization level replaced by -O<level> (--port-opt), or as it is without one."""
    if not level:
        return list(cmd)
    return [f for f in cmd if not re.fullmatch(r"-O[0-3sz]?", f)] + ["-O" + level]


# The port's own C files use SSE2 registers for floating point by default on both systems (port/link/docs/program.md,
# "The port's C files in SSE2"). A folder's flags or --host-fp folder can override this default.
# clang's i686 targets pick a processor without SSE unless they are told.
HOST_FP_FLAGS = ["-msse2", "-mfpmath=sse"]


def with_host_fp(cmd, mode):
    """Applies --host-fp to a port C command. The folder mode leaves it unchanged. The sse mode adds missing
    HOST_FP_FLAGS unless a flag starts with -mfpmath= or -mno-sse.

    On Linux a function that the game calls needs care. For 16 bytes of fixed arguments or more the compiler can copy them
    in one move, which faults on the game's 4-byte aligned stack. -mstackrealign does not help, since it aligns only
    the callee's frame. So port/link/game_runtime.c uses PORT_GAME_READ to load each argument separately."""
    if mode == "folder" or any(f.startswith(("-mfpmath=", "-mno-sse")) for f in cmd):
        return list(cmd)
    return list(cmd) + [f for f in HOST_FP_FLAGS if f not in cmd]


def port_c_note(args):
    """The summary's words on what the options change in the port's C commands."""
    note = ", C files at -O" + args.port_opt if getattr(args, "port_opt", None) else ""
    if getattr(args, "port_flag", None):
        note += ", C files with " + " ".join(args.port_flag)
    if getattr(args, "host_fp", "sse") == "folder":
        note += ", C files with their folder's floating point (--host-fp folder)"
    return note


# ---- what a link with Linux names builds otherwise

# Game objects with Linux names need extra runtime definitions, including new, delete, C++ start-up and guard
# functions, and 64-bit division. Enable those definitions in game_runtime.c only for these objects.
GAME_RUNTIME_FILE, GAME_RUNTIME_LINUX_DEFINE = "port/link/game_runtime.c", "-DPORT_GAME_RUNTIME_LINUX_NAMES"
MEMBER_TABLES_FILE, MEMBER_TABLES_DEFINE = "port/link/member_tables.cpp", "-DPORT_LINK_MEMBER_TABLES"

# The port's C files write a class's members with __thiscall, Microsoft's member call. Such a link's game objects make the
# PC's own: the object first on the stack, taken off by the caller. In C that is a plain call whose first argument is the
# object, so there __thiscall is read as that.
HOST_MEMBER_CALL_DEFINE = "-D__thiscall=__attribute__((cdecl))"


def linux_name_defines(args, src):
    """Return the extra macros a port file needs when the game objects use Linux names.
    Return an empty list when the objects use Microsoft names."""
    if microsoft_names(args):
        return []
    return ([HOST_MEMBER_CALL_DEFINE] if src.endswith(".c") else []) + \
        ([GAME_RUNTIME_LINUX_DEFINE] if src == GAME_RUNTIME_FILE else []) + \
        ([MEMBER_TABLES_DEFINE] if src == MEMBER_TABLES_FILE else [])
