/* port/runtime/host_faults.h: the runtime's fix-up of SSE instructions at
   unaligned addresses (sse_fixup.c), a thread's alternate signal stack for a stack overflow's
   report (port_host_fault_stack), the program's own way to end a run as
   Ctrl+C does (port_host_interrupt) and the time an end may take
   (port_host_end_limit), as plain C calls for the port's host code and
   tests.

   The runtime puts the fix-up in place by itself when the program starts
   (a constructor in sse_fixup.c), on Linux and on Windows, so a program
   that links the runtime needs no call. Host code that sets a handler of
   its own for faults later (on Linux a SIGSEGV action, which replaces the
   runtime's) calls port_sse_fixup_install after it, to put the fix-up in
   front of its handler again: what the fix-up does not make then goes on
   to that handler, as before.

   A thread that host code starts itself (pthread_create on Linux) calls
   port_host_fault_stack first, so a stack overflow on it is reported (the
   runtime does so for the main thread and the threads it starts).

   C calling convention on both sides and no platform type, so host code
   and a game object can include it alike. */
#ifndef PORT_HOST_FAULTS_H
#define PORT_HOST_FAULTS_H

#include "host_paths.h" /* PORT_HOST_CALL */

#ifdef __cplusplus
extern "C" {
#endif

/* Puts the fix-up in front of whatever handles faults now, unless the
   environment variable HALO2_PORT_SSE_FIXUP is "0", which takes it away
   (read at each call). On Linux the SIGSEGV action in place is kept as the
   next one (none when the fix-up is that action already); on Windows the
   fix-up becomes the first vectored exception handler. Returns 1 when the
   fix-up is in place, 0 when it is off (or the host refused). Call it from
   one thread at a time, before or between faults (a start-up call). */
int PORT_HOST_CALL port_sse_fixup_install(void);

/* The moves the fix-up has made since the program started, and in *places
   (when not NULL) the number of instructions it has made them for (the
   first 64 are kept). Thread-safe. */
unsigned long PORT_HOST_CALL port_sse_fixup_moves(unsigned long *places);

/* On Linux, gives the calling thread an alternate signal stack of the
   runtime's, so the fault handler (the fix-up's, which asks for that
   stack) runs even when the thread's own stack is used up: 64 KB at
   least, with a page below it that faults, taken back when the thread
   ends; and keeps the thread's stack's ends, so a fault there is reported
   as the thread's stack overflow (one line on the standard error) before
   it goes on as before. A thread that has an alternate stack already
   keeps it (its stack's ends are kept all the same). Returns 1 when the
   thread has one, 0 when it has none: HALO2_PORT_FAULT_STACK is "0" (read
   at each call), or the host refused. The runtime calls it for the main
   thread when the program starts and for every thread it starts itself
   (the game's, through CreateThread; the gamepad backends'); host code
   calls it first in each thread it starts with pthread_create. Calling it
   again is harmless. On Windows the start-up keeps room on each thread's
   stack for its crash report (windows/start.c: the main thread, and each
   thread the host layer starts), and the call does nothing: it returns 1
   when the program has the start-up, 0 without. Not from a signal
   handler. Defined in sse_fixup.c (Linux) and host_windows_threads.c (Windows):
   port/online's build test links sse_fixup.c by name into its native
   programs for this call, so if the definition moves to another file,
   those have to follow. */
int PORT_HOST_CALL port_host_fault_stack(void);

/* Ends the run the way the host's Ctrl+C does, for the port's own code
   (the window's close): one line on the standard error, then
   - on Linux (sse_fixup.c), the interrupt signal sent to the program's own
     process: with the system's default action (the port sets no handler)
     the process ends at once, with no exit-time function, as at Ctrl+C,
     but only once a save that is being written is whole (files.c,
     port_files_finish; three seconds at most);
     an "ignore" action is set back to the default first. With a handler
     the program has set, that handler runs and the call returns; the end
     it makes has the time of port_host_end_limit;
   - on Windows (the start-up, windows/start.c), the start-up's own way for
     Ctrl+C: a thread of the program's calls exit with the status the
     system's default gives (0xc000013a), so the exit-time functions run;
     the call returns at once, and the calling thread goes on until the
     process ends. A Ctrl+C after it ends the process there and then; once
     a console event or an interrupt is ending the program, the call does
     nothing.
   Any thread may call it, but not a signal handler or an exit-time
   function. */
void PORT_HOST_CALL port_host_interrupt(void);

/* Linux (sse_fixup.c): gives the end of the program, which the caller is
   about to begin with exit, 15 seconds from now. A library whose exit-time
   function never returns would otherwise keep the program, unseen, and
   with it the lock on its folders. After them one line on the standard
   error, and the process ends at once with `status`; -1: by the interrupt
   signal. The first call counts. Not from a signal handler. On Windows the
   start-up's own exit has the same limit (windows/start.c), and there is
   no such call. */
#ifdef __ELF__ /* Linux: a test for the game's msvc-elf target has no __linux__ */
void PORT_HOST_CALL port_host_end_limit(int status);
#endif

#ifdef __cplusplus
}
#endif

#endif
