// The constraint solver reads a stream of operations for each step. A constraint header links
// its terms and results to the velocity accumulators of the two bodies it acts on.
#ifndef HAVOK_SOLVER_DISPATCH_H
#define HAVOK_SOLVER_DISPATCH_H
#include "havok_solver_rows.h"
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

// The result pass advances through linear and angular terms in rows of 48 and 32 bytes respectively.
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

typedef char solver_velocity_size[sizeof(s_havok_solver_velocity_accumulator) == 0x80 ? 1 : -1];
typedef char solver_step_size[sizeof(s_havok_solver_step) == 0x20 ? 1 : -1];
typedef char solver_header_size[sizeof(s_havok_constraint_operation_header) == 0x18 ? 1 : -1];
#endif
