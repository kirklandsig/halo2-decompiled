/* Leaving a map disconnects the simulation from the session, disposes the world and finishes incomplete results. */

#ifndef SIMULATION_MAP_DISPOSE_H
#define SIMULATION_MAP_DISPOSE_H

/* A map restart keeps the watcher, world and results intact. */
void simulation_leave_map(void);

#endif
