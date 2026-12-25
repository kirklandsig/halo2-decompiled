// @flags /O2 /GL-
// The collision dispatcher handles spheres (4) and capsules (7) in either order.
// The sphere-first entry uses the shared linear cast.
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
	handlers.handler[0] = (s_havok_agent_callback)havok_capsule_sphere_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_capsule_sphere_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_capsule_sphere_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_capsule_sphere_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 7, 4);
	handlers.handler[0] = (s_havok_agent_callback)havok_sphere_capsule_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_sphere_capsule_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_sphere_capsule_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 4, 7);
}
