/* Starts and stops the simulation, which keeps the objects and events of a network game the same on all
   machines: it sets the shared pointers to its parts and fills the tables of entity and event
   definitions. */

#ifndef SIMULATION_SETUP_H
#define SIMULATION_SETUP_H

/* Clears the pointers to the world, the watcher and the definitions and marks the simulation unused. */
void simulation_dispose(void);

void simulation_initialize(void);

#endif
