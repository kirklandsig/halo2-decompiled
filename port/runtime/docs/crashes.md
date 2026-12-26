# Faults and crashes

What the runtime does at a fault: some it mends, the rest it reports in words a player can send.

## SSE instructions at addresses that are not aligned (the fix-up)

`sse_fixup.c` does an SSE instruction that needs a 16-byte boundary, and faults because its address has none, itself,
and lets the thread go on. It is in every program that links the runtime.

**Why.** The console's compiler happens to put some of the game's stack buffers on such a boundary, and the game reads
the objects it builds there with instructions that need one. The port's compiler owes a `char` array no alignment. No
compile option answers that; the game source's own answer would be to align the buffer.

- **What it does:** the moves (`movaps`, `movapd`, `movntps`, `movntpd`, `movdqa`, `movntdq`), and the packed
  instructions of SSE and SSE2 that compute on 16 bytes of memory (`addps`, `mulps`, `shufps`, `paddd` and the rest),
  with any 32-bit memory operand. The optimised game has 32 of those that read through a pointer or an index, 31 of
  them in the physics. The result, the rounding and the marks the processor keeps are its own.
- **What it leaves** to what handled faults before: the rest, what cannot be read or written, a call to no code.
- **What it says** (`port runtime: sse fix-up: ...`): each new place once, up to 64 places, and the count at 1,000 and
  each power of ten after.
- **In front.** A constructor puts it in place. On Linux, host code that sets a SIGSEGV action of its own afterwards
  calls `port_sse_fixup_install` again.

## A crash and a stack overflow on Linux

The same handler writes a crash's line, for a bad address, a bus error, an instruction the processor lacks, an
arithmetic fault and an abort:

    port runtime: the game crashed: a bad address (signal 11), a read of 0x00000010, at 0xe83541c5 in liblate.so + 0x000011c5; callers 0x084ea980

For a call to where there is no code it names the address and what called it. The fault then goes on to the handler that
was there, or to the system's own end. A signal that another program sent is no crash.

At a **stack overflow** the kernel has no room for a handler, unless the thread has a signal stack of its own.
`port_host_fault_stack()` gives the calling thread one until it ends, with a page below it that faults. The runtime
covers the main thread, the game's and its own, `port/link/thread_start.c` the others in linked images. The line gives
the thread, the stack's ends and the callers.

## A crash's report

An exception nothing handles writes `port windows: crash: exception ... at ... (image base ...)`, with up to twelve
callers, then where every thread is, and at the end one line in words, which a player's start shows:

    port windows: the program crashed: WHAT; in WHERE, exception 0x... at 0x... (the line "port windows: crash:" further up has its callers)

For a call to an address that holds no code WHAT names the address, what called it and the library that lies in; the
callers further up are the program's own alone.

Where `make-report.cmd` is beside the program the line ends with the file to send, as does Linux's crash line with
`make-report.sh`. The program ends with status 3. The list of threads is written by a thread of the report's own,
since the one that crashed may hold any lock, and ends after 10 seconds at the latest. After a stack overflow that
thread writes the first line too; each thread keeps 16 KB of its stack for it.

**A timed run** (`HALO2_PORT_WINDOWS_SECONDS`) ends the program through `exit` with status 5 and the same list;
`HALO2_PORT_WINDOWS_PLACES_FILE` asks for the list while the program runs: make the file, wait until it is gone, and
read the list on the standard error.

## Ctrl+C and the console's other events

By the system's default they end a program at once. The start-up's handler writes one line and ends it through `exit`,
with the same status (0xC000013A). For Ctrl+C and Ctrl+Break a thread of the program's own does that, so a second
press reaches the system's default, should a function for the end never finish. For the text window's close, a
sign-out and a shutdown the event's own thread does it, since the system ends the program when the handler returns, or
after a few seconds.
