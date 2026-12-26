// A multisphere cast moves the selected spheres along the same path from their own world centres.
// @flags /O2 /GL- /GX
#include "havok_multisphere_query.h"
#include "havok_shape_type_names.h"

long c_havok_sphere_shape::type()
{
	return _havok_shape_type_sphere;
}

// The cast uses the first entry's agent for every test. It counts down from entry_count - 1
// to zero, using the counter as both sphere index and child key even if setup skipped a sphere.
// @retail 0x2e8240
void c_havok_multisphere_agent::havok_multisphere_agent_linear_cast(s_havok_child_query_body const *multisphere_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	s_havok_multisphere const *shape = (s_havok_multisphere const *)multisphere_body->shape;
	s_havok_transform_agent_placement placement(*(s_havok_transform_agent_placement const *)multisphere_body->placement);
	c_havok_sphere_shape sphere(0.0f);
	s_havok_sphere_body child(multisphere_body, &placement);
	s_havok_sphere_entry const *first_entry = agents.entries;
	for (long i = agents.entry_count - 1; i >= 0; --i)
	{
		__m128 const &point = shape->spheres[i];
		__m128 rotated;
		havok_rotate(rotated, placement.transform, point);
		havok_set_add(placement.transform.columns[3],
			((s_havok_transform_agent_placement const *)multisphere_body->placement)->transform.columns[3], rotated);
		sphere.radius = ((float const *)&point)[3];
		child.shape = &sphere;
		child.key = i;
		first_entry->agent->slot_3(&child, other_body, input, collector, start_collector);
	}
}
