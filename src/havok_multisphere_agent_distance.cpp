// @flags /O2 /GL- /GX
// Each child agent finds the closest points between its sphere and the other shape.
#include "havok_multisphere_query.h"

// The entry selects the sphere, but the child key counts down as the entries advance.
// @retail 0x2e7f30
void c_havok_multisphere_agent::havok_multisphere_agent_closest_points(s_havok_child_query_body const *multisphere_body, void const *other_body, void const *input, void *collector)
{
	s_havok_multisphere const *shape = (s_havok_multisphere const *)multisphere_body->shape;
	s_havok_transform_agent_placement placement(*(s_havok_transform_agent_placement const *)multisphere_body->placement);
	c_havok_sphere_shape sphere(0.0f);
	s_havok_sphere_body child(multisphere_body, &placement);
	s_havok_sphere_entry const *entry = agents.entries;
	for (long child_key = agents.entry_count - 1; child_key >= 0; ++entry, --child_key)
	{
		__m128 const &point = shape->spheres[entry->sphere_index];
		__m128 rotated;
		havok_rotate(rotated, placement.transform, point);
		havok_set_add(placement.transform.columns[3],
			((s_havok_transform_agent_placement const *)multisphere_body->placement)->transform.columns[3], rotated);
		sphere.radius = point.m128_f32[3];
		child.shape = &sphere;
		child.key = child_key;
		entry->agent->get_closest_points(&child, other_body, input, collector);
	}
}
