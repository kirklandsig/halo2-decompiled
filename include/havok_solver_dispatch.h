/* The constraint solver reads a stream of operations for each step. A constraint's header links its terms and
   results to the velocity accumulators of the two bodies on which it acts. */

#ifndef HAVOK_SOLVER_DISPATCH_H
#define HAVOK_SOLVER_DISPATCH_H

#include "havok_solver_rows.h"
#include "havok_solver_startup.h"
#include "layout_checks.h"

/* One step of the simulation: how strongly errors, velocities and friction count, and how often to repeat. */
struct s_havok_solver_step
{
	float unknown00, error_scale, velocity_scale, friction_scale, inverse_time;
	float unknown14, unknown18;
	long iterations;
};

/* The velocities of one body while the solver changes them. */
struct s_havok_solver_velocity_accumulator
{
	signed char kind;
	unsigned char unknown01[15];
	__m128 linear, angular, inverse_inertia;
	__m128 accumulated_linear, accumulated_angular;
	unsigned char unknown60[32];
};

struct s_havok_solver_body_pair
{
	s_havok_solver_velocity_accumulator *a, *b;
};

struct s_havok_constraint_operation_header
{
	unsigned long opcode;
	__m128 *terms;
	unsigned char *results;
	s_havok_solver_body_pair bodies;
	long result_stride;
};

/* The pass over the results goes on by one row at a time: 48 bytes for a linear term, 32 for an angular one. */
struct s_havok_solver_linear_term
{
	__m128 linear, angular_a, angular_b;
	s_havok_solver_linear_term *offset(long index);
};

struct s_havok_solver_angular_term
{
	__m128 a, b;
};

struct s_havok_angular_term_cursor : s_havok_solver_angular_term
{
	s_havok_angular_term_cursor *offset(long index);
};

long __cdecl havok_solver_execute_constraints(s_havok_solver_step *step, unsigned char *operations,
	s_havok_solver_velocity_accumulator *bodies, float *impulses);

CHECK_SIZE(s_havok_solver_velocity_accumulator, 0x80);
CHECK_SIZE(s_havok_solver_step, 0x20);
CHECK_SIZE(s_havok_constraint_operation_header, 0x18);

#endif
