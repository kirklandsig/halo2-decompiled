/* Unloading the current map ends the running game and frees the map resources and memory. */

#ifndef GAME_MAP_SHUTDOWN_H
#define GAME_MAP_SHUTDOWN_H

/* A simulation or map restart skips disposal of the simulation views. */
void __fastcall main_unload_current_map(void);

#endif
