/* The main loop loads the map named in the game options. */

#ifndef MAP_RESOURCE_STARTUP_H
#define MAP_RESOURCE_STARTUP_H

struct s_game_options;

/* Loads the map's tags, builds its collision shapes and starts its resource caches. Returns true when the map
   is ready for main_start_loaded_map.
   Waits for a copy on the hard disk if necessary. A failed copy turns on the disc error overlay, resets an
   active game or match session and requests an unload. If the load came from the queue,
   main_perform_pending_map_change clears the unload request when the map change ends.
   If the cached map cannot be read, the game releases the memory allocated for the load. */
bool __fastcall main_load_from_options(s_game_options const *options);

#endif
