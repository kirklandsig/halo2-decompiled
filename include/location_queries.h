/* Finding named scenario objects, raising points into the map and testing the conditions in a cluster. */

#ifndef LOCATION_QUERIES_H
#define LOCATION_QUERIES_H

#include "base_definitions.h"
#include "layout_checks.h"

union point3f;
struct s_location;

enum { k_scenario_object_name_length = 0x20 };

// A scenario name identifies a placement by type and index.
struct s_scenario_object_name
{
	char name[k_scenario_object_name_length];
	short type;
	short index;
};

struct s_scenario_name_table
{
	byte unknown00[0x48];
	long object_name_count;
	s_scenario_object_name *object_names;
};

CHECK_SIZE(s_scenario_object_name, 0x24);
CHECK_OFFSET(s_scenario_name_table, object_name_count, 0x48);
CHECK_OFFSET(s_scenario_name_table, object_names, 0x4c);

/* Raises the point in place by up to 150 steps of 0.05 world units to find a leaf. Returns 1 only if the
   original point was inside, otherwise 0. The object index is unused. */
long __fastcall point_raise_into_structure(long object_index, point3f *point);

/* Requires a valid cluster index. Returns true if the cluster's background loop marks poor visibility.
   At either end of a sound path this cuts the hearing range in actor_rate_audibility to a quarter. */
bool __fastcall location_is_hard_to_see_in(s_location const *location);

/* Returns the position of the first case-sensitive match in the scenario's object name table, or NONE. */
short __fastcall scenario_find_object_name(char const *name, s_scenario_name_table *table);

/* Tests the cluster's fog zone. On success the optional material_type receives the surface material for
   footsteps or impacts. Failure leaves it untouched. */
bool __fastcall location_point_is_submerged(
	s_location const *location, point3f const *point, short *material_type);

#endif
