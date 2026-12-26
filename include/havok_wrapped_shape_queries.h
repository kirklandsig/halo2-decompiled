/* Havok collision queries describe a child shape as a body linked to its parent.
   Distance queries use a collector to keep the nearest result. */

#ifndef HAVOK_WRAPPED_SHAPE_QUERIES_H
#define HAVOK_WRAPPED_SHAPE_QUERIES_H

#define k_havok_maximum_hit_distance 3.40282347e+38f

struct s_havok_distance_query_input;

/* A wrapper exposes its single child to the collision dispatcher. */
struct s_havok_child_shape_wrapper
{
	char field_0[0xc];
	void const *child;
};

/* A tree query can replace the shape and key together while keeping the same placement and parent. */
struct s_havok_child_shape_key
{
	void const *shape;
	long key;
};

/* The query keeps a link to the parent so that a hit can be traced back to the original body. */
struct s_havok_child_query_body : s_havok_child_shape_key
{
	void const *placement;
	s_havok_child_query_body const *parent;

	s_havok_child_query_body() {}

	/* The child keeps the wrapper's key so a hit still identifies the same part of the parent. */
	s_havok_child_query_body(s_havok_child_query_body const *parent_, void const *placement_,
		s_havok_child_shape_wrapper const *wrapper)
	{
		placement = placement_;
		parent = parent_;
		void const *child = wrapper->child;
		key = parent->key;
		shape = child;
	}
};

/* The largest finite float represents a search that has yet to find a point. */
class c_havok_nearest_point_collector
{
public:
	c_havok_nearest_point_collector() : distance(k_havok_maximum_hit_distance) {}
	virtual ~c_havok_nearest_point_collector() {}

	float distance;
};

#undef k_havok_maximum_hit_distance

/* This collector also keeps a word supplied by the caller. */
class c_havok_nearest_result_collector : public c_havok_nearest_point_collector
{
public:
	c_havok_nearest_result_collector(long initial_value) : value(initial_value) {}

	long value;
};

#endif
