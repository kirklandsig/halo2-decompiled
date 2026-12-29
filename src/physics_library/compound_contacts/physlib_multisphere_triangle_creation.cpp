// @flags /O2 /GL- /GX
// These factories create the collision agent for a multisphere and a triangle, in either body order. An agent is the
// object that finds the contacts of one pair of shapes, and a multisphere is a shape of up to eight spheres.
// The agent caches measures of the triangle's edges and area. Its distance tests use them to turn a point
// into weights for the three corners.

#include <xmmintrin.h>
#include "physlib_transform_agent.h"

#include "physlib_multisphere_triangle.h"
#include "physlib_multisphere_triangle_creation.h"

// Creates the agent with the multisphere first. Both factories use only triangle_body and manager.
// The first word of the triangle body points to its shape. manager holds the contact manager's address.
// @retail 0x2f7b20
c_physlib_multisphere_triangle_agent *__cdecl physlib_multisphere_triangle_agent_create(
	s_physlib_transform_agent_side const *multisphere_body,
	s_physlib_multisphere_triangle_corners const **triangle_body,
	s_physlib_transform_factory_table **dispatcher, long manager)
{
	return new c_physlib_multisphere_triangle_agent(triangle_body, manager);
}

// Creates the agent for a pair with the triangle first.
// @retail 0x2f7bb0
c_physlib_triangle_multisphere_agent *__cdecl physlib_triangle_multisphere_agent_create(
	s_physlib_multisphere_triangle_corners const **triangle_body, c_physlib_shape_type_view **multisphere_body,
	s_physlib_transform_factory_table **dispatcher, long manager)
{
	return new c_physlib_triangle_multisphere_agent(triangle_body, manager);
}
