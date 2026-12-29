// @flags /O2 /GL- /GX
// Registers the sphere welder for a sphere (type 4) and a wrapped collection (type 20) in either order.
// The welder keeps triangle face contacts and filters out shallow edge and corner contacts
// already covered by a closer or equally close contact.
// When the collection comes first, the agent reverses the queries and contact updates.
#include "physlib_shape_type_names.h"
#include "bounded_pair_queries.h"
#include "physlib_agent_table.h"
#include "physlib_sphere_welder_registration.h"
#include "physlib_sphere_contact_welding.h"
#include "physlib_wrapper_child_queries.h"
#include "physlib_wrapper_proximity_filter.h"
#include "physlib_welder_casts.h"
#include "physlib_sphere_welder_reverse_penetrations.h"
#include "physlib_sphere_welder_reverse_queries.h"

// The sphere welder for a wrapped collection followed by a sphere.
// Its four query functions are declared in separate views of the same agent (physlib_agent_queries.h).
// Each method converts the agent to the view that has its function.
// The wrapped collection comes first in all four calls.
class c_physlib_reversed_sphere_welder : public c_reversed_bounded_wrapper
{
public:
	c_physlib_reversed_sphere_welder(long contact_manager) : c_reversed_bounded_wrapper(contact_manager) {}
	virtual void get_penetrations(void const *wrapped_body, void const *sphere_body, void const *input, void *collector)
	{
		((c_physlib_tree_penetration_query *)this)->physlib_reversed_sphere_welder_penetrations(
			wrapped_body, sphere_body, input, collector);
	}
	virtual void get_closest_points(void const *wrapped_body, void const *sphere_body, void const *input, void *collector)
	{
		((c_physlib_tree_closest_points *)this)->physlib_reversed_sphere_welder_closest_points(
			wrapped_body, sphere_body, input, collector);
	}
	virtual void linear_cast(void const *wrapped_body, void const *sphere_body, void const *input,
		void *collector, void *start)
	{
		((c_physlib_tree_linear_cast *)this)->physlib_reversed_sphere_welder_cast(
			wrapped_body, sphere_body, input, collector, start);
	}
	virtual void process_collision(void const *wrapped_body, void const *sphere_body, void const *input,
		s_physlib_collision_output *collector)
	{
		((c_physlib_sphere_contact_welder *)this)->physlib_reversed_sphere_welder_update(
			wrapped_body, sphere_body, input, collector);
	}
};

// @retail 0x2fb970
c_physlib_reversed_sphere_welder *__cdecl physlib_reversed_sphere_welder_create(long wrapped_body, long sphere_body, long collision_input, long contact_manager)
{
	return new c_physlib_reversed_sphere_welder(contact_manager);
}

struct s_physlib_child_query_body;
class c_physlib_sphere_welder;
class c_physlib_reversed_sphere_welder;
c_physlib_reversed_sphere_welder *__cdecl physlib_reversed_sphere_welder_create(long wrapped_body, long sphere_body, long collision_input, long contact_manager);

// @retail 0x2fb9d0
void __cdecl physlib_sphere_welder_register(s_physlib_collision_dispatcher *table)
{
	s_physlib_agent_callbacks handlers;
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_sphere_welder_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_welder_query_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] =
		(s_physlib_agent_callback)physlib_welder_query_closest_points;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_welder_linear_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_sphere, _physlib_shape_type_child_wrapper);
	handlers.handler[_physlib_agent_handler_create] = (s_physlib_agent_callback)physlib_reversed_sphere_welder_create;
	handlers.handler[_physlib_agent_handler_penetrations] = (s_physlib_agent_callback)physlib_sphere_welder_reverse_penetrations;
	handlers.handler[_physlib_agent_handler_closest_points] = (s_physlib_agent_callback)physlib_sphere_welder_reverse_proximity;
	handlers.handler[_physlib_agent_handler_linear_cast] = (s_physlib_agent_callback)physlib_sphere_welder_reverse_cast;
	table->physlib_agent_table_register_pair(&handlers, _physlib_shape_type_child_wrapper, _physlib_shape_type_sphere);
}
