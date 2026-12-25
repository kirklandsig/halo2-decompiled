/* Reads the box of a vehicle's contact query from the vehicle's physics definition. */

#ifndef VEHICLE_CONTACT_BOUNDS_H
#define VEHICLE_CONTACT_BOUNDS_H

struct s_havok_component;

bool __fastcall vehicle_get_contact_query_bounds(
	s_havok_component *component, void const *definition_physics, void *buffer);

#endif
