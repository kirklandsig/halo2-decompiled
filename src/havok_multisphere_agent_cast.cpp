// Sweeps the first entry_count spheres of a multisphere along the same path from their world centers.
// Also defines c_havok_sphere_shape::type for the temporary child sphere.
// @flags /O2 /GL- /GX
#include "havok_multisphere_query.h"
#include "havok_shape_type_names.h"

long c_havok_sphere_shape::type()
{
	return _havok_shape_type_sphere;
}

// Sweeps one sphere per stored entry against the other body.
// The cast uses the first entry's agent for every test. It counts down from entry_count - 1
// to zero, using the counter as both sphere index and child key even if setup skipped a sphere.
// @retail 0x2e8240
void c_havok_multisphere_agent::havok_multisphere_agent_linear_cast(s_havok_transform_agent_side const *multisphere_body,
	s_havok_transform_agent_side const *other_body, void const *input, void *collector, void *start_collector)
{
	s_havok_multisphere const *shape = (s_havok_multisphere const *)multisphere_body->shape;
	s_havok_transform_agent_placement placement(*multisphere_body->placement);
	c_havok_sphere_shape sphere(0.0f);
	s_havok_sphere_body child(multisphere_body, &placement);
	s_havok_sphere_entry const *first_entry = agents.entries;
	for (long i = agents.entry_count - 1; i >= 0; --i)
	{
		__m128 const &point = shape->spheres[i];
		__m128 rotated;
		havok_rotate(rotated, placement.transform, point);
		havok_set_add(placement.transform.columns[k_havok_transform_translation_column],
			multisphere_body->placement->transform.columns[k_havok_transform_translation_column], rotated);
		sphere.radius = point.m128_f32[k_havok_sphere_radius_lane];
		child.shape = &sphere;
		child.key = i;
		first_entry->agent->linear_cast(&child, other_body, input, collector, start_collector);
	}
}
