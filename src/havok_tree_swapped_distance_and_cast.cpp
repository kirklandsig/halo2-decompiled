// @flags /O2 /GL- /GX
// When the tree comes first, these queries exchange the bodies so the search can test the other
// shape against the tree's children. The collectors report points and normals in the caller's order.
#include "bounded_pair_queries.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_flip_collectors.h"

void __cdecl havok_tree_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

void __cdecl havok_tree_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);

// The distance limit starts at the largest finite float.
class c_havok_tree_nearest_base
{
public:
	c_havok_tree_nearest_base() : distance(3.40282347e+38f) {}
	virtual ~c_havok_tree_nearest_base() {}

	float distance;
};

class c_havok_tree_nearest_collector : public c_havok_tree_nearest_base
{
public:
	c_havok_tree_nearest_collector(long value_) : value(value_) {}

	long value;
};

// The value parameter holds the caller's point collector. The wrapper moves each point along
// its normal by the separation and reverses the normal before passing the result on.
// @retail 0x2eb290
void __cdecl havok_tree_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value)
{
	/* The wrapper's virtual table is at 0x412970 in the original. */
	c_havok_flip_point_collector collector((c_havok_collision_point_collector *)value);
	havok_tree_query_closest_points(b, a, input, &collector);
}

// The other shape moves in the opposite direction through the tree. Both collectors shift each
// point by the original direction times the fourth component of the reported position.
// @retail 0x2eb2f0
void __cdecl havok_tree_query_linear_cast_swapped(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_tree_query_linear_cast(b, a, &swapped, &first, &second);
	}
	else
	{
		havok_tree_query_linear_cast(b, a, &swapped, &first, 0);
	}
}

// The agent updates its child agents along the reversed path. The optional second collector
// receives contacts within tolerance at the starting position.
// @retail 0x2eb3f0
void c_havok_reversed_bounded_agent::linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query const *query = (s_havok_swapped_cast_query const *)input;
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_tree_agent_linear_cast(b, a, &swapped, &first, &second);
	}
	else
	{
		havok_tree_agent_linear_cast(b, a, &swapped, &first, 0);
	}
}
