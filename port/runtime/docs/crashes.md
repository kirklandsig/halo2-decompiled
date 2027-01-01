# Faults and crashes

What the runtime does at a fault: some it mends, the rest it reports in words a player can send.

## SSE instructions at addresses that are not aligned (the fix-up)

On x86 Linux and Windows, an SSE instruction can fault when its data starts between 16-byte boundaries.
`sse_fixup.c` carries out the instructions it knows and resumes the thread at the next instruction.
`HALO2_PORT_SSE_FIXUP=0` turns this off. On x86 Linux that also turns off the reports of a crash and of a stack overflow (below).

**Why.** The console's compiler happens to put some of the game's stack buffers on a 16-byte boundary. The game
reads objects in them with instructions that need that alignment. The port's compiler need only align a `char`
array to one byte. `-fmax-type-align=4` helps with reads through pointers, but some instructions still need
16-byte alignment. For an example of aligning the buffer itself, see `physlib_tree_walk_ray_cells` in
`src/physics_library/shapes/physlib_surface_tree_raycast.cpp`.

- **What it does:** the moves (`movaps`, `movapd`, `movntps`, `movntpd`, `movdqa`, `movntdq`), and the packed
  instructions of SSE and SSE2 that compute on 16 bytes of memory (`addps`, `mulps`, `shufps`, `paddd` and the rest),
  with any 32-bit addressing mode. `sse_instructions.h` does the shuffles itself. For the other packed instructions
  the processor works on registers with the thread's rounding rules. The handler adds any resulting exception
  flags to the thread's flags.
- **What it passes on.** The previous handler gets other instructions, memory the handler cannot read or write
  and calls to addresses that hold no code.
- **What it says** (`port runtime: sse fix-up: ...`): each new place once, up to 64 places, and the count at 1,000 and
  each power of ten after.
- **Installing the handler.** A constructor installs it. On Linux, if you install another SIGSEGV handler
  afterwards, call `port_sse_fixup_install` again so the fix-up gets the first look at a fault.

## A crash and a stack overflow on Linux

On x86 the same handler reports a bad address, a bus error, an instruction the processor lacks, an arithmetic
fault or an abort (`fault_report_linux.h`). On ARM `arm_faults.c` handles these signals. An x86 report looks like this.

    port runtime: the game crashed: a bad address (signal 11), a read of 0x00000010, at 0xe83541c5 in liblate.so + 0x000011c5, called from 0x084d1f36; callers 0x084ea980

On x86 the handler follows the frame pointers on the stack to find the callers (`crash_frames.h`, also used on
Windows). A graphics driver often uses the frame pointer register for something else. Then the handler searches
the stack for a chain of frames. Some may be left over from calls that have returned, so the first few callers
can be wrong. A thread started by a library may have no callers in the program.

On ARM the report gives the registers and up to 40 words on the stack that point into the program's code.

In the x86 report of a crash in a library, `called from` gives the address in the program that called the library.
The handler leaves it out if it cannot find the address on the stack. For a crash in code that the port wrote as the game ran, as it does to draw without a graphics card, the line
gives the block's name in the place of the library's. For a call to where there is no code it names the address and
what called it. The fault then goes on to the handler that was there, or to the system's own end. On x86 the runtime
passes on a signal sent by another program without reporting a crash. On ARM it reports even a `SIGABRT`
sent by another program.

In the linked x86 game the previous handler is in `port/linker/missing_code.s`. It writes the signal, registers,
stack and frames. Then it calls `port_fault_last_words`. The last line tells the player how to find the crash
message among the numbers and, if `make-report.sh` is beside the program, which file to send.

At a **stack overflow** the kernel has no room for a handler, unless the thread has a signal stack of its own.
`port_host_fault_stack()` gives the calling thread a signal stack if it has none. On x86 a page below the new stack
faults on access. `HALO2_PORT_FAULT_STACK=0` turns off the allocation. The runtime covers the main thread and the
threads it starts. `port/link/thread_start.c` covers the others in linked images. On x86 the report gives the thread,
the stack's ends and the callers.

## A crash's report

On Windows `windows/start.c` installs the handler in `windows/start_crash.h` for unhandled exceptions. It writes
`port windows: crash: exception ... at ... (image base ...)`, up to twelve possible callers in the program's own
code, a list of threads and their positions unless the time limit has claimed the list, any callers found along the
frame pointers, then a line the launcher shows the player.

    port windows: the program crashed: WHAT; in WHERE, exception 0x... at 0x... (the line "port windows: crash:" further up has its callers)

The possible callers are the first return addresses on the stack, and some are of calls that are over. The line
`port windows: the frames at the crash:` gives the callers the handler found, starting with the call into a
library if it found that too. Without any callers the line is left out. The port's C files are built with
`-fno-omit-frame-pointer` for this.
[`name_report.py`](../../link/docs/running.md#reading-a-players-report) puts both together.

WHERE is the program, a library or, as on Linux, a block of code that the port wrote as the game ran.
For a call to an address that holds no code WHAT names the address, what called it and where that lies; the
callers further up are the program's own alone.

If `make-report.cmd` is beside the program the line ends with the file to send. Linux does the same with
`make-report.sh`, and its message window names `check-pc.sh --report` where that file is missing. The Windows game
process ends with status 3.

A separate thread writes the list because the thread that crashed may hold a lock. The program allows 10 seconds
for the list. After a stack overflow the reporting thread gets another 5 seconds to write the first line too.
On stacks of at least 256 KB `port_windows_stack_room` asks Windows to keep 16 KB for handling an overflow.

**A timed run.** At [`HALO2_PORT_WINDOWS_SECONDS`](../../docs/settings.md#variables-for-work-on-the-port)
look for `port windows: still running after` and the list of threads.
The watchdog allows 10 seconds for the list and 5 for the exit handlers.

To get the list during play, set `HALO2_PORT_WINDOWS_PLACES_FILE` to an unused file name before starting.
Create that file when you want the list. The program writes the list to standard error and deletes the file.
Create it again for another list. If the program cannot delete it, it stops taking requests.

## A game that shows no new picture

`port/link/standstill.c` checks the picture count once a second. After 10 seconds without a new picture it writes
a line in the log. On x86 it also tries to record where the game's threads are:

    port link: no new picture for 10 s
    port runtime: at the standstill thread 4711 (the main thread) was at 0xf7f0a1ea in no file, called from 0x0857d8f2; callers 0x0857d7e0 0x08335298
    port link: a new picture again, after 22 s

Only a game that resumes writes the last line. [Wait before quitting](../../docs/trouble.md#while-playing).
The log records at most 20 standstills per run. [`name_report.py`](../../link/docs/running.md#reading-a-players-report)
turns the addresses into function names, as for a crash.

- **On x86 Linux** the program sends `SIGURG` to its own threads so each writes its line. It skips this step if
  another handler has taken the signal or explicitly ignored it. It leaves library threads alone because a library
  may take an interrupted call for a failure. `in no file` means the handler could not match the address to a
  file or a block of code the port wrote.
- **On Windows** the program stops one thread at a time to read its stack. If it finds no caller in the program,
  only the main thread gets a line.
- **On ARM** the log records when pictures stop and when they resume, without thread positions. A phone's game
  paused in the background has neither line.

When the game was ended during a standstill the start file and the check of the PC say so, by these lines. A program that
was ended by force looks the same to them as one that Linux ended for want of memory.

## Ctrl+C and the console's other events

On Windows these events normally end a program at once. The handler in `windows/start_exit.h` writes one line and ends it
through `exit`, with the same status (0xC000013A). For Ctrl+C and Ctrl+Break a thread of the program's own does that,
so a second press reaches the system's default, should a function for the end never finish. For the text window's
close, a sign-out and a shutdown the event's own thread does it, since the system ends the program when the handler
returns, or after a few seconds.
