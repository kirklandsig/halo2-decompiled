# Faults and crashes

What the runtime does at a fault: some it mends, the rest it reports in words a player can send.

## SSE instructions at addresses that are not aligned (the fix-up)

On x86 Linux and Windows, an SSE instruction can fault when its data starts between 16-byte boundaries.
`sse_fixup.c` carries out the instructions it knows and resumes the thread at the next instruction.
`HALO2_PORT_SSE_FIXUP=0` turns this off. On x86 Linux that also turns off the reports of a crash and of a stack overflow (below).

**Why.** The console's compiler happens to put some of the game's stack buffers on such a boundary, and the game reads
the objects it builds there with instructions that need one. The port's compiler owes a `char` array no alignment. No
compile option answers that; the game source's own answer would be to align the buffer.

- **What it does:** the moves (`movaps`, `movapd`, `movntps`, `movntpd`, `movdqa`, `movntdq`), and the packed
  instructions of SSE and SSE2 that compute on 16 bytes of memory (`addps`, `mulps`, `shufps`, `paddd` and the rest),
  with any 32-bit addressing mode. The processor runs the packed instruction on registers with the thread's rounding
  rules. The handler adds any resulting exception flags to the thread's flags.
- **What it passes on.** The previous handler gets other instructions, memory the handler cannot read or write
  and calls to addresses that hold no code.
- **What it says** (`port runtime: sse fix-up: ...`): each new place once, up to 64 places, and the count at 1,000 and
  each power of ten after.
- **In front.** A constructor puts it in place. On Linux, host code that sets a SIGSEGV action of its own afterwards
  calls `port_sse_fixup_install` again.

## A crash and a stack overflow on Linux

On x86 the same handler reports a bad address, a bus error, an instruction the processor lacks, an arithmetic
fault or an abort (`fault_report_linux.h`). On ARM `arm_faults.c` handles these signals. An x86 report looks like this.

    port runtime: the game crashed: a bad address (signal 11), a read of 0x00000010, at 0xe83541c5 in liblate.so + 0x000011c5, called from 0x084d1f36; callers 0x084ea980

The callers are read from the stack along the frame pointers (`crash_frames.h`, for Windows's report too). A graphics
driver mostly uses that register for something else. Then the first frames that follow one another on the stack count.
Calls that are over leave frames there too, so the first few callers can, rarely, be theirs. A crash on a thread that
the library started itself has no callers in the program.

For a crash in a library `called from` is the place in the program that called it, left out where the stack does not
show it. For a crash in code that the port wrote as the game ran, as it does to draw without a graphics card, the line
gives the block's name in the place of the library's. For a call to where there is no code it names the address and
what called it. The fault then goes on to the handler that was there, or to the system's own end. A signal that another
program sent is no crash.

In the game the handler that was there is the link's (`port/linker/missing_code.s`). It writes the signal, the
registers, the stack and the frames, some 70 lines of numbers. A player in a terminal sees only the end of that, so
after them it calls `port_fault_last_words`, and the last line has words again: where the line above stands, and the
file to send.

At a **stack overflow** the kernel has no room for a handler, unless the thread has a signal stack of its own.
`port_host_fault_stack()` gives the calling thread a signal stack if it has none. On x86 a page below the new stack
faults on access. `HALO2_PORT_FAULT_STACK=0` turns off the allocation. The runtime covers the main thread and the
threads it starts. `port/link/thread_start.c` covers the others in linked images. On x86 the report gives the thread,
the stack's ends and the callers.

## A crash's report

On Windows `windows/start.c` reports an unhandled exception. It writes
`port windows: crash: exception ... at ... (image base ...)`, up to twelve possible callers in the program's own
code, a list of threads and their positions, the callers along the frame pointers, then a line the launcher shows the
player.

    port windows: the program crashed: WHAT; in WHERE, exception 0x... at 0x... (the line "port windows: crash:" further up has its callers)

The possible callers are the first return addresses on the stack, and some are of calls that are over. The line
`port windows: the frames at the crash:` has the callers along the frame pointers, after a crash in a library beginning
with the function that called it. The port's C files are built with `-fno-omit-frame-pointer` for this.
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

**A timed run.** Before starting the Windows program set `HALO2_PORT_WINDOWS_SECONDS` to a positive number of
seconds. At the limit the program writes the list of threads and ends through `exit` with status 5.

To get the list during play, set `HALO2_PORT_WINDOWS_PLACES_FILE` to an unused file name before starting.
Create that file when you want the list. The program writes the list to standard error and deletes the file.
Create it again for another list. If the program cannot delete it, it stops taking requests.

## A game that shows no new picture

A game that waits for ever, or goes round in a loop, has no fault to report. The player ends it by hand. So
`port/link/standstill.c` looks at the game's count of pictures once a second. After 10 seconds without a new one the log
has a line for it and one for each of the game's threads, with the function it was in:

    port link: no new picture for 10 s
    port runtime: at the standstill thread 4711 (the main thread) was at 0xf7f0a1ea in no file, called from 0x0857d8f2; callers 0x0857d7e0 0x08335298
    port link: a new picture again, after 22 s

The last line comes only where the game went on: a slow PC can take that long to begin a level. Twenty such standstills are
written of one run, at most. `name_report.py` names the functions, as for a crash.

- **On Linux** a signal that hardly any program uses has each thread write its own line. A thread that a library started
  is not asked, since the library may take the interrupted call for a failure. "In no file" is the kernel's own page,
  where a thread is that waits.
- **On Windows** the thread that looks holds one thread after the other still while it reads its stack. Threads that are in
  no function of the program have no line.
- **On ARM** the first line comes alone. A phone's game that is paused, with the app in the background, has none.

When the game was ended during a standstill the start file and the check of the PC say so, by these lines. A program that
was ended by force looks the same to them as one that Linux ended for want of memory.

## Ctrl+C and the console's other events

On Windows these events normally end a program at once. The handler in `windows/start.c` writes one line and ends it
through `exit`, with the same status (0xC000013A). For Ctrl+C and Ctrl+Break a thread of the program's own does that,
so a second press reaches the system's default, should a function for the end never finish. For the text window's
close, a sign-out and a shutdown the event's own thread does it, since the system ends the program when the handler
returns, or after a few seconds.
