// @flags /O2 /GL-
// The collision dispatcher handles spheres (type 4) and triangles (type 5) in either order.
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
	handlers.handler[0] = (s_havok_agent_callback)havok_triangle_sphere_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_triangle_sphere_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_triangle_sphere_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_triangle_sphere_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 5, 4);
	handlers.handler[0] = (s_havok_agent_callback)havok_sphere_triangle_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_sphere_triangle_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_sphere_triangle_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 4, 5);
}
