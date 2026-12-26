// @flags /O2 /GL-
// The bounding box covers the child at both ends of the body's linear motion over one time step.
#include <xmmintrin.h>
#include "havok_swept_shape.h"

class c_havok_bounded_child_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void box_around(void *transform, float tolerance, s_havok_swept_bounds *out) {}
};

struct s_havok_world_time_step
{
	char pad_0[0x150];
	float time_step;
};

struct s_havok_body_linear_motion
{
	char pad_0[0x40];
	__m128 velocity;
};

struct s_havok_swept_shape_owner
{
	long field_0;
	long field_4;
	s_havok_world_time_step *world;
	char pad_c[0x30];
	s_havok_body_linear_motion *motion;
};

// Expands the child's bounding box to cover one step of the owner's linear motion.
// The contact speed threshold does not apply. Without an owner in a world, the bounds remain those of the child.
// @retail 0x2dbe10
void c_havok_swept_shape::get_bounds(void *transform, float tolerance, s_havok_swept_bounds *out)
{
	((c_havok_bounded_child_shape *)child)->box_around(transform, tolerance, out);
	s_havok_swept_shape_owner *owner = (s_havok_swept_shape_owner *)owner_body;
	__m128 sweep;
	if (owner && owner->world)
	{
		__m128 scalar = _mm_set_ss(owner->world->time_step);
		sweep = _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, 0), owner->motion->velocity);
	}
	else
	{
		sweep = _mm_setzero_ps();
	}
	__m128 maximum = out->maximum;
	out->maximum = _mm_max_ps(_mm_add_ps(maximum, sweep), maximum);
	__m128 minimum = out->minimum;
	out->minimum = _mm_min_ps(_mm_add_ps(minimum, sweep), minimum);
}
