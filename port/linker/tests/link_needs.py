"""Check what a link needs of the PC it runs on, and the file of the program it makes.

Start with check_tools for a tool that is missing. check_loop_tools, check_library_report and check_two_programs_compiler
cover the needs of single options and programs, and check_host_types the names read from the host's libraries.
check_own_libraries covers the libraries that the program asks for, check_split_debug and check_debug_cleanup the file with
its debug information.

port/link/link_test.py runs every check_ function. Case in case.py passes the arguments by the names of the parameters.
link finds a name in any module of port/linker, and out is the test's folder. drv links a program and asm assembles or
compiles C. probe is port/probe.py as a module, and args are the test's own options. A check returns its number of
failures."""

import os
import re
import shutil
import struct
import subprocess
import sys
import time
from types import SimpleNamespace
from unittest.mock import patch

import source_tree

from linker.objects import PT_LOAD
from saved_state import ELF_PROGRAM_STRIDE_OFFSET, ELF_PROGRAM_TABLE_OFFSET
from whole import ELF_HEADER_SIZE

from .case import ROOT, failed, fresh, passed, rel, verdict


PT_GNU_STACK = 0x6474e551       # the type of the program header that has the permissions of the program's stack
PF_READ_WRITE = 6               # a program header's flags: read and write, but not execute


def loaded_bytes(image):
    """List what the loader takes from an ELF file, from its program headers.
    A loaded segment gives (address, flags, size in memory, its bytes in the file). The header for the program's stack
    gives ("stack", flags)."""
    data = image.read_bytes()
    # the headers' number follows the size of one
    at, (size, count) = struct.unpack_from("<I", data, ELF_PROGRAM_TABLE_OFFSET)[0], \
        struct.unpack_from("<HH", data, ELF_PROGRAM_STRIDE_OFFSET)
    rows = []
    for k in range(count):
        kind, off, addr, _, length, memory_size, flags, _ = struct.unpack_from("<8I", data, at + k * size)
        if kind == PT_LOAD:
            # A segment at offset 0 begins with the ELF header. Leave the header out: it has the place of the section
            # table, which split_debug moves.
            start = ELF_HEADER_SIZE if off == 0 else 0
            rows.append((addr, flags, memory_size, data[off + start:off + length]))
        elif kind == PT_GNU_STACK:
            rows.append(("stack", flags))
    return rows


SPLIT_SOURCE = """extern int puts(const char *);
int port_test_split_value = 7;
int port_test_split(int a) { return a * port_test_split_value; }
int main(void) { puts("split"); return port_test_split(6); }
"""


def check_split_debug(link, out, asm):
    """Check that split_debug moves the debug information of a program's file to a file beside it.
    The program is linked with the stand-ins for missing names. After the split its file loads the same bytes, keeps its
    symbols and its build ID, names the new file and runs to the same end, and the new file holds the debug information.
    A program built without -g stays as it is. So does one that objcopy cannot split, and any program where there is no
    objcopy. The program must also ask for no executable stack: an object of the stand-ins that lacks the note on the stack
    would bring one."""
    fails = []
    d = fresh(out / "split")
    (d / "split.c").write_text(SPLIT_SOURCE)
    (d / "stand-ins.s").write_text(link.standins_text([]))
    for cmd in (asm + ["-c", "-o", rel(d / "stand-ins.o"), rel(d / "stand-ins.s")],
                asm + ["-g", "-c", "-o", rel(d / "with.o"), rel(d / "split.c")],
                asm + ["-c", "-o", rel(d / "without.o"), rel(d / "split.c")],
                asm + ["-no-pie", "-Wl,--build-id", "-o", rel(d / "with.elf"), rel(d / "stand-ins.o"), rel(d / "with.o")],
                asm + ["-no-pie", "-o", rel(d / "without.elf"), rel(d / "stand-ins.o"), rel(d / "without.o")]):
        p = link.run(cmd)
        if p.returncode != 0:
            return failed("splitdebug: %s: %s" % (" ".join(cmd[-3:]), p.stderr[-300:]))
    image, aside = d / "with.elf", d / ("with.elf" + link.DEBUG_FILE_SUFFIX)
    symbols = lambda f: link.run(["nm", rel(f)]).stdout
    build_id_of = lambda f: link.run(["readelf", "-nW", rel(f)]).stdout.split("Build ID:")[-1].strip()
    linked, names, build_id, size = loaded_bytes(image), symbols(image), build_id_of(image), image.stat().st_size
    shutil.copy(image, d / "whole.elf")
    note = link.split_debug(image)
    if not aside.exists() or not link.debug_bytes(aside):
        fails.append("no debug information beside the image: %s" % note)
    if link.debug_bytes(image) or image.stat().st_size >= size:
        fails.append("the image still has %d bytes of it, %d bytes in all of %d" % (
            link.debug_bytes(image), image.stat().st_size, size))
    if loaded_bytes(image) != linked:
        fails.append("the image does not load the same bytes")
    if symbols(image) != names or build_id_of(image) != build_id:
        fails.append("the image's symbols or build ID changed")
    if b".gnu_debuglink" not in image.read_bytes() or aside.name.encode() not in image.read_bytes():
        fails.append("the image does not name %s" % aside.name)
    if ("stack", PF_READ_WRITE) not in linked:
        fails.append("the program's stack: %s, expected read and write alone" % [r for r in linked if r[0] == "stack"])
    r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
    if r.returncode != 42 or r.stdout != b"split\n":
        fails.append("the image ended with status %s, output %r" % (r.returncode, r.stdout[:80]))
    # with no objcopy, or one that fails, the image stays as it was linked
    for how, tool in (("not installed", None), ("exit 1", "false")):
        again = d / "again.elf"
        shutil.copy(d / "whole.elf", again)
        whole, find = again.read_bytes(), link.find_tool
        with link.replaced(find_tool=lambda name: tool if name == "objcopy" else find(name)):
            note = link.split_debug(again)
        if again.read_bytes() != whole or how not in note or len(list(d.glob("again.elf*"))) != 1:
            fails.append("with objcopy %s: %r, files %s" % (how, note, sorted(f.name for f in d.glob("again.elf*"))))
    plain = d / "without.elf"
    whole = plain.read_bytes()
    if link.split_debug(plain) != "no debug information" or plain.read_bytes() != whole or \
            (d / ("without.elf" + link.DEBUG_FILE_SUFFIX)).exists():
        fails.append("an image without debug information was changed")
    if fails:
        return failed("splitdebug: " + "; ".join(fails))
    return passed("splitdebug: %d bytes of %d moved beside the image, which loads the same bytes, runs the same and "
                  "names the file; its stack is not executable" % (size - image.stat().st_size, size))


OWN_LIBRARIES_SOURCE = """\
/* generated by port/link/link_test.py: names from the C++ library and from the compiler's support library */
#include <new>
#include <cstdio>
#include <stdexcept>
int main(int argc, char **argv)
{
	unsigned long long big = 1000000007ull * (unsigned)argc;
	char *block = new (std::nothrow) char[16];
	int caught = 0;
	(void)argv;
	try { throw std::runtime_error("own"); } catch (const std::exception &) { caught = 1; }
	delete[] block;
	std::printf("%llu %d\\n", big / (unsigned long long)(argc + 6), caught);
	return 0;
}
"""


def check_own_libraries(link, out, drv):
    """Check the linker flags for the host's C++ library and the compiler's support library (own_library_flags).
    A program that uses both libraries and is linked with the flags asks the system for neither, and it runs. This part is
    checked only if the flags ask for both static libraries. Without the flags the program asks for both.
    With no static C++ library on the host, a program that uses nothing of it asks for neither."""
    fails = []
    d = fresh(out / "ownlibs")
    (d / "uses.cpp").write_text(OWN_LIBRARIES_SOURCE)
    (d / "none.cpp").write_text("extern \"C\" int puts(const char *);\nint main(int argc, char **) { "
                                "puts(\"none\"); return (int)(1000000007ull * argc / (argc + 6ull)) & 0; }\n")
    both = ("libstdc++.so.6", "libgcc_s.so.1")
    find = link.host_file

    def build(name, flags):
        image = d / ("%s-%d.elf" % (name, len(list(d.glob("*.elf")))))
        q = link.run(drv + ["-no-pie", "-pthread", "-o", rel(image), rel(d / (name + ".cpp"))] + flags)
        if q.returncode != 0:
            fails.append("%s does not link with %s: %s" % (name, " ".join(flags), q.stderr[-300:]))
            return [], ""
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        return link.asked_libraries(image), r.stdout.decode("latin-1") if r.returncode == 0 else "exit %d" % r.returncode
    flags = link.own_library_flags()
    asks, said = build("uses", [])
    if not all(b in asks for b in both):
        fails.append("without the words the program asks for %s" % asks)
    if "-static-libstdc++" in flags and "-static-libgcc" in flags:
        asks, said = build("uses", flags)
        if any(b in asks for b in both) or said != "142857143 1\n":
            fails.append("with %s it asks for %s and says %r" % (" ".join(flags), asks, said))
    with link.replaced(host_file=lambda name: None if name == "libstdc++.a" else find(name)):
        shared = link.own_library_flags()
    asks, said = build("none", shared)
    if "-static-libstdc++" in shared or any(b in asks for b in both) or said != "none\n":
        fails.append("with no static C++ library (%s) a program that names nothing in it asks for %s and says %r" % (
            " ".join(shared), asks, said))
    if fails:
        return failed("ownlibs: " + "; ".join(fails))
    shutil.rmtree(d, ignore_errors=True)
    return passed("ownlibs: with %s a program that names something in each asks for neither %s nor %s, and runs; with no "
                  "static C++ library on the host, one that names nothing in it asks for neither" % ((" ".join(flags),) + both))


def path_without(out, names):
    """Make a folder that stands for a PATH without some programs, and return its path.
    It has a link to every program on the PATH but the names given and their versioned forms (name-18 and so on)."""
    folder = fresh(out / "tools-path")
    for directory in os.environ.get("PATH", "").split(os.pathsep):
        if not os.path.isdir(directory):
            continue
        for entry in sorted(os.listdir(directory)):
            if entry in names or any(re.fullmatch(re.escape(excluded) + r"-\d+", entry) for excluded in names):
                continue
            entry_path = os.path.join(directory, entry)
            if not os.path.lexists(folder / entry) and os.path.isfile(entry_path) and os.access(entry_path, os.X_OK):
                os.symlink(entry_path, folder / entry)
    return folder


def check_loop_tools(link, probe):
    """Check that objdump counts as missing only for a link that writes loops.tsv.
    That is the list of the game's loops that only another thread's write, or nothing, can end. --loops asks for it, and so
    does --game-opt without --no-loops."""
    which = shutil.which
    with patch("shutil.which", lambda name: None if name == "objdump" else which(name)):
        for options, required in ((["--game-opt", "2", "--no-loops"], False), (["--game-opt", "2"], True),
                                  (["--loops"], True), ([], False)):
            _, missing = link.tool_report(link.read_options(options), probe)
            if any("objdump:" in line for line in missing) != required:
                return failed("loop tools: %s gave %s" % (options, missing))
    return passed("loop tools: objdump required only for the loop list")


def check_library_report(link, probe):
    """Check the last line of tool_report, which is about the host's 32-bit libraries.
    It must say "found:" when they are all there, and "not checked" with --no-host-link or without g++. Of these cases only
    the one without g++ may report something missing."""
    faults = []
    for options, compiler in ((["--no-host-link"], True), ([], False), ([], True)):
        with patch("shutil.which", lambda name: None if name == "g++" and not compiler else name), \
                link.replaced(host_file=lambda name: name):
            lines, missing = link.tool_report(link.read_options(options), probe)
        checked = compiler and not options
        if ("found:" if checked else "not checked") not in lines[-1] or bool(missing) != (not compiler):
            faults.append("%s with g++ %s gave %s" % (options, compiler, lines[-1]))
    return verdict("library report", faults, "skipped checks and missing g++ distinguished from files found")


def check_two_programs_compiler(out):
    """Check that port/link/two_programs_test.py ends with status 2 and names clang++ when the PATH lacks clang++.
    That script compares the calls that each game function makes in the Linux and in the Windows program."""
    folder = path_without(out, ["clang++"])
    command = [sys.executable, "port/link/two_programs_test.py", "--plant-only"]
    q = subprocess.run(command, cwd=ROOT, env=dict(os.environ, PATH=str(folder)), capture_output=True, text=True)
    shutil.rmtree(folder)
    if q.returncode != 2 or "clang++" not in q.stderr:
        return failed("two programs without clang++: exit %d, %s" % (q.returncode, q.stderr[-300:]))
    return passed("two programs: missing clang++ reported before compilation")


def check_tools(link, probe, out, args):
    """Check that a link finds the tools it needs and stops at once where one is missing (link_tools, tool_report).
    On this host the link's options must find every needed tool, and --check-tools must say so with status 0.
    Then port/link.py runs with a PATH that lacks the game files' compiler, and with Microsoft names once more with a PATH
    that lacks llvm-undname. Each run must stop with status 1 before it makes its folder, with a few plain lines that name
    the tool and its package, and no traceback. --check-tools must then name the tool MISSING, with status 1."""
    opts = ["--compiler", args.compiler] + (["--target", args.target] if args.compiler == "clang" else [])
    lines, missing = link.tool_report(link.read_options(opts), probe)
    if missing:
        return failed("tools: this host lacks what the link needs: %s" % "; ".join(m.strip() for m in missing))
    script = str(ROOT / "port" / "link.py")
    check_before = subprocess.run([sys.executable, script, "--check-tools"] + opts, capture_output=True, text=True,
                                  cwd=str(ROOT), timeout=120)
    required = [line for line in check_before.stdout.splitlines() if "(optional)" not in line]
    if check_before.returncode != 0 or any("MISSING" in line for line in required):
        return failed("tools: --check-tools %s: exit %d: %s" % (
            " ".join(opts), check_before.returncode, check_before.stdout[-500:]))
    game = "clang++" if args.compiler == "clang" else "g++"
    # The game files' compiler. With Microsoft names also llvm-undname, whose absence would leave the keep units out: the
    # files the link generates to make the compiler emit inline functions that other files call (inline_units.py).
    gone = [game] + (["llvm-undname"] if args.compiler == "clang" and "msvc" in args.target else [])
    tag = "link-test-tools"
    tdir = ROOT / "build" / "port" / tag
    said_ok = []
    for tool in gone:
        if tdir.exists():
            shutil.rmtree(tdir)
        env = dict(os.environ, PATH=str(path_without(out, [tool])))
        t0 = time.monotonic()
        link_run = subprocess.run([sys.executable, script, "--tag", tag, "--files", source_tree.path_of("actors.cpp")] + opts,
                                  capture_output=True, text=True, cwd=str(ROOT), env=env, timeout=300)
        took = time.monotonic() - t0
        said = (link_run.stdout + link_run.stderr).strip().splitlines()
        check_after = subprocess.run([sys.executable, script, "--check-tools"] + opts, capture_output=True, text=True,
                                     cwd=str(ROOT), env=env, timeout=120)
        shutil.rmtree(out / "tools-path")
        named = [line for line in said if line.strip().startswith(tool + ":")]
        if link_run.returncode != 1 or "Traceback" in link_run.stderr or not named or "package" not in named[0] \
                or len(said) > 8 or tdir.exists() or took > 60 \
                or check_after.returncode != 1 or not re.search(r"^\s*%s\s+MISSING" % re.escape(tool), check_after.stdout, re.M):
            result = failed("tools: without %s: exit %d in %.1f s, %d lines, folder made %s: %s; --check-tools exit %d: %s" % (
                tool, link_run.returncode, took, len(said), tdir.exists(), "\n".join(said[-10:]),
                check_after.returncode, check_after.stdout[-400:]))
            if tdir.exists():
                shutil.rmtree(tdir)
            return result
        said_ok.append("without %s it stops in %.1f s with %d lines" % (tool, took, len(said)))
    return passed("tools: %d tools found for %s (--check-tools exit 0); %s, each naming the tool and its package, "
                  "before making its folder, and --check-tools names it missing" % (
                      len(lines) - 1, " ".join(opts), "; ".join(said_ok)))


def check_debug_cleanup(link, out):
    """Check that split_debug deletes old debug files, and its own partial ones when the second objcopy command fails.
    The image then stays as it was. A dangling link is left alone.
    The debug information goes to a file that ends with .debug. The one that ends with .slim is the image without it, which
    takes the image's place when both commands succeed."""
    folder = fresh(out / "debug-cleanup")
    image, aside, slim = (folder / ("image" + suffix) for suffix in ("", ".debug", ".slim"))
    image.write_text("original")
    aside.symlink_to("absent")
    slim.touch()
    with link.replaced(debug_bytes=lambda path: 0):
        if link.split_debug(image) != "no debug information" or slim.exists() or not aside.is_symlink():
            return failed("debug cleanup: a stale file stayed or a dangling link was removed")
    aside.unlink()

    def copy(command):
        (ROOT / command[-1]).touch()
        return SimpleNamespace(returncode=int("--strip-debug" in command), stderr="refused")

    with link.replaced(debug_bytes=lambda path: 20, find_tool=lambda name: name, run=copy):
        note = link.split_debug(image)
        if "objcopy: refused" not in note or aside.exists() or slim.exists() or image.read_text() != "original":
            return failed("debug cleanup: a failed split changed the image or left partial output")
    return passed("debug cleanup: stale files removed, original retained on a partial failure")


def check_host_types(link):
    """Check which names link.Host keeps from nm's output, made up here for the host's shared and static libraries.
    A name belongs to the first library that defines it, and loses its version. Of a static library only the definitions
    that other files see are kept. T, W and i are code."""
    # nm's letters for a symbol's type: definitions that other files see, then local and undefined names
    definitions, others = "TDBRWVGSCiu", "tdwvU"

    def nm(command, **kwargs):
        prefix = "shared" if "-D" in command else "static"
        version = "@@version" if "-D" in command else ""
        return SimpleNamespace(stdout="".join("0 %s %s_%s%s\n" % (letter, prefix, letter, version)
                                              for letter in definitions + others))

    with link.replaced(host_file=lambda name: name, subprocess=SimpleNamespace(run=nm)):
        host = link.Host()
    if host.runtime.get("shared_T") != host.SHARED[0] or host.helper.get("static_T") != host.STATIC[0]:
        return failed("host types: did not keep the first definition under its plain name")
    if set(host.helper) != {"static_" + letter for letter in definitions} or \
            host.code != {prefix + letter for prefix in ("static_", "shared_") for letter in "TWi"}:
        return failed("host types: wrong code or definition letters")
    return passed("host types: code and global definitions in both kinds of library")
