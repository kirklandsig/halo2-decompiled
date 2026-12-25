// @flags /O2 /GL- /GX
// A linear cast sweeps each sphere along the same path against the other body without keeping an agent.
// Each cast uses the sphere index as its key and shares the collectors for path and starting hits.

#include "havok_multisphere_dispatch.h"

// @retail 0x2e83c0
void __cdecl havok_multisphere_query_linear_cast(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_dispatch *const *input, void *collector, void *start_collector)
{
	s_havok_multisphere const *shape = (s_havok_multisphere const *)a->shape;
	s_havok_transform_agent_placement placement(*(s_havok_transform_agent_placement const *)a->placement);
	c_havok_sphere_shape sphere(0.0f);
	s_havok_sphere_body child(a, &placement);
	long other_type = ((c_havok_transform_type_view *)b->shape)->type();
	for (long i = 0; i < shape->sphere_count; ++i)
	{
		__m128 const *point = &shape->spheres[i];
		__m128 rotated;
		havok_rotate(rotated, placement.transform, *point);
		havok_set_add(placement.transform.columns[3],
			((s_havok_transform_agent_placement const *)a->placement)->transform.columns[3], rotated);
		sphere.radius = ((float const *)point)[3];
		child.shape = &sphere;
		child.key = i;
		long type = sphere.type();
		havok_cast_handler_proc handler = (*input)->linear_cast[type][other_type];
		handler(&child, b, input, collector, start_collector);
	}
}
