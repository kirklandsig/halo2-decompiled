// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates a kind of bounded object
// (which takes the value as its fourth argument).
#include "bounded_pair_queries.h"

class c_havok_convex_welder : public c_bounded_pair_queries
{
public:
	c_havok_convex_welder(long value_) : c_bounded_pair_queries(value_) {}
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_tree_penetration_query *)this)->havok_welder_agent_penetrations(a, b, input, collector);
	}
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector)
	{
		((c_havok_tree_closest_points *)this)->havok_welder_agent_closest_points(a, b, input, collector);
	}
	virtual void linear_cast(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		((c_havok_tree_linear_cast *)this)->havok_welder_agent_linear_cast(a, b, input, collector, start);
	}
	virtual void process_collision(void const *a, void const *b, void const *input, s_havok_swapped_contact_collector *collector)
	{
		((c_havok_convex_contact_welder *)this)->havok_convex_welder_update_contacts(a, b, input, collector);
	}
	virtual void update_filter(s_havok_tree_body_view const *a, s_havok_tree_type_view **b, s_havok_tree_filter_context const *context)
	{
		havok_welder_update_filter((s_havok_tree_type_view **)a, (s_havok_tree_body_view const *)b, context);
	}
};

// Creates a convex welding agent that filters contacts on the parts of the second shape.
// @retail 0x2f9bb0
c_havok_convex_welder *__cdecl havok_convex_welder_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_convex_welder(value);
}
