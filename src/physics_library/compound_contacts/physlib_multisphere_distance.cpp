// @flags /O2 /GL- /GX
// Finds the closest points between a multisphere, one shape made of up to eight spheres, and another body.
// The query tests each sphere by itself. It keeps no agent, the object the physics library otherwise keeps for a pair
// of shapes. The shared collector receives results keyed by sphere index.

#include "physlib_multisphere_dispatch.h"

// Sends each sphere's closest points to the collector.
// @retail 0x2e80a0
void __cdecl physlib_multisphere_query_closest_points(s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_child_query_body const *other_body, s_physlib_dispatch *const *input, void *collector)
{
	s_physlib_multisphere const *shape = (s_physlib_multisphere const *)multisphere_body->shape;
	s_physlib_transform_agent_placement placement(*multisphere_body->placement);
	c_physlib_sphere_shape sphere(0.0f);
	s_physlib_sphere_body child(multisphere_body, &placement);
	// The body stores an untyped shape pointer. Its virtual type query selects the handler.
	long other_type = ((c_physlib_shape_type_view *)other_body->shape)->type();
	for (long i = 0; i < shape->sphere_count; ++i)
	{
		__m128 const *point = &shape->spheres[i];
		__m128 rotated;
		physlib_rotate(rotated, placement.transform, *point);
		physlib_set_add(placement.transform.columns[k_physlib_transform_translation_column],
			multisphere_body->placement->transform.columns[k_physlib_transform_translation_column], rotated);
		sphere.radius = point->m128_f32[k_physlib_sphere_radius_lane];
		child.shape = &sphere;
		child.key = i;
		long sphere_type = sphere.type();
		physlib_query_handler_proc handler = (*input)->closest[sphere_type][other_type];
		handler(&child, other_body, input, collector);
	}
}
