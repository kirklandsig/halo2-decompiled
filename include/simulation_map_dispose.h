/* Leaving a map disconnects the simulation from the session, disposes the world and finishes incomplete results. */

#ifndef SIMULATION_MAP_DISPOSE_H
#define SIMULATION_MAP_DISPOSE_H

/* Disconnects the session watcher, disposes of the simulation world and finishes incomplete results.
   A map restart keeps all three intact. */
void simulation_leave_map(void);

#endif
