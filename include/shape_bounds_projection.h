#ifndef SHAPE_BOUNDS_PROJECTION_H
#define SHAPE_BOUNDS_PROJECTION_H

#include <xmmintrin.h>

struct transform_2df220;
struct bounds_2df220;

class shape_2df220
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	// the bounding box under a transform, grown by a tolerance
	virtual void slot_6(transform_2df220 const &transform, float tolerance, bounds_2df220 &out) const {}

	float function_2df220(__m128 const &direction) const;
};

#endif
