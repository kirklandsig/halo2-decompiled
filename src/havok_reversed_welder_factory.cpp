// @flags /O2 /GL- /GX
// Creates the welding agent for a pair with a wrapped tree first and a convex shape second.
// Welding combines the contacts from the tree's convex parts and discards those hidden by another part's surface.
// The welder expects the convex shape first, so each query here swaps the bodies and turns the results back.

#include "bounded_pair_queries.h"
#include "havok_reversed_welder_factory.h"

// Each cast selects the view of this agent that implements the corresponding query.
class c_havok_reversed_convex_welder : public c_reversed_bounded_wrapper
{
public:
	c_havok_reversed_convex_welder(long contact_manager) : c_reversed_bounded_wrapper(contact_manager) {}
	virtual void get_penetrations(void const *tree_body, void const *convex_body, void const *input, void *collector)
	{
		((c_havok_tree_penetration_query *)this)->havok_reversed_convex_welder_penetrations(tree_body, convex_body, input, collector);
	}
	virtual void get_closest_points(void const *tree_body, void const *convex_body, void const *input, void *collector)
	{
		((c_havok_tree_closest_points *)this)->havok_reversed_convex_welder_closest_points(tree_body, convex_body, input, collector);
	}
	virtual void linear_cast(void const *tree_body, void const *convex_body, void const *input, void *collector, void *start_collector)
	{
		((c_havok_tree_linear_cast *)this)->havok_reversed_convex_welder_cast(tree_body, convex_body, input, collector, start_collector);
	}
	// Appends contacts to the shared output and reverses only the new normals.
	virtual void process_collision(void const *tree_body, void const *convex_body, void const *input, s_havok_collision_output *output)
	{
		((c_havok_convex_contact_welder *)this)->havok_reversed_convex_welder_update(tree_body, convex_body, input, output);
	}
};

// Returns a new welding agent for a wrapped tree followed by a convex shape.
// The agent keeps only the fourth argument, the contact manager it shares with its child agents.
// @retail 0x2fa070
c_havok_reversed_convex_welder *__cdecl havok_reversed_convex_welder_create(long first_side, long second_side, long collision_input, long contact_manager)
{
	return new c_havok_reversed_convex_welder(contact_manager);
}
