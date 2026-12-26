/* The main loop loads the map named in the game options. */

#ifndef MAP_RESOURCE_STARTUP_H
#define MAP_RESOURCE_STARTUP_H

struct s_game_options;

/* Waits until the map is copied to the hard disk, unless it lies there already, then loads it. Returns whether
   it is loaded. If the copy fails, the disc error is shown and the map is unloaded. If the copied map cannot be
   read, its memory is given back. */
bool __fastcall main_load_from_options(s_game_options const *options);

#endif
