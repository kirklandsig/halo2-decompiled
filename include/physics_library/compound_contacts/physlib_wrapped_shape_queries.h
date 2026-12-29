/* The physics library's collision queries describe a child shape as a body linked to its parent. The level's fixed body
   uses a wrapper around its collision tree. This header has both records. The two classes at its end are collectors,
   objects that a query reports to, for the nearest point. No query in the source uses them. */

#ifndef PHYSLIB_WRAPPED_SHAPE_QUERIES_H
#define PHYSLIB_WRAPPED_SHAPE_QUERIES_H

#define k_physlib_maximum_hit_distance 3.40282347e+38f

struct s_physlib_distance_query_input;

/* A shape that holds another shape. This view has only the first shape pointer, at offset 0xc.
   For a single-child wrapper it is the child. For a bounding volume it is the outer test shape,
   not the shape inside the volume. */
struct s_physlib_child_shape_wrapper
{
	char shape_base[0xc];
	void const *child;
};

/* A child shape and the key that identifies it inside its parent. A tree query can replace the shape and key
   together while keeping the same placement and parent. */
struct s_physlib_child_shape_key
{
	void const *shape;
	long key;
};

/* A body as the queries see it: a shape, its key and its placement. The link to the parent lets a query trace a
   hit back to the original body, which has no parent. */
struct s_physlib_child_query_body : s_physlib_child_shape_key
{
	/* An s_physlib_query_placement (physlib_query_transform.h). Its transform field is the world transform. */
	void const *placement;
	s_physlib_child_query_body const *parent;

	s_physlib_child_query_body() {}

	/* Build a query body for the wrapped child at the supplied placement and link it to its parent.
	   The child keeps the wrapper's key so a hit still identifies the same part of the parent. */
	s_physlib_child_query_body(s_physlib_child_query_body const *parent_, void const *placement_,
		s_physlib_child_shape_wrapper const *wrapper)
	{
		placement = placement_;
		parent = parent_;
		void const *child = wrapper->child;
		key = parent->key;
		shape = child;
	}
};

/* Holds the distance to the nearest point of a search. It starts at the largest finite float, which
   represents a search that has yet to find a point. */
class c_physlib_nearest_point_collector
{
public:
	c_physlib_nearest_point_collector() : distance(k_physlib_maximum_hit_distance) {}
	virtual ~c_physlib_nearest_point_collector() {}

	float distance;
};

#undef k_physlib_maximum_hit_distance

/* This collector also keeps a word supplied by the caller. */
class c_physlib_nearest_result_collector : public c_physlib_nearest_point_collector
{
public:
	c_physlib_nearest_result_collector(long initial_value) : value(initial_value) {}

	long value;
};

#endif
