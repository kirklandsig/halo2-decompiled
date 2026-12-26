/* Each rigid body writes its motion to the solver once per physics step.
   The solver reads the same seven rows by index or as velocities, inertia, centre and axes. */

#ifndef MOTION_DISPATCH_H
#define MOTION_DISPATCH_H

#include "havok_motion_base.h"

enum
{
	k_havok_solver_axis_count = 3,
	k_havok_motion_row_count = 7
};

/* The solver uses these axes to turn angular velocities into body coordinates. */
struct s_havok_solver_axes
{
	__m128 rows[k_havok_solver_axis_count];

	/* Clear the rows first to get an identity matrix. */
	void set_diagonal_one()
	{
		rows[0].m128_f32[0] = 1.0f;
		rows[1].m128_f32[1] = 1.0f;
		rows[2].m128_f32[2] = 1.0f;
	}
};

/* Time allowed for one motion update. */
struct s_havok_motion_step
{
	float delta_time;  /* seconds */
};

/* One body in the solver buffer. The fourth component of inverse_inertia holds inverse mass. */
struct s_havok_motion_output
{
	unsigned char kind;
	unsigned char metadata[11];

	/* Keyframed and spherical bodies set this byte when they supply identity axes. */
	union
	{
		unsigned char enabled;
		char axes_already_local;
	};

	union
	{
		__m128 rows[k_havok_motion_row_count];
		struct
		{
			__m128 linear_velocity;
			__m128 angular_velocity;
			__m128 inverse_inertia;
			__m128 centre;
			s_havok_solver_axes axes;
		};
	};

	float &component(long row, long lane)
	{
		return rows[row].m128_f32[lane];
	}
};

#endif
