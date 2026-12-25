/* The game uses structure clusters to check visibility, hearing conditions and submersion. */

#ifndef LOCATION_QUERIES_H
#define LOCATION_QUERIES_H

union point3f;
struct s_location;
struct s_scenario_name_table;

/* Raise the point in place by up to 150 steps of 0.05 world units to find a leaf. The result is true only
   if the original point was already inside the structure. */
long __fastcall point_raise_into_structure(long object_index, point3f *point);

/* Bit 0 of the cluster's environment tag marks poor visibility. If either end of a sound path has this
   flag, actor_rate_audibility cuts the actor's hearing range to a quarter. */
bool __fastcall location_is_hard_to_see_in(s_location const *location);

/* Return the first case-sensitive match in the scenario's object names, or NONE. */
short __fastcall scenario_find_object_name(char const *name, s_scenario_name_table *table);

/* A submerged point can supply the surface material for footsteps and impacts through zone_index. */
bool __fastcall location_point_is_submerged(
	s_location const *location, point3f const *point, short *zone_index);

#endif
