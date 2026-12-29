/* When an island with constraints integrates, each body writes its motion to the solver as an
   s_physlib_motion_output. Its seven rows can be read by index or as velocities, inertia, center and axes.
   Once the solver has built its own rows for the
   joints and contacts, sums of the linear and angular velocities take the place of the center and the first axis.
   s_physlib_solver_motion_result is the same record as the body reads it back after that. */

#ifndef MOTION_DISPATCH_H
#define MOTION_DISPATCH_H

#include "physlib_motion_base.h"
#include "physlib_solver_rows.h"

enum
{
	k_physlib_solver_axis_count = 3,
	k_physlib_motion_row_count = 7
};

/* The component of an accumulated torque that is not zero while torque waits to be applied. Sphere and diagonal
   motions set it. Only diagonal motion tests it. */
enum { k_physlib_pending_torque_lane = 3 };

/* These axes turn world vectors into body coordinates. The solver uses them for constraint axes too. */
struct s_physlib_solver_axes
{
	__m128 rows[k_physlib_solver_axis_count];

	/* Writes the ones of an identity matrix. The rows must be cleared before. */
	void set_diagonal_one()
	{
		rows[0].m128_f32[0] = 1.0f;
		rows[1].m128_f32[1] = 1.0f;
		rows[2].m128_f32[2] = 1.0f;
	}
};

/* The time that one motion update covers. */
struct s_physlib_motion_step
{
	float delta_time;  /* seconds */
};

/* A body's record after the solver has finished. The first pair holds the final velocities. The accumulated ones are
   sums over the solver's iterations, and the body multiplies them by a scale to get the mean velocities for its
   sweep through the step. Angular velocities use body axes for diagonal inertia.
   unknown00 covers the kind and axis flag of s_physlib_motion_output. unknown60 covers its last two axes. */
struct s_physlib_solver_motion_result
{
	char unknown00[0x10];
	__m128 next_linear_velocity;
	__m128 next_angular_velocity;
	__m128 inverse_inertia;
	__m128 accumulated_linear;
	__m128 accumulated_angular;
	char unknown60[0x20];
};

CHECK_SIZE(s_physlib_solver_motion_result, 0x80);

/* One body in the solver buffer. kind tells a body's record from the end of the list. It says nothing about the kind
   of motion: all of them write k_physlib_solver_body_kind. The fourth component of inverse_inertia holds inverse mass.
   s_physlib_diagonal_solver_state writes the axes as a transposed matrix. Constraint builders
   read the rows directly through s_physlib_jacobian_body_input in physlib_solver_rows.h. */
struct s_physlib_motion_output
{
	unsigned char kind;
	unsigned char unknown01[11];

	/* A set byte lets the solver use a constraint axis without rotating it. Keyframed and spherical
	   bodies set it. Diagonal inertia bodies clear it and supply the transposed body axes. */
	union
	{
		unsigned char uses_world_angular_axes_byte;
		char uses_world_angular_axes;
	};

	union
	{
		__m128 rows[k_physlib_motion_row_count];
		struct
		{
			__m128 linear_velocity;   /* world coordinates */
			__m128 angular_velocity;  /* body coordinates for diagonal inertia, world coordinates for a sphere */
			__m128 inverse_inertia;
			__m128 centre;
			s_physlib_solver_axes axes;
		};
	};

	float &component(long row, long lane)
	{
		return rows[row].m128_f32[lane];
	}
};

#endif
