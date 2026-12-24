// @flags /O2 /GL- /GX
// Havok (third-party physics library): a query of a shape holding a tree of
// parts against another shape, the two sides swapped for the tree query,
// into a collector of the nearest result.
#include "bounded_pair_queries.h"
#include "havok_agent_queries.h"
#include "havok_reversed_collectors.h"
#include "havok_reversed_cast.h"
#include "havok_flip_collectors.h"

void __cdecl havok_tree_query_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

void __cdecl havok_tree_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);

// a collector that starts with no result: the largest float as its distance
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

// Finds closest points with a tree shape as the first shape and turns the results back.
// @retail 0x2eb290
void __cdecl havok_tree_query_closest_points_swapped(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, long value)
{
	/* the caller's collector, wrapped in the one that turns what the
	   swapped query finds back (retail table 0x412970) */
	c_havok_flip_point_collector collector((c_havok_collision_point_collector *)value);
	havok_tree_query_closest_points(b, a, input, &collector);
}

// the query with the two sides the other way round: its direction turned
// around, and each collector wrapped in one that turns its results back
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

// the query with the two sides the other way round: its direction turned
// around, and each collector wrapped in one that turns its results back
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
