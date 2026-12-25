"""The commands that compile: a game file's (port/probe.py's own), and a port C file's (its folder's own)."""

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

# --game-opt LEVEL: each flag takes away something an optimising compiler assumes and the game's source does not keep to
# (port/link/README.md, "An optimised game build"): memory read through a pointer of another type; signed numbers that wrap
# round; a null pointer offset before it is tested; a function that ends without its result; an endless loop written on
# purpose; a loop that waits for another thread by reading plain memory again. The last one keeps a frame pointer in every
# function, by which a fault's report names the callers.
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


def probe_settings(args, probe):
    """What port/probe.py's command() reads, with the C++ standard and the calling convention its own options default to."""
    clang = args.compiler == "clang"
    return argparse.Namespace(**dict(vars(args), std="gnu++11" if clang else None, cc="fastcall" if clang else "cdecl",
                                     compat="port/compat", strip_asm=False, objects=False, host_dirs=[]))


def base_command(args, probe):
    """The probe's syntax-only command for this compiler, without the file, and in words where its flags come from."""
    settings, marker = probe_settings(args, probe), "@FILE@"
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
        source += ", optimised (--game-opt %s: %s)" % (args.game_opt, " ".join(added))
    command += ["-D" + define for define in args.define] + list(args.flag)
    if args.flag:
        source += ", with " + " ".join(args.flag)
    if args.define:
        source += ", with " + " ".join("-D" + define for define in args.define)
    return command, source


def object_flags(args, compile_cmd):
    """The flags a link adds to the probe's command (compile_cmd) for its objects: GCC_OBJECT_FLAGS, those of them the command
    lacks, with GCC; none with clang."""
    return [flag for flag in GCC_OBJECT_FLAGS if flag not in compile_cmd] if args.compiler == "gcc" else []


def microsoft_names(args):
    """Whether the objects carry Microsoft names and make Microsoft's member call: clang with one of its msvc targets."""
    return args.compiler == "clang" and "msvc" in (args.target or "")


def compiler_version(name):
    """What a compiler says it is: "Ubuntu clang version 18.1.3 (1ubuntu1)"."""
    return run([name, "--version"]).stdout.split("\n")[0].strip() or name


CONVENTIONS_KEPT = {}


def conventions_kept(compile_cmd):
    """Whether a compile command keeps Microsoft's calling conventions (clang reads the keywords, or the compiler layer maps
    them to the compiler's attributes) or defines them away, asked of the preprocessor with the command's own includes."""
    key = tuple(compile_cmd)
    if key not in CONVENTIONS_KEPT:
        p = run(list(compile_cmd) + ["-E", "-P", "-x", "c++", "-"],
                input="port_link_conv __stdcall __fastcall port_link_conv\n")
        m = re.findall(r"port_link_conv(.*?)port_link_conv", p.stdout)
        CONVENTIONS_KEPT[key] = p.returncode != 0 or not m or m[-1].strip() != ""
    return CONVENTIONS_KEPT[key]


def cdecl_default_of(compile_cmd):
    """Whether every function a Linux name stands for is a C call. A Linux name records no convention, so with other ones in
    use it does not tell how its function returns."""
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
            if not isinstance(node, ast.Assign) or not any(isinstance(t, ast.Name) and t.id == "RUNTIME_CC" for t in node.targets):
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
            return tuple(flags[:1] + target + [f for f in flags[1:] if not f.startswith(("--target", "-m32", "-W"))] + ["-w"])
    return None


def folder_c_command(folder):
    """The C command a port folder gives its own code, read (not run) from a RUNTIME_CC list in one of the folder's Python
    files: its compiler, its flags without the warnings; None when it names none. The folder's compiler is kept whatever
    --compiler says, since its code may use what only that one reads."""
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
    """A port C command with its optimisation level replaced by -O<level> (--port-opt), or as it is without one."""
    if not level:
        return list(cmd)
    return [f for f in cmd if not re.fullmatch(r"-O[0-3sz]?", f)] + ["-O" + level]


# The port's own C files do their floating point in SSE2 registers on both systems (port/link/README.md, "The port's C files
# in SSE2"): clang's i686 targets pick a processor without SSE unless they are told.
HOST_FP_FLAGS = ["-msse2", "-mfpmath=sse"]


def with_host_fp(cmd, mode):
    """A port C command with the port's floating point (--host-fp): for 'sse' those of HOST_FP_FLAGS it does not name yet,
    unless it names an -mfpmath of its own or turns SSE off; for 'folder' the command as it is. Code the game calls needs
    -mstackrealign with SSE2 on Linux, which every folder's command has. That realigns the frame and not the arguments: a
    function the game calls with 16 bytes of arguments or more reads them one by one (port/link/game_runtime.c's
    PORT_GAME_READ)."""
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

# The names only such a link's game objects call (operator new and delete, the C++ start-up and guard calls, the 64-bit
# divisions): the port's link of its own compiler would only ask the PC's library for more with them in.
GAME_RUNTIME_FILE, GAME_RUNTIME_LINUX_DEFINE = "port/link/game_runtime.c", "-DPORT_GAME_RUNTIME_LINUX_NAMES"
MEMBER_TABLES_FILE, MEMBER_TABLES_DEFINE = "port/link/member_tables.cpp", "-DPORT_LINK_MEMBER_TABLES"

# The port's C files write a class's members with __thiscall, Microsoft's member call. Such a link's game objects make the
# PC's own: the object first on the stack, taken off by the caller. In C that is a plain call whose first argument is the
# object, so there __thiscall is read as that.
HOST_MEMBER_CALL_DEFINE = "-D__thiscall=__attribute__((cdecl))"


def linux_name_defines(args, src):
    """The macros a port file gets in a link with Linux names; none in the port's own compiler's."""
    if microsoft_names(args):
        return []
    return ([HOST_MEMBER_CALL_DEFINE] if src.endswith(".c") else []) + \
        ([GAME_RUNTIME_LINUX_DEFINE] if src == GAME_RUNTIME_FILE else []) + \
        ([MEMBER_TABLES_DEFINE] if src == MEMBER_TABLES_FILE else [])
