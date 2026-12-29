/* port/runtime/game_waits.h: record the game thread's waits and the file
   thread's current work. Other parts of the port read the totals through host_waits.h. */
#ifndef PORT_GAME_WAITS_H
#define PORT_GAME_WAITS_H

#include "host_waits.h"

/* Yield the processor. On the game thread, count one turn of the wait
   identified by the return address of the SwitchToThread call. */
void port_wait_turn(const void *place);

/* Returns 1 if the game thread is still polling and the wait has lasted
   at least two turns and two milliseconds. A turn must be in progress
   or have ended less than a millisecond ago.
   The file thread can then stop waiting for a map flush while the flush
   continues in the background (map_copies.c). */
int port_game_waits_long(void);

/* Record that file work of the kind WORK (enum port_file_work) begins, and
   that it has ended. Put the two around a call that does file work.
   port_work_end sets PORT_WORK_NONE, whatever was set before. Both do
   nothing on the game's own thread, which does not wait for itself. */
void port_work_begin(int work);
void port_work_end(void);

#endif
