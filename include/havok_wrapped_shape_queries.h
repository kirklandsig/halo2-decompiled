// Havok collision queries describe a child shape as a body linked to its parent.
// Distance queries use a collector to keep the nearest result.

#ifndef HAVOK_WRAPPED_SHAPE_QUERIES_H
#define HAVOK_WRAPPED_SHAPE_QUERIES_H

struct s_havok_distance_query_input;

struct s_havok_child_shape_wrapper
{
	char field_0[0xc];
	void const *child;
};

// A tree query can replace the shape and key together while keeping the same placement and parent.
struct s_havok_child_shape_key
{
	void const *shape;
	long key;
};

struct s_havok_child_query_body : s_havok_child_shape_key
{
	void const *placement;
	s_havok_child_query_body const *parent;

	s_havok_child_query_body() {}

	// The child keeps the wrapper's key so a hit still identifies the same part of the parent.
	s_havok_child_query_body(s_havok_child_query_body const *parent_, void const *placement_, s_havok_child_shape_wrapper const *wrapper)
	{
		placement = placement_;
		parent = parent_;
		void const *child = wrapper->child;
		key = parent->key;
		shape = child;
	}
};

void __cdecl havok_tree_query_closest_points(s_havok_child_query_body const *a, s_havok_child_query_body const *b, s_havok_distance_query_input const *input, void *collector);

// The largest finite float represents a search that has yet to find a point.
class c_havok_nearest_point_collector
{
public:
	c_havok_nearest_point_collector() : distance(3.40282347e+38f) {}
	virtual ~c_havok_nearest_point_collector() {}

	float distance;
};

class c_havok_nearest_result_collector : public c_havok_nearest_point_collector
{
public:
	c_havok_nearest_result_collector(long value_) : value(value_) {}

	long value;
};

#endif
