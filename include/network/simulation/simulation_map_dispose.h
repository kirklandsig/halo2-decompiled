/* Leaving a map disconnects the simulation from the session, disposes of the world and marks unfinished match results
   as incomplete. */

#ifndef SIMULATION_MAP_DISPOSE_H
#define SIMULATION_MAP_DISPOSE_H

/* Disconnects the session watcher, disposes of the simulation world and closes unfinished match results as incomplete.
   A map restart keeps all three intact. */
void simulation_leave_map(void);

#endif
