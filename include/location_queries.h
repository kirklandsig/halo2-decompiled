/* Finding named scenario objects, raising points into the map and testing the conditions in a cluster. */

#ifndef LOCATION_QUERIES_H
#define LOCATION_QUERIES_H

union point3f;
struct s_location;
struct s_scenario_name_table;

/* Raises the point in place by up to 150 steps of 0.05 world units to find a leaf. Returns 1 only if the
   original point was inside, otherwise 0. The object index is unused. */
long __fastcall point_raise_into_structure(long object_index, point3f *point);

/* The cluster's background sound can mark poor visibility. If either end of a sound path has this
   flag, actor_rate_audibility cuts the actor's hearing range to a quarter. */
bool __fastcall location_is_hard_to_see_in(s_location const *location);

/* Return the first case-sensitive match in the scenario's object names, or NONE. */
short __fastcall scenario_find_object_name(char const *name, s_scenario_name_table *table);

/* Tests the cluster's fog zone. On success the optional material_type receives the surface material for
   footsteps or impacts. Failure leaves it untouched. */
bool __fastcall location_point_is_submerged(
	s_location const *location, point3f const *point, short *material_type);

#endif
