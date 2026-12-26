/* The network game shares one world, a watcher for session changes and a registry of entity and event types. */

#ifndef SIMULATION_SETUP_H
#define SIMULATION_SETUP_H

/* Clears the pointers to the world, the watcher and the definitions and marks the simulation unused.
   Does nothing if the simulation is already unused. */
void simulation_dispose(void);

/* Connects the shared pointers to network storage and fills both definition tables before publishing their counts. */
void simulation_initialize(void);

#endif
