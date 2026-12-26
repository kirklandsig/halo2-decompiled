/* The default reach calculation projects the farthest corner of a shape's local bounding box
   onto the given direction. It asks for the box with the identity transform and zero tolerance. */

#ifndef SHAPE_BOUNDS_PROJECTION_H
#define SHAPE_BOUNDS_PROJECTION_H

#include <xmmintrin.h>

struct s_havok_bounds_transform;
struct s_havok_bounds;

/* The reach query uses only the bounding box entry in a shape's table of functions. The six slots before it
   are placeholders for the methods that come first in every shape. */
class c_havok_bounded_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}

	/* The tolerance expands the transformed bounding box. A contact listener always returns a zero box. */
	virtual void get_bounds(
		s_havok_bounds_transform const &transform, float tolerance, s_havok_bounds &out) const {}

	/* Returns the corner's dot product with direction. The direction need not have unit length. */
	float havok_shape_reach_from_bounds(__m128 const &direction) const;
};

#endif
