/* Starts and stops the simulation, which keeps the objects and events of a network game the same on all machines.
   The network game shares one world, a watcher for session changes and a registry of entity and event types. */

#ifndef SIMULATION_SETUP_H
#define SIMULATION_SETUP_H

/* Clears the pointers to the world, the watcher and the definitions and marks the simulation unused.
   Does nothing if the simulation is already unused. */
void simulation_dispose(void);

/* Starts the simulation and marks it as in use. Connects the shared pointers to network storage and fills the tables
   of entity and event definitions before publishing their counts. */
void simulation_initialize(void);

#endif
