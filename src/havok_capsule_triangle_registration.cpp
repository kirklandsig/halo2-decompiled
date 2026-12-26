// @flags /O2 /GL-
// Havok (third-party physics library): registering the functions that handle a capsule and a triangle, in
// either order, with the collision dispatcher.
#include "havok_agent_table.h"
#include "havok_shape_type_names.h"
#include "havok_capsule_triangle_registration.h"
#include "havok_triangle_capsule_creation.h"
#include "havok_triangle_capsule_queries.h"
#include "havok_triangle_capsule_cast.h"
#include "havok_capsule_triangle_creation.h"
#include "havok_capsule_triangle_queries.h"
#include "havok_pair_linear_cast.h"

enum
{
	_agent_handler_create = 0,
	_agent_handler_penetrations = 1,
	_agent_handler_closest_points = 2,
	_agent_handler_linear_cast = 3
};

struct s_havok_transform_agent_side;
struct s_havok_transform_factory_table;
class c_havok_triangle_capsule_agent;
struct s_havok_capsule_query_triangle;
class c_havok_capsule_triangle_agent;

// Registers the collision handlers for a capsule and a triangle in either order with the dispatcher.
// The triangle-first handlers exchange the shapes and turn the results back.
// With the capsule first, the dispatcher can use the ordinary pair cast.
// @retail 0x2f7a70
void __cdecl havok_capsule_triangle_agent_register(s_havok_collision_dispatcher *dispatcher)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_agent_handler_create] = (s_havok_agent_callback)havok_triangle_capsule_agent_create;
	handlers.handler[_agent_handler_penetrations] = (s_havok_agent_callback)havok_triangle_capsule_penetrations;
	handlers.handler[_agent_handler_closest_points] = (s_havok_agent_callback)havok_triangle_capsule_closest_points;
	handlers.handler[_agent_handler_linear_cast] = (s_havok_agent_callback)havok_triangle_capsule_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_triangle, _havok_shape_type_capsule);
	handlers.handler[_agent_handler_create] = (s_havok_agent_callback)havok_capsule_triangle_agent_create;
	handlers.handler[_agent_handler_penetrations] = (s_havok_agent_callback)havok_capsule_triangle_penetrations;
	handlers.handler[_agent_handler_closest_points] = (s_havok_agent_callback)havok_capsule_triangle_closest_points;
	handlers.handler[_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	dispatcher->havok_agent_table_register_pair(&handlers, _havok_shape_type_capsule, _havok_shape_type_triangle);
}
