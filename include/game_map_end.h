/* When the game leaves a map, subsystems with map end callbacks run them in reverse startup order. */

#ifndef GAME_MAP_END_H
#define GAME_MAP_END_H

/* Marks the game as no longer running and calls the map end callback of every subsystem that has one, last
   to first. flag, which game_map_begin sets, is cleared only after all of them. */
void __fastcall game_map_end(void);

#endif
