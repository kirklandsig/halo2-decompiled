/* How the loading screen of the PC port waits for the thread that copies a map from the disc, between two pictures.
   Nothing here is in the original game or in its matching build. */

#ifndef MAP_COPY_SIGNAL_H
#define MAP_COPY_SIGNAL_H

#include <xtl.h>

#if GAME_BUILD

/* port_copy_wait returns when done is set, when a piece has been copied or after the given time, whichever is first.
   The caller looks at done itself. port_copy_finished wakes it: the copying thread calls it after each task that has
   ended. Both are in port/runtime/clock_threads.c. A program without the port sleeps for a moment instead, and the
   caller asks again. */
#ifdef PORT_MAP_COPY_SIGNAL
extern "C" void __cdecl port_copy_wait(bool const volatile *done, unsigned int milliseconds) PORT_C_LABEL("port_copy_wait");
extern "C" void __cdecl port_copy_finished(void) PORT_C_LABEL("port_copy_finished");
#else
inline void port_copy_wait(bool const volatile *, unsigned int) { Sleep(1); }
inline void port_copy_finished(void) {}
#endif

#endif

#endif
