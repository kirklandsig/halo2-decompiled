/* port/runtime/host_faults.h: the runtime's fix-up of aligned SSE moves
   (sse_fixup.c), and the program's own way to end a run as Ctrl+C does
   (port_host_interrupt), as plain C calls for the port's host code and
   tests.

   The runtime puts the fix-up in place by itself when the program starts
   (a constructor in sse_fixup.c), on Linux and on Windows, so a program
   that links the runtime needs no call. Host code that sets a handler of
   its own for faults later (on Linux a SIGSEGV action, which replaces the
   runtime's) calls port_sse_fixup_install after it, to put the fix-up in
   front of its handler again: what the fix-up does not make then goes on
   to that handler, as before.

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

/* Ends the run the way the host's Ctrl+C does, for the port's own code
   (the window's close): one line on the standard error, then
   - on Linux (sse_fixup.c), the interrupt signal sent to the program's own
     process: with the system's default action (the port sets no handler)
     the process ends at once, with no exit-time function, as at Ctrl+C;
     an "ignore" action is set back to the default first. With a handler
     the program has set, that handler runs and the call returns;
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

#ifdef __cplusplus
}
#endif

#endif
