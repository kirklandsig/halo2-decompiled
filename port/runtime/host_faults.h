/* port/runtime/host_faults.h: the runtime's fix-up of aligned SSE moves
   (sse_fixup.c), as plain C calls for the port's host code and tests.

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

#ifdef __cplusplus
}
#endif

#endif
