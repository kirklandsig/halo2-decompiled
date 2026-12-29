"""Build and run small Linux tests of game functions with the game's compiler flags.
Prepare linker commands for Windows tests of the compiler runtime.

A test can include a game source file or link it separately. The linker tolerates
unresolved references in code the test never reaches. Stubs handle missing console library calls.
Requires clang and a 32-bit host C library. No game data is needed."""

import importlib.util
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402
LINK = ["clang", "--target=i686-linux-gnu", "-w", "-no-pie", "-Wl,--unresolved-symbols=ignore-all"]


def load(name, path):
    """A script of the port as a module."""
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class Compiler:
    """port/probe.py's command for a game file, for the Linux build. Changes the working directory to ROOT."""

    def __init__(self):
        sys.dont_write_bytecode = True
        sys.path.insert(0, str(ROOT / "port"))
        os.chdir(ROOT)
        self.probe, link = load("probe", "port/probe.py"), load("link", "port/link.py")
        # the two builds tested here: port/link.py's default and the player's (--game-opt 2)
        self.levels = {"-O0": ["-O0"], "-O2": ["-O2"] + link.GAME_OPT_FLAGS["clang"]}

    def command(self, source, folder, **settings):
        """Return probe.py's compiler command with the source last.
        The caller supplies the optimization level and output options."""
        return [c for c in self.probe.command(self.probe.settings(**settings), source, Path(folder))
                if c != "-fsyntax-only"]


class BuildError(Exception):
    """A step of a test build failed."""


class WindowsLink:
    """Prepare the startup objects and imports once for a set of small Windows programs."""

    def __init__(self, probe, tools, dlls, folder, run):
        start, bad = probe.windows_start_objects(folder, run)
        if not start:
            raise BuildError("%s does not compile" % bad)
        imports = probe.windows_import_libraries(tools, dlls, folder, run)
        system = probe.windows_decorated_libraries(tools, dlls, folder, run, start.values())[0]
        self.linker = [tools["lld"], *probe.WINDOWS_LINK_FLAGS, "/ENTRY:" + probe.WINDOWS_ENTRY]
        self.libraries = {name: [start["start"], start[name], imports[name][0], *system]
                          for name in probe.WINDOWS_C_LIBRARIES if name in imports}

    def command(self, library, program, objects):
        """The caller supplies the test objects, including the runtime if the test needs it."""
        return [*self.linker, "/OUT:%s" % program, *objects, *self.libraries[library]]


def run(command, text=True):
    return subprocess.run(command, capture_output=True, text=text, errors="replace" if text else None)


# Byte offsets in the ELF32 file header and in each section header.
ELF32_SECTION_TABLE_OFFSET = 32
ELF32_SECTION_ENTRY_SIZE_OFFSET = 46  # The section count immediately follows the entry size.
ELF32_SECTION_TYPE_OFFSET = 4
SHT_STRTAB = 3


def rename(path):
    """Replace @ with ~ in the object's string tables.
    GNU ld treats @ as a version separator and can merge distinct Microsoft names with the same prefix."""
    data = bytearray(path.read_bytes())
    table, = struct.unpack_from("<I", data, ELF32_SECTION_TABLE_OFFSET)
    size, count = struct.unpack_from("<HH", data, ELF32_SECTION_ENTRY_SIZE_OFFSET)
    for i in range(count):
        kind, _, _, start, length = struct.unpack_from("<IIIII", data, table + i * size + ELF32_SECTION_TYPE_OFFSET)
        if kind == SHT_STRTAB:
            data[start:start + length] = data[start:start + length].replace(b"@", b"~")
    path.write_bytes(data)


def library_calls(objects, path):
    """Write assembly stubs for unresolved console library calls and return the file path.
    Each stub pops the number of argument bytes given after ~ in its name."""
    def names(which):
        return set(run(["nm", which] + objects).stdout.split())
    calls = [name for name in sorted(names("-u") - names("--defined-only")) if re.fullmatch(r"_\w+~\d+", name)]
    path.write_text('.section .note.GNU-stack,"",@progbits\n.text\n' + "".join(
        '.globl "%s"\n"%s": ret $%s\n' % (name, name, name.rpartition("~")[2]) for name in calls))
    return str(path)


def host_command(source):
    """The command for a file of the port's own, with the arithmetic and stack flags of port/runtime/test.py."""
    return ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign", "-msse2", "-mfpmath=sse",
            "-Iport/platform", source]


def build_and_run(compiler, sources, flags, stem, text=True):
    """Compile, link and run a test. Use host flags for .c files and the supplied game flags for other sources.
    Return the first failed command's result or the program's result. With text=False, output is bytes."""
    objects = []
    for i, source in enumerate(sources):
        objects.append("%s-%d.o" % (stem, i))
        command = host_command(source) if source.endswith(".c") else compiler.command(
            source, os.path.dirname(stem)) + flags
        done = run(command + ["-c", "-o", objects[-1]], text)
        if done.returncode:
            return done
        rename(Path(objects[-1]))
    done = run(LINK + objects + [library_calls(objects, Path(stem + "-calls.s")), "-o", stem, "-lm"], text)
    return done if done.returncode else run([stem], text)


def tests_in(folder):
    """List the .cpp tests. Each must include a game source file so float_unit.py can find its rounding rules."""
    tests = sorted(Path(folder).glob("*.cpp"))
    for test in tests:
        if not re.search(r'^#include "(?:\.\./)+src/[\w/]+\.cpp"', test.read_text(), re.M):
            sys.exit("%s includes no source file of the game, so it would not be built as the game is" % test)
    return tests


def words_of(source, mark):
    """What the lines "// @MARK ..." at the head of a test say."""
    head = re.match(r"(?://[^\n]*\n)*", Path(source).read_text()).group(0)
    return re.findall(r"^// @%s (.*)$" % mark, head, re.M)


def directive_words(source, mark):
    """Split all occurrences of a directive at the head of the test into words in source order."""
    return [word for line in words_of(source, mark) for word in line.split()]


def sources_for(test):
    """Return the test followed by the files named in its @with lines."""
    return [str(test)] + directive_words(test, "with")
