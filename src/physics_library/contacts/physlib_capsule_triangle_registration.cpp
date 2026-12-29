// @flags /O2 /GL-
// Registering the functions that handle a capsule and a triangle, in either order, with the collision dispatcher.
#include "physlib_agent_table.h"
#include "physlib_shape_type_names.h"
#include "physlib_capsule_triangle_registration.h"
#include "physlib_triangle_capsule_creation.h"
#include "physlib_triangle_capsule_queries.h"
#include "physlib_triangle_capsule_cast.h"
#include "physlib_capsule_triangle_creation.h"
#include "physlib_capsule_triangle_queries.h"
#include "physlib_pair_linear_cast.h"

enum
{
	_agent_handler_create = 0,
	_agent_handler_penetrations = 1,
	_agent_handler_closest_points = 2,
	_agent_handler_linear_cast = 3
};

struct s_physlib_transform_agent_side;
struct s_physlib_transform_factory_table;
class c_physlib_triangle_capsule_agent;
struct s_physlib_capsule_query_triangle;
class c_physlib_capsule_triangle_agent;

// Registers the collision handlers for a capsule and a triangle in either order with the dispatcher.
// The triangle-first handlers exchange the shapes and turn the results back.
// With the capsule first, the dispatcher can use the ordinary pair cast.
// @retail 0x2f7a70
void __cdecl physlib_capsule_triangle_agent_register(s_physlib_collision_dispatcher *dispatcher)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_agent_handler_create] = (s_physlib_agent_callback)physlib_triangle_capsule_agent_create;
	handlers.handler[_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_triangle_capsule_penetrations;
	handlers.handler[_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_triangle_capsule_closest_points;
	handlers.handler[_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_triangle_capsule_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_triangle, _physlib_shape_type_capsule);
	handlers.handler[_agent_handler_create] = (s_physlib_agent_callback)physlib_capsule_triangle_agent_create;
	handlers.handler[_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_capsule_triangle_penetrations;
	handlers.handler[_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_capsule_triangle_closest_points;
	handlers.handler[_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	dispatcher->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_capsule, _physlib_shape_type_triangle);
}
