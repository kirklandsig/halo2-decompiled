// @flags /O2 /GL- /GX
// The convex welding agent filters contacts with the child shapes of the second body.
// Welding discards edge and vertex contacts hidden by other contacts.
// It delegates penetration, distance and sweep queries to the tree handlers.

#include "bounded_pair_queries.h"
#include "physlib_convex_welder_factory.h"

class c_physlib_convex_welder : public c_bounded_pair_queries
{
public:
	c_physlib_convex_welder(long contact_manager) : c_bounded_pair_queries(contact_manager) {}
	virtual void get_penetrations(void const *first_body, void const *second_body, void const *input, void *collector)
	{
		((c_physlib_tree_penetration_query *)this)->physlib_welder_agent_penetrations(first_body, second_body, input, collector);
	}
	virtual void get_closest_points(void const *first_body, void const *second_body, void const *input, void *collector)
	{
		((c_physlib_tree_closest_points *)this)->physlib_welder_agent_closest_points(first_body, second_body, input, collector);
	}
	virtual void linear_cast(void const *first_body, void const *second_body, void const *input, void *collector, void *start_collector)
	{
		((c_physlib_tree_linear_cast *)this)->physlib_welder_agent_linear_cast(first_body, second_body, input, collector, start_collector);
	}
	virtual void process_collision(void const *first_body, void const *second_body, void const *input, s_physlib_collision_output *collector)
	{
		((c_physlib_convex_contact_welder *)this)->physlib_convex_welder_update_contacts(first_body, second_body, input, collector);
	}
	// The parameter types match the reversed agent, which gets the wrapped tree first. Here it comes second.
	virtual void update_filter(s_physlib_tree_body_view const *first_body, s_physlib_tree_type_view **second_body, s_physlib_tree_filter_context const *context)
	{
		physlib_welder_update_filter((s_physlib_tree_type_view **)first_body, (s_physlib_tree_body_view const *)second_body, context);
	}
};

// Creates a convex welding agent with the contact manager its child agents share.
// The factory ignores both bodies and the collision input.
// @retail 0x2f9bb0
c_physlib_convex_welder *__cdecl physlib_convex_welder_create(long first_side, long second_side, long collision_input, long contact_manager)
{
	return new c_physlib_convex_welder(contact_manager);
}
