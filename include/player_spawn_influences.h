/* Scores the spawn points of multiplayer games. */

#ifndef PLAYER_SPAWN_INFLUENCES_H
#define PLAYER_SPAWN_INFLUENCES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { k_maximum_spawn_influences = 0x80 };

struct s_spawn_influence
{
	point3f point;
	real inner_radius;
	real outer_radius;
	real upper_height;
	real lower_height;
	real weight;
};
CHECK_SIZE(s_spawn_influence, 0x20);

struct s_spawn_influence_list
{
	long count;
	s_spawn_influence influences[k_maximum_spawn_influences];
};
CHECK_SIZE(s_spawn_influence_list, 0x1004);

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
