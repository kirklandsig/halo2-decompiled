/* Scores the spawn points of multiplayer games. */

#ifndef PLAYER_SPAWN_INFLUENCES_H
#define PLAYER_SPAWN_INFLUENCES_H

#include "base_definitions.h"

union point3f;
struct s_spawn_influence_list;

void __fastcall spawn_influences_initialize();
void __fastcall spawn_influence_add_by_type(long type, point3f const *point, s_spawn_influence_list *list);

/* In multiplayer, adds a random fraction of the weight in the globals tag to the local influences.
   Deterministic scoring uses the caller's seed. Outside multiplayer the score is zero. */
real __fastcall spawn_point_score(
	point3f const *point, long player_index, bool deterministic, s_spawn_influence_list *list,
	dword *seed);

/* Gathers all influences for one player who is about to spawn. The list is empty outside multiplayer
   games. */
void __fastcall spawn_influences_collect(long player_index, s_spawn_influence_list *list);

bool __fastcall spawn_point_has_room(long tag_index, point3f const *position);

#endif
