/* Between frames, the loading screen of the PC port waits for the thread that copies a map from the disc.
   Nothing here is in the original game or in its matching build. */

#ifndef MAP_COPY_SIGNAL_H
#define MAP_COPY_SIGNAL_H

#include <xtl.h>

#if GAME_BUILD

/* port_copy_wait returns when done is set, when a map copy task ends or when the time runs out, whichever is first.
   The file thread calls port_copy_finished after each map copy task. The task can be a different one, so the
   caller checks done again. Both functions are in port/runtime/clock_threads.c.
   Without the port's signal, the caller sleeps for a millisecond and checks again. */
#ifdef PORT_MAP_COPY_SIGNAL
extern "C" void __cdecl port_copy_wait(bool const volatile *done, unsigned int milliseconds) PORT_C_LABEL("port_copy_wait");
extern "C" void __cdecl port_copy_finished(void) PORT_C_LABEL("port_copy_finished");
#else
inline void port_copy_wait(bool const volatile *, unsigned int) { Sleep(1); }
inline void port_copy_finished(void) {}
#endif

#endif

#endif
