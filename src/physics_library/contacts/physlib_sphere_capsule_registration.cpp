// @flags /O2 /GL-
// The collision dispatcher handles spheres (4) and capsules (7) in either order.
// The sphere-first entry uses the shared linear cast.
#include "physlib_shape_type_names.h"
#include "physlib_agent_table.h"
#include "physlib_pair_collector.h"
#include "physlib_sphere_capsule_registration.h"
#include "physlib_sphere_capsule_creation.h"
#include "physlib_capsule_sphere_cast.h"
#include "physlib_sphere_capsule_queries.h"
#include "physlib_pair_linear_cast.h"

class c_physlib_sphere_capsule_agent;
void __cdecl physlib_capsule_sphere_penetrations(s_physlib_sphere_capsule_body const *capsule_body, s_physlib_sphere_capsule_body const *sphere_body, void const *input, c_physlib_capsule_overlap_collector *collector);

// @retail 0x2f0e00
void __cdecl physlib_sphere_capsule_agent_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_capsule_sphere_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_capsule_sphere_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_capsule_sphere_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_capsule_sphere_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_capsule, _physlib_shape_type_sphere);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_sphere_capsule_agent_create;
	handlers.handler[_physlib_agent_handler_penetrations] =
		(s_physlib_agent_callback)physlib_sphere_capsule_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_sphere_capsule_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_pair_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_sphere, _physlib_shape_type_capsule);
}
