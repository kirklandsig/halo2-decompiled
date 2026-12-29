/* The physics solver adjusts the velocities of one island, a group of bodies simulated together.
   Each row describes a joint or contact along one direction. A stream of operations tells the solver
   how to use the rows.
   Start with physlib_solver_execute_constraints below for the solver's inputs and results.
   physlib_island_solve_constraints gathers those inputs, calls the solver and moves the bodies.
   physlib_island_integrate in physlib_island_integration.cpp calls it when the island has constraints. */

#ifndef PHYSLIB_SOLVER_DISPATCH_H
#define PHYSLIB_SOLVER_DISPATCH_H

#include "physlib_solver_rows.h"
#include "physlib_solver_startup.h"
#include "layout_checks.h"

/* The settings of one step of the simulation. The world keeps them (s_physlib_solver_step_parameters) and sets the two
   times before each step. */
struct s_physlib_solver_step
{
	float unused_solver_value; /* The world sets it to 1.0 and the solver never reads it. */
	float error_scale; /* The share of an error that one iteration makes up for. */
	float velocity_scale; /* The share of the bodies' velocity along a row that one iteration takes away. */
	float friction_scale; /* Stands in for error_scale in the rows of friction. The world sets half of error_scale. */
	float substep_time; /* The seconds that one iteration stands for. */
	float inverse_substep_time;
	float coupling_scale; /* Multiplies the coupling of two contact normals that are solved together: how much an
	                         impulse along one changes the velocity along the other. The world sets it to 0.99.
	                         Used by the builder of contacts, which has a copy. */
	long iteration_count;
	float inverse_iteration_count;
};

#define k_physlib_solver_body_size 0x80

/* The solver keeps each body's velocities in the record its motion writes (s_physlib_motion_output).
   All motions use k_physlib_solver_body_kind. The kind field distinguishes a body from the end of the list.
   Once all rows are built, the velocity sums take the place of the center and the first axis. */
struct s_physlib_solver_velocity_accumulator
{
	signed char kind;
	unsigned char unknown01[11]; /* No motion writes these bytes, and the solver never reads them. */
	/* A set flag lets the row builders use a constraint axis without rotating it. */
	unsigned char uses_world_angular_axes;
	unsigned char padding_before_velocities[3];
	__m128 linear; /* The velocity of the center, in the world's coordinates. */
	__m128 angular; /* Angular velocity in body coordinates for diagonal inertia or world coordinates for a sphere. */
	__m128 inverse_inertia; /* The fourth component is the inverse mass. */
	__m128 accumulated_linear; /* The sums over the iterations so far. The motion divides them by their number. */
	__m128 accumulated_angular;
	__m128 remaining_axes[2]; /* Only the builders read these. */
};

/* The records of the two bodies that a joint or contact connects. */
struct s_physlib_solver_body_pair
{
	s_physlib_solver_velocity_accumulator *a;
	s_physlib_solver_velocity_accumulator *b;
};

/* Starts the operations of one joint or contact: its first row, where its results go, how many bytes lie from one
   result to the next, and the two bodies. */
struct s_physlib_constraint_operation_header
{
	unsigned long opcode;
	__m128 *terms;
	unsigned char *results;
	s_physlib_solver_body_pair bodies;
	long result_stride;
};

/* The result of a row is an s_physlib_friction_axis_result: the row's impulse, then the distance or the angle that is
   left. */
#define k_physlib_result_error_offset 4
CHECK_OFFSET(s_physlib_friction_axis_result, error, k_physlib_result_error_offset);

/* Rows as the solver walks over them. offset gives the row that lies index rows further on. It is a call and no sum in
   some places, to match the original's code. */
struct s_physlib_linear_row_cursor : s_physlib_linear_jacobian_row
{
	s_physlib_linear_row_cursor *offset(long index);
};

struct s_physlib_angular_row_cursor : s_physlib_angular_jacobian_row
{
	s_physlib_angular_row_cursor *offset(long index);
};

/* Changes the velocities of the bodies and writes the result of each row. Returns 1 when done.
   A record with kind set to k_physlib_solver_body_end_kind ends the body list.
   The caller supplies one zero in impulses for each row. Each entry receives the sum of that row's impulses. */
long __cdecl physlib_solver_execute_constraints(s_physlib_solver_step *step, unsigned char *operations,
	s_physlib_solver_velocity_accumulator *bodies, float *impulses);

/* Solves the joints and contacts of an island and moves its bodies by one step.
   physlib_island_constraint_solver.cpp tells which record each address belongs to. */
void __cdecl physlib_island_solve_constraints(void *step_timing, void *solver_parameters, void *constraint_input,
	void *gravity, void *island, void *bodies, long body_count, long constraints, long constraint_count);

CHECK_OFFSET(s_physlib_solver_velocity_accumulator, uses_world_angular_axes, 0xc);
CHECK_OFFSET(s_physlib_solver_velocity_accumulator, accumulated_linear, 0x40);
CHECK_SIZE(s_physlib_solver_velocity_accumulator, k_physlib_solver_body_size);
CHECK_OFFSET(s_physlib_solver_step, substep_time, 0x10);
CHECK_SIZE(s_physlib_solver_step, 0x24);
CHECK_SIZE(s_physlib_constraint_operation_header, k_physlib_operation_header_size);
CHECK_SIZE(s_physlib_linear_row_cursor, sizeof(s_physlib_linear_jacobian_row));
CHECK_SIZE(s_physlib_angular_row_cursor, sizeof(s_physlib_angular_jacobian_row));

#endif
