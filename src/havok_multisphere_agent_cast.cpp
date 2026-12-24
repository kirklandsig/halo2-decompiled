// @flags /O2 /GL- /GX
#include "lane_a_multisphere_query.h"

// The sphere's virtual shape type, folded with the retail return-four body.
long c_havok_sphere_shape::type()
{
	return 4;
}

// Casts each sphere along the path, always through the agent kept for the first sphere.
// @retail 0x2e8240
void c_havok_multisphere_agent::havok_multisphere_agent_linear_cast(s_havok_child_query_body const *a, void const *b, void const *input, void *collector, void *start_collector)
{
	s_havok_multisphere const *shape = (s_havok_multisphere const *)a->shape;
	s_havok_transform_agent_placement placement(*(s_havok_transform_agent_placement const *)a->placement);
	c_havok_sphere_shape sphere(0.0f);
	s_havok_sphere_body child(a, &placement);
	s_havok_sphere_entry const *entry = agents.entries;
	for (long i = agents.entry_count - 1; i >= 0; --i)
	{
		__m128 const &point = shape->spheres[i];
		__m128 rotated;
		havok_rotate(rotated, placement.transform, point);
		havok_set_add(placement.transform.rows[3],
			((s_havok_transform_agent_placement const *)a->placement)->transform.rows[3], rotated);
		sphere.radius = ((float const *)&point)[3];
		child.shape = &sphere;
		child.key = i;
		entry->agent->slot_3(&child, b, input, collector, start_collector);
	}
}
