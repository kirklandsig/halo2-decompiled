/* Each rigid body writes its motion to the solver once per physics step.
   The solver reads the same seven rows by index or as velocities, inertia, centre and axes. */

#ifndef MOTION_DISPATCH_H
#define MOTION_DISPATCH_H

#include "havok_motion_base.h"
#include "havok_solver_rows.h"

enum
{
	k_havok_solver_axis_count = 3,
	k_havok_motion_row_count = 7
};

/* These axes turn world vectors into body coordinates. The solver uses them for constraint axes too. */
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

/* The solver leaves the final velocities in the first pair. Scale the accumulated velocities
   to get the means for the sweep. Angular velocities use body axes for diagonal inertia. */
struct s_havok_solver_motion_result
{
	char unknown00[0x10];
	__m128 next_linear_velocity;
	__m128 next_angular_velocity;
	__m128 inverse_inertia;
	__m128 accumulated_linear;
	__m128 accumulated_angular;
	char unknown60[0x20];
};

CHECK_SIZE(s_havok_solver_motion_result, 0x80);

/* One body in the solver buffer. The fourth component of inverse_inertia holds inverse mass.
   s_havok_diagonal_solver_state writes the axes as a transposed matrix. Constraint builders
   read the rows directly through s_havok_jacobian_body_input in havok_solver_rows.h. */
struct s_havok_motion_output
{
	unsigned char kind;
	unsigned char metadata[11];

	/* A set byte lets the solver use a constraint axis without rotating it. Keyframed and spherical
	   bodies set it. Diagonal inertia bodies clear it and supply the transposed body axes. */
	union
	{
		unsigned char axes_already_local_byte;
		char axes_already_local;
	};

	union
	{
		__m128 rows[k_havok_motion_row_count];
		struct
		{
			__m128 linear_velocity;   /* world coordinates */
			__m128 angular_velocity;  /* body coordinates for diagonal inertia, world coordinates for a sphere */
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
