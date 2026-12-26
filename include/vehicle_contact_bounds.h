/* Reads the box of a vehicle's contact query from the vehicle's physics definition. */

#ifndef VEHICLE_CONTACT_BOUNDS_H
#define VEHICLE_CONTACT_BOUNDS_H

struct s_havok_component;

/* definition_physics points to an s_vehicle_physics_definition. Copies the first geometry entry's
   local x, y and z limits into buffer as an s_vehicle_query_bounds and returns true.
   Returns false and leaves the buffer alone if the entry or its box is absent. Ignores component. */
bool __fastcall vehicle_get_contact_query_bounds(
	s_havok_component *component, void const *definition_physics, void *buffer);

#endif
