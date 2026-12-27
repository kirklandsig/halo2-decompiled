// @flags /O2 /GL-
// Registers the collision handlers for spheres (type 4) and triangles (type 5) with the dispatcher in both orders.
#include "havok_shape_type_names.h"
#include "havok_agent_table.h"
#include "havok_sphere_triangle_registration.h"
#include "havok_sphere_triangle_creation.h"
#include "havok_triangle_sphere_queries.h"
#include "havok_triangle_sphere_cast.h"
#include "havok_sphere_triangle_penetrations.h"
#include "havok_sphere_triangle_closest.h"
#include "havok_pair_linear_cast.h"

struct s_havok_transform_agent_side;
struct s_havok_transform_factory_table;
class c_havok_triangle_sphere_agent;
struct s_havok_sphere_query_triangle;
class c_havok_sphere_triangle_agent;

// @retail 0x2f1ab0
void __cdecl havok_sphere_triangle_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_triangle_sphere_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_triangle_sphere_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_triangle_sphere_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_triangle_sphere_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_triangle, _havok_shape_type_sphere);
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_sphere_triangle_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_sphere_triangle_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_sphere_triangle_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_sphere, _havok_shape_type_triangle);
}
