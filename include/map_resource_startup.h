/* The main loop loads the map named in the game options. */

#ifndef MAP_RESOURCE_STARTUP_H
#define MAP_RESOURCE_STARTUP_H

struct s_game_options;

/* Loads the map named in the game options and returns true on success. It waits for the map's copy to the hard disk
   unless the copy is already there. A failed copy turns on the disc error overlay, resets an active game or match
   session and sets a pending map unload request, which main_perform_pending_map_change cancels when a queued load
   ends. If the copied map cannot be read, the memory taken for it is released. */
bool __fastcall main_load_from_options(s_game_options const *options);

#endif
