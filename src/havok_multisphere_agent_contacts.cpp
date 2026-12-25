// @flags /O2 /GL- /GX
// Each child agent collects contacts for a temporary sphere placed at its world centre.
#include "havok_multisphere_query.h"

// The entry selects the sphere, but the child key counts down as the entries advance.
// @retail 0x2e7dc0
void c_havok_multisphere_agent::havok_multisphere_agent_collect_contacts(s_havok_child_query_body const *a, void const *b, void const *input, void *collector)
{
	s_havok_multisphere const *shape = (s_havok_multisphere const *)a->shape;
	s_havok_transform_agent_placement placement(*(s_havok_transform_agent_placement const *)a->placement);
	c_havok_sphere_shape sphere(0.0f);
	s_havok_sphere_body child(a, &placement);
	s_havok_sphere_entry const *entry = agents.entries;
	for (long i = agents.entry_count - 1; i >= 0; ++entry, --i)
	{
		__m128 const &point = shape->spheres[entry->sphere_index];
		__m128 rotated;
		havok_rotate(rotated, placement.transform, point);
		havok_set_add(placement.transform.columns[3],
			((s_havok_transform_agent_placement const *)a->placement)->transform.columns[3], rotated);
		sphere.radius = ((float const *)&point)[3];
		child.shape = &sphere;
		child.key = i;
		entry->agent->slot_4(&child, b, input, collector);
	}
}
