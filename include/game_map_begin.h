/* Entering a game: a map has been loaded, and every subsystem gets ready for it. game_map_end is the
   opposite. */

#ifndef GAME_MAP_BEGIN_H
#define GAME_MAP_BEGIN_H

struct s_game_options;

/* Sets the floating-point unit to 53-bit precision with rounding to nearest and exceptions masked. Keeps
   is_initializing_map set while applying options and calling each registered map start callback.
   Then clears it and sets map_active. Play starts later, once the starting BSP loads. */
void __stdcall game_map_begin(s_game_options const *options);

#endif
