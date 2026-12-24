// Force callbacks and sweep interpolation use these fields of a 0x110-byte motion.
// This view exposes only the data and methods those operations need.

#ifndef HAVOK_MOTION_FORCE_VIEW_H
#define HAVOK_MOTION_FORCE_VIEW_H
#include "havok_motion_integration.h"

class c_havok_motion_force_view : public c_motion_fields
{
public:
	__m128 saved_linear;
	__m128 saved_angular;
	__m128 inverse_inertia;
	__m128 force;
	__m128 torque;
	void add_force_at(__m128 const &value, __m128 const &point);
	void interpolate_sweep(float fraction, float delta_time);
};
#endif
