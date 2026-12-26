/* When the game leaves a map, subsystems with map end callbacks run them in reverse startup order. */

#ifndef GAME_MAP_END_H
#define GAME_MAP_END_H

/* Clears is_running before the callbacks and map_active after the last one. */
void __fastcall game_map_end(void);

#endif
