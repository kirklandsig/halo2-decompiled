/* The impacts of a physics component: finding the one that a contact belongs to, and making room for a new
   one. */

#ifndef HAVOK_COMPONENT_IMPACTS_H
#define HAVOK_COMPONENT_IMPACTS_H

#include "base_definitions.h"

struct s_havok_component;
struct s_havok_impact_contact;

/* Finds the impact of the component that a contact belongs to and returns its index, or NONE. contact is
   an s_impact_data under another type name. */
long __fastcall havok_component_impact_find(
	s_havok_component *component, s_havok_impact_contact const *contact, bool check_position);

/* Returns whether both lists have room. */
bool __fastcall havok_component_impact_make_room(
	long rigid_body_index, s_havok_component *component, real maximum_camera_distance_squared);

#endif
