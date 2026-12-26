/* port/runtime/game_waits.h: record the game thread's waits and the file
   thread's current work. Other parts of the port read the totals through host_waits.h. */
#ifndef PORT_GAME_WAITS_H
#define PORT_GAME_WAITS_H

#include "host_waits.h"

/* Yield the processor. On the game thread, count one turn of the wait
   identified by the return address of the SwitchToThread call. */
void port_wait_turn(const void *place);

/* Return 1 if the game thread has been polling for at least two turns
   and two milliseconds. The file thread can then stop waiting for a map
   flush while the flush continues in the background (map_copies.c). */
int port_game_waits_long(void);

/* around a call that does file work (enum port_file_work). Nothing on the
   game's own thread, which does not wait for itself */
void port_work_begin(int work);
void port_work_end(void);

#endif
