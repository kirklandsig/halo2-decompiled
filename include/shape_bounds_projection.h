#ifndef SHAPE_BOUNDS_PROJECTION_H
#define SHAPE_BOUNDS_PROJECTION_H

#include <xmmintrin.h>

struct s_havok_bounds_transform;
struct s_havok_local_bounds;

class c_havok_bounded_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	// the bounding box under a transform, grown by a tolerance
	virtual void slot_6(s_havok_bounds_transform const &transform, float tolerance, s_havok_local_bounds &out) const {}

	float havok_shape_reach_from_bounds(__m128 const &direction) const;
};

#endif
