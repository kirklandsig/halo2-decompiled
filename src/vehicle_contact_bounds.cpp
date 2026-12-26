// @flags /O2 /Gr
/* Reads the box of a vehicle's contact query from the vehicle's physics definition. */

#include "base_definitions.h"
#include "vehicle_contact_bounds.h"
#include "vehicle_tag_definition.h"

/* Copy the lower and upper limits of x, y and z, in that order. Leave the buffer untouched if the block is empty or
   its first element lacks a box. The parameter order matches the original's code. */
// @retail 0x205510
bool vehicle_get_contact_query_bounds(s_havok_component *component, void const *definition_physics, void *buffer)
{
	bool result = false;
	s_vehicle_physics_definition const *physics = (s_vehicle_physics_definition const *)definition_physics;
	if (physics->geometry_count)
	{
		s_vehicle_contact_geometry *geometry = physics->geometry;
		if (geometry->flags & k_vehicle_has_query_bounds)
		{
			*(s_vehicle_query_bounds *)buffer = geometry->bounds;
			result = true;
		}
	}
	return result;
}
