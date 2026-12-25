/* Speed and acceleration limits smooth weapon sway, device movement and changes in aim. */

#ifndef MOTION_SMOOTHING_H
#define MOTION_SMOOTHING_H

#include "base_definitions.h"

union vector3f;
struct real_bounds;
struct box2f;
struct point2f;

/* With wrapping enabled, the shorter distance around the interval sets the desired velocity. A snap
   returns true, clamps the target to the interval and sets velocity to zero. */
bool __fastcall real_approach_with_acceleration(
	real *position, real *velocity, real target, real time_step, real speed_limit, real acceleration_limit,
	bool wrap, real lo, real hi);

/* unit_update_aim_and_look passes the angular velocity from one tick to the next in position. */
void __fastcall vector3f_turn_with_acceleration(
	vector3f *forward, vector3f const *target, real time_step, vector3f *angular_velocity, real speed_limit, real acceleration_limit);

byte __fastcall real_pack_byte_rounded_down(real lo, real hi, real value);

/* Each component is clamped to its own range. The current rounding mode selects the integer step. */
void __fastcall real3_quantize_in_bounds(real const *in, real_bounds const *ranges, long bits, long *out);

/* Each pair of bounds gives the exact values for zero and the largest code of the given bit width. */
void __fastcall real3_dequantize_in_bounds(real const *ranges, long bits, real *out, long const *in);

/* The result includes the original box as well as the supplied points. */
void __fastcall box2f_include_points(box2f *bounds, point2f const *points, long count);

#endif
