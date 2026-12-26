/* port/runtime/game_waits.h: what the runtime's own files tell of a wait
   (game_waits.c); what others read of it is in host_waits.h. */
#ifndef PORT_GAME_WAITS_H
#define PORT_GAME_WAITS_H

#include "host_waits.h"

/* one turn of a waiting loop of the game, at PLACE: gives up the processor */
void port_wait_turn(const void *place);

/* whether the game's thread stands in such a loop and has for some
   milliseconds. For the file thread, which then gives up what it only waits
   for itself */
int port_game_waits_long(void);

/* around a call that does file work (enum port_file_work). Nothing on the
   game's own thread, which does not wait for itself */
void port_work_begin(int work);
void port_work_end(void);

#endif
