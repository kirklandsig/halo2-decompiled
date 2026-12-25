// @flags /O2 /GL-
// The collision dispatcher handles spheres (4) and boxes (6) in either order.
// The sphere-first entry uses the shared linear cast.
#include "havok_agent_table.h"
#include "havok_sphere_box_registration.h"
#include "havok_sphere_box_creation.h"
#include "havok_box_sphere_queries.h"
#include "havok_box_sphere_cast.h"
#include "havok_sphere_box_queries.h"
#include "havok_pair_linear_cast.h"

struct s_havok_sphere_box_body;
class c_havok_sphere_box_overlap_collector;
class c_havok_sphere_box_agent;

// @retail 0x2f2800
void __cdecl havok_sphere_box_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_box_sphere_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_box_sphere_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_box_sphere_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_box_sphere_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 6, 4);
	handlers.handler[0] = (s_havok_agent_callback)havok_sphere_box_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_sphere_box_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_sphere_box_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 4, 6);
}
