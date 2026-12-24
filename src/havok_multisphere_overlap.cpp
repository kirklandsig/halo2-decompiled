// @flags /O2 /GL- /GX
#include "lane_a_multisphere_dispatch.h"

// Tests a multisphere for overlap with another shape without a kept agent.
// @retail 0x2e86e0
void __cdecl havok_multisphere_query_penetrations(s_havok_child_query_body const *a, s_havok_child_query_body const *b, lane_a_dispatch *const *input, void *collector)
{
	lane_a_multisphere const *shape = (lane_a_multisphere const *)a->shape;
	s_havok_transform_agent_placement placement(*(s_havok_transform_agent_placement const *)a->placement);
	c_havok_sphere_shape sphere(0.0f);
	lane_a_sphere_body child(a, &placement);
	long other_type = ((c_havok_transform_type_view *)b->shape)->type();
	for (long i = 0; i < shape->sphere_count; ++i)
	{
		__m128 const *point = &shape->spheres[i];
		__m128 rotated;
		lane_a_rotate(rotated, placement.transform, *point);
		lane_a_set_add(placement.transform.rows[3],
			((s_havok_transform_agent_placement const *)a->placement)->transform.rows[3], rotated);
		sphere.radius = ((float const *)point)[3];
		child.shape = &sphere;
		child.key = i;
		long type = sphere.type();
		lane_a_query_handler handler = (*input)->penetration[type][other_type];
		handler(&child, b, input, collector);
		if (((lane_a_stop_collector *)collector)->early_out)
			break;
	}
}
