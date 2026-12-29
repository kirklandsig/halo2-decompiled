/* Unloading the current map ends the running game and frees the map resources and memory. */

#ifndef GAME_MAP_SHUTDOWN_H
#define GAME_MAP_SHUTDOWN_H

/* Ends a running game and releases the loaded map, or just the texture cache that the interface has while
   no map is loaded.
   Simulation and map restarts keep the simulation views that connect the game to other machines. */
void __fastcall main_unload_current_map(void);

#endif
