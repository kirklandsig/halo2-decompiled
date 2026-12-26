// @flags /O2 /GL-
// The collision dispatcher handles triangles and multispheres in either order.

#include "havok_agent_table.h"
#include "havok_multisphere_triangle_registration.h"
#include "havok_multisphere_triangle_creation.h"
#include "havok_triangle_multisphere_queries.h"
#include "havok_triangle_multisphere_cast.h"
#include "havok_multisphere_triangle_penetrations.h"
#include "havok_multisphere_triangle_query.h"
#include "havok_pair_linear_cast.h"

struct s_havok_transform_agent_side;
struct s_havok_transform_factory_table;
class c_havok_triangle_multisphere_agent;
struct s_havok_multisphere_triangle_corners;
class c_havok_multisphere_triangle_agent;

enum
{
	_shape_kind_triangle = 5,
	_shape_kind_multisphere = 9
};

enum
{
	_agent_callback_create = 0,
	_agent_callback_penetrations = 1,
	_agent_callback_closest_points = 2,
	_agent_callback_linear_cast = 3
};

// The triangle-first order needs a reversed cast. The multisphere-first order uses the generic cast.
// @retail 0x2f8900
void __cdecl havok_multisphere_triangle_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_agent_callback_create] = (s_havok_agent_callback)havok_triangle_multisphere_agent_create;
	handlers.handler[_agent_callback_penetrations] = (s_havok_agent_callback)havok_triangle_multisphere_penetrations;
	handlers.handler[_agent_callback_closest_points] = (s_havok_agent_callback)havok_triangle_multisphere_closest_points;
	handlers.handler[_agent_callback_linear_cast] = (s_havok_agent_callback)havok_triangle_multisphere_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _shape_kind_triangle, _shape_kind_multisphere);
	handlers.handler[_agent_callback_create] = (s_havok_agent_callback)havok_multisphere_triangle_agent_create;
	handlers.handler[_agent_callback_penetrations] = (s_havok_agent_callback)havok_multisphere_triangle_penetrations;
	handlers.handler[_agent_callback_closest_points] = (s_havok_agent_callback)havok_multisphere_triangle_closest_points;
	handlers.handler[_agent_callback_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _shape_kind_multisphere, _shape_kind_triangle);
}
