// @flags /O2 /GL- /GX
// Tests a multisphere, one shape made of up to eight spheres, for overlap with another body.
// The query tests each sphere by itself. It keeps no agent, the object Havok otherwise keeps for a pair of shapes.
// The collector can stop the search after any sphere.

#include "havok_multisphere_dispatch.h"

// Reports overlapping pairs until the collector signals early_out.
// @retail 0x2e86e0
void __cdecl havok_multisphere_query_penetrations(s_havok_transform_agent_side const *multisphere_body,
	s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *collector)
{
	s_havok_multisphere const *shape = (s_havok_multisphere const *)multisphere_body->shape;
	s_havok_transform_agent_placement placement(*multisphere_body->placement);
	c_havok_sphere_shape sphere(0.0f);
	s_havok_sphere_body child(multisphere_body, &placement);
	// The body stores an untyped shape pointer. Its virtual type query selects the handler.
	long other_type = ((c_havok_shape_type_view *)other_body->shape)->type();
	for (long i = 0; i < shape->sphere_count; ++i)
	{
		__m128 const *point = &shape->spheres[i];
		__m128 rotated;
		havok_rotate(rotated, placement.transform, *point);
		havok_set_add(placement.transform.columns[k_havok_transform_translation_column],
			multisphere_body->placement->transform.columns[k_havok_transform_translation_column], rotated);
		sphere.radius = point->m128_f32[k_havok_sphere_radius_lane];
		child.shape = &sphere;
		child.key = i;
		long sphere_type = sphere.type();
		havok_query_handler_proc handler = (*input)->penetration[sphere_type][other_type];
		handler(&child, other_body, input, collector);
		if (((s_havok_stop_collector *)collector)->early_out)
			break;
	}
}
