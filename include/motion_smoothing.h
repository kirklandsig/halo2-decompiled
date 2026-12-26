/* Speed and acceleration limits smooth weapon sway, device movement and changes in aim.
   The packing helpers fit suspension travel into a byte and world positions into three integer codes. */

#ifndef MOTION_SMOOTHING_H
#define MOTION_SMOOTHING_H

#include "base_definitions.h"

union vector3f;
struct real_bounds;
struct box2f;
struct point2f;

/* Advance position and velocity by time_step seconds. With wrapping enabled, the shorter distance around
   the interval sets the desired velocity. Return true only when snapping to the clamped target and
   setting velocity to zero. */
bool __fastcall real_approach_with_acceleration(
	real *position, real *velocity, real target, real time_step, real speed_limit, real acceleration_limit,
	bool wrap, real lo, real hi);

/* Turn forward toward target over time_step seconds. Carry angular_velocity (radians per second) into
   the next tick. If both limits are nonpositive, face the target immediately and stop turning. */
void __fastcall vector3f_turn_with_acceleration(
	vector3f *forward, vector3f const *target, real time_step, vector3f *angular_velocity,
	real speed_limit, real acceleration_limit);

/* Encode a value in [lo, hi] without rounding it up. A range of 0.0001 or less gives zero. */
byte __fastcall real_pack_byte_rounded_down(real lo, real hi, real value);

/* Clamp each of the three components to its own range and give each code bits bits.
   The current rounding mode selects the integer step. */
void __fastcall real3_quantize_in_bounds(real const *in, real_bounds const *ranges, long bits, long *out);

/* Supply three consecutive low and high pairs. Zero gives the low bound exactly.
   The largest code of the given bit width and any larger code give the high bound exactly. */
void __fastcall real3_dequantize_in_bounds(real const *ranges, long bits, real *out, long const *in);

/* The result includes the original box as well as the supplied points. */
void __fastcall box2f_include_points(box2f *bounds, point2f const *points, long count);

#endif
