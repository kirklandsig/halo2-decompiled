#ifndef HAVOK_WRAPPED_SHAPE_QUERIES_H
#define HAVOK_WRAPPED_SHAPE_QUERIES_H
// Havok (third-party physics library): one side of a query passed on as the
// child shape of a wrapping shape, at the same key and placement, with the
// wrapping side as its parent; and a collector of the nearest result.

struct s_havok_distance_query_input;

// a shape that wraps a child shape
struct s_havok_child_shape_wrapper
{
	char field_0[0xc];
	void const *child;
};

// The shape and key are copied together while a child keeps its placement
// and parent unchanged.
struct s_havok_child_shape_key
{
	void const *shape;
	long key;
};

// one side of a query: a shape, the key of the part concerned, where it sits,
// and the side it is a part of
struct s_havok_child_query_body : s_havok_child_shape_key
{
	void const *placement;
	s_havok_child_query_body const *parent;

	s_havok_child_query_body() {}
	// the wrapped child of a side, in the same place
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

// a collector that starts with no result: the largest float as its distance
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
