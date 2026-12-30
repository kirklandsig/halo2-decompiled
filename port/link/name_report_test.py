#!/usr/bin/env python3
"""Check how name_report.py finds the function that crashed and its callers on Linux and Windows.

Start at main for the checks. CALLS describes the functions and calls in the small program
that the test links for both systems. The test makes up crash reports from their addresses.
It also checks which reports and programs name_report.py refuses.

    python3 port/link/name_report_test.py

It needs clang, lld, nm, readelf, strip, c++filt and llvm-undname, and none of the game's files.
"""

import contextlib
import io
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import NamedTuple

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import name_report  # noqa: E402
from check_results_test import CheckResults  # noqa: E402

# The functions start 16 bytes apart in this order. A direct call returns
# at offset 5, a call through %eax at offset 2. The nop and the jumps make no call.
# made_stub is what a linker makes for a library's function.
CALLS = (("made_crashes", "nop"), ("made_middle", "call {made_crashes}"), ("made_outer", "call {made_middle}"),
         ("made_over_long_ago", "call {made_outer}"), ("made_by_pointer", "call *%eax"), ("made_jumps_on", "jmp {made_crashes}"),
         ("made_calls_the_jump", "call {made_jumps_on}"), ("made_start", "call {made_calls_the_jump}"),
         ("made_earlier", "call {made_start}"), ("made_first", "call {made_earlier}"),
         ("made_leftover", "call {made_by_pointer}"), ("made_older_leftover", "call {made_leftover}"),
         ("made_stub", "jmp *_made_table"), ("made_calls_library", "call {made_stub}"),
         ("made_library_user", "call {made_calls_library}"))
LINUX_CODE, WINDOWS_CODE = 0x08049000, 0x00401000
WINDOWS_IMAGE_BASE = 0x00400000
MOVED = 0x00a50000                  # how far Windows had moved the program in the made-up reports
BUILD = "Source: 0123456789 of 2026-01-02\nThe game's program: halo2-port.exe, 4096 bytes, checksum 1 (cksum)\n"
STANDSTILL = "port link: no new picture for 10 s\n"
check = CheckResults()


def run(*command):
    subprocess.run([str(word) for word in command], check=True)


def programs(folder):
    """(the Linux program, the Windows one with its map beside it)"""
    linux, windows = folder / "image-run.elf", folder / "image.exe"
    # name_report.Program translates the Linux symbols' ~ back to @.
    for target, sign, link_command in (
            ("i686-linux-gnu", "~",
             ("ld.lld", "-m", "elf_i386", "-Ttext=0x%x" % LINUX_CODE,
              "-e", "_made_entry", "-o", linux)),
            ("i686-pc-windows-msvc", "@",
             ("lld-link", "/subsystem:console", "/nodefaultlib", "/safeseh:no", "/entry:made_entry",
              "/map:%s" % windows.with_suffix(".map"), "/out:%s" % windows))):
        names = {name: '"?%s%s%sYGXXZ"' % (name, sign, sign) for name, _ in CALLS}
        source, made_object = folder / (target + ".s"), folder / (target + ".o")
        source.write_text("".join(".balign 16\n.globl {0}\n{0}:\n{1}\nret\n".format(names[name], call.format(**names))
                                  for name, call in CALLS) + ".globl _made_entry\n_made_entry:\nret\n"
                          ".globl _made_by_nobody\n_made_by_nobody = 0\n"         # as a game's program has names that nobody defines
                          ".data\n_made_table:\n.long 0\n")
        run("clang", "--target=" + target, "-c", "-o", made_object, source)
        run(*link_command, made_object)
    return [linux, windows]


def place(name, behind=0, code=WINDOWS_CODE + MOVED):
    """An address in a function of the made-up program, as a report has it."""
    return "0x%08x" % (code + 16 * [n for n, _ in CALLS].index(name) + behind)


def functions(lines):
    """Lines without how far into its function each address is."""
    return [line.split("+")[0] for line in lines]


class Answer(NamedTuple):
    status: int
    lines: list

    # Keep failed checks' output in the same form as a plain pair.
    __repr__ = tuple.__repr__


def ask(folder, program, text):
    """(the status, the lines it printed). Overwrites report.txt in folder."""
    (folder / "report.txt").write_text(text)
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        status = name_report.main([str(folder / "report.txt"), str(program)])
    return Answer(status, [line.strip() for line in said.getvalue().splitlines()])


def crash_line(at, stack, how="reading 0x00000010", base=WINDOWS_IMAGE_BASE + MOVED):
    return "port windows: crash: exception 0xc0000005 at %s (image base 0x%08x); %s; stack: %s\n" % (
        at, base, how, " ".join(stack))


def linux_crash_line(at, callers):
    """Return the Linux runtime's line for a read from a bad address."""
    return "port runtime: the game crashed: a bad address (signal 11), a read of 0x00000010, at %s; callers %s\n" % (
        at, callers)


def words_line(at, where):
    return "port windows: the program crashed: it read memory it does not have, at 0x00000010; in %s, exception 0xc0000005 at %s " \
        "(the line \"port windows: crash:\" further up has its callers)\n" % (where, at)


def thread_line(number, at, words):
    return "port windows: thread 0x%08x at %s (image base 0x%08x); stack pointer 0x0019f000, top 0x001a0000; stack words:%s " \
        "(3 that are no place in the program are left out)\n" % (
            number, at, WINDOWS_IMAGE_BASE + MOVED, "".join(" " + word for word in words))


OLD = place("made_over_long_ago", 5)
INSIDE = place("made_crashes", 1)


def check_windows(folder, program):
    """The callers are told from what older calls left on the stack, wherever Windows had put the program."""
    got = ask(folder, program, BUILD + crash_line(INSIDE, [OLD, place("made_middle", 5), OLD, place("made_outer", 5)]))
    check("Windows: the function, its callers, nothing of older calls", got.status == 0 and
          [line.split(" (")[0] for line in got.lines[-3:]] == [
              "in made_crashes+0x1", "called from made_middle+0x5", "called from made_outer+0x5"], got)
    leftovers = [place("made_by_pointer", 2), place("made_leftover", 5), place("made_older_leftover", 5)]
    callers = [place("made_middle", 5), place("made_outer", 5)]
    for what, stack in (("before", leftovers + callers), ("after", callers + leftovers[1:])):
        got = ask(folder, program, crash_line(INSIDE, stack))
        check("Windows: nor of older calls that fit each other, %s the callers" % what, functions(got.lines[-3:]) == [
            "in made_crashes", "called from made_middle", "called from made_outer"], got)
    check("Windows: the build stands first", ask(folder, program, BUILD + crash_line(INSIDE, [])).lines[:2] == BUILD.splitlines())
    # This report uses the linker's image base, with no relocation.
    by_pointer = place("made_by_pointer", 2, WINDOWS_CODE)
    got = ask(folder, program, crash_line("0x00000000", [by_pointer], "running 0x00000000", WINDOWS_IMAGE_BASE))
    check("Windows: a call to no code", got.status == 0 and "in 0x00000000, outside the program" in got.lines and
          "perhaps from made_by_pointer+0x2" in got.lines[-1], got)
    # made_jumps_on jumps to made_crashes without leaving a return address.
    got = ask(folder, program, crash_line(INSIDE, [OLD] + [place(name, 5) for name in (
        "made_calls_the_jump", "made_start", "made_earlier", "made_first")]))
    check("Windows: a function that was jumped to", functions(got.lines[-4:]) == [
        "perhaps from made_calls_the_jump", "called from made_start", "called from made_earlier", "called from made_first"], got)
    twice = place("made_by_pointer", 2)
    got = ask(folder, program, crash_line("0x7bc10000", [twice, twice, OLD, twice]))
    check("Windows: one call by a pointer that lies there more than once",
          sum("made_by_pointer" in line for line in got.lines) == 1, got)


def check_windows_library(folder, program):
    """A crash in a library that was handed something bad: the function that called it comes first."""
    library, stack = "0x7a57a327", [place("made_middle", 5), place("made_calls_library", 5), place("made_library_user", 5)]
    got = ask(folder, program, crash_line(library, stack) + words_line(library, "msvcrt.dll"))
    check("Windows: a crash in a library", got.status == 0 and
          "in msvcrt.dll, exception 0xc0000005 at " + library in got.lines[-4] and functions(got.lines[-3:]) == [
              "in 0x7a57a327, outside the program", "called from made_calls_library", "called from made_library_user"], got)
    got = ask(folder, program, crash_line(library, [place("made_by_pointer", 2), place("made_leftover", 5), place("made_calls_library", 5)]))
    check("Windows: a library that was called by a pointer", functions(got.lines[-2:]) == [
        "perhaps from made_by_pointer", "called from made_leftover"], got)
    got = ask(folder, program, crash_line(INSIDE, [place("made_calls_library", 5), place("made_middle", 5), place("made_outer", 5)]) +
              words_line(library, "msvcrt.dll"))
    check("Windows: a library's call that was over, and another crash's words", got.lines[-4].startswith("port windows: crash: ") and
          functions(got.lines[-3:]) == ["in made_crashes", "called from made_middle", "called from made_outer"], got)


def check_windows_frames(folder, program):
    """Check that the frame pointers identify the callers from the first recorded frame outward.
    Closer to the crash, the stack can supply callers that keep no frame pointer.
    Old return addresses on the stack must not displace the recorded callers."""
    left_over = [place(name, 5) for name in ("made_calls_the_jump", "made_start", "made_earlier", "made_first")]
    frames = "port windows: the frames at the crash: %s %s\n" % (place("made_by_pointer", 2), place("made_leftover", 5))
    got = ask(folder, program, crash_line(INSIDE, left_over + [place("made_by_pointer", 2)]) + frames)
    check("Windows: callers by the frame pointers", got.status == 0 and functions(got.lines[-2:]) == [
        "called from made_by_pointer", "called from made_leftover"], got)
    stack = [OLD, place("made_middle", 5), place("made_outer", 5), place("made_leftover", 5)]
    got = ask(folder, program, crash_line(INSIDE, stack) + frames.replace(place("made_by_pointer", 2), place("made_outer", 5)))
    check("Windows: and below them those that keep none", functions(got.lines[-3:]) == [
        "called from made_middle", "called from made_outer", "called from made_leftover"], got)
    left_over = [place("made_calls_library", 5), place("made_by_pointer", 2)]
    got = ask(folder, program, crash_line("0x7a57a327", left_over + [place("made_by_pointer", 2), place("made_leftover", 5)]) + frames)
    check("Windows: nothing further in than the function that called the library", functions(got.lines[-3:]) == [
        "in 0x7a57a327, outside the program", "called from made_by_pointer", "called from made_leftover"], got)
    got = ask(folder, program, crash_line(INSIDE, [OLD]) + crash_line(INSIDE, []) + frames)
    check("Windows: frames of the crash before them alone", sum("made_leftover" in line for line in got.lines) == 1, got)


def check_threads(folder, program):
    """Check that callers survive whether the crash line or the thread list shows more of the stack.
    Check where the other threads stopped, how matching threads share a line and how two crashes stay separate."""
    text = crash_line(INSIDE, [place("made_middle", 5)]) + \
        "port windows: the threads at the crash: 2 (the report's own left out), each held still in turn; up to 256 stack words each, " \
        "from the stack pointer up\n" + thread_line(0x24, INSIDE, [
            place("made_middle", 1), place("made_middle", 5), place("made_middle"), place("made_outer", 5), INSIDE, INSIDE, INSIDE]) + \
        thread_line(0x28, "0x7bc10000", [place("made_by_pointer", 2)])
    got = ask(folder, program, text)
    check("Windows: more callers from the list of threads, and the other thread", got.status == 0 and functions(got.lines[-4:]) == [
        "in made_crashes", "called from made_middle", "called from made_outer",
        "thread 0x00000028: in 0x7bc10000, outside the program <- made_by_pointer"], got)
    got = ask(folder, program, crash_line(INSIDE, [OLD, place("made_middle", 5), OLD, place("made_outer", 5)]) + thread_line(
        0x24, INSIDE, [OLD, "0x00000007", place("made_middle", 5)]))
    check("Windows: callers beyond the words of the list", functions(got.lines[-2:]) == [
        "called from made_middle", "called from made_outer"], got)
    waiting = [thread_line(number, "0x7bc10000", [place("made_by_pointer", 2)]) for number in (0x2c, 0x30)]
    got = ask(folder, program, text + "".join(waiting) + thread_line(0x34, "0x7bc10000", []))
    check("Windows: threads in the same place share a line", functions(got.lines[-2:]) == [
        "thread 0x00000028 and 2 more: in 0x7bc10000, outside the program <- made_by_pointer",
        "thread 0x00000034: in 0x7bc10000, outside the program"], got)
    got = ask(folder, program, text + text)
    check("Windows: two games in one report", got.status == 0 and
          sum(line.startswith("port windows: crash") for line in got.lines) == 2, got)


def check_linux(folder, program):
    """Linux's lines have the callers themselves."""
    inside, by_pointer = place("made_crashes", 1, LINUX_CODE), place("made_by_pointer", 2, LINUX_CODE)
    callers = "; callers %s %s\n" % tuple(place(name, 5, LINUX_CODE) for name in ("made_middle", "made_outer"))
    bad = "the game crashed: a bad address (signal 11), "
    for what, line, first in (
            ("in the program", bad + "a read of 0x00000010, at " + inside, "in made_crashes"),
            ("in a library", bad + "at 0xe83541c5 in liblate.so + 0x000011c5", "in 0xe83541c5, outside the program"),
            ("a call to no code", bad + "a call to 0x00000000, where there is no code, called from " + by_pointer, "in made_by_pointer"),
            ("a full stack", "stack overflow on thread 7 (not the main thread): at %s, address 0xe0000000, stack pointer 0xe0000010"
             % inside, "in made_crashes"),
            ("a library's own end", "the game crashed: it stopped itself (signal 6), called from " + by_pointer, "in made_by_pointer"),
            ("the program's own end", "the game crashed: it stopped itself (signal 6)", "called from made_middle")):
        got = ask(folder, program, "port runtime: " + line + callers)
        lines = functions(line for line in got.lines if line.startswith(("in ", "called from ")))
        check("Linux: %s" % what, got.status == 0 and lines[0] == first and
              lines[-2:] == ["called from made_middle", "called from made_outer"], got)
    got = ask(folder, program, "port runtime: %sat 0xe83541c5 in liblate.so + 0x000011c5, called from %s; callers %s\n" % (
        bad, place("made_calls_library", 5, LINUX_CODE), place("made_library_user", 5, LINUX_CODE)))
    check("Linux: who called the library", got.status == 0 and functions(got.lines[-3:]) == [
        "in 0xe83541c5, outside the program", "called from made_calls_library", "called from made_library_user"], got)


def check_links_lines(folder, program):
    """Check that the signal handler's frames work alone and extend the runtime's
    caller list without counting the same crash twice."""
    inside, middle, outer = (place(name, offset, LINUX_CODE)
                             for name, offset in (("made_crashes", 1), ("made_middle", 5), ("made_outer", 5)))
    link = "port link: signal 0x0000000b at %s, address 0x00000010, error 0x00000004, trap 0x0000000e\n" \
        "port link: registers eax 0x0000000c\nport link: stack 0x00000000\n" % inside + \
        "".join("port link: frame %s\n" % at for at in (middle, outer, "0xee906cb9"))
    words = linux_crash_line(inside, middle)
    second = link.replace(inside, place("made_start", 1, LINUX_CODE))
    # Each crash takes five lines: an empty one, the crash, its function and two callers.
    for what, text, crashes in (("alone", link, 1),
                                ("after the runtime's line", words + link, 1),
                                ("of two games", words + link + second, 2)):
        got = ask(folder, program, text)
        check("Linux: the link's own lines, %s" % what, got.status == 0 and len(got.lines) == 5 * crashes and
              functions(got.lines[2:5]) == ["in made_crashes", "called from made_middle", "called from made_outer"] and
              ("the game crashed" in got.lines[1]) == (words in text), got)


def check_standstill(folder, program, code):
    """A game that showed no new picture any more: where its threads were, on either system."""
    windows, inside, by_pointer = code != LINUX_CODE, place("made_crashes", 1, code), place("made_by_pointer", 2, code)
    system, base = ("windows", " (image base 0x%08x)" % (WINDOWS_IMAGE_BASE + MOVED)) if windows else ("runtime", "")
    middle, outer, user = (place(name, 5, code) for name in ("made_middle", "made_outer", "made_library_user"))

    def thread(name, at, *callers):
        return "port %s: at the standstill thread %s was at %s%s; callers%s\n" % (
            system, name, at, base, "".join(" " + caller for caller in callers) or " (none found)")
    main = thread("41 (the main thread)", inside, middle, outer)
    others = thread("42", "0xf7001234 in a library.so", by_pointer) + thread("43", "0xf7001234 in a library.so", by_pointer)
    what = "Windows" if windows else "Linux"
    got = ask(folder, program, BUILD + STANDSTILL + others + main)
    check("%s: a game whose pictures stopped" % what, got.status == 0 and
          got.lines[3] == "no new picture for 10 s: the main thread" and functions(got.lines[4:]) == [
              "in made_crashes", "called from made_middle", "called from made_outer",
              "thread 42 and 1 more: in 0xf7001234, outside the program <- made_by_pointer"], got)
    got = ask(folder, program, STANDSTILL + main + "port link: a new picture again, after 14 s\n" + STANDSTILL + others)
    check("%s: one that went on, and stopped again with a main thread that said nothing" % what, got.status == 0 and
          [line for line in got.lines if "picture" in line] == [
              "no new picture for 10 s, and then a new picture again, after 14 s: the main thread", "no new picture for 10 s"], got)
    if not windows:
        got = ask(folder, program, STANDSTILL + thread("41 (the main thread)", "0xf7001234 in no file, called from " + place(
            "made_calls_library", 5, code), user))
        check("Linux: who called the library it waits in", functions(got.lines[-2:]) == [
            "called from made_calls_library", "called from made_library_user"], got)


def check_named_from_elsewhere(folder, linux, windows):
    """Check that PROGRAM can be a path relative to the current folder, also outside the repository's root."""
    before = os.getcwd()
    os.chdir(folder)
    try:
        linux_line = linux_crash_line(place("made_crashes", 1, LINUX_CODE), place("made_middle", 5, LINUX_CODE))
        windows_line = crash_line(INSIDE, [place("made_middle", 5)])
        for program, text in ((linux, linux_line), (windows, windows_line)):
            got = ask(folder, program.name, text)
            check("%s named from its own folder" % program.name, got.status == 0 and functions(got.lines[-2:]) == [
                "in made_crashes", "called from made_middle"], got)
    finally:
        os.chdir(before)


def check_refused(folder, linux, windows):
    """Check the exit status and explanation for each unusable input and for a report without a crash.
    Deletes the Windows program's map."""
    # None of these offsets follows the direct call at the start of its function.
    line = crash_line(INSIDE, [place("made_middle", 6), place("made_outer", 9), place("made_start", 1)])
    got = ask(folder, windows, BUILD + line)
    check("another program", got.status == 2 and "of another program than" in got.lines[0] and
          "0123456789" in got.lines[0] and len(got.lines) == 1, got)
    got = ask(folder, linux, line)
    check("the other system's program", got.status == 2 and "the other system" in got.lines[0], got)
    got = ask(folder, windows, STANDSTILL +
              "port runtime: at the standstill thread 41 (the main thread) was at 0xf7001234 in no file; callers (none found)\n")
    check("the other system's program, for a game whose pictures stopped", got.status == 2 and "the other system" in got.lines[0], got)
    got = ask(folder, windows, BUILD + "port link: a line\n")
    check("no crash", got.status == 1 and "no crash" in got.lines[-1], got)
    windows.with_suffix(".map").unlink()
    got = ask(folder, windows, line)
    check("a Windows program without its names", got.status == 2 and "image.map" in got.lines[0], got)
    got = ask(folder, folder / "report.txt", line)
    check("no program", got.status == 2 and "no 32-bit program" in got.lines[0], got)
    run("strip", "-o", folder / "stripped.elf", linux)
    got = ask(folder, folder / "stripped.elf", BUILD)
    check("a Linux program without its names", got.status == 2 and "has no names" in got.lines[0], got)


def main():
    with tempfile.TemporaryDirectory(prefix="name-report-") as name:
        folder = Path(name)
        linux, windows = programs(folder)
        check_windows(folder, windows)
        check_windows_library(folder, windows)
        check_windows_frames(folder, windows)
        check_threads(folder, windows)
        check_linux(folder, linux)
        check_links_lines(folder, linux)
        check_standstill(folder, linux, LINUX_CODE)
        check_standstill(folder, windows, WINDOWS_CODE + MOVED)
        check_named_from_elsewhere(folder, linux, windows)
        check_refused(folder, linux, windows)
    return check.finish()


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
