#!/usr/bin/env python3
"""port/link/link_test.py: a check of port/link.py's run machinery.

It compiles one small file as a game file is compiled (port/link.py's
command for the chosen compiler), calling functions nothing defines with
every calling convention the game uses, reads the stack pointer around each
call, and links it with port/link.py's generated stand-ins three times:

  through  every stand-in reports its first call and returns zero; the
           stack pointer must be the same after each call as before it (a
           stand-in pops its arguments as its convention does), and the
           calls must be reported once each, in order
  stop     the first call stops the run with port/link.py's exit status and
           names the function and its caller
  fault    a read of a global nothing defines faults; the stand-ins'
           handler reports the signal, the address 0 and the processor's
           error code, which port/link.py's fault_note reads as a read
           (and, with the globals left at 0, names them)
  globals  the same read with port/link.py's zero-filled stand-ins for the
           missing globals, sized from their declarations (a plain one by
           sizeof, an array declared without a bound by its element, one
           whose type the first file leaves incomplete in the next file
           that uses it): the read gives zero and the run ends normally;
           then a write 0x14 bytes past a pointer the program holds as zero
           faults, and fault_note names it a write past a null pointer, not
           a missing global (none is left at 0 in that image)
  objects  in the run that goes through, the creating calls (an argument
           declared as a pointer to a pointer, on the stack or in a
           register) hand back fresh zero-filled blocks (--fake-objects)
  names    two classes' member functions of one name, defined in two
           objects, stay two functions in the link (every run checks it
           first): GNU ld reads the Microsoft names '?f@a@@QAEJXZ' and
           '?f@b@@QAEJXZ' (no parameters) as versions of one symbol '?f', so
           the two clash (and with --allow-multiple-definition one takes
           every call);
           port/link.py links renamed copies of the objects
  time     a run still going at the time limit is stopped by a signal the
           stand-ins' handler reports, with where the run was; and a run
           waiting in a system call at the time limit: port/link.py's
           snapshot of its threads shows the main thread waiting, with the
           caller (main) on its stack
  traps    a fault with no address, named from the faulting instruction:
           the compiler's trap for unreachable code (ud2, an invalid
           instruction) and an aligned SSE store to an address that is not
           16-byte aligned (a general protection fault)
  files    port/link.py's file trace (--trace-files): a traced run's opens
           of files in its drive folders, by drive, with failed opens and
           opens for writing (skipped without strace)
  exit     port/link/start.cpp's end of a run: the game's main exits with a
           status after registering an exit-time function; the status
           stays, that function runs, and a static object's destructor
           (which the console never runs) does not; with a plain main it
           does (the control)
  progress what a run reached (--run's progress.tsv): a program that
           counts frames and draw calls in the graphics device's own state
           record, built with port/graphics's C command, is read while it
           runs; and the summary's mixer line (the first move after the
           mixer's first value, or none)
  pad      the scripted gamepad (--press, port/link/pad.c) linked with a
           stand-in for the runtime's gamepad calls: it plugs one gamepad
           in, presses each button of its script at its time for its hold,
           in the order of the times, and leaves out an entry it cannot read
  cleanup  what a run leaves (--keep-run-files keeps it): the drive
           folders the run made are deleted, a folder that was there before
           and one a HALO2_PORT_DRIVE_<LETTER> folder stands in for are
           not, and so is the frame file; frame_numbers reads a made-up
           frame's size, pixels not black and distinct colours

Run from the repository root, with Python 3, the compilers and no Wine:

  python3 port/link/link_test.py                     # clang, msvc-elf (the port's compiler)
  python3 port/link/link_test.py --compiler gcc      # GCC, the probe's command

Files go to build/port/link-test/. Exit status 0 when every check passes.
"""

import argparse
import importlib.util
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent

# The test file. Each call is between two reads of the stack pointer. It
# is built as the game is, without optimisation: then the code restores the
# stack pointer after every statement (an optimised build may fold one
# call's argument space into the next, so two reads can differ), and a
# stand-in that pops too much or too little shows as a difference. The calls cover a C call, a
# standard call, a fast call with stack arguments, a fast call with a
# float argument (which travels on the stack), a member function, a
# standard-call member function, and a float result.
TEST_SOURCE = r"""
// generated by port/link/link_test.py
struct port_test_class
{
	long member(long a, long b, long c);
	long __stdcall std_member(long a, long b);
	long __fastcall fast_member(long a, long b);
};
extern "C" long __cdecl port_test_c(long a);
extern "C" long __stdcall port_test_std(long a, long b, long c);
extern "C" long __fastcall port_test_fast(long a, long b, long c, long d);
long __stdcall port_test_cpp_std(long a, float b, double c);
long __fastcall port_test_cpp_fast(long a, float b, long c, long d);
float port_test_cpp_float(long a, long b, long c);
long __fastcall port_test_wide(__int64 a, long b, long c);
long __stdcall port_test_small(bool a, short b, char c);
extern "C" long __stdcall port_test_make(long a, port_test_class **out, long c);
long __fastcall port_test_cpp_make(long a, long b, void **out);
long __fastcall port_test_reg_make(void **out, long b);
extern long port_test_global;
extern long port_test_array[];

struct port_test_left { long same(); };
struct port_test_right { long same(); };
long port_test_left::same() { return 2; }      /* the other in SECOND_SOURCE */

#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
static volatile long port_test_spin_count;
static long *volatile port_test_null;      /* a pointer the program holds as zero */
static char port_test_bytes[64] __attribute__((aligned(16)));

extern "C" int __cdecl port_test_main(int argc, char **argv) __asm__("main");

static int __attribute__((noinline)) port_test_calls(int fault)
{
	int bad = 0;
	long before, after;
	port_test_class object;
	if (fault == 2)
		for (;;)
			port_test_spin_count++;     /* still going at the time limit */
	if (fault == 4)
		for (;;)
			__asm__ __volatile__("int $0x80" : : "a"(29));   /* waits in a system call (pause) */
	if (fault == 3)
	{
		port_test_null[5] = 7;          /* a write 0x14 bytes past a null pointer */
		return 0;
	}
	if (fault == 5)
		__asm__ __volatile__("ud2");    /* the compiler's trap for unreachable code */
	if (fault == 6)
	{
		/* an aligned SSE store 4 bytes past a 16-byte boundary */
		__asm__ __volatile__("xorps %%xmm0, %%xmm0\n\tmovaps %%xmm0, (%0)" : : "r"(port_test_bytes + 4) : "memory");
		return 0;
	}
	if (fault)
		return (int)(port_test_global + port_test_array[5]);
	PORT_TEST_SP(before); port_test_c(1); PORT_TEST_SP(after); bad |= (before != after) << 0;
	PORT_TEST_SP(before); port_test_std(1, 2, 3); PORT_TEST_SP(after); bad |= (before != after) << 1;
	PORT_TEST_SP(before); port_test_fast(1, 2, 3, 4); PORT_TEST_SP(after); bad |= (before != after) << 2;
	PORT_TEST_SP(before); port_test_cpp_std(1, 2.0f, 3.0); PORT_TEST_SP(after); bad |= (before != after) << 3;
	PORT_TEST_SP(before); port_test_cpp_fast(1, 2.0f, 3, 4); PORT_TEST_SP(after); bad |= (before != after) << 4;
	PORT_TEST_SP(before); float f = port_test_cpp_float(1, 2, 3); PORT_TEST_SP(after);
	bad |= (before != after || (PORT_TEST_FLOAT_RESULT && f != 0.0f)) << 5;
	PORT_TEST_SP(before); object.member(1, 2, 3); PORT_TEST_SP(after); bad |= (before != after) << 6;
	PORT_TEST_SP(before); object.std_member(1, 2); PORT_TEST_SP(after); bad |= (before != after) << 7;
	PORT_TEST_SP(before); object.fast_member(1, 2); PORT_TEST_SP(after); bad |= (before != after) << 8;
	PORT_TEST_SP(before); port_test_wide(1, 2, 3); PORT_TEST_SP(after); bad |= (before != after) << 9;
	PORT_TEST_SP(before); port_test_small(true, 2, 3); PORT_TEST_SP(after); bad |= (before != after) << 10;
	void *made[4] = {0, 0, 0, 0};
	PORT_TEST_SP(before); port_test_make(1, (port_test_class **)&made[0], 3); PORT_TEST_SP(after);
	bad |= (before != after) << 11;
	PORT_TEST_SP(before); port_test_cpp_make(1, 2, &made[1]); PORT_TEST_SP(after); bad |= (before != after) << 12;
	PORT_TEST_SP(before); port_test_reg_make(&made[2], 2); PORT_TEST_SP(after); bad |= (before != after) << 13;
	port_test_make(1, (port_test_class **)&made[3], 3);
	/* the stand-in objects: each call hands back a fresh zero-filled block */
	if (PORT_TEST_FAKE && (!made[0] || !made[1] || !made[2] || !made[3] || made[0] == made[3] ||
	                       made[0] == made[1] || made[1] == made[2] || *(long *)made[3] != 0))
		bad |= 1 << 14;
	port_test_c(2);
	return bad;
}

extern "C" int __cdecl port_test_main(int argc, char **argv)
{
	port_test_left left;
	port_test_right right;
	if (left.same() != 2 || right.same() != 3)
		return PORT_TEST_SAME_STATUS;    /* the two functions became one */
	if (argc > 1 && argv[1][0] == 'u')
		return port_test_calls(5);      /* "unreachable" */
	if (argc > 1 && argv[1][0] == 'a')
		return port_test_calls(6);      /* "aligned" */
	int bad = port_test_calls(argc > 4 ? 4 : argc > 3 ? 3 : argc > 2 ? 2 : argc > 1);
	if (argc > 1)
		return 0;
	for (int i = 0; i < 16; i++)
		if (bad & (1 << i))
			return i + 1;            /* the first call that moved the stack pointer */
	return 0;
}
"""

# the second file: another class's member function of the same name,
# defined in its own object as two game files would
SECOND_SOURCE = r"""
// generated by port/link/link_test.py
struct port_test_right { long same(); };
long port_test_right::same() { return 3; }
"""

# a global whose type the first file that uses it leaves incomplete and a
# second file completes: port/link.py measures it in the second (20 bytes)
SHAPE_FIRST = r"""
// generated by port/link/link_test.py
struct port_test_shape;
extern port_test_shape port_test_shaped;
void *port_test_shape_address() { return &port_test_shaped; }
"""
SHAPE_SECOND = r"""
// generated by port/link/link_test.py
struct port_test_shape { long words[5]; };
extern port_test_shape port_test_shaped;
long port_test_shape_word() { return port_test_shaped.words[4]; }
"""

# the end of a run: the game's main (the name port/link/start.cpp calls)
# registers an exit-time function, as the port's sound device does, and
# exits with a status; a static object's destructor is registered by the
# static constructors before main. With port/link/start.cpp the status
# stays, the later function runs and the destructor does not (the console
# never runs it); with a plain main (the control) the destructor runs.
EXIT_SOURCE = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" void __cdecl exit(int status);
struct port_test_static
{
	port_test_static() {}
	~port_test_static() { write(2, "port test: destructor ran\n", 26); }
};
port_test_static port_test_object;
static void __cdecl port_test_later(void)
{
	write(2, "port test: later ran\n", 21);
}
void function_12190()
{
	atexit(port_test_later);
	exit(PORT_TEST_EXIT_STATUS);
}
"""
EXIT_PLAIN_MAIN = r"""
// generated by port/link/link_test.py: a main without port/link/start.cpp's end
void function_12190();
extern "C" int __cdecl port_test_plain_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_plain_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	function_12190();
	return 0;
}
"""
EXIT_STATUS = 7

# the file trace (port/link.py --trace-files): a host program that opens
# files by host path, as the port's runtime does: a file on d: twice, a
# file that is not there, and a file it writes on z:
FILES_SOURCE = r"""
/* generated by port/link/link_test.py */
#include <fcntl.h>
#include <unistd.h>
int main(int argc, char **argv)
{
	int fd;
	if (argc < 4)
		return 2;
	fd = open(argv[1], O_RDONLY);
	if (fd >= 0)
		close(fd);
	fd = open(argv[1], O_RDONLY);
	if (fd >= 0)
		close(fd);
	fd = open(argv[2], O_RDONLY);
	if (fd >= 0)
		close(fd);
	fd = open(argv[3], O_WRONLY | O_CREAT | O_TRUNC, 0666);
	if (fd >= 0)
	{
		if (write(fd, "x", 1) != 1)
			return 3;
		close(fd);
	}
	return 0;
}
"""

PROGRESS_SOURCE = r"""
/* generated by port/link/link_test.py: counts in the graphics device's
   state record as the device does, 20 ms a frame, a draw call from frame 10,
   then waits 0.3 s before it ends */
#define _POSIX_C_SOURCE 199309L
#include <time.h>
#include "graphics.h"
struct port_graphics_state port_graphics;
int main(void)
{
	struct timespec step = { 0, 20000000 };
	int i;
	for (i = 0; i < 60; i++)
	{
		port_graphics.swaps++;
		if (i == 10)
			port_graphics.draws = 7;
		nanosleep(&step, 0);
	}
	/* the reader reads every 0.1 s: the last counts stay for it */
	step.tv_nsec = 300000000;
	nanosleep(&step, 0);
	return 0;
}
"""

# the scripted gamepad (port/link/pad.c) with a stand-in for the runtime's
# gamepad calls: each state change written with its time, then 1.5 s for
# the script to finish
PAD_SOURCE = r"""
/* generated by port/link/link_test.py */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <time.h>
static struct timespec pad_test_start;
static double pad_test_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)(t.tv_sec - pad_test_start.tv_sec) + (double)(t.tv_nsec - pad_test_start.tv_nsec) / 1e9;
}
int port_gamepad_claim(void)
{
	return 2;
}
void port_gamepad_set_state(int port, unsigned short buttons, const unsigned char analog[8],
	short left_x, short left_y, short right_x, short right_y)
{
	int i, a = -1;
	for (i = 0; i < 8; i++)
		if (analog[i])
			a = i;
	printf("state %d %#x %d %d %.2f\n", port, buttons, a, left_x | left_y | right_x | right_y, pad_test_now());
	fflush(stdout);
}
int main(void)
{
	struct timespec wait = { 1, 500000000 };
	clock_gettime(CLOCK_MONOTONIC, &pad_test_start);
	nanosleep(&wait, 0);
	return 0;
}
"""

CALL_ORDER = ["port_test_c", "port_test_std", "port_test_fast", "port_test_cpp_std",
              "port_test_cpp_fast", "port_test_cpp_float", "member", "std_member", "fast_member",
              "port_test_wide", "port_test_small", "port_test_make", "port_test_cpp_make",
              "port_test_reg_make"]
# the exit status of a run that goes through: the first call that moved the
# stack pointer (its place in CALL_ORDER, from 1), or this for a stand-in
# object that is missing, shared or not zero
FAKE_STATUS = 15
# every run's exit status when two classes' functions of one name were linked as one
SAME_STATUS = 16


def load_link():
    spec = importlib.util.spec_from_file_location("port_link", ROOT / "port" / "link.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def check_exit(link, compile_cmd, out, drv, rename):
    """The end of a run: the game's main exits with EXIT_STATUS after
    registering an exit-time function; linked with port/link/start.cpp the
    status stays, that function runs and the static object's destructor
    does not; linked with a plain main the destructor runs (the control).
    The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    cmd = list(compile_cmd) + ["-DPORT_TEST_EXIT_STATUS=%d" % EXIT_STATUS]
    (out / "exit-game.cpp").write_text(EXIT_SOURCE)
    (out / "exit-plain-main.cpp").write_text(EXIT_PLAIN_MAIN)
    sources = (("game", out / "exit-game.cpp"), ("plain", out / "exit-plain-main.cpp"),
               ("start", ROOT / "port" / "link" / "start.cpp"))
    objs = {}
    for key, src in sources:
        obj = out / ("exit-%s.o" % key)
        q = link.run(cmd + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL exit: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
            return 1
        objs[key] = obj
    got = {}
    for mode, parts in (("start", ("start", "game")), ("plain", ("plain", "game"))):
        objects = [objs[p] for p in parts]
        if rename:
            keys = [rel(o) for o in objects]
            tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
            names, _ = link.link_name_map(tables)
            if names:
                objects, _ = link.rename_objects(objects, keys, tables, names, out / ("exit-objects-" + mode), 1)
        image = out / ("exit-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects])
        if q.returncode != 0 or not image.exists():
            print("FAIL exit: the %s link failed: %s" % (mode, q.stderr[-500:]))
            return 1
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        err = r.stderr.decode("latin-1")
        got[mode] = (r.returncode, "later ran" in err, "destructor ran" in err)
    if got["plain"][2] is not True:
        print("FAIL exit: the control (a plain main) ran no static destructor %s, so the check shows nothing" % (
            got["plain"],))
        return 1
    if got["start"] != (EXIT_STATUS, True, False):
        print("FAIL exit: with port/link/start.cpp: exit %s, the later exit-time function %s, the static "
              "destructor %s (expected exit %d, ran, did not run)" % (
                  got["start"][0], "ran" if got["start"][1] else "did not run",
                  "ran" if got["start"][2] else "did not run", EXIT_STATUS))
        return 1
    print("ok   exit: with port/link/start.cpp the run ends with exit %d, the exit-time function registered "
          "after main started runs and the static object's destructor does not (a plain main runs it)" % EXIT_STATUS)
    return 0


def check_files(link, out, cc):
    """port/link.py's file trace: a traced run of FILES_SOURCE in a fresh
    drive root lists, by drive, the file on d: (two opens), the missing one
    (a failed open) and the one written on z:. Skipped without strace. The
    number of failures (0 or 1)."""
    if not (link.find_tool("strace") or link.shutil.which("strace")):
        print("skip files: strace is not installed")
        return 0
    def rel(p):
        return os.path.relpath(p, ROOT)
    src = out / "files.c"
    src.write_text(FILES_SOURCE)
    image = out / "files.elf"
    q = link.run(cc + ["-o", rel(image), rel(src)])
    if q.returncode != 0:
        print("FAIL files: the test program does not build: %s" % q.stderr[-500:])
        return 1
    root = out / "files-root"
    if root.exists():
        link.shutil.rmtree(root)
    (root / "d" / "maps").mkdir(parents=True)
    (root / "z").mkdir()
    (root / "d" / "maps" / "test.map").write_bytes(bytes(100))
    # the run's drives are the test's own, whatever the caller's environment names
    saved = dict((k, v) for k, v in os.environ.items() if k.startswith("HALO2_PORT_DRIVE_"))
    for k in saved:
        del os.environ[k]
        link.ENV.pop(k, None)
    try:
        trace = out / "files-trace.txt"
        if trace.exists():
            trace.unlink()
        status, outs, err = link.run_image(image, out, 20, [str(root / "d" / "maps" / "test.map"),
                                                             str(root / "d" / "maps" / "missing.map"),
                                                             str(root / "z" / "out.bin")],
                                           env={"HALO2_PORT_ROOT": str(root)}, trace=trace)
        rows, other = link.traced_files(trace, root)
    finally:
        os.environ.update(saved)
        link.ENV.update(saved)
    want = [("d", "maps/test.map", 2, 0, 0, "", 100, "file"), ("d", "maps/missing.map", 1, 1, 0, "ENOENT", -1,
                                                                    "missing"),
            ("z", "out.bin", 1, 0, 1, "", 1, "file")]
    if status != 0 or rows != want:
        print("FAIL files: exit %s, traced %s, expected %s" % (status, rows, want))
        return 1
    print("ok   files: the traced run's opens by drive: %s (%d other host paths)" % (
        link.files_summary(rows), other))
    return 0


def check_progress(link, out):
    """port/link.py's progress readout: PROGRESS_SOURCE's counts read from
    the running program (frames presented 60, draw calls 7 from about
    0.2 s); then progress_summary's mixer line on made-up rows. The number
    of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    src = out / "progress.c"
    src.write_text(PROGRESS_SOURCE)
    image = out / "progress.elf"
    cc = [f for f in (link.folder_c_command("port/graphics") or
                      ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS) if f != "-c"]
    q = link.run(cc + ["-Iport/graphics", "-no-pie", "-o", rel(image), rel(src)])
    if q.returncode != 0:
        print("FAIL progress: the test program does not build: %s" % q.stderr[-500:])
        return 1
    fields, note = link.progress_fields(image, out)
    rows = []
    status, outs, err = link.run_image(image, out, 20, progress=(fields, rows))
    line, firsts = link.progress_summary(fields, rows)
    got = dict((f[0], (f[1], f[2])) for f in firsts)
    draws = got.get("draw calls", (None, 0))
    ok = status == 0 and got.get("frames presented", (None, 0))[1] == 60 and draws[1] == 7 and \
        draws[0] is not None and 0.05 < draws[0] < 1.5 and "mixer frame" in note
    mix = [("mixer frame", 0, "<Q")]
    moved = link.progress_summary(mix, [(0.0, [0]), (0.1, [20]), (0.5, [20]), (0.6, [5000])])[1][0][1]
    never = link.progress_summary(mix, [(0.0, [0]), (0.1, [20])])[1][0][1]
    if not ok or moved != 0.6 or never is not None:
        print("FAIL progress: exit %s, %s (%s); mixer moved %s, never %s" % (status, line, note, moved, never))
        return 1
    print("ok   progress: %s (%s); the mixer line: first move at %.1f s, or none" % (line, note, moved))
    return 0


def check_pad(link, out):
    """The scripted gamepad: port/link/pad.c built with the port's C
    command and PAD_SOURCE (a stand-in for the runtime's two gamepad calls),
    run with a script given out of order and with a bad entry: the start
    button at 0.2 s for 0.3 s, the A button at 0.6 s for the default 0.5 s.
    The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    src = out / "pad-host.c"
    src.write_text(PAD_SOURCE)
    image = out / "pad.elf"
    cc = [f for f in (link.folder_c_command("port/link") or
                      ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS) if f != "-c"]
    q = link.run(cc + ["-pthread", "-o", rel(image), rel(src), "port/link/pad.c"])
    if q.returncode != 0:
        print("FAIL pad: the test program does not build: %s" % q.stderr[-500:])
        return 1
    script = link.pad_script(["a-button@0.6", "start-button@0.2/0.3,nonsense@1"])
    status, outs, err = link.run_image(image, out, 20, env={"HALO2_PORT_LINK_PAD": script})
    states = [(int(p), int(b, 16), int(a), int(s), float(t)) for p, b, a, s, t in
              re.findall(r"^state (\d+) (0x[0-9a-f]+|0) (-?\d+) (-?\d+) ([0-9.]+)$", outs, re.M)]
    want = [(2, 0x10, -1, 0, 0.2), (2, 0, -1, 0, 0.5), (2, 0, 0, 0, 0.6), (2, 0, -1, 0, 1.1)]
    pads = link.PAD_LINE_RE.findall(err)
    ok = status == 0 and len(states) == len(want) and all(
        g[:4] == w[:4] and abs(g[4] - w[4]) < 0.08 for g, w in zip(states, want)) and \
        any(x.startswith("plugged into port 2") for x in pads) and \
        any(x.startswith("entry left out: nonsense") for x in pads) and \
        sum(1 for x in pads if " down at " in x) == 2
    if not ok:
        print("FAIL pad: exit %s, states %s (expected about %s), pad lines %s" % (status, states, want, pads))
        return 1
    print("ok   pad: %s: %s" % (script, "; ".join(x for x in pads if " at " in x)))
    return 0


def check_cleanup(link, out):
    """What a run leaves: remove_run_files deletes the drive folders a run
    made and the frame file, and keeps a folder that was there before and
    one a HALO2_PORT_DRIVE_<LETTER> folder stands in for; frame_numbers
    reads a made-up 4 x 2 frame. The number of failures (0 or 1)."""
    root = out / "cleanup-root"
    if root.exists():
        link.shutil.rmtree(root)
    (root / "u").mkdir(parents=True)
    (root / "u" / "kept.bin").write_bytes(b"x")
    before = set(os.listdir(root))
    for d in ("z", "n", "q"):
        (root / d).mkdir()
        (root / d / "made.bin").write_bytes(b"y")
    frame = out / "cleanup-frame.bmp"
    # 4 x 2 pixels, rows bottom up: three black, two of one colour, three others
    px = [0, 0, 0, 0x00102030, 0x00102030, 0x00ff0000, 0x0000ff00, 0xff0000ff]
    frame.write_bytes(b"BM" + link.struct.pack("<IHHI", 54 + 32, 0, 0, 54) +
                      link.struct.pack("<IiiHHIIiiII", 40, 4, 2, 1, 32, 0, 32, 0, 0, 0, 0) +
                      link.struct.pack("<8I", *px))
    numbers = link.frame_numbers(frame)
    saved = os.environ.get("HALO2_PORT_DRIVE_Q")
    os.environ["HALO2_PORT_DRIVE_Q"] = str(out)
    try:
        note = link.remove_run_files(root, before, [frame])
    finally:
        if saved is None:
            del os.environ["HALO2_PORT_DRIVE_Q"]
        else:
            os.environ["HALO2_PORT_DRIVE_Q"] = saved
    left = sorted(os.listdir(root))
    if numbers != (4, 2, 5, 5) or left != ["q", "u"] or frame.exists() or \
            not (root / "u" / "kept.bin").exists() or "z:" not in note or "frame file" not in note:
        print("FAIL cleanup: frame numbers %s (expected (4, 2, 5, 5)), left %s (expected ['q', 'u']), "
              "note %r" % (numbers, left, note))
        return 1
    link.shutil.rmtree(root)
    print("ok   cleanup: %s; a made-up frame: %d x %d, %d pixels not black, %d colours" % ((note,) + numbers))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--compiler", choices=("gcc", "clang"), default="clang")
    ap.add_argument("--target", default=None)
    ap.add_argument("--no-rename", action="store_true",
                    help="link the Microsoft-named object as it is (shows the names check failing)")
    args = ap.parse_args()
    link = load_link()
    probe = link.load_probe()
    if args.target is None:
        args.target = "msvc-elf" if "msvc-elf" in link.probe_attr(probe, "CLANG_TARGETS", {}) \
            else "i686-linux-gnu"
    ns = argparse.Namespace(compiler=args.compiler, target=args.target, std=None, cc=None,
                            host_headers=False, game_build=False)
    link.ensure_shims(probe)
    cmd, source = link.base_command(ns, probe)
    ms_names = args.compiler == "clang" and "msvc" in args.target
    # a Linux name does not record a function's result type, so its stand-in
    # cannot leave 0.0 on the x87 stack for a float result (the caller reads
    # an empty stack: not a number); a Microsoft name does
    cdecl_default = link.cdecl_default_of([c for c in cmd if c != "-fsyntax-only"])
    compile_cmd = [c for c in cmd if c != "-fsyntax-only"] + \
        ["-DPORT_TEST_FLOAT_RESULT=%d" % (1 if ms_names else 0),
         "-DPORT_TEST_FAKE=%d" % (1 if ms_names or cdecl_default else 0),
         "-DPORT_TEST_SAME_STATUS=%d" % SAME_STATUS]
    out = ROOT / "build" / "port" / "link-test"
    out.mkdir(parents=True, exist_ok=True)
    src = out / "calls.cpp"
    src.write_text(TEST_SOURCE)
    obj = out / "calls.o"
    p = link.run(compile_cmd + ["-c", "-o", os.path.relpath(obj, ROOT), os.path.relpath(src, ROOT)])
    if p.returncode != 0:
        print("the test file does not compile:\n" + p.stderr[-2000:])
        return 1
    src2 = out / "second.cpp"
    src2.write_text(SECOND_SOURCE)
    obj2 = out / "second.o"
    p = link.run(compile_cmd + ["-c", "-o", os.path.relpath(obj2, ROOT), os.path.relpath(src2, ROOT)])
    if p.returncode != 0:
        print("the second test file does not compile:\n" + p.stderr[-2000:])
        return 1
    print("compiled as a game file (%s)" % source)
    second = set(name for name, t, size in link.read_symbols(obj2) if t not in link.UNDEF_TYPES)
    missing = [name for name, t, size in link.read_symbols(obj) if t in link.UNDEF_TYPES
               and name.startswith(("port_test", "_port_test", "@port_test", "?", "_Z"))
               and name not in second]
    dem = link.demangle_all(missing)
    funcs, data = [], []
    for n in sorted(missing):
        d = dem.get(n, n)
        if ms_names and not n.startswith("?"):
            d = link.c_name(n)                # as port/link.py names them
        if "port_test_global" in d or "port_test_array" in d:
            data.append(n)
            continue
        pops, fret = link.callee_pops(n, d, ms_names, cdecl_default)
        funcs.append((n, d, "test", pops, fret))
    failures = 0
    unsure = [f for f in funcs if f[3] is None]
    if unsure and (ms_names or cdecl_default):
        print("FAIL: no argument size for %s" % ", ".join(f[1] for f in unsure))
        failures += 1
    drv = (["g++", "-m32"] if args.compiler == "gcc" else ["clang++", "--target=i686-linux-gnu"] +
           (["-fuse-ld=bfd"] if ms_names else []))
    asm = ["gcc", "-m32"] if args.compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]

    # the stand-in objects: the argument places each creating call's
    # declaration gives (a C name's from the source text, as port/link.py
    # reads the game's and the port's headers)
    index = link.SourceIndex()
    index.scan_file(os.path.relpath(src, ROOT), TEST_SOURCE)
    tdefs = link.all_typedefs(index)
    fills = {}
    for f in funcs:
        if f[3] is not None:
            slots = link.fake_object_slots(f[0], f[1], ms_names, index, tdefs, cdecl_default)
            if slots:
                fills[f[0]] = slots
    makers = [f[1] for f in funcs if re.search(r"port_test_(cpp_|reg_)?make\b", f[1])]
    if (ms_names or cdecl_default) and sorted(f[1] for f in funcs if f[0] in fills) != sorted(makers):
        print("FAIL objects: argument places found for %s, expected %s" % (
            sorted(f[1] for f in funcs if f[0] in fills), sorted(makers)))
        failures += 1
    elif ms_names or cdecl_default:
        print("ok   objects: places for %s" % ", ".join("%s %s" % (link.strip_params(f[1]).split()[-1], [
            x if isinstance(x, str) else "%d(%%esp)" % x for x in fills[f[0]]]) for f in funcs if f[0] in fills))

    # the missing globals' sizes, as port/link.py measures them
    gl = []
    if data:
        rel = os.path.relpath(src, ROOT)
        items = [(n, link.name_parts(dem.get(n, n), n)[0] if n.startswith(("?", "_Z")) else link.c_name(n),
                  [rel]) for n in data]
        sizes = link.global_sizes(compile_cmd, out, items, 1)
        want = {"port_test_global": (4, "whole", rel), "port_test_array": (4, "element", rel)}
        for n, q, _ in items:
            got = sizes.get(n)
            exp = want.get(q.split("::")[-1])
            if got != exp:
                print("FAIL globals: %s measured %s, expected %s" % (q, got, exp))
                failures += 1
            else:
                print("ok   globals: %s measured %d bytes (%s)" % (q, got[0], got[1]))
            gl.append((n, got[0] if got and got[1] == "whole" else link.GLOBAL_FLOOR))
    # a type incomplete in the first file that uses the global: the next file
    shape = []
    for name, text in (("shape-first.cpp", SHAPE_FIRST), ("shape-second.cpp", SHAPE_SECOND)):
        (out / name).write_text(text)
        shape.append(os.path.relpath(out / name, ROOT))
    got = link.global_sizes(compile_cmd, out / "shape", [("shape", "port_test_shaped", shape)], 1).get("shape")
    if got != (20, "whole", shape[1]):
        print("FAIL globals: port_test_shaped measured %s, expected 20 bytes in %s" % (got, shape[1]))
        failures += 1
    else:
        print("ok   globals: port_test_shaped measured %d bytes in the second file (its type is incomplete "
              "in the first)" % got[0])

    # the link's names: a Microsoft-named object is linked as a renamed copy
    link_names, unlink, link_objs = {}, {}, [obj, obj2]
    if ms_names and not args.no_rename:
        keys = [os.path.relpath(o, ROOT) for o in (obj, obj2)]
        tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
        link_names, unlink = link.link_name_map(tables)
        if link_names:
            link_objs, note = link.rename_objects([obj, obj2], keys, tables, link_names,
                                                  out / "link-objects", 1)
            renamed = link_objs != [obj, obj2]
            print("ok   names: %s" % note if renamed else "FAIL names: " + note)
            failures += not renamed

    def build(mode):
        s = out / ("stand-ins-%s.s" % mode)
        s.write_text(link.standins_text(funcs, through=(mode in ("through", "globals")),
                                        globals_=gl if mode == "globals" else (),
                                        fills=fills if mode == "through" else None,
                                        names=link_names))
        so = out / ("stand-ins-%s.o" % mode)
        q = link.run(asm + ["-c", "-o", os.path.relpath(so, ROOT), os.path.relpath(s, ROOT)])
        if q.returncode != 0:
            return None, "the stand-ins do not assemble: " + q.stderr[-500:]
        image = out / ("calls-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", os.path.relpath(image, ROOT), os.path.relpath(so, ROOT),
                            "-Wl,--warn-unresolved-symbols"] + [os.path.relpath(o, ROOT) for o in link_objs])
        if q.returncode != 0 or not image.exists():
            return None, "the link failed: " + q.stderr[-500:]
        return image, ""

    def run(image, *extra):
        r = subprocess.run([str(image)] + list(extra), capture_output=True, timeout=30,
                           stdin=subprocess.DEVNULL)
        return r.returncode, r.stderr.decode("latin-1")

    # through: every call returns, the stack is balanced, each is reported once in order
    image, why = build("through")
    if image is None:
        print("FAIL through: " + why)
        failures += 1
    elif not unsure:
        status, err = run(image)
        names = re.findall(r"port link: missing test: (.*) \[", err)
        order = [next((c for c in CALL_ORDER if re.search(r"\b%s\b" % c, n)), n) for n in names]
        fault = re.search(r"port link: signal .*", err)
        if fault:
            print("FAIL through: the run faulted after the calls (%s), so a stand-in left the stack "
                  "unbalanced" % fault.group(0))
            failures += 1
        elif status == SAME_STATUS:
            print("FAIL names: two classes' functions of one name were linked as one")
            failures += 1
        elif status == FAKE_STATUS:
            print("FAIL objects: a creating call did not hand back a fresh zero-filled block")
            failures += 1
        elif status != 0:
            bad = CALL_ORDER[status - 1] if 0 < status <= len(CALL_ORDER) else "?"
            print("FAIL through: the stack pointer moved across %s, the first that did (exit %d)" % (
                bad, status))
            failures += 1
        else:
            print("ok   through: the stack pointer is the same across all %d calls" % len(CALL_ORDER))
            if fills:
                print("ok   objects: each creating call handed back a fresh zero-filled block")
        if order != CALL_ORDER:
            print("FAIL through: reported %s, expected %s" % (order, CALL_ORDER))
            failures += 1
        else:
            print("ok   through: each call reported once, in order (%d reports)" % len(names))
    else:
        print("skip through: a Linux name records no convention, and this command %s" % (
            "keeps __stdcall and __fastcall" if link.conventions_kept([c for c in cmd if c != "-fsyntax-only"])
            else "has the fastcall default"))

    # stop: the first call ends the run and names its caller
    image, why = build("stop")
    if image is None:
        print("FAIL stop: " + why)
        failures += 1
    else:
        status, err = run(image)
        m = re.search(r"port link: missing test: (.*) \[(.*)\]\nport link: called from 0x([0-9a-f]{8})", err)
        if status == SAME_STATUS:
            print("FAIL names: two classes' functions of one name were linked as one")
            failures += 1
        elif status != link.STOP_EXIT or not m or "port_test_c" not in m.group(1):
            print("FAIL stop: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            syms = [(a, unlink.get(n, n)) for a, n in link.text_symbols(image)]
            name, off = link.symbol_at(syms, int(m.group(3), 16) - 1)
            if name and "port_test_calls" in link.demangle_all([name]).get(name, name):
                print("ok   stop: exit %d at %s, called from %s+0x%x" % (status, m.group(1), name, off))
            else:
                print("FAIL stop: the caller maps to %s" % name)
                failures += 1

        # fault: a missing global is at address 0
        status, err = run(image, "fault")
        f = link.FAULT_RE.search(err)
        if status != link.STOP_EXIT or not f or int(f.group(1), 16) != 11 or int(f.group(3), 16) >= 0x1000:
            print("FAIL fault: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            syms = [(a, unlink.get(n, n)) for a, n in link.text_symbols(image)]
            name, off = link.symbol_at(syms, int(f.group(2), 16))
            sig, ip, addr, ferr, ftrap = (int(x, 16) if x else None for x in f.groups())
            note = link.fault_note(sig, ip, addr, ferr, ftrap, len(data))
            if link.fault_access(sig, ferr, ftrap) != "read" or "missing global" not in note:
                print("FAIL fault: error 0x%s, trap 0x%s read as %r" % (f.group(4), f.group(5), note))
                failures += 1
            else:
                print("ok   fault: signal 11 in %s+0x%x: %s" % (name, off, note))

        # traps without an address: the compiler's unreachable trap and an
        # aligned SSE store to an address that is not aligned, named from
        # the faulting instruction
        for mode, sig_want, trap_want, op_want, words in (
                ("unreachable", 4, link.INVALID_OPCODE_TRAP, "ud2", "unreachable"),
                ("aligned", 11, link.PROTECTION_TRAP, "movaps", "16-byte aligned")):
            status, err = run(image, mode)
            f = link.FAULT_RE.search(err)
            if status != link.STOP_EXIT or not f:
                print("FAIL %s: exit %s, standard error %r" % (mode, status, err[:300]))
                failures += 1
                continue
            sig, ip, addr, ferr, ftrap = (int(x, 16) if x else None for x in f.groups())
            insn = link.instruction_at(image, ip)
            note = link.fault_note(sig, ip, addr, ferr, ftrap, 0, insn)
            if sig != sig_want or ftrap != trap_want or not insn or insn.split()[0] != op_want or \
                    words not in note:
                print("FAIL %s: signal %d, trap %s, instruction %r read as %r" % (mode, sig, ftrap, insn, note))
                failures += 1
            else:
                print("ok   %s: signal %d, trap %d at `%s`: %s" % (mode, sig, ftrap, insn, note[:90]))

    # globals: with their stand-ins the same read gives zero
    image, why = build("globals")
    if image is None:
        print("FAIL globals: " + why)
        failures += 1
    elif len(gl) != 2:
        print("FAIL globals: %d missing globals found, expected 2" % len(gl))
        failures += 1
    else:
        status, err = run(image, "fault")
        if status != 0 or "port link: signal" in err:
            print("FAIL globals: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            print("ok   globals: the reads give zero with %s" % ", ".join("%d bytes" % b for n, b in gl))
        # null: no missing global is at 0 here, so a low address is a null pointer's
        status, err = run(image, "fault", "null", "write")
        f = link.FAULT_RE.search(err)
        if status != link.STOP_EXIT or not f or int(f.group(1), 16) != 11 or int(f.group(3), 16) != 0x14:
            print("FAIL null: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            sig, ip, addr, ferr, ftrap = (int(x, 16) if x else None for x in f.groups())
            note = link.fault_note(sig, ip, addr, ferr, ftrap, 0)
            if link.fault_access(sig, ferr, ftrap) != "write" or "past a null pointer" not in note or \
                    "no missing global" not in note:
                print("FAIL null: error 0x%s, trap 0x%s read as %r" % (f.group(4), f.group(5), note))
                failures += 1
            else:
                print("ok   null: %s" % note)

    # time: a run still going at the time limit reports where it was
    image, why = build("stop")
    if image is not None:
        status, outs, err = link.run_image(image, out, 2, ["fault", "spin"])
        f = re.search(r"port link: signal 0x([0-9a-f]{8}) at 0x([0-9a-f]{8})", err)
        syms = [(a, unlink.get(n, n)) for a, n in link.text_symbols(image)]
        name = link.symbol_at(syms, int(f.group(2), 16))[0] if f else None
        if status is not None or not f or int(f.group(1), 16) != link.TIME_SIGNAL or \
                "port_test_calls" not in (link.demangle_all([name]).get(name, name) if name else ""):
            print("FAIL time: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            print("ok   time: at the time limit the run was in %s" % name)
        snaps = []
        status, outs, err = link.run_image(image, out, 2, ["fault", "wait", "in", "a", "call"], threads=snaps)
        main_t = [t for t in snaps if t[1]]
        found = []
        if main_t and main_t[0][5]:
            data = main_t[0][5]
            for i in range(0, len(data) - 3, 4):
                a = int.from_bytes(data[i:i + 4], "little")
                n, off = link.symbol_at(syms, a - 1)
                if n and off < 0x10000 and any(lo < a <= hi for lo, hi in link.exec_ranges(image)):
                    found.append(link.demangle_all([n]).get(n, n))
        if status is not None or not main_t or main_t[0][2] != 29 or "main" not in found:
            print("FAIL threads: exit %s, main thread %s, code on its stack %s" % (
                status, main_t[0][:5] if main_t else None, found[:6]))
            failures += 1
        else:
            print("ok   threads: at the time limit the main thread was %s, with %s on its stack (%d threads)" % (
                link.WAIT_WORDS.get(main_t[0][2]), ", ".join(found[:3]), len(snaps)))

    # exit: the end of a run skips the game's exit-time destructors (port/link/start.cpp)
    failures += check_exit(link, compile_cmd, out, drv, ms_names and not args.no_rename)
    # files: the file trace of a run (--trace-files)
    failures += check_files(link, out, asm)
    # progress: what a run reached, read from the devices' counters (--run)
    failures += check_progress(link, out)
    # pad: the scripted gamepad (--press)
    failures += check_pad(link, out)
    # cleanup: the run's generated files deleted once read, and the frame's numbers
    failures += check_cleanup(link, out)
    print("%d failures" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
