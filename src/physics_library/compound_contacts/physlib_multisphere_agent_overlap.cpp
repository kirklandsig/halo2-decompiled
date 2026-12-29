// @flags /O2 /GL- /GX
#include "physlib_multisphere_query.h"

// The multisphere agent tests its spheres for overlap until the collector asks it to stop.
// The entry selects the sphere, but the child key counts down as the entries advance.
// @retail 0x2e8560
void c_physlib_multisphere_agent::physlib_multisphere_agent_penetrations(s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_transform_agent_side const *other_body, void const *input, void *collector)
{
	s_physlib_multisphere const *shape = (s_physlib_multisphere const *)multisphere_body->shape;
	s_physlib_transform_agent_placement placement(*multisphere_body->placement);
	c_physlib_sphere_shape sphere(0.0f);
	s_physlib_sphere_body child(multisphere_body, &placement);
	s_physlib_sphere_entry const *entry = agents.entries;
	long const count = agents.entry_count;
	long child_key = count - 1;
	for (; child_key >= 0; ++entry, --child_key)
	{
		__m128 const &point = shape->spheres[entry->sphere_index];
		__m128 rotated;
		physlib_rotate(rotated, placement.transform, point);
		physlib_set_add(placement.transform.columns[k_physlib_transform_translation_column],
			multisphere_body->placement->transform.columns[k_physlib_transform_translation_column], rotated);
		sphere.radius = point.m128_f32[k_physlib_sphere_radius_lane];
		child.shape = &sphere;
		child.key = child_key;
		entry->agent->get_penetrations(&child, other_body, input, collector);
		if (((s_physlib_stop_collector *)collector)->get_early_out())
			break;
	}
}
