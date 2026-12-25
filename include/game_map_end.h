/* When the game leaves a map, subsystems with map end callbacks run them in reverse startup order. */

#ifndef GAME_MAP_END_H
#define GAME_MAP_END_H

// Callbacks run in reverse startup order with is_running clear and map_active still set.
void __fastcall game_map_end(void);

#endif
