#!/usr/bin/env python3
"""port/link/name_report_test.py: name_report.py on made-up reports of a made-up program, linked for both systems.

    python3 port/link/name_report_test.py

It needs clang, lld, nm, readelf, c++filt and llvm-undname, and none of the game's files.
"""

import contextlib
import io
import subprocess
import sys
import tempfile
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import name_report  # noqa: E402

# The functions start 16 bytes apart in this order. A direct call returns
# at offset 5, a call through %eax at offset 2. The nop and jmp make no call.
CALLS = (("made_crashes", "nop"), ("made_middle", "call {made_crashes}"), ("made_outer", "call {made_middle}"),
         ("made_over_long_ago", "call {made_outer}"), ("made_by_pointer", "call *%eax"), ("made_jumps_on", "jmp {made_crashes}"),
         ("made_calls_the_jump", "call {made_jumps_on}"), ("made_start", "call {made_calls_the_jump}"),
         ("made_earlier", "call {made_start}"), ("made_first", "call {made_earlier}"),
         ("made_leftover", "call {made_by_pointer}"), ("made_older_leftover", "call {made_leftover}"))
LINUX_CODE, WINDOWS_CODE = 0x08049000, 0x00401000
MOVED = 0x00a50000                  # how far Windows had moved the program in the made-up reports
BUILD = "Source: 0123456789 of 2026-01-02\nThe game's program: halo2-port.exe, 4096 bytes, checksum 1 (cksum)\n"
fails = []


def check(name, good, *seen):
    print("%s %s%s" % ("ok  " if good else "FAIL", name, "" if good else ": %s" % (seen,)))
    fails.extend([] if good else [name])


def run(*command):
    subprocess.run([str(word) for word in command], check=True)


def programs(folder):
    """(the Linux program, the Windows one with its map beside it)"""
    made = []
    # name_report.Program translates the Linux symbols' ~ back to @.
    for target, sign, link_command in (
            ("i686-linux-gnu", "~",
             ("ld.lld", "-m", "elf_i386", "-Ttext=0x%x" % LINUX_CODE,
              "-e", "_made_entry", "-o", folder / "image-run.elf")),
            ("i686-pc-windows-msvc", "@",
             ("lld-link", "/subsystem:console", "/nodefaultlib", "/safeseh:no", "/entry:made_entry",
              "/map:%s" % (folder / "image.map"), "/out:%s" % (folder / "image.exe")))):
        names = {name: '"?%s%s%sYGXXZ"' % (name, sign, sign) for name, _ in CALLS}
        source, made_object = folder / (target + ".s"), folder / (target + ".o")
        source.write_text("".join(".balign 16\n.globl {0}\n{0}:\n{1}\nret\n".format(names[name], call.format(**names))
                                  for name, call in CALLS) + ".globl _made_entry\n_made_entry:\nret\n"
                          ".globl _made_by_nobody\n_made_by_nobody = 0\n")        # as a game's program has names that nobody defines
        run("clang", "--target=" + target, "-c", "-o", made_object, source)
        run(*link_command, made_object)
        made.append(Path(link_command[-1]) if sign == "~" else folder / "image.exe")
    return made


def place(name, behind=0, code=WINDOWS_CODE + MOVED):
    """An address in a function of the made-up program, as a report has it."""
    return "0x%08x" % (code + 16 * [n for n, _ in CALLS].index(name) + behind)


def functions(lines):
    """Lines without how far into its function each address is."""
    return [line.split("+")[0] for line in lines]


def ask(folder, program, text):
    """(the status, the lines it printed). Overwrites report.txt in folder."""
    (folder / "report.txt").write_text(text)
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        status = name_report.main([str(folder / "report.txt"), str(program)])
    return status, [line.strip() for line in said.getvalue().splitlines()]


def crash_line(at, stack, how="reading 0x00000010", base=0x400000 + MOVED):
    return "port windows: crash: exception 0xc0000005 at %s (image base 0x%08x); %s; stack: %s\n" % (
        at, base, how, " ".join(stack))


def thread_line(number, at, words, left_out=3):
    return "port windows: thread 0x%08x at %s (image base 0x%08x); stack pointer 0x0019f000, top 0x001a0000; stack words: %s " \
        "(%d that are no place in the program are left out)\n" % (number, at, 0x400000 + MOVED, " ".join(words), left_out)


OLD = place("made_over_long_ago", 5)
INSIDE = place("made_crashes", 1)


def check_windows(folder, program):
    """The callers are told from what older calls left on the stack, wherever Windows had put the program."""
    got = ask(folder, program, BUILD + crash_line(INSIDE, [OLD, place("made_middle", 5), OLD, place("made_outer", 5)]))
    check("Windows: the function, its callers, nothing of older calls", got[0] == 0 and [line.split(" (")[0] for line in got[1][-3:]] == [
        "in made_crashes+0x1", "called from made_middle+0x5", "called from made_outer+0x5"], got)
    leftovers = [place("made_by_pointer", 2), place("made_leftover", 5), place("made_older_leftover", 5)]
    callers = [place("made_middle", 5), place("made_outer", 5)]
    for what, stack in (("before", leftovers + callers), ("behind", callers + leftovers[1:])):
        got = ask(folder, program, crash_line(INSIDE, stack))
        check("Windows: nor of older calls that fit each other, %s the callers" % what, functions(got[1][-3:]) == [
            "in made_crashes", "called from made_middle", "called from made_outer"], got)
    check("Windows: the build stands first", ask(folder, program, BUILD + crash_line(INSIDE, []))[1][:2] == BUILD.splitlines())
    # This report uses the linker's image base, with no relocation.
    by_pointer = place("made_by_pointer", 2, WINDOWS_CODE)
    got = ask(folder, program, crash_line("0x00000000", [by_pointer], "running 0x00000000", 0x400000))
    check("Windows: a call to no code", got[0] == 0 and "in 0x00000000, outside the program" in got[1] and
          "perhaps from made_by_pointer+0x2" in got[1][-1], got)
    # made_jumps_on jumps to made_crashes without leaving a return address.
    got = ask(folder, program, crash_line(INSIDE, [OLD] + [place(name, 5) for name in (
        "made_calls_the_jump", "made_start", "made_earlier", "made_first")]))
    check("Windows: a function that was jumped to", functions(got[1][-4:]) == [
        "perhaps from made_calls_the_jump", "called from made_start", "called from made_earlier", "called from made_first"], got)
    twice = place("made_by_pointer", 2)
    got = ask(folder, program, crash_line("0x7bc10000", [twice, twice, OLD, twice]))
    check("Windows: one call by a pointer that lies there more than once", sum("made_by_pointer" in line for line in got[1]) == 1, got)


def check_threads(folder, program):
    """The list of threads behind a crash has more of the stack than the crash's own line, and where the others were."""
    text = crash_line(INSIDE, [place("made_middle", 5)]) + \
        "port windows: the threads at the crash: 2 (the report's own left out), each held still in turn; up to 256 stack words each, " \
        "from the stack pointer up\n" + thread_line(0x24, INSIDE, [
            place("made_middle", 1), place("made_middle", 5), place("made_middle"), place("made_outer", 5), INSIDE, INSIDE, INSIDE]) + \
        thread_line(0x28, "0x7bc10000", [place("made_by_pointer", 2)])
    got = ask(folder, program, text)
    check("Windows: more callers from the list of threads, and the other thread", got[0] == 0 and functions(got[1][-4:]) == [
        "in made_crashes", "called from made_middle", "called from made_outer",
        "thread 0x00000028: in 0x7bc10000, outside the program <- made_by_pointer"], got)
    got = ask(folder, program, text + text)
    check("Windows: two games in one report", got[0] == 0 and sum(line.startswith("port windows: crash") for line in got[1]) == 2, got)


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
            ("the program's own end", "the game crashed: the program stopped itself (signal 6)", "called from made_middle")):
        got = ask(folder, program, "port runtime: " + line + callers)
        lines = functions(line for line in got[1] if line.startswith(("in ", "called from ")))
        check("Linux: %s" % what, got[0] == 0 and lines[0] == first and
              lines[-2:] == ["called from made_middle", "called from made_outer"], got)


def check_links_lines(folder, program):
    """Check that the signal handler's frames work alone and extend the runtime's
    caller list without counting the same crash twice."""
    inside, middle, outer = (place(name, offset, LINUX_CODE)
                             for name, offset in (("made_crashes", 1), ("made_middle", 5), ("made_outer", 5)))
    link = "port link: signal 0x0000000b at %s, address 0x00000010, error 0x00000004, trap 0x0000000e\n" \
        "port link: registers eax 0x0000000c\nport link: stack 0x00000000\n" % inside + \
        "".join("port link: frame %s\n" % at for at in (middle, outer, "0xee906cb9"))
    words = "port runtime: the game crashed: a bad address (signal 11), a read of 0x00000010, at %s; callers %s\n" % (inside, middle)
    second = link.replace(inside, place("made_start", 1, LINUX_CODE))
    for what, text, crashes in (("alone", link, 1),
                                ("behind the runtime's line", words + link, 1),
                                ("of two games", words + link + second, 2)):
        got = ask(folder, program, text)
        check("Linux: the link's own lines, %s" % what, got[0] == 0 and len(got[1]) == 5 * crashes and functions(got[1][2:5]) == [
            "in made_crashes", "called from made_middle", "called from made_outer"] and
              ("the game crashed" in got[1][1]) == (words in text), got)


def check_refused(folder, linux, windows):
    """Check the exit status and explanation for each unusable input and for a report without a crash.
    Deletes the Windows program's map."""
    # None of these offsets follows the direct call at the start of its function.
    line = crash_line(INSIDE, [place("made_middle", 6), place("made_outer", 9), place("made_start", 1)])
    got = ask(folder, windows, BUILD + line)
    check("another program", got[0] == 2 and "of another program than" in got[1][0] and "0123456789" in got[1][0] and len(got[1]) == 1, got)
    got = ask(folder, linux, line)
    check("the other system's program", got[0] == 2 and "the other system" in got[1][0], got)
    got = ask(folder, windows, BUILD + "port link: a line\n")
    check("no crash", got[0] == 1 and "no crash" in got[1][-1], got)
    windows.with_suffix(".map").unlink()
    got = ask(folder, windows, line)
    check("a Windows program without its names", got[0] == 2 and "image.map" in got[1][0], got)
    got = ask(folder, folder / "report.txt", line)
    check("no program", got[0] == 2 and "no 32-bit program" in got[1][0], got)


def main():
    with tempfile.TemporaryDirectory(prefix="name-report-") as name:
        folder = Path(name)
        linux, windows = programs(folder)
        check_windows(folder, windows)
        check_threads(folder, windows)
        check_linux(folder, linux)
        check_links_lines(folder, linux)
        check_refused(folder, linux, windows)
    print("FAILED: %d" % len(fails) if fails else "all checks passed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
