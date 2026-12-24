// @flags /O2 /GL- /GX
// The dispatcher pairs a sphere (type 4) with a wrapped collection (type 20) in either order.
// When the collection comes first, the agent reverses the queries and contact updates.
#include "bounded_pair_queries.h"
#include "havok_agent_table.h"

class c_havok_reversed_sphere_welder : public c_reversed_bounded_wrapper
{
public:
	c_havok_reversed_sphere_welder(long value_) : c_reversed_bounded_wrapper(value_) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_tree_penetration_query *)this)->havok_reversed_sphere_welder_penetrations(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_tree_closest_points *)this)->havok_reversed_sphere_welder_proximity(a, b, input, collector);
	}
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((c_havok_tree_linear_cast *)this)->havok_reversed_sphere_welder_cast(a, b, input, collector, start);
	}
	virtual void process_collision(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_sphere_contact_welder *)this)->havok_reversed_sphere_welder_update(a, b, input, collector);
	}
};

// @retail 0x2fb970
c_havok_reversed_sphere_welder *__cdecl havok_reversed_sphere_welder_create(long wrapped_body, long sphere_body, long dispatcher, long value)
{
	return new c_havok_reversed_sphere_welder(value);
}

struct s_havok_child_query_body;
class c_havok_sphere_welder;
class c_havok_reversed_sphere_welder;
struct s_havok_distance_query_input;
c_havok_sphere_welder *__cdecl havok_sphere_welder_create(long sphere_body, long wrapped_body, long dispatcher, long value);
void __cdecl havok_welder_query_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_welder_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);
void __cdecl havok_welder_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);
c_havok_reversed_sphere_welder *__cdecl havok_reversed_sphere_welder_create(long wrapped_body, long sphere_body, long dispatcher, long value);
void __cdecl havok_sphere_welder_reverse_penetrations(void const *a, void const *b, void const *input, void *collector);
void __cdecl havok_sphere_welder_reverse_proximity(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value);
void __cdecl havok_sphere_welder_reverse_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// @retail 0x2fb9d0
void __cdecl havok_sphere_welder_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_sphere_welder_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_welder_query_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_welder_query_closest_points;
	handlers.handler[3] = (s_havok_agent_callback)havok_welder_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 4, 20);
	handlers.handler[0] = (s_havok_agent_callback)havok_reversed_sphere_welder_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_sphere_welder_reverse_penetrations;
	handlers.handler[2] = (s_havok_agent_callback)havok_sphere_welder_reverse_proximity;
	handlers.handler[3] = (s_havok_agent_callback)havok_sphere_welder_reverse_cast;
	table->havok_agent_table_register_pair(&handlers, 20, 4);
}
