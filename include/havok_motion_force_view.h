#ifndef HAVOK_MOTION_FORCE_VIEW_H
#define HAVOK_MOTION_FORCE_VIEW_H
#include "havok_motion_integration.h"

// Layout read by the force callbacks and the swept-pose interpolation.
// This is an accessed prefix, not a complete callable virtual interface.
// Allocation sites establish the 0x110 extent.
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
