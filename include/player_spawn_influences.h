/* Scoring multiplayer spawn points for one player. Nearby players, moving objects, map zones
   and the rules of the game all influence the choice. */

#ifndef PLAYER_SPAWN_INFLUENCES_H
#define PLAYER_SPAWN_INFLUENCES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum { k_maximum_spawn_influences = 0x80 };

/* A region in world units. Within its height limits the full weight applies inside the inner radius
   and falls linearly to zero at the outer radius. */
struct s_spawn_influence
{
	point3f point;
	real inner_radius;
	real outer_radius;
	real upper_height;  /* Distance above point. */
	real lower_height;  /* Distance below point. */
	real weight;
};
CHECK_SIZE(s_spawn_influence, 0x20);

/* The spawn search builds one list and uses it for every candidate position. */
struct s_spawn_influence_list
{
	long count;
	s_spawn_influence influences[k_maximum_spawn_influences];
};
CHECK_SIZE(s_spawn_influence_list, 0x1004);

/* Loads radii, weights and height limits from the globals tag, then applies scenario overrides. */
void __fastcall spawn_influences_initialize();

/* Appends the settings for type (0 to 11) at point unless the list is full. */
void __fastcall spawn_influence_add_by_type(long type, point3f const *point, s_spawn_influence_list *list);

/* In multiplayer, adds a random fraction of the weight in the globals tag to the local influences.
   Only deterministic scoring advances seed. The player index is unused.
   Outside multiplayer the score is zero. */
real __fastcall spawn_point_score(
	point3f const *point, long player_index, bool deterministic, s_spawn_influence_list *list,
	dword *seed);

/* Gathers all influences for one player who is about to spawn. The list is empty outside multiplayer
   games. */
void __fastcall spawn_influences_collect(long player_index, s_spawn_influence_list *list);

/* Tests the biped tag's first pill or, if absent, its first sphere 0.0701 units above position.
   Returns true for NONE or if no contact blocks the spawn. */
bool __fastcall spawn_point_has_room(long tag_index, point3f const *position);

#endif
