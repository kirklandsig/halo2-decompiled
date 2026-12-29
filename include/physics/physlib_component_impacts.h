/* Matching new contacts to existing impacts and choosing which impacts to drop when the lists fill up. */

#ifndef PHYSLIB_COMPONENT_IMPACTS_H
#define PHYSLIB_COMPONENT_IMPACTS_H

#include "base_definitions.h"

struct s_physlib_component;
struct s_impact_data;

/* Returns the first matching impact index or NONE.
   A vehicle's friction points, such as its wheels, can share a sound for a pair of materials.
   The contact and impact must agree on whether they use a shared sound. Both kinds require
   the same pair of materials in either order. Impacts without a shared sound also require the
   same component pair in either order, the same friction point and the same joint type.
   Bipeds must be using their physics model. With check_position the points must
   be less than 0.5 world units apart, or less than 4 apart with a normal dot product above about 0.525. */
long __fastcall physlib_component_impact_find(
	s_physlib_component *component, s_impact_data const *contact, bool check_position);

/* Tries to make room for an impact and returns true if both the component list and global pool
   have room after any deletion. Returns false if the body cannot record impacts. NONE skips that test.
   A full list loses the last entry in list order whose priority exceeds replacement_priority_threshold.
   If only the pool is full, the same test applies to its last sorted slot.
   Some callers raise the threshold by 10% above the new impact's squared camera distance.
   Priority starts as the squared distance to the nearest local camera, capped at 25000000.
   With no local camera it starts at that limit. The impact update multiplies it by 1.5 for
   an impact with sounds or effects. */
bool __fastcall physlib_component_impact_make_room(
	long rigid_body_index, s_physlib_component *component, real replacement_priority_threshold);

#endif
