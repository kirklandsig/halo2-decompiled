/* The physics solver takes the bodies of one island, the rows that describe their joints and contacts, and a stream of
   operations that tell how to use the rows. It changes the velocities of the bodies until they agree with the rows. */

#ifndef HAVOK_SOLVER_DISPATCH_H
#define HAVOK_SOLVER_DISPATCH_H

#include "havok_solver_rows.h"
#include "havok_solver_startup.h"
#include "layout_checks.h"

/* The settings of one step of the simulation. The world keeps them (s_havok_solver_step_parameters) and sets the two
   times before each step. */
struct s_havok_solver_step
{
	float unknown00;
	float error_scale; /* The share of an error that one iteration makes up for. */
	float velocity_scale; /* The share of the bodies' velocity along a row that one iteration takes away. */
	float friction_scale; /* Stands in for error_scale in the rows of friction. The world sets half of error_scale. */
	float substep_time; /* The seconds that one iteration stands for. */
	float inverse_substep_time;
	float coupling_scale; /* Used by the builder of contacts, which has a copy. */
	long iteration_count;
	float inverse_iteration_count;
};

/* The kinds of a body's record. Every motion writes the first; the second ends the list. */
#define k_havok_solver_body_kind 2
#define k_havok_solver_body_end_kind 3
#define k_havok_solver_body_size 0x80

/* One body while the solver works on it. It is the record that the body's motion wrote (s_havok_motion_output): when
   all rows are built, the sums of the velocities take the place of the centre and of the first axis. */
struct s_havok_solver_velocity_accumulator
{
	signed char kind;
	unsigned char unknown01[15];
	__m128 linear; /* The velocity of the centre, in the world's coordinates. */
	__m128 angular; /* The turning, in the coordinates that the rows are in. */
	__m128 inverse_inertia; /* The fourth component is the inverse mass. */
	__m128 accumulated_linear; /* The sums over the iterations so far. The motion divides them by their number. */
	__m128 accumulated_angular;
	__m128 remaining_axes[2]; /* Only the builders read these. */
};

struct s_havok_solver_body_pair
{
	s_havok_solver_velocity_accumulator *a;
	s_havok_solver_velocity_accumulator *b;
};

/* Starts the operations of one joint or contact: its first row, where its results go, how many bytes lie from one
   result to the next, and the two bodies. */
struct s_havok_constraint_operation_header
{
	unsigned long opcode;
	__m128 *terms;
	unsigned char *results;
	s_havok_solver_body_pair bodies;
	long result_stride;
};

/* A result is two floats: the row's impulse and the distance or angle that is left. */
#define k_havok_result_error_offset 4

/* A linear row again, for the pass that writes the results. offset is a call there, to match the original's code. */
struct s_havok_solver_linear_term
{
	__m128 linear;
	__m128 angular_a;
	__m128 angular_b;
	s_havok_solver_linear_term *offset(long index);
};

/* The same for an angular row. */
struct s_havok_solver_angular_term
{
	__m128 a;
	__m128 b;
};

struct s_havok_angular_term_cursor : s_havok_solver_angular_term
{
	s_havok_angular_term_cursor *offset(long index);
};

/* Changes the velocities of the bodies and writes the result of each row. A record of a kind of its own ends the list
   of bodies. impulses has a zero for each row and takes the sum of the row's impulses. Returns 1 when it is done. */
long __cdecl havok_solver_execute_constraints(s_havok_solver_step *step, unsigned char *operations,
	s_havok_solver_velocity_accumulator *bodies, float *impulses);

CHECK_OFFSET(s_havok_solver_velocity_accumulator, accumulated_linear, 0x40);
CHECK_SIZE(s_havok_solver_velocity_accumulator, k_havok_solver_body_size);
CHECK_OFFSET(s_havok_solver_step, substep_time, 0x10);
CHECK_SIZE(s_havok_solver_step, 0x24);
CHECK_SIZE(s_havok_constraint_operation_header, k_havok_operation_header_size);

#endif
