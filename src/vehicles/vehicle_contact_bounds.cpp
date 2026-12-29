// @flags /O2 /Gr
/* Reads the box of a vehicle's contact query from the vehicle's physics definition. */

#include "base_definitions.h"
#include "vehicle_contact_bounds.h"
#include "vehicle_tag_definition.h"

/* Copies the first geometry entry's local x, y and z limits into bounds and returns true.
   If the entry or its box is absent, returns false and leaves bounds unchanged.
   The function ignores component. The parameter order matches the original's code. */
// @retail 0x205510
bool vehicle_get_contact_query_bounds(s_physlib_component *component, void const *definition_physics, s_vehicle_query_bounds *bounds)
{
	bool result = false;
	s_vehicle_physics_definition const *physics = (s_vehicle_physics_definition const *)definition_physics;
	if (physics->geometry_count)
	{
		s_vehicle_contact_geometry *geometry = physics->geometry;
		if (geometry->flags & k_vehicle_has_query_bounds)
		{
			*bounds = geometry->bounds;
			result = true;
		}
	}
	return result;
}
