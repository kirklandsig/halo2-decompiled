// @flags /O2 /GL-
// The collision dispatcher handles spheres (4) and capsules (7) in either order.
// The sphere-first entry uses the shared linear cast.
#include "havok_shape_type_names.h"
#include "havok_agent_table.h"
#include "havok_pair_collector.h"
#include "havok_sphere_capsule_registration.h"
#include "havok_sphere_capsule_creation.h"
#include "havok_capsule_sphere_cast.h"
#include "havok_sphere_capsule_queries.h"
#include "havok_pair_linear_cast.h"

class c_havok_sphere_capsule_agent;
void __cdecl havok_capsule_sphere_penetrations(s_havok_sphere_capsule_body const *capsule_body, s_havok_sphere_capsule_body const *sphere_body, void const *input, c_havok_capsule_overlap_collector *collector);

// @retail 0x2f0e00
void __cdecl havok_sphere_capsule_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_capsule_sphere_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_capsule_sphere_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_capsule_sphere_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_capsule_sphere_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_capsule, _havok_shape_type_sphere);
	handlers.handler[_havok_agent_handler_create] = (s_havok_agent_callback)havok_sphere_capsule_agent_create;
	handlers.handler[_havok_agent_handler_penetrations] = (s_havok_agent_callback)havok_sphere_capsule_penetrations;
	handlers.handler[_havok_agent_handler_closest_points] = (s_havok_agent_callback)havok_sphere_capsule_closest_points;
	handlers.handler[_havok_agent_handler_linear_cast] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_type_sphere, _havok_shape_type_capsule);
}
