/* Finding named scenario objects, raising points into the map and testing the conditions in a cluster.
   A cluster is a group of leaves of the level's BSP tree, about the size of a room. */

#ifndef LOCATION_QUERIES_H
#define LOCATION_QUERIES_H

#include "base_definitions.h"
#include "scenario_named_objects.h"

union point3f;
struct s_location;

/* Raises the point in place if necessary and returns 1 only if it was already inside the structure.
   Otherwise it returns 0, even if raising the point succeeds. It tries up to 150 steps of 0.05 world
   units to find a leaf, a piece of the space inside the structure. If no step finds one, the point stays
   7.5 units above its old place. The object index is unused. */
long __fastcall point_raise_into_structure(long object_index, point3f *point);

/* Returns true if the cluster's background sound loop marks poor visibility. The cluster index must be valid.
   At either end of a sound path poor visibility cuts the hearing range in actor_rate_audibility to a quarter. */
bool __fastcall location_is_hard_to_see_in(s_location const *location);

/* Returns the position of the first case-sensitive match in the scenario's object name table, or NONE. */
short __fastcall scenario_find_object_name(char const *name, s_scenario_name_table *table);

/* A point counts as submerged if it lies in the cluster's fog and the fog plane entry has a material.
   Effects use this test to distinguish above water from underwater. On success the optional material_type
   receives the surface material for footsteps or impacts. Failure leaves it untouched. */
bool __fastcall location_point_is_submerged(
	s_location const *location, point3f const *point, short *material_type);

#endif
