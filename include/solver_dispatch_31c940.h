#ifndef SOLVER_DISPATCH_31C940_H
#define SOLVER_DISPATCH_31C940_H
#include "solver_rows_31e7b0.h"
#include "solver_validation_31c540.h"

struct s_havok_solver_step
{
	float unknown00, error_scale, velocity_scale, friction_scale, inverse_time;
	float unknown14, unknown18;
	long iterations;
};
struct s_havok_solver_velocity_accumulator
{
	signed char kind;
	unsigned char unknown01[15];
	__m128 linear, angular, inverse_inertia;
	__m128 accumulated_linear, accumulated_angular;
	unsigned char unknown60[32];
};
// The two bodies a constraint acts on, as its op-stream header hands them over.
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

// Existing out-of-line row cursor helpers called by retail's result pass.
struct s_havok_solver_linear_term
{
	__m128 linear, angular_a, angular_b;
	s_havok_solver_linear_term *offset(long index);
};
struct s_havok_solver_angular_term { __m128 a, b; };
struct s_havok_angular_term_cursor : s_havok_solver_angular_term
{
	s_havok_angular_term_cursor *offset(long index);
};

long __cdecl havok_solver_execute_constraints(s_havok_solver_step *step, unsigned char *operations,
	s_havok_solver_velocity_accumulator *bodies, float *impulses);

typedef char solver_velocity_size_31c940[sizeof(s_havok_solver_velocity_accumulator) == 0x80 ? 1 : -1];
typedef char solver_step_size_31c940[sizeof(s_havok_solver_step) == 0x20 ? 1 : -1];
typedef char solver_header_size_31c940[sizeof(s_havok_constraint_operation_header) == 0x18 ? 1 : -1];
#endif
