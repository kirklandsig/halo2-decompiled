// @flags /O2 /GL- /GX
// Both factories use the triangle to prepare the barycentric terms for the pair's distance tests.
// The triangle can be either body in the pair.

#include <xmmintrin.h>
#include "havok_transform_agent.h"

#include "havok_multisphere_triangle.h"
#include "havok_multisphere_triangle_creation.h"

// @retail 0x2f7b20
c_havok_multisphere_triangle_agent *__cdecl havok_multisphere_triangle_agent_create(
	s_havok_transform_agent_side const *multisphere_body, s_havok_multisphere_triangle_corners const **triangle_body,
	s_havok_transform_factory_table **dispatcher, long manager)
{
	return new c_havok_multisphere_triangle_agent(triangle_body, manager);
}

// @retail 0x2f7bb0
c_havok_triangle_multisphere_agent *__cdecl havok_triangle_multisphere_agent_create(
	s_havok_multisphere_triangle_corners const **triangle_body, c_havok_transform_type_view **multisphere_body,
	s_havok_transform_factory_table **dispatcher, long manager)
{
	return new c_havok_triangle_multisphere_agent(triangle_body, manager);
}
