// @flags /O2 /GL-
// Registers the functions that test a multisphere, one shape made of up to eight spheres, against a triangle.
// The collision dispatcher selects them by the two shape types, in either order.

#include "physlib_agent_table.h"
#include "physlib_shape_type_names.h"
#include "physlib_multisphere_triangle_registration.h"
#include "physlib_multisphere_triangle_creation.h"
#include "physlib_triangle_multisphere_queries.h"
#include "physlib_triangle_multisphere_cast.h"
#include "physlib_multisphere_triangle_penetrations.h"
#include "physlib_multisphere_triangle_query.h"
#include "physlib_pair_linear_cast.h"

struct s_physlib_transform_agent_side;
struct s_physlib_transform_factory_table;
class c_physlib_triangle_multisphere_agent;
struct s_physlib_multisphere_triangle_corners;
class c_physlib_multisphere_triangle_agent;

enum
{
	_agent_callback_create = 0,
	_agent_callback_penetrations = 1,
	_agent_callback_closest_points = 2,
	_agent_callback_linear_cast = 3
};

// Register collision handlers for both orders of a multisphere and a triangle.
// With the triangle first, the cast moves the spheres in the opposite direction.
// With the multisphere first, the generic cast handles the pair.
// @retail 0x2f8900
void __cdecl physlib_multisphere_triangle_agent_register(s_physlib_collision_dispatcher *dispatcher)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_agent_callback_create] = (s_physlib_agent_callback)physlib_triangle_multisphere_agent_create;
	handlers.handler[_agent_callback_penetrations] =
		(s_physlib_agent_callback)physlib_triangle_multisphere_penetrations;
	handlers.handler[_agent_callback_closest_points] = (s_physlib_agent_callback)physlib_triangle_multisphere_closest_points;
	handlers.handler[_agent_callback_linear_cast] = (s_physlib_agent_callback)physlib_triangle_multisphere_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_triangle,
		_physlib_shape_type_multisphere);
	handlers.handler[_agent_callback_create] = (s_physlib_agent_callback)physlib_multisphere_triangle_agent_create;
	handlers.handler[_agent_callback_penetrations] =
		(s_physlib_agent_callback)physlib_multisphere_triangle_penetrations;
	handlers.handler[_agent_callback_closest_points] = (s_physlib_agent_callback)physlib_multisphere_triangle_closest_points;
	handlers.handler[_agent_callback_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_multisphere,
		_physlib_shape_type_triangle);
}
