/* Reads the local box that sets the bounds for the vehicle's hover and suspension rays. */

#ifndef VEHICLE_CONTACT_BOUNDS_H
#define VEHICLE_CONTACT_BOUNDS_H

struct s_physlib_component;
struct s_vehicle_query_bounds;

/* Copies the first geometry entry's local x, y and z limits into bounds and returns true.
   Returns false and leaves bounds alone if the entry or its box is absent.
   definition_physics points to an s_vehicle_physics_definition. The function ignores component. */
bool __fastcall vehicle_get_contact_query_bounds(
	s_physlib_component *component, void const *definition_physics, s_vehicle_query_bounds *bounds);

#endif
