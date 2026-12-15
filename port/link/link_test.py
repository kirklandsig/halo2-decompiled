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
  chain    a null write under a function whose frame is 2 KB: the fault
           report's stack words end inside that frame, and the frame
           pointer chain the handler follows names every caller up to main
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
           16-byte aligned (a general protection fault), whose operand's
           address is named from the registers the handler reports: the
           global it falls in, and how far past a 16-byte boundary
  abort    a run that stops itself (abort, signal 6) after the port
           runtime's refusal of a release: the handler reports it as it
           does a fault; the refused address is named as the image's global
           and the caller as the image's function, and where it stopped
           (outside the image's code) by the run's memory map
  stopped  a main thread still running at the time limit, read again with
           the run stopped: where it was
  sample   a run sampled while it goes (--sample): the main thread, three
           calls deep and running, read with the run stopped each time: its
           place and its call chain, innermost first, with no stale entry;
           and the game's script threads, from a stand-in laid out as the
           game's headers lay out the script runtime: the game time, the
           sleeping thread, its script and the function its frame evaluates;
           and the watched values (--watch): a field through a global's
           pointer, a global's own value, and a name the image lacks
  alignment every global keeps its object's alignment in the image
           (port/link.py's alignment.tsv), a 16-byte aligned one listed
  files    port/link.py's file trace (--trace-files): a traced run's opens
           of files in its drive folders, by drive, with failed opens and
           opens for writing (skipped without strace)
  exit     port/link/start.cpp's end of a run: the game's main exits with a
           status after registering an exit-time function; the status
           stays, that function runs (as the runtime's own, which stops
           the gamepad's motors, is registered and runs), and a static
           object's destructor (which the console never runs) does not;
           with a plain main it does (the control)
  standin  --stand-in: port/link/stand_ins.cpp compiled as link.py
           compiles it, with and without the stand-in asked, and linked
           with a game file that declares the global as the game does and
           port/link/start.cpp: asked, the global points at a zero-filled
           record when the game's main runs and the run's line is one
           link.py reads; not asked, the object defines nothing and the
           global stays null; and a name the file does not offer is
           refused
  portopt  --port-opt: the port's C command with its optimisation level
           replaced (one -O flag, the rest kept in order), and the software
           pixel stage's file compiles with its folder's command at -O3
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
  windows  the Windows mode's own parts (--windows; no Windows program is
           run): a COFF name as the ELF objects spell it, the linker's map
           read back, what a tree without the recipe's pieces is told; the
           Windows run's stand-ins compiled for a COFF target define each
           missing name exactly and import only the write and the exit
           they use; port/link/start.cpp defines main in an ELF object and
           _main in a COFF one (skipped without clang's Windows target)
  bridge   a Linux-named link (GCC, clang's linux target) only: a game
           file calls a standard call, a fast call and a C++ standard call
           by their Linux names, and port code defines them under their
           Microsoft names only (_name@8, @name@12, ?name@@YG...);
           port/link.py's linux_names() checks each declaration, writes the
           jumps, and the linked program's results and stack pointer come
           out as the calls' own; a fourth name the game declares with 4
           bytes of arguments while the port defines @8 is not bridged
  members  a Linux-named link only: a game file calls an object whose
           table of virtual functions it builds by hand from standard
           calls, and a C++ replacement (as port/link/member_tables.cpp)
           takes the object's place (port_replacements, the game's own
           definition made weak in the link copy); and it uses a class
           whose constructor, member, static datum and table of virtual
           functions the port's C code defines under Microsoft names with
           __thiscall, built with the host's member call (linux_names
           bridges the members and the table, and renames the datum). Each
           result and the stack pointer come out as the calls' own; linked
           without the replacement, the hand-built object's calls do not
  runtime  the game's C runtime calls: a game file calls each name
           port/link/game_runtime.c defines as the game does (memcpy as
           an aggregate's copy, atexit as a static object's destructor
           registration), linked through port/link.py's plan
           (game_runtime_plan), which points its calls at the file's
           port_game_ definitions: each call gives the meaning the game
           relies on, with the stack pointer the same after it, and the
           game object's copy names none of them plainly; then with
           --count-calls' entries in front, the run's reader counts each
           name as often as the program called it
  output   run.log keeps the last part of a long standard output; the
           whole of it goes to run-stdout.txt byte for byte, and a later
           run whose output fits deletes that file

Run from the repository root, with Python 3, the compilers and no Wine:

  python3 port/link/link_test.py                     # clang, msvc-elf (the port's compiler)
  python3 port/link/link_test.py --compiler gcc      # GCC, the probe's command

Files go to build/port/link-test/. Exit status 0 when every check passes.
"""

import argparse
import importlib.util
import os
import re
import shutil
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

/* the port runtime's refusal (port/compat/msvc_runtime.c's operator delete
   of an address its new did not return), as it says it and stops */
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" void __cdecl abort(void);
extern "C" int __cdecl usleep(unsigned long microseconds);

#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
static volatile long port_test_spin_count;
static long *volatile port_test_null;      /* a pointer the program holds as zero */
static char port_test_bytes[64] __attribute__((aligned(16)));
/* globals of two alignments, after a byte: each keeps its object's in the image */
char port_test_byte = 1;
long port_test_aligned[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
long port_test_plain[3] = {5, 6, 7};

static void __attribute__((noinline)) port_test_refuse(void *block)
{
	char message[192];
	int n = snprintf(message, sizeof(message), "port runtime: operator delete of 0x%08lX, called from 0x%08lX: "
	                 "operator new did not return this address. Stopping.\n",
	                 (unsigned long)block, (unsigned long)__builtin_return_address(0));
	write(2, message, (unsigned long)n);
	usleep(600000);                     /* the run's memory map is read meanwhile */
	abort();
}

extern "C" int __cdecl port_test_main(int argc, char **argv) __asm__("main");

/* the game's script runtime as its headers lay it out (include/hs_scheduler.h,
   include/data_array.h, include/globals.h, include/hs.h), which port/link.py's
   --sample reads: a record pool's size at 0x24, its high-water index at 0x38
   and its records at 0x44; a thread's salt, kind, script, sleep and top
   frame (0x10), its bottom frame at 0x18; a frame's next and node; a node's
   function index (+2), flags (+6), next (+8) and value (+0x10, a call's
   name node, whose next is the first argument); the game time at +8 */
struct port_test_pool
{
	char name[0x20];
	long maximum_count;
	long size;
	char unknown28[0x10];
	long high_water;
	char unknown3c[8];
	unsigned char *data;
	long bitmap;
};
struct port_test_time { char unknown00[8]; long game_time; };
struct port_test_function { short return_type; unsigned short flags; void (*evaluate)(void); };
static void __attribute__((noinline)) port_test_evaluate(void) { port_test_spin_count++; }
static port_test_function port_test_function_3 = {0, 0, port_test_evaluate};
port_test_function *g_4744e0[4] = {0, 0, 0, &port_test_function_3};
static unsigned char port_test_threads[2 * 0x418];
static unsigned char port_test_nodes[6 * 0x14];
static port_test_pool port_test_thread_pool, port_test_node_pool;
static port_test_time port_test_clock;
port_test_pool *g_4f9384 = &port_test_thread_pool;
port_test_pool *g_4f9394 = &port_test_node_pool;
port_test_time *g_510c54 = &port_test_clock;

/* one script thread (the second record): script 5, sleeping until tick 100
   at game time 40, its one frame evaluating node 2, a call of function 3
   whose one argument (node 3) is a call of function 3 with the value 7 */
static void port_test_node(int index, short function_index, unsigned char flags, long next, long value)
{
	unsigned char *n = port_test_nodes + index * 0x14;
	*(short *)n = (short)(0x70 + index);
	*(short *)(n + 2) = function_index;
	n[6] = flags;
	*(long *)(n + 8) = next;
	*(long *)(n + 0x10) = value;
}
static void port_test_scripts(void)
{
	port_test_thread_pool.size = 0x418;
	port_test_thread_pool.high_water = 2;
	port_test_thread_pool.data = port_test_threads;
	port_test_node_pool.size = 0x14;
	port_test_node_pool.high_water = 6;
	port_test_node_pool.data = port_test_nodes;
	port_test_clock.game_time = 40;
	unsigned char *t = port_test_threads + 0x418;
	*(short *)t = 0x1234;
	*(long *)(t + 4) = 5;
	*(long *)(t + 8) = 100;
	*(unsigned char **)(t + 0x10) = t + 0x18;
	*(long *)(t + 0x1c) = 2;
	port_test_node(2, 3, 0, -1, 1);      /* the call; its name is node 1 */
	port_test_node(1, 3, 1, 3, 0);       /* the name; the first argument is node 3 */
	port_test_node(3, 3, 0, -1, 4);      /* a call; its name is node 4 */
	port_test_node(4, 3, 1, 5, 0);
	port_test_node(5, 0, 1, -1, 7);      /* a value, the last argument */
}

/* three frames deep, still running at the time limit (--sample) */
static void __attribute__((noinline)) port_test_deep_b(int n)
{
	for (;;)
		port_test_spin_count += n;
}
static int __attribute__((noinline)) port_test_deep_a(int n)
{
	port_test_deep_b(n + 1);
	return n;
}

/* a null write under a function whose frame is larger than the fault
   report's stack words reach: its callers come from the frame pointer chain */
static int __attribute__((noinline)) port_test_chain_inner(int n)
{
	port_test_null[5] = n;
	return n;
}
static int __attribute__((noinline)) port_test_chain_outer(int n)
{
	volatile char block[0x800];     /* under a page: no stack probe is called */
	block[0] = (char)n;
	block[sizeof(block) - 1] = (char)n;
	return port_test_chain_inner(n) + block[0];
}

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
	if (fault == 8)
		return port_test_deep_a(fault);
	if (fault == 9)
		return port_test_chain_outer(fault);
	if (fault == 3)
	{
		port_test_null[5] = 7;          /* a write 0x14 bytes past a null pointer */
		return 0;
	}
	if (fault == 5)
		__asm__ __volatile__("ud2");    /* the compiler's trap for unreachable code */
	if (fault == 7)
	{
		port_test_refuse(port_test_bytes + 16);    /* a release the runtime refuses */
		return 0;
	}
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
	if (argc > 1 && argv[1][0] == 'r')
		return port_test_calls(7);      /* "refused" */
	if (argc > 1 && argv[1][0] == 'd')
	{
		port_test_scripts();
		return port_test_calls(8);      /* "deep" */
	}
	if (argc > 1 && argv[1][0] == 'c')
		return port_test_calls(9);      /* "chain" */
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

# the bridge (Linux names): a game file that calls three functions by their
# Linux names and keeps a fourth's address without calling it, and port
# code that defines them under Microsoft names only, as the runtimes do
BRIDGE_GAME = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" unsigned long __stdcall port_test_bridge_s(unsigned long a, unsigned long b);
extern "C" unsigned long __fastcall port_test_bridge_f(unsigned long a, unsigned long b, unsigned long c);
extern "C" unsigned long __stdcall port_test_bridge_bad(unsigned long a);
unsigned long __stdcall port_test_bridge_cpp(unsigned long a, char const *b);
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
unsigned long (__stdcall *volatile port_test_bridge_kept)(unsigned long);
extern "C" int __cdecl port_test_bridge_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_bridge_main(int argc, char **argv)
{
	unsigned long sp0, sp1, sp2, sp3, sp4, sp5;
	unsigned long r1, r2, r3;
	(void)argv;
	if (argc > 99)
		port_test_bridge_kept = port_test_bridge_bad;
	PORT_TEST_SP(sp0);
	r1 = port_test_bridge_s(5, 7);
	PORT_TEST_SP(sp1);
	PORT_TEST_SP(sp2);
	r2 = port_test_bridge_f(2, 3, 4);
	PORT_TEST_SP(sp3);
	PORT_TEST_SP(sp4);
	r3 = PORT_TEST_BRIDGE_CPP ? port_test_bridge_cpp(9, "abc") : 0;
	PORT_TEST_SP(sp5);
	char line[] = "port test: bridge 0000 0000 0000 same\n";
	unsigned long v[3] = { r1, r2, r3 };
	for (int i = 0; i < 3; i++)
		for (int k = 0; k < 4; k++)
			line[18 + i * 5 + 3 - k] = "0123456789abcdef"[(v[i] >> (4 * k)) & 15];
	if (sp0 != sp1 || sp2 != sp3 || sp4 != sp5)
		line[33] = 'D', line[34] = 'I', line[35] = 'F', line[36] = 'F';
	write(1, line, sizeof(line) - 1);
	return 0;
}
"""
BRIDGE_PORT = r"""
/* generated by port/link/link_test.py: port code that defines each call
   under its Microsoft name only, as the runtimes' PORT_EXPORT does */
unsigned long __attribute__((stdcall)) bridge_s(unsigned long a, unsigned long b) __asm__("_port_test_bridge_s@8");
unsigned long __attribute__((stdcall)) bridge_s(unsigned long a, unsigned long b) { return a * 16 + b; }
unsigned long __attribute__((fastcall)) bridge_f(unsigned long a, unsigned long b, unsigned long c)
	__asm__("@port_test_bridge_f@12");
unsigned long __attribute__((fastcall)) bridge_f(unsigned long a, unsigned long b, unsigned long c)
{
	return a * 256 + b * 16 + c;
}
unsigned long __attribute__((stdcall)) bridge_bad(unsigned long a, unsigned long b) __asm__("_port_test_bridge_bad@8");
unsigned long __attribute__((stdcall)) bridge_bad(unsigned long a, unsigned long b) { return a + b; }
unsigned long __attribute__((stdcall)) bridge_cpp(unsigned long a, char const *b)
	__asm__("?port_test_bridge_cpp@@YGKKPBD@Z");
unsigned long __attribute__((stdcall)) bridge_cpp(unsigned long a, char const *b)
{
	return a * 256 + (unsigned char)b[2];
}
"""

# the members (Linux names): a game file with an object whose table it
# builds by hand from standard calls, as src/unknown_11c9c0.cpp does, and a
# class the port's C code implements under Microsoft names, as port/library's
# page allocator is (src/unknown_081780.cpp: the game emits a partial, weak
# table for the derived class, and other files call later slots)
MEMBERS_GAME = r"""
// generated by port/link/link_test.py
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
inline void *operator new(__SIZE_TYPE__, void *where) { return where; }

class port_test_allocator
{
public:
	virtual long add(long a) { return 0; }
	virtual long mul(long a, long b) { return 0; }
};
long __stdcall port_test_add(long a) { return a + 1; }
long __stdcall port_test_mul(long a, long b) { return a * b; }
struct port_test_callbacks
{
	long (__stdcall *add)(long);
	long (__stdcall *mul)(long, long);
};
extern const port_test_callbacks port_test_callbacks_table = { port_test_add, port_test_mul };
const void *port_test_hand_object = (const void *)&port_test_callbacks_table;
port_test_allocator *volatile port_test_hand = (port_test_allocator *)&port_test_hand_object;

class port_test_library
{
public:
	port_test_library(long a);
	virtual long v0() { return 0; }
	long value;
};
class port_test_view : public port_test_library
{
public:
	virtual long v0() { return 1; }
	__forceinline port_test_view(long a) : port_test_library(a) {}
};
/* the view of the same object another file has: the slots the port fills */
class port_test_view3
{
public:
	virtual long v0();
	virtual long v1(long a);
	virtual long v2(long a, long b);
};
/* a class whose table the port writes and whose destructor is virtual: one
   slot there, two in the host's layout, so its table must be left alone */
class port_test_counted
{
public:
	virtual ~port_test_counted() {}
	virtual long v1() { return 2; }
};
port_test_counted port_test_counted_object;
class port_test_device
{
public:
	long scale(long b);
	static long count;
	long value;
};

extern "C" int __cdecl port_test_members_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_members_main(int argc, char **argv)
{
	unsigned long sp[6];
	long r[6];
	char buffer[sizeof(port_test_view)];
	port_test_device device;
	(void)argc;
	(void)argv;
	PORT_TEST_SP(sp[0]);
	r[0] = port_test_hand->add(5);
	r[1] = port_test_hand->mul(6, 7);
	PORT_TEST_SP(sp[1]);
	port_test_view *view = new (buffer) port_test_view(5);
	port_test_view3 *volatile three = (port_test_view3 *)view;
	PORT_TEST_SP(sp[2]);
	r[2] = three->v1(2);
	r[3] = three->v2(3, 4);
	PORT_TEST_SP(sp[3]);
	device.value = 9;
	PORT_TEST_SP(sp[4]);
	r[4] = device.scale(3);
	PORT_TEST_SP(sp[5]);
	r[5] = port_test_device::count;
	char line[] = "port test: members 0000 0000 0000 0000 0000 0000 same\n";
	for (int i = 0; i < 6; i++)
		for (int k = 0; k < 4; k++)
			line[19 + i * 5 + 3 - k] = "0123456789abcdef"[(r[i] >> (4 * k)) & 15];
	if (sp[0] != sp[1] || sp[2] != sp[3] || sp[4] != sp[5])
		line[49] = 'D', line[50] = 'I', line[51] = 'F', line[52] = 'F';
	write(1, line, sizeof(line) - 1);
	return 0;
}
"""
# The game's C runtime calls (port/link/game_runtime.c): a game file that
# calls each name the file defines as the game does (through port/compat's
# headers; memcpy as the copy of an aggregate the compiler makes itself,
# atexit as the registration of a static object's destructor, which clang's
# code for the Microsoft targets makes), checks the meaning the game relies
# on and the stack pointer around each call, and says how often it called
# each name. Run with PORT_TEST_LINGER set it waits a moment at the end, so
# port/link.py's reader takes the counters' last values.
RUNTIME_GAME = r"""
// generated by port/link/link_test.py
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" char *__cdecl getenv(const char *name);
extern "C" int __cdecl usleep(unsigned long microseconds);
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))

static void say(const char *text)
{
	unsigned long n = 0;
	while (text[n])
		n++;
	write(1, text, n);
}

static void report(const char *name, int calls, bool good, bool same_sp, const char *detail)
{
	char line[256];
	snprintf(line, sizeof(line), "%s %s calls %d sp %s%s%s\n", name, good ? "ok" : "FAIL", calls,
		same_sp ? "same" : "differs", detail[0] ? " " : "", detail);
	say(line);
}

/* the arguments come through volatile objects, so the compiler folds no call */
static volatile double v_half = 0.5, v_one = 1.0, v_two = 2.0, v_three = 3.0, v_ten = 10.0;
static volatile long v_count = 37;
static const char *volatile v_version = "version", *volatile v_version2 = "versioN", *volatile v_halo = "halo";
static const char *volatile v_two_words = "halo two", *volatile v_too = "halo too";

struct port_test_block { unsigned char bytes[1024]; };
static port_test_block block_a, block_b;

static void t_memset(void)
{
	static unsigned char buffer[64];
	long a, b;
	buffer[37] = 7;
	PORT_TEST_SP(a);
	void *r = memset(buffer, 0x5a, (size_t)v_count);
	PORT_TEST_SP(b);
	bool good = r == buffer && buffer[0] == 0x5a && buffer[36] == 0x5a && buffer[37] == 7;
	report("memset", 1, good, a == b, "");
}

static void t_memcpy(void)
{
	long a, b;
	for (int i = 0; i < 1024; i++)
		block_a.bytes[i] = (unsigned char)(i * 7);
	PORT_TEST_SP(a);
	block_b = block_a;          /* the compiler's own copy: a call of memcpy */
	PORT_TEST_SP(b);
	bool good = block_b.bytes[0] == 0 && block_b.bytes[1023] == (unsigned char)(1023 * 7) &&
		block_b.bytes[500] == (unsigned char)(500 * 7);
	report("memcpy", 1, good, a == b, "");
}

static void t_memmove(void)
{
	static char text[16] = "abcdefgh";
	long a, b;
	PORT_TEST_SP(a);
	void *r = memmove(text + 2, text, (size_t)(v_count - 31));
	PORT_TEST_SP(b);
	bool good = r == text + 2 && text[0] == 'a' && text[1] == 'b' && text[2] == 'a' && text[7] == 'f';
	report("memmove", 1, good, a == b, "overlapping, upward");
}

static void t_memcmp(void)
{
	long a, b, c, d;
	PORT_TEST_SP(a);
	int same = memcmp(v_two_words, v_two_words, 8);
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	int other = memcmp(v_two_words, v_too, 8);
	PORT_TEST_SP(d);
	report("memcmp", 2, same == 0 && other != 0, a == b && c == d, "zero for equal blocks only");
}

static void t_strcmp(void)
{
	long a, b, c, d;
	PORT_TEST_SP(a);
	int same = strcmp(v_version, v_version);
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	int other = strcmp(v_version, v_version2);
	PORT_TEST_SP(d);
	report("strcmp", 2, same == 0 && other != 0, a == b && c == d, "zero for equal text only");
}

static void t_strlen(void)
{
	long a, b;
	PORT_TEST_SP(a);
	size_t n = strlen(v_halo);
	PORT_TEST_SP(b);
	report("strlen", 1, n == 4, a == b, "");
}

static void t_strncpy(void)
{
	static char field[8];
	long a, b, c, d;
	for (int i = 0; i < 8; i++)
		field[i] = 'x';
	PORT_TEST_SP(a);
	strncpy(field, v_halo + 2, 5);
	PORT_TEST_SP(b);
	bool padded = field[0] == 'l' && field[1] == 'o' && !field[2] && !field[3] && !field[4] && field[5] == 'x';
	PORT_TEST_SP(c);
	char *r = strncpy(field, v_two_words, 5);
	PORT_TEST_SP(d);
	bool full = r == field && field[4] == ' ' && field[5] == 'x';
	report("strncpy", 2, padded && full, a == b && c == d, "pads with zeros; a full field gets none");
}

static void t_strrchr(void)
{
	static const char *volatile path = "maps\\ui\\main";
	long a, b;
	PORT_TEST_SP(a);
	const char *r = strrchr(path, '\\');
	PORT_TEST_SP(b);
	report("strrchr", 1, r == path + 7, a == b, "the last separator");
}

static void t_strspn(void)
{
	long a, b;
	PORT_TEST_SP(a);
	static const char *volatile text = " \t x y", *volatile delimiters = " \t";
	size_t n = strspn(text, delimiters);
	PORT_TEST_SP(b);
	report("strspn", 1, n == 3, a == b, "");
}

static void t_strpbrk(void)
{
	static const char *volatile text = "abc,def;g", *volatile delimiters = ";,";
	long a, b;
	PORT_TEST_SP(a);
	const char *r = strpbrk(text, delimiters);
	PORT_TEST_SP(b);
	report("strpbrk", 1, r == text + 3, a == b, "");
}

static void t_strstr(void)
{
	static const char *volatile text = "objects\\scenery\\crate", *volatile part = "scenery", *volatile none = "vehicle";
	long a, b, c, d;
	PORT_TEST_SP(a);
	const char *r = strstr(text, part);
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	const char *n = strstr(text, none);
	PORT_TEST_SP(d);
	report("strstr", 2, r == text + 8 && n == 0, a == b && c == d, "the first place, or null");
}

static bool near(double x, double want)
{
	double d = x - want;
	return d < 1e-15 && d > -1e-15;
}

#define PORT_TEST_MATH(name, call, check, detail) \
	static void t_##name(void) \
	{ \
		long a, b; \
		char text[96]; \
		PORT_TEST_SP(a); \
		double r = call; \
		PORT_TEST_SP(b); \
		snprintf(text, sizeof(text), "%.17g %s", r, detail); \
		report(#name, 1, check, a == b, text); \
	}

PORT_TEST_MATH(sqrt, sqrt(v_two + v_one / 4), r == 1.5, "")
PORT_TEST_MATH(sin, sin(v_half - v_half), r == 0.0, "")
PORT_TEST_MATH(cos, cos(v_half - v_half), r == 1.0, "")
PORT_TEST_MATH(tan, tan(v_half - v_half), r == 0.0, "")
PORT_TEST_MATH(acos, acos(-v_one), near(r, 3.141592653589793), "")
PORT_TEST_MATH(atan, atan(v_one), near(r, 0.7853981633974483), "")
PORT_TEST_MATH(exp, exp(v_half - v_half), r == 1.0, "")
PORT_TEST_MATH(log, log(v_one), r == 0.0, "")
PORT_TEST_MATH(log10, log10(v_ten * v_ten * v_ten), near(r, 3.0), "")
PORT_TEST_MATH(floor, floor(-v_three / v_two), r == -2.0, "toward minus infinity")
PORT_TEST_MATH(ceil, ceil(-v_three / v_two), r == -1.0, "toward plus infinity")
PORT_TEST_MATH(atan2, atan2(v_one, -v_one), near(r, 2.356194490192345), "the second quadrant")
PORT_TEST_MATH(pow, pow(v_two, v_ten), r == 1024.0, "")
PORT_TEST_MATH(fmod, fmod(-v_ten + v_three, v_three), r == -1.0, "the sign of the first argument")

static void t_time(void)
{
	long a, b, c, d;
	long stored = 0;
	PORT_TEST_SP(a);
	long now = (long)time(0);
	PORT_TEST_SP(b);
	PORT_TEST_SP(c);
	long again = (long)time((time_t *)&stored);
	PORT_TEST_SP(d);
	char text[64];
	snprintf(text, sizeof(text), "%ld", now);
	report("time", 2, now > 0 && again >= now && again - now < 5 && stored == again, a == b && c == d, text);
}

/* atexit: two static objects with destructors register them in this order
   while the static constructors run (clang's code for the Microsoft
   targets calls atexit for each); the C library runs them in reverse */
struct port_test_static
{
	const char *name;
	port_test_static(const char *n) : name(n) {}
	~port_test_static() { say("atexit ran "); say(name); say("\n"); }
};
static port_test_static first_static("first"), second_static("second");

static void t_atexit(void)
{
	report("atexit", 2, first_static.name[0] == 'f' && second_static.name[0] == 's', true,
		"registered before main; see the lines after the run");
}

static void (*const tests[])(void) = {
	t_memset, t_memcpy, t_memmove, t_memcmp, t_strcmp, t_strlen, t_strncpy, t_strrchr, t_strspn, t_strpbrk,
	t_strstr,
	t_sqrt, t_sin, t_cos, t_tan, t_acos, t_atan, t_exp, t_log, t_log10, t_floor, t_ceil, t_atan2, t_pow,
	t_fmod, t_time, t_atexit,
};

extern "C" unsigned long port_count_calls[] __attribute__((weak));

extern "C" int __cdecl port_test_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	for (unsigned i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
		tests[i]();
	say("done\n");
	if (getenv("PORT_TEST_LINGER"))
		usleep(700000);         /* the counters' last values read meanwhile */
	return 0;
}
"""

MEMBERS_REPLACEMENT = r"""
// generated by port/link/link_test.py: the hand-built object's place taken
// by one whose entries take the host's member call, as port/link/member_tables.cpp does
#define PORT_LINK_REPLACES(name) \
	extern "C" { extern const char port_link_replaces_##name; const char port_link_replaces_##name = 1; }
struct port_test_callbacks
{
	long (__stdcall *add)(long);
	long (__stdcall *mul)(long, long);
};
extern const port_test_callbacks port_test_callbacks_table;
static long __cdecl port_test_forward_add(void *object, long a)
{
	(void)object;
	return port_test_callbacks_table.add(a);
}
static long __cdecl port_test_forward_mul(void *object, long a, long b)
{
	(void)object;
	return port_test_callbacks_table.mul(a, b);
}
static const void *const port_test_forward_table[2] =
{
	(const void *)port_test_forward_add,
	(const void *)port_test_forward_mul,
};
PORT_LINK_REPLACES(port_test_hand_object)
const void *port_test_hand_object = (const void *)port_test_forward_table;
"""
MEMBERS_PORT = r"""
/* generated by port/link/link_test.py: a class implemented in C under its
   Microsoft names, with Microsoft's member call, as port/library/pages.c is */
struct port_test_object { const void *const *methods; long value; };
struct port_test_object *__thiscall port_test_construct(struct port_test_object *self, long a)
	__asm__("??0port_test_library@@QAE@J@Z");
struct port_test_object *__thiscall port_test_construct(struct port_test_object *self, long a)
{
	self->value = a;
	return self;
}
static long __thiscall port_test_slot0(struct port_test_object *self) { return self->value; }
static long __thiscall port_test_slot1(struct port_test_object *self, long a) { return self->value + a; }
static long __thiscall port_test_slot2(struct port_test_object *self, long a, long b) { return self->value * a + b; }
const void *const port_test_table[3] __asm__("??_7port_test_view@@6B@") =
	{ (const void *)port_test_slot0, (const void *)port_test_slot1, (const void *)port_test_slot2 };
const void *const port_test_counted_table[2] __asm__("??_7port_test_counted@@6B@") =
	{ (const void *)port_test_slot0, (const void *)port_test_slot0 };
long __thiscall port_test_scale(void *device, long b) __asm__("?scale@port_test_device@@QAEJJ@Z");
long __thiscall port_test_scale(void *device, long b) { return *(long *)device * b; }
long port_test_count __asm__("?count@port_test_device@@2JA") = 3;
"""

# the stand-ins (--stand-in): a game file that declares the solver's scratch
# pointer as src/unknown_31c100.cpp does and reports it when the game's main
# runs; linked with port/link/stand_ins.cpp and port/link/start.cpp
STANDIN_SOURCE = r"""
// generated by port/link/link_test.py
#include <stdio.h>
struct scratch_31c100
{
	unsigned char unknown00[8];
	char *data;
	long size;
	unsigned char active;
};
scratch_31c100 *g_484b38;
void function_12190()
{
	if (!g_484b38)
		printf("port test: scratch null\n");
	else
		printf("port test: scratch set, data %s, size %ld, active %d\n", g_484b38->data ? "set" : "null",
			g_484b38->size, (int)g_484b38->active);
	fflush(0);
}
"""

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
          "after main started runs (as the runtime's own, which stops the gamepad's motors, is), and the "
          "static object's destructor does not run (a plain main runs it)" % EXIT_STATUS)
    return 0


def check_bridge(link, compile_cmd, out, drv, asm, compiler):
    """A Linux-named link's bridge (port/link.py's linux_names): the game
    file's calls reach the port's Microsoft-named definitions through the
    generated jumps, with the calls' own results and stack pointer, and a
    name whose declaration disagrees with the definition is not bridged.
    The number of failures (0 or 1)."""
    import argparse as _argparse
    def rel(p):
        return os.path.relpath(p, ROOT)
    cpp = bool(link.find_tool("llvm-undname"))
    bdir = out / "bridge"
    bdir.mkdir(parents=True, exist_ok=True)
    game, port = bdir / "bridge-game.cpp", bdir / "bridge-port.c"
    game.write_text(BRIDGE_GAME)
    port.write_text(BRIDGE_PORT)
    gobj, pobj = bdir / "bridge-game.o", bdir / "bridge-port.o"
    q = link.run(list(compile_cmd) + ["-DPORT_TEST_BRIDGE_CPP=%d" % cpp, "-c", "-o", rel(gobj), rel(game)])
    if q.returncode != 0:
        print("FAIL bridge: the game file does not compile: %s" % q.stderr[-500:])
        return 1
    # built as the runtime's own files are (its folder's command: clang,
    # whose assembler reads a Microsoft name as a label; GCC's does not)
    pcmd = link.folder_c_command("port/runtime") or (asm + ["-std=c99", "-O1"])
    q = link.run(pcmd + ["-c", "-o", rel(pobj), rel(port)])
    if q.returncode != 0:
        print("FAIL bridge: the port file does not compile: %s" % q.stderr[-500:])
        return 1
    built = [{"file": rel(game), "status": "built", "object": rel(gobj)}]
    port_built = [{"file": rel(port), "status": "built", "object": rel(pobj)}]
    tables = dict((r["object"], link.read_symbols(ROOT / r["object"])) for r in built + port_built)
    host = _argparse.Namespace(runtime={}, helper={})
    ns = _argparse.Namespace(compiler=compiler)
    # the check units of the game file need the flag the object had
    cmd = list(compile_cmd) + ["-DPORT_TEST_BRIDGE_CPP=%d" % cpp]
    rows, res, note, renames = link.linux_names(ns, cmd, bdir, built, port_built, tables, host, 1)
    status = dict((r[0], r[8]) for r in rows)
    want = {"port_test_bridge_s": "bridged", "port_test_bridge_f": "bridged"}
    if cpp:
        want["_Z20port_test_bridge_cppmPKc"] = "bridged"
    if any(status.get(k) != v for k, v in want.items()) or \
            not status.get("port_test_bridge_bad", "").startswith("not bridged: the game calls it as __stdcall, 4 bytes"):
        print("FAIL bridge: the rows say %s" % status)
        return 1
    objects = [gobj, pobj, ROOT / res["object"]]
    keys = [rel(o) for o in objects]
    tables[keys[2]] = link.read_symbols(objects[2])
    names, _ = link.link_name_map(tables)
    if names:
        objects, _ = link.rename_objects(objects, keys, tables, names, bdir / "objects", 1)
    image = bdir / "bridge.elf"
    q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects] +
                 ["-Wl,--unresolved-symbols=ignore-all"])
    if q.returncode != 0 or not image.exists():
        print("FAIL bridge: the link failed: %s" % q.stderr[-500:])
        return 1
    r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
    got = r.stdout.decode("latin-1").strip()
    expect = "port test: bridge 0057 0234 %s same" % ("0963" if cpp else "0000")
    if r.returncode != 0 or got != expect:
        print("FAIL bridge: exit %d, %r (expected %r)" % (r.returncode, got, expect))
        return 1
    print("ok   bridge: %d names bridged (a standard call, a fast call%s), each call's result and the stack "
          "pointer as the call's own; the one declared with 4 bytes against the port's @8 not bridged" % (
              len(want), ", a C++ standard call" if cpp else "; no llvm-undname, so no C++ name"))
    return 0


def check_members(link, compile_cmd, out, drv, asm, compiler):
    """A Linux-named link's objects and members of a class: the port's
    replacement of an object whose table the game builds by hand
    (port_replacements), and the members, datum and table the port's C code
    defines under Microsoft names (linux_names), linked as port/link.py
    links them and run; then the same link without the replacement, whose
    hand-built object must fail. The number of failures (0 or 1)."""
    import argparse as _argparse
    if not link.find_tool("llvm-undname"):
        print("ok   members: skipped (no llvm-undname, so no C++ Microsoft name is read)")
        return 0
    def rel(p):
        return os.path.relpath(p, ROOT)
    mdir = out / "members"
    if mdir.exists():
        shutil.rmtree(mdir)
    mdir.mkdir(parents=True)
    game, port, repl = mdir / "members-game.cpp", mdir / "members-port.c", mdir / "members-replace.cpp"
    game.write_text(MEMBERS_GAME)
    port.write_text(MEMBERS_PORT)
    repl.write_text(MEMBERS_REPLACEMENT)
    pcmd = (link.folder_c_command("port/runtime") or (asm + ["-std=c99", "-O1"])) + [link.HOST_MEMBER_CALL_DEFINE]
    for src, cmd in ((game, list(compile_cmd)), (port, pcmd), (repl, list(compile_cmd))):
        q = link.run(cmd + ["-c", "-o", rel(src.with_suffix(".o")), rel(src)])
        if q.returncode != 0:
            print("FAIL members: %s does not compile: %s" % (src.name, q.stderr[-500:]))
            return 1
    gobj, pobj, robj = game.with_suffix(".o"), port.with_suffix(".o"), repl.with_suffix(".o")
    host = _argparse.Namespace(runtime={}, helper={})
    ns = _argparse.Namespace(compiler=compiler, target="i686-linux-gnu", no_linux_names=False)
    expect = "port test: members 0006 002a 0007 0013 001b 0003 same"
    for replace in (True, False):
        built = [{"file": rel(game), "status": "built", "object": rel(gobj)}]
        port_built = [{"file": rel(port), "status": "built", "object": rel(pobj)}]
        if replace:
            port_built.append({"file": rel(repl), "status": "built", "object": rel(robj)})
        tables = dict((r["object"], link.read_symbols(ROOT / r["object"])) for r in built + port_built)
        ldir = mdir / ("replaced" if replace else "control")
        ldir.mkdir()
        rows, res, note, renames = link.linux_names(ns, list(compile_cmd), ldir, built, port_built, tables, host, 1)
        status = dict((r[0], r[8]) for r in rows)
        want = {"_ZN17port_test_libraryC2El": "bridged", "_ZN16port_test_device5scaleEl": "bridged",
                "_ZN16port_test_device5countE": "bridged", "_ZTV14port_test_view": "bridged"}
        if any(status.get(k) != v for k, v in want.items()) or \
                not status.get("_ZTV17port_test_counted", "").startswith("not bridged: the class has a virtual") or \
                renames != {"?count@port_test_device@@2JA": "_ZN16port_test_device5countE"}:
            print("FAIL members: the rows say %s; renames %s" % (status, renames))
            return 1
        port_built.append(res)
        tables[res["object"]] = link.read_symbols(ROOT / res["object"])
        rrows, weaken = link.port_replacements(tables, built, port_built)
        want_rows = [["port_test_hand_object", rel(repl), "4", rel(game), "4", "replaced"]] if replace else []
        if rrows != want_rows or dict(weaken) != ({rel(gobj): {"port_test_hand_object"}} if replace else {}):
            print("FAIL members: the replacements say %s, %s" % (rrows, dict(weaken)))
            return 1
        objects = [gobj, pobj] + ([robj] if replace else []) + [ROOT / res["object"]]
        keys = [r["object"] for r in built + port_built]
        names, _ = link.link_name_map(tables)
        names.update(renames)
        objects, _ = link.rename_objects(objects, keys, tables, names, ldir / "objects", 1, weaken)
        image = ldir / "members.elf"
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects] +
                     ["-Wl,--unresolved-symbols=ignore-all", "-Wl,--allow-multiple-definition"])
        if q.returncode != 0 or not image.exists():
            print("FAIL members: the link failed: %s" % q.stderr[-500:])
            return 1
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        got = r.stdout.decode("latin-1").strip()
        if replace and (r.returncode != 0 or got != expect):
            print("FAIL members: exit %d, %r (expected %r)" % (r.returncode, got, expect))
            return 1
        if not replace and r.returncode == 0 and got == expect:
            print("FAIL members: the control (no replacement) gave the replaced object's results")
            return 1
        if not replace:
            control = "exit %d, %r" % (r.returncode, got)
    print("ok   members: the hand-built object's calls go through the port's replacement, and a constructor, "
          "a member, a static datum and a table of 3 slots the port's C code defines under Microsoft names "
          "are bridged, each result and the stack pointer as the calls' own; the table of a class with a virtual "
          "destructor is left alone; without the replacement: %s" % control)
    return 0


def check_runtime(link, compile_cmd, out, drv, asm, compiler, ms_names):
    """The game's C runtime calls (port/link.py's game_runtime_plan and
    --count-calls): a game file (RUNTIME_GAME) calls each name
    port/link/game_runtime.c defines, and port/link.py's plan points its
    calls at the file's definitions. Linked so and run, each call must
    give the meaning the game relies on, with the stack pointer the same
    after it, and the game object's copy must name none of them plainly.
    Then the same link with --count-calls' entries in front: port/link.py's
    reader must take each name's count as the program says it called it.
    The number of failures (0 or 1)."""
    import time as _time
    def rel(p):
        return os.path.relpath(p, ROOT)
    rdir = out / "runtime"
    if rdir.exists():
        shutil.rmtree(rdir)
    rdir.mkdir(parents=True)
    game, gobj = rdir / "runtime-game.cpp", rdir / "runtime-game.o"
    game.write_text(RUNTIME_GAME)
    q = link.run(list(compile_cmd) + ["-c", "-o", rel(gobj), rel(game)])
    if q.returncode != 0:
        print("FAIL runtime: the game file does not compile: %s" % q.stderr[-500:])
        return 1
    src = ROOT / "port" / "link" / "game_runtime.c"
    pobj = rdir / "game_runtime.o"
    # built as port/link.py builds the port's C files (build_port_sources)
    pcmd = link.folder_c_command("port/link") or (
        (["gcc", "-m32"] if compiler == "gcc" else ["clang", "--target=i686-linux-gnu"]) + link.PORT_C_FLAGS)
    q = link.run(pcmd + ["-c", "-o", rel(pobj), rel(src)])
    if q.returncode != 0:
        print("FAIL runtime: port/link/game_runtime.c does not compile: %s" % q.stderr[-500:])
        return 1
    built = [{"file": rel(game), "status": "built", "object": rel(gobj)}]
    port_built = [{"file": rel(src), "status": "built", "object": rel(pobj)}]
    tables = dict((r["object"], link.read_symbols(ROOT / r["object"])) for r in built + port_built)
    defined = sorted(n[len(link.GAME_RUNTIME_PREFIX):] for n, t, size in tables[rel(pobj)]
                     if t in link.STRONG_TYPES and n.startswith(link.GAME_RUNTIME_PREFIX))
    host = link.Host()
    rows, renames = link.game_runtime_plan(tables, built, port_built, host)
    planned = dict((r[0], r) for r in rows)
    named = set(n for n, t, size in tables[rel(gobj)] if t in link.UNDEF_TYPES)
    # the names the game file reaches only through its compiler's own code
    # may be missing from a Linux-named build's object: atexit (that build
    # registers a static object's destructor through __cxa_atexit) and
    # memcpy (GCC copies the aggregate inline); the port's compiler calls
    # both, as the game's objects do
    own_code = {"atexit": "a static object's destructor registers through __cxa_atexit there",
                "memcpy": "the compiler copies the aggregate inline"}
    absent = [n for n in defined if n not in named]
    tested = [n for n in defined if n in named]
    wrong = [n for n in tested if planned.get(n, [None] * 5)[4] != rel(src)]
    if not defined or wrong or any(n not in own_code or ms_names for n in absent):
        print("FAIL runtime: port/link/game_runtime.c defines %s; the game file names %s; the plan points %s "
              "elsewhere" % (defined, sorted(set(defined) & named), wrong))
        return 1

    def linked(mode, extra_objs, maps):
        objects = [gobj, pobj] + extra_objs
        keys = [rel(o) for o in objects]
        tabs = dict((k, link.read_symbols(ROOT / k)) for k in keys)
        names, _ = link.link_name_map(tabs)
        objects, _ = link.rename_objects(objects, keys, tabs, names, rdir / ("objects-" + mode), 1, None, maps)
        image = rdir / ("runtime-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects])
        if q.returncode != 0 or not image.exists():
            return None, objects, "the %s link failed: %s" % (mode, q.stderr[-500:])
        return image, objects, ""

    def results(text):
        got = {}
        for line in text.splitlines():
            m = re.match(r"^(\w+) (ok|FAIL) calls (\d+) sp (same|differs)(?: (.*))?$", line)
            if m:
                got[m.group(1)] = (m.group(2), int(m.group(3)), m.group(4), (m.group(5) or "").strip())
        return got

    # the plan's link: the game object's calls go to the port's definitions
    image, objects, why = linked("defined", [], renames)
    if image is None:
        print("FAIL runtime: " + why)
        return 1
    left = sorted(n for n, t, size in link.read_symbols(objects[0]) if t in link.UNDEF_TYPES and n in tested)
    t_run = _time.time()
    r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
    text = r.stdout.decode("latin-1")
    got = results(text)
    bad = []
    for n in tested:
        g = got.get(n)
        if g is None or g[0] != "ok" or g[2] != "same":
            bad.append("%s: %s" % (n, g))
    if "time" in tested and got.get("time"):
        try:
            if abs(int(got["time"][3].split()[0]) - t_run) > 10:
                bad.append("time: %s, the host's clock says %d" % (got["time"][3], t_run))
        except ValueError:
            bad.append("time: %r" % (got["time"][3],))
    if "atexit" in tested and re.findall(r"atexit ran (\w+)", text) != ["second", "first"]:
        bad.append("atexit: the destructors ran %s (expected second, then first)" % re.findall(
            r"atexit ran (\w+)", text))
    if r.returncode != 0 or "done" not in text or bad or left:
        print("FAIL runtime: exit %d; %s%s" % (r.returncode, "; ".join(bad) or "no line bad",
                                             "; the game object's copy still names %s" % left if left else ""))
        return 1

    # --count-calls: an entry in front of every C runtime name the game file calls
    cs, co = rdir / "count-calls.s", rdir / "count-calls.o"
    cs.write_text(link.count_calls_text(rows))
    q = link.run(asm + ["-c", "-o", rel(co), rel(cs)])
    if q.returncode != 0:
        print("FAIL runtime: the counting entries do not assemble: %s" % q.stderr[-500:])
        return 1
    cmaps = {rel(gobj): dict((r[0], link.COUNT_PREFIX + r[0]) for r in rows)}
    cimage, cobjects, why = linked("counted", [co], cmaps)
    if cimage is None:
        print("FAIL runtime: " + why)
        return 1
    addr = link.symbol_address(cimage, link.COUNT_TABLE)
    counters = {"address": addr, "count": len(rows)} if addr is not None else None
    status, outs, errs = link.run_image(cimage, rdir, 20, env={"PORT_TEST_LINGER": "1"}, counters=counters)
    cgot = results(outs)
    counts = counters.get("counts") if counters else None
    if status != 0 or counts is None:
        print("FAIL runtime: the counted run: exit %s, counters %s" % (status, "read" if counts else "not read"))
        return 1
    bad = []
    for i, r in enumerate(rows):
        if r[0] in tested:
            want = cgot.get(r[0], (None, None))[1]
            if counts[i] != want or cgot[r[0]][0] != "ok":
                bad.append("%s counted %d, called %s" % (r[0], counts[i], want))
    if bad:
        print("FAIL runtime: " + "; ".join(bad))
        return 1
    for n in tested:
        g = got[n]
        print("ok   runtime: %-8s through port/link/game_runtime.c, %d call%s, the stack pointer the same%s; "
              "counted %d" % (n, g[1], "" if g[1] == 1 else "s", " (%s)" % g[3] if g[3] else "",
                              counts[[r[0] for r in rows].index(n)]))
    for n in absent:
        print("ok   runtime: %-8s not named by this Linux-named build's game object (%s)" % (n, own_code[n]))
    print("ok   runtime: %d names port/link/game_runtime.c defines, each the game object's call (none left plain "
          "in its copy); %d C runtime names the game file calls counted by --count-calls's entries, read by "
          "the run's reader" % (len(tested), len(rows)))
    return 0


def check_standin(link, compile_cmd, out, drv, rename):
    """--stand-in: port/link/stand_ins.cpp with and without its stand-in for
    g_484b38, linked with a game file that declares the global as the game
    does and with port/link/start.cpp. The number of failures (0 or 1)."""
    def rel(p):
        return os.path.relpath(p, ROOT)
    offered = link.stand_ins_offered()
    if "g_484b38" not in offered:
        print("FAIL standin: %s offers %s, not g_484b38" % (link.STAND_INS_FILE, offered))
        return 1
    (out / "standin-game.cpp").write_text(STANDIN_SOURCE)
    game, start = out / "standin-game.o", out / "standin-start.o"
    for src, obj in ((out / "standin-game.cpp", game), (ROOT / "port" / "link" / "start.cpp", start)):
        q = link.run(list(compile_cmd) + ["-c", "-o", rel(obj), rel(src)])
        if q.returncode != 0:
            print("FAIL standin: %s does not compile: %s" % (rel(src), q.stderr[-500:]))
            return 1
    got = {}
    for mode, names in (("asked", ["g_484b38"]), ("not", [])):
        ns = type("args", (), {"stand_in": names})()
        obj = out / ("standin-%s.o" % mode)
        defines = link.stand_in_defines(ns, link.STAND_INS_FILE)
        if link.stand_in_defines(ns, "port/link/start.cpp"):
            print("FAIL standin: the stand-in macros reach a file other than %s" % link.STAND_INS_FILE)
            return 1
        q = link.run(list(compile_cmd) + defines + ["-c", "-o", rel(obj), link.STAND_INS_FILE])
        if q.returncode != 0:
            print("FAIL standin: %s (%s) does not compile: %s" % (link.STAND_INS_FILE, mode, q.stderr[-500:]))
            return 1
        defined = [n for n, t, size in link.read_symbols(obj) if t not in link.UNDEF_TYPES and t not in "tbdr"]
        objects = [start, game, obj]
        if rename:
            keys = [rel(o) for o in objects]
            tables = dict((k, link.read_symbols(ROOT / k)) for k in keys)
            nmap, _ = link.link_name_map(tables)
            if nmap:
                objects, _ = link.rename_objects(objects, keys, tables, nmap, out / ("standin-objects-" + mode), 1)
        image = out / ("standin-%s.elf" % mode)
        q = link.run(drv + ["-no-pie", "-o", rel(image)] + [rel(o) for o in objects])
        if q.returncode != 0 or not image.exists():
            print("FAIL standin: the %s link failed: %s" % (mode, q.stderr[-500:]))
            return 1
        r = subprocess.run([str(image)], capture_output=True, timeout=30, stdin=subprocess.DEVNULL)
        text = r.stdout.decode("latin-1")
        got[mode] = (r.returncode, link.STAND_IN_LINE_RE.findall(text),
                     [l for l in text.splitlines() if l.startswith("port test:")], defined)
    asked, notasked = got["asked"], got["not"]
    want = ["port test: scratch set, data null, size 0, active 0"]
    if asked[0] != 0 or len(asked[1]) != 1 or "g_484b38" not in asked[1][0] or asked[2] != want:
        print("FAIL standin: asked: exit %s, stand-in lines %s, the game saw %s (expected exit 0, one line "
              "naming g_484b38, %s)" % (asked[0], asked[1], asked[2], want))
        return 1
    if notasked[0] != 0 or notasked[1] or notasked[2] != ["port test: scratch null"] or notasked[3]:
        print("FAIL standin: not asked: exit %s, stand-in lines %s, the game saw %s, the object defines %s "
              "(expected exit 0, none, the pointer null, nothing)" % notasked)
        return 1
    p = subprocess.run([sys.executable, str(ROOT / "port" / "link.py"), "--stand-in", "port_test_none",
                        "--tag", "link-test-standin"], capture_output=True, text=True, timeout=60)
    if p.returncode == 0 or "not offered" not in p.stderr:
        print("FAIL standin: an unoffered name was not refused (exit %d: %s)" % (p.returncode, p.stderr[-300:]))
        return 1
    print("ok   standin: asked, g_484b38 points at a zero-filled record when the game's main runs and the "
          "run says so (%s); not asked, the object defines nothing and the pointer stays null; an unoffered "
          "name is refused" % asked[1][0][:40])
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


def check_sample(link, out, image, unlink):
    """--sample: the test program three calls deep, spinning (its 'deep'
    mode), sampled every 0.2 s for 1.5 s: each sample stops the run and
    finds the main thread in port_test_deep_b, called from port_test_deep_a,
    port_test_calls and main, in that order and with nothing between them;
    the stand-in script runtime gives game time 40 and one thread (script
    5, until tick 100, evaluating function 3, port_test_evaluate, whose
    expression is a call of function 3 with a call of function 3 with the
    value 7); and the samples' files and run.txt lines are written."""
    sampler = link.Sampler(image, 0.2, unlink, {}, watch=["g_510c54->8:4", "g_4f9384", "port_test_absent:2"])
    status, outs, err = link.run_image(image, out, 1.5, ["deep"], sampler=sampler)
    code = sampler.code
    want = ["port_test_deep_a", "port_test_calls", "main"]
    bad = []
    for seconds, rows, scripts, picture in sampler.samples:
        main_r = [r for r in rows if r[1]]
        if not main_r:
            bad.append("%.1f s: no main thread" % seconds)
            continue
        tid, is_main, nr, sp, pc, chain = main_r[0]
        at = code.function(pc) if pc is not None else None
        names = [code.function(a - 1) for a, how in chain]
        got = [n[1] for n in names if n]
        if nr != -1 or not at or "port_test_deep_b" not in at[1] or len(got) < 3 or \
                any(w not in g for w, g in zip(want, got)) or any(how == "indirect" for a, how in chain[:3]):
            bad.append("%.1f s: %s at %s, calls %s" % (seconds, nr, at[1] if at else pc,
                                                         [(g, h) for g, (a, h) in zip(got, chain)]))
        gt, threads = scripts if scripts else (None, [])
        if gt != 40 or len(threads) != 1 or threads[0][0] != (0x1234 << 16 | 1) or threads[0][2:4] != (5, 100) or \
                len(threads[0][5]) != 1 or threads[0][5][0][:2] != ("function", 3) or \
                not code.function(threads[0][5][0][2] or 0) or \
                "port_test_evaluate" not in code.function(threads[0][5][0][2])[1] or \
                len(threads[0][5][0]) < 4 or threads[0][5][0][3] != (
                    "call", 3, threads[0][5][0][2], [("call", 3, threads[0][5][0][2], [("value", 0, 7)])]):
            bad.append("%.1f s: script threads %s at game time %s" % (seconds, threads, gt))
    sdir = out / "sample"
    sdir.mkdir(exist_ok=True)
    note, lines = link.write_samples(sdir, sampler, lambda a: "0x%08x" % a, lambda fn: "port_test" in fn[1])
    # --watch: the game time through the pointer the global holds, the
    # global's own value (the pool's address), and a name the image lacks
    if sampler.watch_bad != ["port_test_absent:2"] or not sampler.watched or \
            any(v[0] != 40 or not v[1] for t, v in sampler.watched) or \
            "g_510c54->8:4 changed 0 times" not in note or not (sdir / "watch.tsv").exists():
        bad.append("watched %s, not found %s" % (sampler.watched[:2], sampler.watch_bad))
    if len(sampler.samples) < 3 or bad or "port_test_deep_b" not in note or \
            "until tick 100 (+60)" not in (sdir / "scripts.tsv").read_text() or \
            "port_test_evaluate (function 3)[port_test_evaluate (function 3)[0x7]]" not in \
            (sdir / "scripts.tsv").read_text():
        print("FAIL sample: %d samples (exit %s); %s; %s" % (len(sampler.samples), status, bad[:2], note[:300]))
        return 1
    tid, is_main, nr, sp, pc, chain = [r for r in sampler.samples[0][1] if r[1]][0]
    print("ok   sample: %d samples, each with the run stopped: in %s, called from %s; the script thread: script "
          "5 until tick 100 at game time 40, evaluating %s, its expression read through two calls to the value 7; "
          "watched: the game time 40 through its pointer" % (
              len(sampler.samples), code.function(pc)[1], " <- ".join(
                  code.function(a - 1)[1] + " (%s)" % how for a, how in chain[:3]),
              code.function(sampler.samples[0][2][1][0][5][0][2])[1]))
    return 0


def check_cleanup(link, out):
    """What a run leaves: remove_run_files deletes the drive folders a run
    made and the frame file with its counts file, and keeps a folder that was there before and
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
    counts = link.companion_file(frame)
    counts.write_text("frame\t1\n")
    saved = os.environ.get("HALO2_PORT_DRIVE_Q")
    os.environ["HALO2_PORT_DRIVE_Q"] = str(out)
    try:
        note = link.remove_run_files(root, before, [frame, counts])
    finally:
        if saved is None:
            del os.environ["HALO2_PORT_DRIVE_Q"]
        else:
            os.environ["HALO2_PORT_DRIVE_Q"] = saved
    left = sorted(os.listdir(root))
    if numbers != (4, 2, 5, 5) or left != ["q", "u"] or frame.exists() or counts.exists() or \
            not (root / "u" / "kept.bin").exists() or "z:" not in note or "frame file" not in note:
        print("FAIL cleanup: frame numbers %s (expected (4, 2, 5, 5)), left %s (expected ['q', 'u']), "
              "note %r" % (numbers, left, note))
        return 1
    link.shutil.rmtree(root)
    print("ok   cleanup: %s; a made-up frame: %d x %d, %d pixels not black, %d colours" % ((note,) + numbers))
    return 0


def check_portopt(link, out):
    """--port-opt: with_port_opt leaves a port C command as it is without a
    level, and with one gives the command with one -O flag (the level
    asked), every other flag in its order; the software pixel stage's file
    (port/graphics/graphics_pixel.c) compiles with its folder's command at
    -O3. The number of failures (0 or 1)."""
    base = link.folder_c_command("port/graphics") or ["clang", "--target=i686-linux-gnu"] + link.PORT_C_FLAGS
    made = link.with_port_opt(base, "3")
    rest = [f for f in base if not re.fullmatch(r"-O[0-3sz]?", f)]
    levels = [f for f in made if re.fullmatch(r"-O[0-3sz]?", f)]
    if link.with_port_opt(base, None) != base or levels != ["-O3"] or made[:-1] != rest:
        print("FAIL portopt: the command at -O3 is %s (from %s)" % (made, base))
        return 1
    obj = out / "portopt-pixel.o"
    q = link.run(made + ["-c", "-o", os.path.relpath(obj, ROOT), "port/graphics/graphics_pixel.c"])
    if q.returncode != 0 or not obj.exists():
        print("FAIL portopt: port/graphics/graphics_pixel.c does not compile at -O3: %s" % q.stderr[-500:])
        return 1
    print("ok   portopt: the port's C command at -O3 has one -O flag and keeps the rest in order (%d flags); "
          "the software pixel stage compiles at -O3" % len(rest))
    return 0


def check_windows(link, out):
    """The Windows mode's own parts, without a Windows program run:
    windows_elf_name (a COFF object's name as the ELF objects spell it),
    windows_map and windows_where on a made-up map, windows_owners on a
    tree with no probe, the stand-ins' report read back by
    WINDOWS_MISSING_RE; then, with clang's Windows target and an nm that
    reads COFF, the stand-ins object (each missing function and global
    under its exact name, only the write, the exit and the image base
    undefined) and port/link/start.cpp's main under each object format's
    name. The number of failures (0 or 1)."""
    names = [("_memcpy", "memcpy"), ("_Sleep@4", "_Sleep@4"), ("@port_fast@8", "@port_fast@8"),
             ("?port_test@@YAXXZ", "?port_test@@YAXXZ"), ("__imp__Sleep@4", "_Sleep@4"),
             ("__imp__printf", "printf"), ("__imp_?port_test@@YAXXZ", "?port_test@@YAXXZ")]
    wrong = [(c, link.windows_elf_name(c), e) for c, e in names if link.windows_elf_name(c) != e]
    if wrong:
        print("FAIL windows: COFF names as ELF names: %s" % wrong)
        return 1
    map_file = out / "windows-test.map"
    map_file.write_text(" Address  Publics by Value              Rva+Base       Lib:Object\n\n"
                        " 0001:00000000       _port_first                00401000     first.obj\n"
                        " 0001:00000040       ?port_second@@YAXXZ        00401040     second.obj\n"
                        " 0002:00000000       _port_data                 00402000     first.obj\n")
    rows, owner = link.windows_map(map_file)
    keys = [a for a, n in rows]
    where = link.windows_where(rows, keys, {"?port_second@@YAXXZ": "void port_second(void)"}, 0x401044)
    if len(rows) != 3 or owner.get("_port_data") != "first.obj" or where != "void port_second(void)+0x4" \
            or "outside" not in link.windows_where(rows, keys, {}, 0x400000):
        print("FAIL windows: the map read back: %s, %s, %s" % (rows, owner, where))
        return 1
    rt, lacking = link.windows_owners(None)
    if rt is not None or not lacking:
        print("FAIL windows: a tree with no probe: %s, %s" % (rt, lacking))
        return 1
    # the linker's flags: the probe's list when it has one, else link.py's copy
    class probe_with_flags:
        WINDOWS_LINK_FLAGS = ["/NOLOGO", "/PORT_TEST_FLAG"]
    flags_from_probe, said_probe = link.windows_link_flags(probe_with_flags)
    flags_no_probe, said_copy = link.windows_link_flags(None)
    if flags_from_probe != ["/NOLOGO", "/PORT_TEST_FLAG"] or "probe" not in said_probe \
            or flags_no_probe != link.WINDOWS_LINK_FLAGS or "copy" not in said_copy:
        print("FAIL windows: the linker's flags: %s (%s); with no probe %s (%s)" % (
            flags_from_probe, said_probe, flags_no_probe, said_copy))
        return 1
    said = "port link: missing platform: port_test(long) [?port_test@@YGXJ@Z]\n" \
           "port link: called from 0x00401234 (image base 0x00400000)\n"
    m = link.WINDOWS_MISSING_RE.search(said)
    if not m or m.group(1, 2, 3, 4, 5) != ("platform", "port_test(long)", "?port_test@@YGXJ@Z", "00401234",
                                           "00400000"):
        print("FAIL windows: the stand-ins' report is not read back: %s" % (m.groups() if m else None))
        return 1
    nm = link.find_tool("llvm-nm")
    functions = [("_port_missing_c", "port_missing_c", "platform"),
                 ("_port_missing_std@8", "port_missing_std", "platform"),
                 ("?port_missing@@YIXJ@Z", "void __fastcall port_missing(long)", "game-no-source")]
    globals_ = [("?port_missing_global@@3JA", 16), ("_port_missing_array", 4096)]
    src, obj = out / "windows-stand-ins.c", out / "windows-stand-ins.obj"
    src.write_text(link.windows_standins_text(functions, globals_))
    q = link.run(["clang", "--target=i686-pc-windows-msvc", "-O1", "-w", "-c", str(src), "-o", str(obj)]) \
        if nm else None
    if q is None or (q.returncode != 0 and re.search(r"unknown target|No available targets", q.stderr)):
        print("ok   windows: COFF names as ELF names (%d), the map read back, a tree with no probe told what it "
              "lacks (%d names), the linker's flags from the probe; the stand-ins and the start-up for a COFF "
              "target: skipped (no %s)" % (
                  len(names), len(lacking), "llvm-nm" if not nm else "Windows target in clang"))
        return 0
    if q.returncode != 0:
        print("FAIL windows: the stand-ins do not compile: %s" % q.stderr[-500:])
        return 1
    defined, undefined = link.coff_symbols(nm, obj)
    want = set(n for n, d, g in functions) | set(n for n, size in globals_)
    allowed = set(["__write", "__imp__ExitProcess@4", "___ImageBase"])
    if not want <= defined or not undefined <= allowed:
        print("FAIL windows: the stand-ins object defines %s of %s and leaves %s undefined (allowed: %s)" % (
            sorted(want & defined), sorted(want), sorted(undefined), sorted(allowed)))
        return 1
    mains = {}
    for key, target in (("ELF", "i686-linux-gnu"), ("COFF", "i686-pc-windows-msvc")):
        sobj = out / ("windows-start-%s.o" % key)
        # the host's C headers stand in for Windows's, as in the probe's msvc targets
        dirs = [f for d in link.host_include_dirs() if "/lib/gcc/" not in d for f in ("-idirafter", d)]
        q = link.run(["clang++", "--target=" + target, "-fms-extensions", "-w"] +
                     (dirs if key == "COFF" else []) + ["-c", "port/link/start.cpp", "-o", str(sobj)])
        if q.returncode != 0:
            print("FAIL windows: port/link/start.cpp does not compile for %s: %s" % (target, q.stderr[-500:]))
            return 1
        d, _ = link.coff_symbols(nm, sobj)
        mains[key] = sorted(n for n in d if n in ("main", "_main"))
    if mains != {"ELF": ["main"], "COFF": ["_main"]}:
        print("FAIL windows: port/link/start.cpp's main by object format: %s" % mains)
        return 1
    print("ok   windows: COFF names as ELF names (%d), the map read back, a tree with no probe told what it "
          "lacks (%d names), the linker's flags from the probe; the stand-ins for a COFF target define %d "
          "functions and %d globals under their "
          "names and leave only %s undefined; port/link/start.cpp defines main in an ELF object, _main in a "
          "COFF one" % (len(names), len(lacking), len(functions), len(globals_), ", ".join(sorted(undefined))))
    return 0


def check_output(link, out):
    """run.log and the whole-stream files (write_run_log): a standard
    output longer than run.log keeps is written whole, byte for byte, with
    run.log holding its end and naming the file; a short standard error
    stays in run.log alone; a later run whose output fits deletes the whole
    file. The number of failures (0 or 1)."""
    root = out / "output-root"
    if root.exists():
        link.shutil.rmtree(root)
    root.mkdir(parents=True)
    lines = ["line %06d \xe9\n" % i for i in range(link.RUN_LOG_KEEP // 8)]
    long_out = "".join(lines)
    note = link.write_run_log(root, "head", long_out, "short error\n")
    whole = root / "run-stdout.txt"
    log = (root / "run.log").read_bytes()
    ok = whole.exists() and whole.read_bytes() == long_out.encode("latin-1") and \
        log.startswith(b"head\n") and log.endswith(b"# standard error\nshort error\n") and \
        lines[-1].encode("latin-1") in log and lines[0].encode("latin-1") not in log and \
        b"run-stdout.txt" in log and not (root / "run-stderr.txt").exists() and \
        ("run-stdout.txt (%d lines)" % len(lines)) in note
    note2 = link.write_run_log(root, "head", "short\n", "")
    ok = ok and not whole.exists() and note2 == ""
    link.shutil.rmtree(root)
    if not ok:
        print("FAIL output: note %r, then %r" % (note, note2))
        return 1
    print("ok   output: %s; a later short run deleted it" % note)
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
            note = link.fault_description(link.RunNames(image, unlink), err, f)[2]
            # the aligned store's operand: named from the registers the
            # handler reports, 4 bytes into the 16-byte aligned array
            if mode == "aligned" and not ("port_test_bytes+0x4 " in note and "4 bytes past a 16-byte" in note):
                words = "port_test_bytes+0x4 (4 bytes past a 16-byte boundary)"
            if sig != sig_want or ftrap != trap_want or not insn or insn.split()[0] != op_want or \
                    words not in note:
                print("FAIL %s: signal %d, trap %s, instruction %r read as %r" % (mode, sig, ftrap, insn, note))
                failures += 1
            else:
                print("ok   %s: signal %d, trap %d at `%s`: %s" % (mode, sig, ftrap, insn, (
                    note[:90] if mode != "aligned" else note[note.index("the operand"):])))

        # abort: a run that stops itself (the port runtime's refusal of a
        # release) is reported with its stack, the address it refused named
        # as the image's global, the caller as the image's function, and
        # where it stopped (outside the image's code) by the run's memory map
        maps = []
        status, outs, err = link.run_image(image, out, 10, ["refuse"], maps=maps)
        f = link.FAULT_RE.search(err)
        if status != link.STOP_EXIT or not f or int(f.group(1), 16) != link.ABORT_SIGNAL:
            print("FAIL abort: exit %s, standard error %r" % (status, err[-300:]))
            failures += 1
        else:
            rn = link.RunNames(image, unlink, {}, maps)
            sig, ip, note = link.fault_description(rn, err, f)
            at = rn.where(ip)
            if "stopped itself" not in note or "port_test_bytes+0x10 " not in note or \
                    "port_test_calls" not in note or "outside the image's code: in " not in at:
                print("FAIL abort: %r, stopped at %s (%d mappings read)" % (note, at, len(maps)))
                failures += 1
            else:
                words = [int(w, 16) for w in re.findall(r"port link: stack 0x([0-9a-f]{8})", err)]
                hf = [re.sub(r"^.*the host library (\S+)\+0x[0-9a-f]+ \(after its exported (\S+?)\+.*$", r"\1 \2", h)
                      for h in rn.host_frames(words)]
                print("ok   abort: %s; stopped in %s%s" % (
                    note[note.index("refused"):].split(" (the return")[0], at.split(": in ", 1)[1][:-1],
                    "; host frames: " + ", ".join(hf) if hf else ""))

        # chain: a null write under a function with a 2 KB frame. The
        # stack's top words end inside that frame; the frame pointer chain
        # the handler follows names every caller up to main
        status, err = run(image, "chain")
        f = link.FAULT_RE.search(err)
        rn = link.RunNames(image, unlink)
        chain = [link.short_place(w).split("+")[0] for w in link.frame_chain(rn, err)]
        in_words = [link.short_place(rn.where(a - 1)).split("+")[0] for a in
                    (int(w, 16) for w in re.findall(r"port link: stack 0x([0-9a-f]{8})", err))
                    if rn.in_code(a - 1) and any(lo < a <= hi for lo, hi in rn.ranges)]
        want = ["port_test_chain_outer", "port_test_calls", "main"]
        if status != link.STOP_EXIT or not f or chain != want or "port_test_calls" in in_words:
            print("FAIL chain: exit %s, the frame pointer chain %s (expected %s), the stack words' code %s" % (
                status, chain, want, in_words))
            failures += 1
        else:
            print("ok   chain: a fault under a 2 KB frame: the %d stack words name %s, the frame pointer chain "
                  "%s" % (link.STACK_WORDS, ", ".join(in_words) or "no caller", " <- ".join(chain)))

    # alignment: every global at its object's alignment in the image, the
    # 16-byte aligned one listed (port/link.py's alignment.tsv)
    image, why = build("stop")
    if image is not None:
        arows, achecked, aobjs = link.alignment_check(image, [(obj, "calls.cpp"), (obj2, "second.cpp")], unlink)
        table = link.object_alignments(obj)
        al = dict((link.demangle_all([r[0]]).get(r[0], r[0]), r) for r in arows)
        hit = [r for n, r in al.items() if "port_test_aligned" in n]
        plain = [a for n, a in table.items() if "port_test_plain" in link.demangle_all([n]).get(n, n)]
        if not hit or hit[0][3] != 16 or not hit[0][5] or hit[0][4] % 16 or any(not r[5] for r in arows) or \
                not plain or plain[0][0] < 4:
            print("FAIL alignment: rows %s, port_test_plain %s" % (arows, plain))
            failures += 1
        else:
            print("ok   alignment: %d globals checked; port_test_aligned at 16 bytes in its object and at 0x%x in "
                  "the image; none moved off its object's alignment" % (achecked, hit[0][4]))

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
        spin = []
        status, outs, err = link.run_image(image, out, 2, ["fault", "spin"], threads=spin)
        f = re.search(r"port link: signal 0x([0-9a-f]{8}) at 0x([0-9a-f]{8})", err)
        syms = [(a, unlink.get(n, n)) for a, n in link.text_symbols(image)]
        name = link.symbol_at(syms, int(f.group(2), 16))[0] if f else None
        if status is not None or not f or int(f.group(1), 16) != link.TIME_SIGNAL or \
                "port_test_calls" not in (link.demangle_all([name]).get(name, name) if name else ""):
            print("FAIL time: exit %s, standard error %r" % (status, err[:300]))
            failures += 1
        else:
            print("ok   time: at the time limit the run was in %s" % name)
        # a thread running at the time limit gives no registers; read again
        # with the run stopped, it gives where it was
        main_s = [t for t in spin if t[1]]
        pname = link.symbol_at(syms, main_s[0][4])[0] if main_s and main_s[0][4] is not None else None
        if not main_s or main_s[0][2] != -1 or \
                "port_test_calls" not in (link.demangle_all([pname]).get(pname, pname) if pname else ""):
            print("FAIL stopped: the running main thread read as %s" % (main_s[0][:5] if main_s else None,))
            failures += 1
        else:
            print("ok   stopped: the main thread, running at the time limit, read with the run stopped: in %s" %
                  link.demangle_all([pname]).get(pname, pname))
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

    # sample: a run sampled while it goes (--sample)
    if image is not None:
        failures += check_sample(link, out, image, unlink)
    # exit: the end of a run skips the game's exit-time destructors (port/link/start.cpp)
    failures += check_exit(link, compile_cmd, out, drv, ms_names and not args.no_rename)
    # bridge: a Linux-named link reaches the port's Microsoft names (linux_names)
    if not ms_names:
        failures += check_bridge(link, compile_cmd, out, drv, asm, args.compiler)
        # members: the objects and members of classes in such a link
        failures += check_members(link, compile_cmd, out, drv, asm, args.compiler)
    # runtime: the game's C runtime calls, through port/link/game_runtime.c (and --count-calls)
    failures += check_runtime(link, compile_cmd, out, drv, asm, args.compiler, ms_names)
    # standin: a stand-in for a global nothing in the source sets (--stand-in)
    failures += check_standin(link, compile_cmd, out, drv, ms_names and not args.no_rename)
    # files: the file trace of a run (--trace-files)
    failures += check_files(link, out, asm)
    # progress: what a run reached, read from the devices' counters (--run)
    failures += check_progress(link, out)
    # pad: the scripted gamepad (--press)
    failures += check_pad(link, out)
    # portopt: the port's own C files at another optimisation level (--port-opt)
    failures += check_portopt(link, out)
    # windows: the Windows mode's own parts (--windows), with no Windows program run
    failures += check_windows(link, out)
    # output: a long standard output kept whole beside run.log
    failures += check_output(link, out)
    # cleanup: the run's generated files deleted once read, and the frame's numbers
    failures += check_cleanup(link, out)
    print("%d failures" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
