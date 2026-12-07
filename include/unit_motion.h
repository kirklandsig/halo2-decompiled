#pragma once

/* the three-phase motion record the unit turning code plans (0xc7300), evens (0xc75d0)
   and steps (0xc7750) */
#include "unknown_11c920.h"

/* a motion in three phases: an acceleration, a coast and a deceleration */
struct s_unit_motion
{
	bool done;
	byte unknown01[3];
	real position;
	real velocity;
	real acceleration;
	real field_10_4;
	real coast_time;
	real deceleration;
	real s_type_8c87de;
};

bool function_c7750(s_unit_motion const *motion, real position, real velocity, real time, real *out_velocity,
	real *out_position);
