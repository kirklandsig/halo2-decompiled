/* Matching new contacts to existing impacts and choosing which impacts to drop when the lists fill up. */

#ifndef HAVOK_COMPONENT_IMPACTS_H
#define HAVOK_COMPONENT_IMPACTS_H

#include "base_definitions.h"

struct s_havok_component;
struct s_havok_impact_contact;

/* Returns the first matching impact index or NONE. With check_position the points must be less than
   0.5 world units apart, or less than 4 apart with a normal dot product above about 0.525. */
long __fastcall havok_component_impact_find(
	s_havok_component *component, s_havok_impact_contact const *contact, bool check_position);

/* Returns true if both the component list and the global pool have room. NONE skips the body's
   permission check. A full list can lose its last entry beyond the squared camera distance limit.
   If only the pool is full, only the last sorted impact is eligible. */
bool __fastcall havok_component_impact_make_room(
	long rigid_body_index, s_havok_component *component, real maximum_camera_distance_squared);

#endif
