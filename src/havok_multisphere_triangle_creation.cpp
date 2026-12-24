// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair
// of shapes one of which is a triangle, holding the terms that solve for a
// point's weights in the triangle's plane and four unset indices, either way
// round.
#include <xmmintrin.h>
#include "havok_transform_agent.h"

#include "havok_multisphere_triangle.h"

// a triangle against another shape: the terms that solve for a point's
// weights in the triangle's plane, and eight indices that start unset
// @retail 0x2f7b20
c_havok_multisphere_triangle_agent *__cdecl havok_multisphere_triangle_agent_create(s_havok_transform_agent_side const *description, s_havok_multisphere_triangle_corners const **other, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_multisphere_triangle_agent(other, arg_3);
}

// the same with the two shapes the other way round
// @retail 0x2f7bb0
c_havok_triangle_multisphere_agent *__cdecl havok_triangle_multisphere_agent_create(s_havok_multisphere_triangle_corners const **description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_triangle_multisphere_agent(description, arg_3);
}
