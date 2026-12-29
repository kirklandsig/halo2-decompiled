// @flags /O2 /GL-
// The collision dispatcher handles spheres (4) and boxes (6) in either order.
// The sphere-first entry uses the shared linear cast.
#include "physlib_shape_type_names.h"
#include "physlib_agent_table.h"
#include "physlib_sphere_box_registration.h"
#include "physlib_sphere_box_creation.h"
#include "physlib_box_sphere_queries.h"
#include "physlib_box_sphere_cast.h"
#include "physlib_sphere_box_queries.h"
#include "physlib_pair_linear_cast.h"

struct s_physlib_sphere_box_body;
class c_physlib_sphere_box_overlap_collector;
class c_physlib_sphere_box_agent;

// @retail 0x2f2800
void __cdecl physlib_sphere_box_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_box_sphere_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_box_sphere_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_box_sphere_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_box_sphere_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_box, _physlib_shape_type_sphere);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_sphere_box_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_sphere_box_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_sphere_box_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_sphere, _physlib_shape_type_box);
}
