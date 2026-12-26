/* The main loop loads the map named in the game options. */

#ifndef MAP_RESOURCE_STARTUP_H
#define MAP_RESOURCE_STARTUP_H

struct s_game_options;

/* The loader waits for a copy unless the map is already cached or has failed three times. A copy failure
   requests an unload. A failure reading the cached map releases its memory stage. */
bool __fastcall main_load_from_options(s_game_options const *options);

#endif
