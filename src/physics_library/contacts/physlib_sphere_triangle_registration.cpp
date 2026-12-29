// @flags /O2 /GL-
// Registers the collision handlers for spheres (type 4) and triangles (type 5) with the dispatcher in both orders.
#include "physlib_shape_type_names.h"
#include "physlib_agent_table.h"
#include "physlib_sphere_triangle_registration.h"
#include "physlib_sphere_triangle_creation.h"
#include "physlib_triangle_sphere_queries.h"
#include "physlib_triangle_sphere_cast.h"
#include "physlib_sphere_triangle_penetrations.h"
#include "physlib_sphere_triangle_closest.h"
#include "physlib_pair_linear_cast.h"

struct s_physlib_transform_agent_side;
struct s_physlib_transform_factory_table;
class c_physlib_triangle_sphere_agent;
struct s_physlib_sphere_query_triangle;
class c_physlib_sphere_triangle_agent;

// @retail 0x2f1ab0
void __cdecl physlib_sphere_triangle_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_triangle_sphere_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_triangle_sphere_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_triangle_sphere_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] =
		(s_physlib_agent_callback)physlib_triangle_sphere_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_triangle, _physlib_shape_type_sphere);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_sphere_triangle_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_sphere_triangle_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_sphere_triangle_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_sphere, _physlib_shape_type_triangle);
}
