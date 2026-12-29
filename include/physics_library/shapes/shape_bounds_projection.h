/* The default reach calculation projects the farthest corner of a shape's local bounding box
   onto the given direction. It asks for the box with the identity transform and zero tolerance. */

#ifndef SHAPE_BOUNDS_PROJECTION_H
#define SHAPE_BOUNDS_PROJECTION_H

#include <xmmintrin.h>

struct s_physlib_bounds_transform;
struct s_physlib_bounds;

/* The reach query uses only the bounding box entry in a shape's table of functions. The six slots before it
   are placeholders for the methods that come first in every shape. */
class c_physlib_bounded_shape
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}

	/* Calls through this slot ask the shape to write its bounding box in the frame of transform,
	   grown by tolerance on each side. The empty body here only holds the slot.
	   A contact listener always writes a zero box. */
	virtual void get_bounds(
		s_physlib_bounds_transform const &transform, float tolerance, s_physlib_bounds &out) const {}

	/* Returns an upper bound on how far the shape extends along direction: the dot product of the box's
	   farthest corner with it. The direction need not have unit length. */
	float physlib_shape_reach_from_bounds(__m128 const &direction) const;
};

#endif
