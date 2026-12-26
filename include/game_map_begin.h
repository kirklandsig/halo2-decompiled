/* Entering a game: a map has been loaded, and every subsystem gets ready for it. game_map_end is the
   opposite. */

#ifndef GAME_MAP_BEGIN_H
#define GAME_MAP_BEGIN_H

struct s_game_options;

/* Prepares a loaded map for play: applies the options and calls each registered map start callback, with
   is_initializing_map set meanwhile, and then sets map_active. Before that, sets the floating-point unit to
   53-bit precision with rounding to nearest and exceptions masked. Play starts later, once the first section
   of the map (its starting BSP) loads. */
void __stdcall game_map_begin(s_game_options const *options);

#endif
