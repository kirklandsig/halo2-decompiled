// @flags /O2 /GL- /GX
#include "havok_multisphere_query.h"

// The multisphere agent tests its spheres for overlap until the collector asks it to stop.
// The entry selects the sphere, but the child key counts down as the entries advance.
// @retail 0x2e8560
void c_havok_multisphere_agent::havok_multisphere_agent_penetrations(s_havok_transform_agent_side const *multisphere_body,
	s_havok_transform_agent_side const *other_body, void const *input, void *collector)
{
	s_havok_multisphere const *shape = (s_havok_multisphere const *)multisphere_body->shape;
	s_havok_transform_agent_placement placement(*multisphere_body->placement);
	c_havok_sphere_shape sphere(0.0f);
	s_havok_sphere_body child(multisphere_body, &placement);
	s_havok_sphere_entry const *entry = agents.entries;
	long const count = agents.entry_count;
	long child_key = count - 1;
	for (; child_key >= 0; ++entry, --child_key)
	{
		__m128 const &point = shape->spheres[entry->sphere_index];
		__m128 rotated;
		havok_rotate(rotated, placement.transform, point);
		havok_set_add(placement.transform.columns[k_havok_transform_translation_column],
			multisphere_body->placement->transform.columns[k_havok_transform_translation_column], rotated);
		sphere.radius = point.m128_f32[k_havok_sphere_radius_lane];
		child.shape = &sphere;
		child.key = child_key;
		entry->agent->get_penetrations(&child, other_body, input, collector);
		if (((s_havok_stop_collector *)collector)->get_early_out())
			break;
	}
}
