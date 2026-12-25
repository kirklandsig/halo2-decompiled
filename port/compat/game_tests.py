"""port/compat/game_tests.py: what the tests of the game's own functions share: a game file, or a test that includes one,
compiled as port/link.py compiles it, and linked alone into a small Linux program.

Such a test names no other part of the game. What its functions call elsewhere and never reach is left without an address,
and a call of the console's libraries does nothing. Needs clang with a 32-bit host C library, and no game data."""

import importlib.util
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LINK = ["clang", "--target=i686-linux-gnu", "-w", "-no-pie", "-Wl,--unresolved-symbols=ignore-all"]


def load(name, path):
    """A script of the port as a module."""
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class Compiler:
    """port/probe.py's command for a game file, for the Linux build."""

    def __init__(self):
        sys.dont_write_bytecode = True
        sys.path.insert(0, str(ROOT / "port"))
        os.chdir(ROOT)
        self.probe, link = load("probe", "port/probe.py"), load("link", "port/link.py")
        # the two builds there are: port/link.py's own, and the player's (--game-opt 2)
        self.levels = {"-O0": ["-O0"], "-O2": ["-O2"] + link.GAME_OPT_FLAGS["clang"]}

    def command(self, source, folder, **settings):
        """Without a level, and without what it is to make; SETTINGS: port/probe.py's. The source is its last word."""
        return [c for c in self.probe.command(self.probe.settings(**settings), source, Path(folder)) if c != "-fsyntax-only"]


def run(command, text=True):
    return subprocess.run(command, capture_output=True, **({"text": True, "errors": "replace"} if text else {}))


def rename(path):
    """Writes '~' for each '@' in an object's names: GNU ld reads what follows an '@' as a version, and takes two
    Microsoft names that are alike before it for one."""
    data = bytearray(path.read_bytes())
    table, = struct.unpack_from("<I", data, 32)
    size, count = struct.unpack_from("<HH", data, 46)
    for i in range(count):
        kind, _, _, start, length = struct.unpack_from("<IIIII", data, table + i * size + 4)
        if kind == 3:  # a table of names
            data[start:start + length] = data[start:start + length].replace(b"@", b"~")
    path.write_bytes(data)


def library_calls(objects, path):
    """Writes an assembler file with a function that does nothing for each call of the console's libraries that these
    objects leave open: the number at the end of such a name is the size of the arguments that the called function takes
    off the stack."""
    def names(which):
        return set(run(["nm", which] + objects).stdout.split())
    calls = [name for name in sorted(names("-u") - names("--defined-only")) if re.fullmatch(r"_\w+~\d+", name)]
    path.write_text('.section .note.GNU-stack,"",@progbits\n.text\n' + "".join(
        '.globl "%s"\n"%s": ret $%s\n' % (name, name, name.rpartition("~")[2]) for name in calls))
    return str(path)


def host_command(source):
    """The command for a file of the port's own, as port/runtime/test.py compiles it."""
    return ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign", "-msse2", "-mfpmath=sse",
            "-Iport/platform", source]


def build_and_run(compiler, sources, flags, stem, text=True):
    """Compiles a test and what is linked with it (a .c file is the port's own, any other a game file, with these flags)
    and runs the program; the last command run, with its output (as bytes with text=False)."""
    objects = []
    for i, source in enumerate(sources):
        objects.append("%s-%d.o" % (stem, i))
        command = host_command(source) if source.endswith(".c") else compiler.command(source, os.path.dirname(stem)) + flags
        done = run(command + ["-c", "-o", objects[-1]], text)
        if done.returncode:
            return done
        rename(Path(objects[-1]))
    done = run(LINK + objects + [library_calls(objects, Path(stem + "-calls.s")), "-o", stem, "-lm"], text)
    return done if done.returncode else run([stem], text)


def tests_in(folder):
    """The tests of a folder. Each has to include a file of the game: by it float_unit.py knows how the console rounds."""
    tests = sorted(Path(folder).glob("*.cpp"))
    for test in tests:
        if not re.search(r'^#include "[^"]*/src/\w+\.cpp"', test.read_text(), re.M):
            sys.exit("%s includes no source file of the game, so it would not be built as the game is" % test)
    return tests


def words_of(source, mark):
    """What the lines "// @MARK ..." at the head of a test say."""
    head = re.match(r"(?://[^\n]*\n)*", Path(source).read_text()).group(0)
    return re.findall(r"^// @%s (.*)$" % mark, head, re.M)
