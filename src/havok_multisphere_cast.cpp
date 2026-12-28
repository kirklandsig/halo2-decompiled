// @flags /O2 /GL- /GX
// Sweeps a multisphere, one shape made of up to eight spheres, along a path against another body.
// The cast tests each sphere by itself. It keeps no agent, the object Havok otherwise keeps for a pair of shapes.
// Each cast uses the sphere index as its key and shares the collectors for path and starting hits.

#include "havok_multisphere_dispatch.h"

// Reports hits along the path and any requested initial contacts.
// input is the address of header.dispatcher, the first field of an s_havok_linear_cast_query. That record also
// holds the path. Each handler receives the same address.
// @retail 0x2e83c0
void __cdecl havok_multisphere_query_linear_cast(s_havok_transform_agent_side const *multisphere_body,
	s_havok_child_query_body const *other_body, s_havok_dispatch *const *input, void *collector, void *start_collector)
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
		havok_cast_handler_proc handler = (*input)->linear_cast[sphere_type][other_type];
		handler(&child, other_body, input, collector, start_collector);
	}
}
