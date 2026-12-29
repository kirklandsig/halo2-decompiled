// @flags /O2 /GL-
// The physics solver. It changes the velocities of the bodies of one island so that they fit the joints and contacts
// between them, and tells each joint and contact which impulses that took and what is still wrong. An island is a group
// of bodies that touch or are joined and are solved together.
//
// A joint or contact comes as rows. A row is one direction in which it acts on two bodies. Beside the rows stands a
// stream of operations, which tells how to use them. physlib_solver_rows.h explains both, and physlib_solver_rows.cpp
// writes them.
//
// An operation gives its two bodies the impulse that brings their velocity along a row to where the row wants it. That
// also changes what earlier rows had set, so the solver goes round several times. One round is an iteration. Each
// stands for an equal part of the simulation step.
//
// Begin at physlib_solver_execute_constraints. It goes from the middle of the file to its end and has four passes. The
// first three make up an iteration, and the fourth comes once, after the last iteration:
// 1. every operation pushes its two bodies;
// 2. the velocities of the bodies are added to their sums;
// 3. every row's error loses what the bodies now move along the row;
// 4. every row's impulse and the error that is left are written to the results of its joint or contact.
// The helpers in front of it do the arithmetic of one row.
#include "physlib_solver_dispatch.h"
#include "physlib_matrix_compare.h"
#include <math.h>
#include "float_rounding.h"

// The sizes of rows that are solved together, in vectors.
#define k_linear_pair_vectors (2 * k_physlib_linear_row_vectors)
#define k_contact_friction_vectors (k_linear_pair_vectors + k_physlib_angular_row_vectors) // The angular row is the spin.
#define k_spin_error_vector (k_linear_pair_vectors + 1) // Vector b of the spin, which holds its error.

// The first pair of contacts reads its two rows from the last of their six vectors, which is b of row 1. These tell how
// far back the others lie.
#define k_row_0_linear_back 5
#define k_row_0_angular_a_back 4
#define k_row_0_angular_b_back 3
#define k_row_1_linear_back 2
#define k_row_1_angular_a_back 1

// One of the numbers behind the first word of an operation, by its offset in bytes.
static __forceinline float &operation_float(unsigned char *op, long offset)
{
	return *(float *)(op + offset);
}

// The same by the operation's record in physlib_solver_rows.h and the number's name there.
#define OPERATION_FLOAT(op, record, field) operation_float(op, (long)offsetof(record, field))

// What a callback operation calls: it gets the next row and the data in the operation.
typedef void (__cdecl *t_physlib_solver_row_callback)(__m128 *next_row, void *data);

// Four floats at once, with the arithmetic that the helpers below need. Some functions keep their result in a local
// before they store it, to match the original's code.
struct s_solver_vector
{
	__m128 value;

	__forceinline s_solver_vector() {}
	__forceinline s_solver_vector(s_solver_vector const &v) : value(v.value) {}
	__forceinline void operator=(s_solver_vector const &v) { value = v.value; }
	__forceinline void add(s_solver_vector const &v) { value = _mm_add_ps(value, v.value); }
	__forceinline void sub(s_solver_vector const &v)
	{
		__m128 result = _mm_sub_ps(value, v.value);
		value = result;
	}
	__forceinline void mul(s_solver_vector const &v) { value = _mm_mul_ps(value, v.value); }
	__forceinline void set_mul(s_solver_vector const &a, s_solver_vector const &b)
	{
		__m128 result = _mm_mul_ps(a.value, b.value);
		value = result;
	}
	__forceinline void set_mul(float factor, s_solver_vector const &v)
	{
		__m128 scalar = _mm_set_ss(factor);
		value = _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, k_physlib_splat_x), v.value);
	}
	__forceinline void set_sub(s_solver_vector const &a, s_solver_vector const &b)
	{
		__m128 result = _mm_sub_ps(a.value, b.value);
		value = result;
	}

	// The sum of the first three components goes into the first.
	__forceinline void set_sum3(s_solver_vector const &v)
	{
		__m128 xy = _mm_add_ss(_mm_shuffle_ps(v.value, v.value, k_physlib_splat_y), v.value);
		__m128 xyz = _mm_add_ss(_mm_shuffle_ps(v.value, v.value, k_physlib_splat_z), xy);
		value = xyz;
	}

	// The first component.
	__forceinline float x() const
	{
		float result;
		_mm_store_ss(&result, value);
		return result;
	}

	// The fourth component. The vectors of a row keep the row's error and mass there.
	__forceinline float &w() { return value.m128_f32[3]; }

	// The sum of the first three components.
	__forceinline float sum3() const
	{
		s_solver_vector sum;
		sum.set_sum3(*this);
		return sum.x();
	}
};

// A vector of a record as an s_solver_vector, the first to change it and the second to read it.
#define AS_VECTOR(x) (*(s_solver_vector *)&(x))
#define AS_CONST_VECTOR(x) (*(s_solver_vector const *)&(x))

// The two numbers of the result at an address. Each stands alone on the left of an assignment.
#define RESULT_IMPULSE(result) *(float *)result
#define RESULT_ERROR(result) *(float *)(result + k_physlib_result_error_offset)

// Gives the impulse for a change of the velocity along a row, held between the two limits of the operation. The step's
// error scale is the share of the change that one iteration makes. The parameter impulse comes in as the row's mass and
// is the impulse from the first line on.
static __forceinline float bounded_error_impulse(float velocity_change, s_physlib_solver_step *const &step,
	unsigned char *op, float impulse)
{
	impulse = velocity_change * impulse * step->error_scale;

	// Beyond a limit the product is the limit itself, but for rounding.
	if (impulse > OPERATION_FLOAT(op, s_physlib_bounded_impulse_operation, maximum))
		impulse = impulse * (OPERATION_FLOAT(op, s_physlib_bounded_impulse_operation, maximum) / impulse);
	else if (impulse < OPERATION_FLOAT(op, s_physlib_bounded_impulse_operation, minimum))
		impulse = impulse * (OPERATION_FLOAT(op, s_physlib_bounded_impulse_operation, minimum) / impulse);
	return impulse;
}

// Tells how fast the two bodies move along a linear row: the velocity of body A less that of body B along the axis, and
// what the turning of each adds to it.
static __forceinline float linear_row_velocity(s_physlib_linear_jacobian_row const *row,
	s_physlib_solver_velocity_accumulator *const &body_a, s_physlib_solver_velocity_accumulator *const &body_b)
{
	s_solver_vector linear;
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	linear.set_sub(AS_CONST_VECTOR(body_a->linear), AS_CONST_VECTOR(body_b->linear));
	angular_a.set_mul(AS_CONST_VECTOR(body_a->angular), AS_CONST_VECTOR(row->a));
	angular_b.set_mul(AS_CONST_VECTOR(body_b->angular), AS_CONST_VECTOR(row->b));
	linear.mul(AS_CONST_VECTOR(row->linear));
	angular_a.add(angular_b);
	angular_a.add(linear);
	return angular_a.sum3();
}

// Tells how fast the two bodies turn along an angular row.
static __forceinline float angular_row_velocity(s_physlib_angular_jacobian_row const *row,
	s_physlib_solver_velocity_accumulator *const &body_a, s_physlib_solver_velocity_accumulator *const &body_b)
{
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	angular_a.set_mul(AS_CONST_VECTOR(body_a->angular), AS_CONST_VECTOR(row->a));
	angular_b.set_mul(AS_CONST_VECTOR(body_b->angular), AS_CONST_VECTOR(row->b));
	angular_a.add(angular_b);
	return angular_a.sum3();
}

// Pushes body A along a linear row and body B the other way. The inverse inertia makes a change of the turning out of
// the impulse, and its fourth component, the inverse mass, a change of the velocity. The row holds the axis of body B
// already reversed, so both changes of the turning are added.
static __forceinline void add_linear_impulse_to_bodies(float impulse, s_physlib_linear_jacobian_row const *row,
	s_physlib_solver_body_pair bodies)
{
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	s_solver_vector linear_a;
	s_solver_vector linear_b;
	angular_a.set_mul(impulse, AS_CONST_VECTOR(bodies.a->inverse_inertia));
	angular_b.set_mul(impulse, AS_CONST_VECTOR(bodies.b->inverse_inertia));
	linear_a.value = _mm_shuffle_ps(angular_a.value, angular_a.value, k_physlib_splat_w);
	linear_b.value = _mm_shuffle_ps(angular_b.value, angular_b.value, k_physlib_splat_w);
	linear_a.mul(AS_CONST_VECTOR(row->linear));
	linear_b.mul(AS_CONST_VECTOR(row->linear));
	AS_VECTOR(bodies.a->linear).add(linear_a);
	AS_VECTOR(bodies.b->linear).sub(linear_b);
	angular_a.mul(AS_CONST_VECTOR(row->a));
	angular_b.mul(AS_CONST_VECTOR(row->b));
	AS_VECTOR(bodies.a->angular).add(angular_a);
	AS_VECTOR(bodies.b->angular).add(angular_b);
}

// Turns body A along an angular row and body B the other way.
static __forceinline void add_angular_impulse_to_bodies(float impulse, s_physlib_angular_jacobian_row const *row,
	s_physlib_solver_body_pair bodies)
{
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	angular_a.set_mul(impulse, AS_CONST_VECTOR(bodies.a->inverse_inertia));
	angular_b.set_mul(impulse, AS_CONST_VECTOR(bodies.b->inverse_inertia));
	angular_a.mul(AS_CONST_VECTOR(row->a));
	angular_b.mul(AS_CONST_VECTOR(row->b));
	AS_VECTOR(bodies.a->angular).add(angular_a);
	AS_VECTOR(bodies.b->angular).add(angular_b);
}

// Takes from the errors of two linear rows what the bodies now move along them. velocity_0 and velocity_1 gather that
// for each row. The two rows are worked out side by side, to match the original's code. Two locals hold something else
// at first for that: velocity_1 begins as the turning of body A, and shared is the turning of body B before it is the
// velocity between the bodies.
static __forceinline void reduce_error_pair(__m128 *const &cursor,
	s_physlib_solver_velocity_accumulator *const &body_a, s_physlib_solver_velocity_accumulator *const &body_b)
{
	s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)cursor;
	s_solver_vector velocity_1 = AS_CONST_VECTOR(body_a->angular);
	s_solver_vector linear;
	s_solver_vector velocity_0;
	s_solver_vector angular_b_0;
	s_solver_vector angular_b_1;
	velocity_0.set_mul(velocity_1, AS_CONST_VECTOR(row[0].a));
	velocity_1.mul(AS_CONST_VECTOR(row[1].a));
	linear.set_sub(AS_CONST_VECTOR(body_a->linear), AS_CONST_VECTOR(body_b->linear));
	s_solver_vector shared = AS_CONST_VECTOR(body_b->angular);
	angular_b_0.set_mul(shared, AS_CONST_VECTOR(row[0].b));
	angular_b_1.set_mul(shared, AS_CONST_VECTOR(row[1].b));
	shared = linear;
	velocity_0.add(angular_b_0);
	shared.mul(AS_CONST_VECTOR(row[0].linear));
	velocity_0.add(shared);
	velocity_1.add(angular_b_1);
	linear.mul(AS_CONST_VECTOR(row[1].linear));
	velocity_1.add(linear);
	s_solver_vector sum_1;
	sum_1.set_sum3(velocity_1);
	AS_VECTOR(row[0].linear).w() -= velocity_0.sum3();
	AS_VECTOR(row[1].linear).w() -= sum_1.x();
}

// Does what linear_row_velocity does, for a row whose vectors come one by one: axis is linear, and angular points at a
// with b behind it. The first pair of contacts needs this form to match the original's code.
static __forceinline float linear_row_velocity_by_vectors(__m128 const &axis, __m128 const *angular,
	s_physlib_solver_velocity_accumulator *const &body_a, s_physlib_solver_velocity_accumulator *const &body_b)
{
	s_solver_vector linear;
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	linear.set_sub(AS_CONST_VECTOR(body_a->linear), AS_CONST_VECTOR(body_b->linear));
	angular_a.set_mul(AS_CONST_VECTOR(body_a->angular), AS_CONST_VECTOR(angular[0]));
	angular_b.set_mul(AS_CONST_VECTOR(body_b->angular), AS_CONST_VECTOR(angular[1]));
	linear.mul(AS_CONST_VECTOR(axis));
	angular_a.add(angular_b);
	angular_a.add(linear);
	return angular_a.sum3();
}

// Does what add_linear_impulse_to_bodies does, for a row in that form.
static __forceinline void add_linear_impulse_by_vectors(float impulse, __m128 const &axis, __m128 const *angular,
	s_physlib_solver_velocity_accumulator *const &body_a, s_physlib_solver_velocity_accumulator *const &body_b)
{
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	s_solver_vector linear_a;
	s_solver_vector linear_b;
	angular_a.set_mul(impulse, AS_CONST_VECTOR(body_a->inverse_inertia));
	angular_b.set_mul(impulse, AS_CONST_VECTOR(body_b->inverse_inertia));
	linear_a.value = _mm_shuffle_ps(angular_a.value, angular_a.value, k_physlib_splat_w);
	linear_b.value = _mm_shuffle_ps(angular_b.value, angular_b.value, k_physlib_splat_w);
	linear_a.mul(AS_CONST_VECTOR(axis));
	linear_b.mul(AS_CONST_VECTOR(axis));
	AS_VECTOR(body_a->linear).add(linear_a);
	AS_VECTOR(body_b->linear).sub(linear_b);
	angular_a.mul(AS_CONST_VECTOR(angular[0]));
	angular_b.mul(AS_CONST_VECTOR(angular[1]));
	AS_VECTOR(body_a->angular).add(angular_a);
	AS_VECTOR(body_b->angular).add(angular_b);
}

// Gives the seconds that one iteration stands for. They come by their address, to match the original's code.
static __forceinline float const &substep_time_of(s_physlib_solver_step *const &step)
{
	return step->substep_time;
}

// Solves the rows of one island. operations is the stream, bodies the first of the bodies' records, up to the one that
// ends the list, and impulses has a zero for each row. Afterwards the bodies have their new velocities and the sums of
// them, impulses has the sum of each row's impulses, and every row's result is written. Returns 1 when it is done.
// @retail 0x31c940
long __cdecl physlib_solver_execute_constraints(s_physlib_solver_step *step, unsigned char *operations,
	s_physlib_solver_velocity_accumulator *bodies, float *impulses)
{
	long iteration;

	// The scales of the step, kept while an operation has put others in their place.
	float saved_error_scale;
	float saved_velocity_scale;

	float contact_friction_limit;
	float linear_friction_limit;
	float angular_friction_limit;
	long result_stride;
	int run_kind;

	// These two are for the second row of the first pair of contacts. They stand here to match the original's code.
	float first_pair_velocity_change_1 = 0.0f;
	float first_pair_own_factor_1 = 0.0f;

	if (!g_480c60)
	{
		physlib_solver_startup();
		if (!g_480c60) return 0;
	}

	for (iteration = 0; iteration < step->iteration_count; ++iteration)
	{
		s_physlib_solver_step *settings = step;
		saved_error_scale = settings->error_scale;
		saved_velocity_scale = settings->velocity_scale;
		unsigned char *op = operations;
		__m128 *terms;
		s_physlib_solver_velocity_accumulator *body_a;
		s_physlib_solver_velocity_accumulator *body_b;
		float *total_impulse = impulses;

		// First pass: the operations. One turn of this loop takes one header and the operations up to the next header.
		// op is the address of an operation, whose first byte is its kind. terms is the address of the next row.
		for (;;)
		{
			s_physlib_constraint_operation_header *header = (s_physlib_constraint_operation_header *)op;
			body_a = header->bodies.a;
			body_b = header->bodies.b;
			s_physlib_solver_body_pair body_pair = { body_a, body_b };
			terms = header->terms;
			op += sizeof(*header);

			// Most cases stay with their kind until another one comes. velocity is how fast the two bodies move along a
			// row, and velocity_change is what the row wants added to that. The step's scales say how much the row's
			// error and the velocity count in it. Times the row's mass, velocity_change is the impulse.
			for (;;)
			{
				// The last vector of the next two rows. Only the first pair of contacts reads it.
				__m128 *last_vector = terms + k_row_0_linear_back;
			dispatch:
				switch (*(signed char *)op)
				{
					// The first pair of contacts and the friction with spin share these two, to match the original's
					// code.
					float shared_impulse_0;
					float shared_impulse_1;

				case _physlib_operation_end:
					goto operations_done;

				case _physlib_operation_header:
					goto next_header;

				// One contact. Its row lies along the surface's normal and only pushes: when the bodies already part
				// fast enough, nothing happens.
				case _physlib_operation_contact_normal:
				{
					do
					{
						s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
						float velocity_change = row->linear.m128_f32[k_physlib_row_error_lane] * step->error_scale
							- linear_row_velocity(row, body_a, body_b) * step->velocity_scale;
						if (velocity_change > 0.0f)
						{
							float impulse = velocity_change * row->a.m128_f32[k_physlib_row_mass_lane];
							add_linear_impulse_to_bodies(impulse, row, body_pair);
							*total_impulse += impulse;
						}

						terms += k_physlib_linear_row_vectors;
						++total_impulse;
						op += k_physlib_plain_operation_size;
					} while (*op == _physlib_operation_contact_normal);
					break;
				}

				// Two contacts of the same bodies, one row each. A push on one also moves the bodies at the other, so
				// the impulses are worked out together. Each is the change that its own row wants times the row's own
				// factor, and the change that the other row wants times the coupling in the operation. This case takes
				// one pair or two. The first reads its rows from the last vector backwards, to match the original's
				// code.
				case _physlib_operation_contact_normal_pair:
				{
					{
						float row_error_0 = last_vector[-k_row_0_linear_back].m128_f32[k_physlib_row_error_lane];
						float velocity_0 = linear_row_velocity_by_vectors(*terms, last_vector - k_row_0_angular_a_back,
							body_a, body_b);
						float velocity_1 = linear_row_velocity_by_vectors(last_vector[-k_row_1_linear_back],
							last_vector - k_row_1_angular_a_back, body_a, body_b);
						float velocity_change_0 = row_error_0 * step->error_scale - velocity_0 * step->velocity_scale;
						first_pair_velocity_change_1 =
							last_vector[-k_row_1_linear_back].m128_f32[k_physlib_row_error_lane] * step->error_scale
							- velocity_1 * step->velocity_scale;
						PORT_ROUND(velocity_change_0);
						float own_factor_0 =
							last_vector[-k_row_0_angular_b_back].m128_f32[k_physlib_row_own_factor_lane];
						shared_impulse_0 = own_factor_0 * velocity_change_0
							+ first_pair_velocity_change_1
							* OPERATION_FLOAT(op, s_physlib_normal_pair_operation, coupling);
						first_pair_own_factor_1 = last_vector[0].m128_f32[k_physlib_row_own_factor_lane];
						shared_impulse_1 = first_pair_own_factor_1 * first_pair_velocity_change_1
							+ velocity_change_0 * OPERATION_FLOAT(op, s_physlib_normal_pair_operation, coupling);
						PORT_ROUND(shared_impulse_0);
						PORT_ROUND(shared_impulse_1);

						// Neither contact may pull. When one of the two would, the other gets the impulse that it needs
						// by itself, or none when that would pull too.
						if (shared_impulse_0 > 0.0f)
						{
							if (shared_impulse_1 > 0.0f)
							{
								add_linear_impulse_by_vectors(shared_impulse_0, *terms,
									last_vector - k_row_0_angular_a_back, body_a, body_b);
								total_impulse[0] += shared_impulse_0;
								add_linear_impulse_by_vectors(shared_impulse_1, last_vector[-k_row_1_linear_back],
									last_vector - k_row_1_angular_a_back, body_a, body_b);
								total_impulse[1] += shared_impulse_1;
								goto first_pair_done;
							}
							goto first_pair_row_0_alone;
						}
						shared_impulse_1 = first_pair_velocity_change_1
							* last_vector[-k_row_1_angular_a_back].m128_f32[k_physlib_row_mass_lane];
						if (shared_impulse_1 <= 0.0f)
						{
						// Only the first contact may push.
						first_pair_row_0_alone:
							shared_impulse_0 = velocity_change_0
								* last_vector[-k_row_0_angular_a_back].m128_f32[k_physlib_row_mass_lane];
							if (shared_impulse_0 > 0.0f)
							{
								add_linear_impulse_by_vectors(shared_impulse_0, *terms,
									last_vector - k_row_0_angular_a_back, body_a, body_b);
								total_impulse[0] += shared_impulse_0;
							}
							goto first_pair_done;
						}

						// Only the second contact pushes.
						add_linear_impulse_by_vectors(shared_impulse_1, last_vector[-k_row_1_linear_back],
							last_vector - k_row_1_angular_a_back, body_a, body_b);
						total_impulse[1] += shared_impulse_1;
					}
				first_pair_done:
					terms += k_linear_pair_vectors;
					last_vector += k_linear_pair_vectors;
					total_impulse += 2;
					op += k_physlib_normal_pair_operation_size;

					// The jump goes behind the line that sets last_vector, which has moved on by itself.
					if (*op != _physlib_operation_contact_normal_pair)
						goto dispatch;

					// The second pair, in the same way.
					{
						s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
						float velocity_0 = linear_row_velocity(row, body_a, body_b);
						float velocity_1 = linear_row_velocity(row + 1, body_a, body_b);
						float velocity_change_0 = row[0].linear.m128_f32[k_physlib_row_error_lane] * step->error_scale
							- velocity_0 * step->velocity_scale;
						float velocity_change_1 = row[1].linear.m128_f32[k_physlib_row_error_lane] * step->error_scale
							- velocity_1 * step->velocity_scale;
						PORT_ROUND(velocity_change_0);
						float own_factor_0 = row[0].b.m128_f32[k_physlib_row_own_factor_lane];
						float impulse_0 = own_factor_0 * velocity_change_0
							+ velocity_change_1 * OPERATION_FLOAT(op, s_physlib_normal_pair_operation, coupling);
						float own_factor_1 = row[1].b.m128_f32[k_physlib_row_own_factor_lane];
						float impulse_1 = own_factor_1 * velocity_change_1
							+ velocity_change_0 * OPERATION_FLOAT(op, s_physlib_normal_pair_operation, coupling);
						PORT_ROUND(impulse_0);
						PORT_ROUND(impulse_1);

						// Neither contact may pull. When one of the two would, the other gets the impulse that it needs
						// by itself, or none when that would pull too.
						if (impulse_0 > 0.0f)
						{
							if (impulse_1 > 0.0f)
							{
								add_linear_impulse_to_bodies(impulse_0, row, body_pair);
								total_impulse[0] += impulse_0;
								add_linear_impulse_to_bodies(impulse_1, row + 1, body_pair);
								total_impulse[1] += impulse_1;
								goto second_pair_done;
							}
							goto second_pair_row_0_alone;
						}
						impulse_1 = velocity_change_1 * row[1].a.m128_f32[k_physlib_row_mass_lane];
						if (impulse_1 <= 0.0f)
						{
						// Only the first contact may push.
						second_pair_row_0_alone:
							impulse_0 = velocity_change_0 * row[0].a.m128_f32[k_physlib_row_mass_lane];
							if (impulse_0 > 0.0f)
							{
								add_linear_impulse_to_bodies(impulse_0, row, body_pair);
								total_impulse[0] += impulse_0;
							}
							goto second_pair_done;
						}

						// Only the second contact pushes.
						add_linear_impulse_to_bodies(impulse_1, row + 1, body_pair);
						total_impulse[1] += impulse_1;
					}
				second_pair_done:
					terms += k_linear_pair_vectors;
					total_impulse += 2;
					op += k_physlib_normal_pair_operation_size;

					// The friction of the same contacts often comes next and is the next case.
					if (*op != _physlib_operation_contact_friction_with_spin)
						break;
				}

				// The friction of all contacts of the two bodies, at the middle of the contacts: two linear rows along
				// the surface and an angular one, the spin, around its normal. The three impulses share one limit. For
				// that the spin counts as a push at the mean distance of the contacts from their middle, the radius.
				// The builder has divided the spin's mass by the radius, and here the impulse is multiplied by it after
				// the limit.
				case _physlib_operation_contact_friction_with_spin:
				{
					s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
					s_physlib_angular_jacobian_row *spin = (s_physlib_angular_jacobian_row *)(row + 2);

					// The share of the impulses that the limit leaves. It is set here to match the original's code.
					float kept_share = 1.0f;

					float spin_mass = spin->a.m128_f32[k_physlib_row_mass_lane];
					float spin_error = spin->b.m128_f32[k_physlib_row_error_lane];
					float velocity_0 = linear_row_velocity(row, body_a, body_b);
					float velocity_1 = linear_row_velocity(row + 1, body_a, body_b);
					float spin_impulse = (spin_error * step->friction_scale
						- angular_row_velocity(spin, body_a, body_b) * step->velocity_scale) * spin_mass;
					float velocity_change_0 = row[0].linear.m128_f32[k_physlib_row_error_lane] * step->friction_scale
						- velocity_0 * step->velocity_scale;
					float velocity_change_1 = row[1].linear.m128_f32[k_physlib_row_error_lane] * step->friction_scale
						- velocity_1 * step->velocity_scale;
					PORT_ROUND(spin_impulse);
					PORT_ROUND(velocity_change_0);
					PORT_ROUND(velocity_change_1);
					contact_friction_limit = OPERATION_FLOAT(op, s_physlib_contact_friction_operation, maximum);
					shared_impulse_0 = velocity_change_0 * row[0].b.m128_f32[k_physlib_row_own_factor_lane]
						+ velocity_change_1 * OPERATION_FLOAT(op, s_physlib_contact_friction_operation, coupling);
					shared_impulse_1 = velocity_change_1 * row[1].b.m128_f32[k_physlib_row_own_factor_lane]
						+ velocity_change_0 * OPERATION_FLOAT(op, s_physlib_contact_friction_operation, coupling);
					double length_squared = (double)(spin_impulse * spin_impulse) + shared_impulse_1 * shared_impulse_1
						+ shared_impulse_0 * shared_impulse_0;

					// Beyond the limit the surfaces slip: the impulses are cut to it, and the errors by the same share,
					// so that later iterations and steps do not pull the bodies all the way back.
					if (length_squared > contact_friction_limit * contact_friction_limit)
					{
						kept_share = OPERATION_FLOAT(op, s_physlib_contact_friction_operation, maximum)
							/ sqrtf(length_squared);
						shared_impulse_0 *= kept_share;
						shared_impulse_1 *= kept_share;
						spin_impulse *= kept_share;
						row[0].linear.m128_f32[k_physlib_row_error_lane] *= kept_share;
						row[1].linear.m128_f32[k_physlib_row_error_lane] *= kept_share;
						spin->b.m128_f32[k_physlib_row_error_lane] *= kept_share;
					}
					spin_impulse *= OPERATION_FLOAT(op, s_physlib_contact_friction_operation, radius);
					PORT_ROUND(spin_impulse);
					add_linear_impulse_to_bodies(shared_impulse_0, row, body_pair);
					total_impulse[0] += shared_impulse_0;
					add_linear_impulse_to_bodies(shared_impulse_1, row + 1, body_pair);
					total_impulse[1] += shared_impulse_1;
					add_angular_impulse_to_bodies(spin_impulse, spin, body_pair);
					total_impulse[2] += spin_impulse;

					terms += k_contact_friction_vectors;
					total_impulse += 3;
					op += k_physlib_spin_friction_operation_size;
					if (*op != _physlib_operation_header)
						break;
					goto next_header;
				}

				// The same without the spin: two linear rows along the surface, whose impulses share one limit.
				case _physlib_operation_contact_friction:
				{
					s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
					float velocity_0 = linear_row_velocity(row, body_a, body_b);
					float velocity_1 = linear_row_velocity(row + 1, body_a, body_b);
					float velocity_change_0 = row[0].linear.m128_f32[k_physlib_row_error_lane] * step->friction_scale
						- velocity_0 * step->velocity_scale;
					float velocity_change_1 = row[1].linear.m128_f32[k_physlib_row_error_lane] * step->friction_scale
						- velocity_1 * step->velocity_scale;
					PORT_ROUND(velocity_change_0);
					PORT_ROUND(velocity_change_1);
					float limit = OPERATION_FLOAT(op, s_physlib_contact_friction_operation, maximum);
					float limit_squared = limit * limit;
					PORT_ROUND(limit_squared);
					float own_factor_0 = row[0].b.m128_f32[k_physlib_row_own_factor_lane];
					float impulse_0 = own_factor_0 * velocity_change_0
						+ velocity_change_1 * OPERATION_FLOAT(op, s_physlib_contact_friction_operation, coupling);
					float own_factor_1 = row[1].b.m128_f32[k_physlib_row_own_factor_lane];
					float impulse_1 = own_factor_1 * velocity_change_1
						+ velocity_change_0 * OPERATION_FLOAT(op, s_physlib_contact_friction_operation, coupling);
					float length_squared = (double)(impulse_0 * impulse_0) + impulse_1 * impulse_1;
					if (length_squared > limit_squared)
					{
						float kept_share = sqrtf(limit_squared / length_squared);
						impulse_0 *= kept_share;
						impulse_1 *= kept_share;
						row[0].linear.m128_f32[k_physlib_row_error_lane] *= kept_share;
						row[1].linear.m128_f32[k_physlib_row_error_lane] *= kept_share;
					}
					add_linear_impulse_to_bodies(impulse_0, row, body_pair);
					total_impulse[0] += impulse_0;
					add_linear_impulse_to_bodies(impulse_1, row + 1, body_pair);
					total_impulse[1] += impulse_1;

					terms += k_linear_pair_vectors;
					total_impulse += 2;
					op += k_physlib_contact_friction_operation_size;
					if (*op != _physlib_operation_header)
						break;
					goto next_header;
				}

				// The friction of a joint against turning: one angular row with a limit of its own. As with contacts,
				// the error is cut with the impulse.
				case _physlib_operation_angular_friction:
				{
					do
					{
						s_physlib_angular_jacobian_row *row = (s_physlib_angular_jacobian_row *)terms;
						angular_friction_limit = OPERATION_FLOAT(op, s_physlib_friction_limit_operation, maximum);
						float &row_error = row->b.m128_f32[k_physlib_row_error_lane];
						float old_row_error = row_error;
						float impulse = (old_row_error * step->friction_scale
							- angular_row_velocity(row, body_a, body_b) * step->velocity_scale)
							* row->a.m128_f32[k_physlib_row_mass_lane];
						float magnitude = (float)fabs(impulse);
						if (magnitude > angular_friction_limit)
						{
							float kept_share = angular_friction_limit / magnitude;
							impulse *= kept_share;
							row_error *= kept_share;
						}
						add_angular_impulse_to_bodies(impulse, row, body_pair);
						*total_impulse += impulse;

						terms += k_physlib_angular_row_vectors;
						++total_impulse;
						op += k_physlib_friction_limit_operation_size;
					} while (*op == _physlib_operation_angular_friction);
					break;
				}

				// The range of an angle: one angular row. Below the minimum it turns the bodies up, above the maximum
				// down, and between them it leaves them alone. The operation holds the error that belongs to each end
				// of the range. An error is what is missing, so it falls as the angle grows: below the minimum it is
				// greater than the one that belongs to the minimum.
				case _physlib_operation_angular_limits:
				{
					do
					{
						s_physlib_angular_jacobian_row *row = (s_physlib_angular_jacobian_row *)terms;
						float velocity = angular_row_velocity(row, body_a, body_b) * step->velocity_scale;
						float velocity_change =
							(row->b.m128_f32[k_physlib_row_error_lane]
								- OPERATION_FLOAT(op, s_physlib_angular_limit_operation, minimum))
							* OPERATION_FLOAT(op, s_physlib_angular_limit_operation, softness) - velocity;
						if (velocity_change > 0.0f)
						{
							PORT_ROUND(velocity_change);
							float impulse = velocity_change * row->a.m128_f32[k_physlib_row_mass_lane];
							add_angular_impulse_to_bodies(impulse, row, body_pair);
							*total_impulse += impulse;
						}
						else
						{
							velocity_change =
								(row->b.m128_f32[k_physlib_row_error_lane]
									- OPERATION_FLOAT(op, s_physlib_angular_limit_operation, maximum))
								* OPERATION_FLOAT(op, s_physlib_angular_limit_operation, softness) - velocity;
							if (velocity_change < 0.0f)
							{
								float impulse = velocity_change * row->a.m128_f32[k_physlib_row_mass_lane];
								add_angular_impulse_to_bodies(impulse, row, body_pair);
								*total_impulse += impulse;
							}
						}

						terms += k_physlib_angular_row_vectors;
						++total_impulse;
						op += k_physlib_angular_limit_operation_size;
					} while (*op == _physlib_operation_angular_limits);
					break;
				}

				// One angular row whose impulse stays between the two limits of the operation. The step's error scale
				// applies to the velocity as well.
				case _physlib_operation_bounded_angular:
				{
					do
					{
						s_physlib_angular_jacobian_row *row = (s_physlib_angular_jacobian_row *)terms;
						float velocity = angular_row_velocity(row, body_a, body_b);
						float row_error = row->b.m128_f32[k_physlib_row_error_lane];
						float impulse = bounded_error_impulse(row_error - velocity, step, op,
							row->a.m128_f32[k_physlib_row_mass_lane]);
						add_angular_impulse_to_bodies(impulse, row, body_pair);
						*total_impulse += impulse;

						terms += k_physlib_angular_row_vectors;
						++total_impulse;
						op += k_physlib_bounded_impulse_operation_size;
					} while (*op == _physlib_operation_bounded_angular);
					break;
				}

				// One angular row that brings an angle to its place, in both directions and without a limit.
				case _physlib_operation_angular_correction:
				{
					do
					{
						s_physlib_angular_jacobian_row *row = (s_physlib_angular_jacobian_row *)terms;
						float mass = row->a.m128_f32[k_physlib_row_mass_lane];
						float row_error = row->b.m128_f32[k_physlib_row_error_lane];
						float velocity = angular_row_velocity(row, body_a, body_b);
						float impulse = mass * (row_error * step->error_scale - velocity * step->velocity_scale);
						add_angular_impulse_to_bodies(impulse, row, body_pair);
						*total_impulse += impulse;

						terms += k_physlib_angular_row_vectors;
						++total_impulse;
						op += k_physlib_plain_operation_size;
					} while (*op == _physlib_operation_angular_correction);
					break;
				}

				// One linear row that brings a distance along an axis to its place, in both directions and without a
				// limit. Joints hold two points together with it.
				case _physlib_operation_linear_correction:
				{
					do
					{
						s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
						float mass = row->a.m128_f32[k_physlib_row_mass_lane];
						float row_error = row->linear.m128_f32[k_physlib_row_error_lane];
						float velocity = linear_row_velocity(row, body_a, body_b);
						float impulse = mass * (row_error * step->error_scale - velocity * step->velocity_scale);
						add_linear_impulse_to_bodies(impulse, row, body_pair);
						*total_impulse += impulse;

						terms += k_physlib_linear_row_vectors;
						++total_impulse;
						op += k_physlib_plain_operation_size;
					} while (*op == _physlib_operation_linear_correction);
					break;
				}

				// The friction of a joint against sliding along an axis: one linear row with a limit of its own. The
				// error is cut with the impulse.
				case _physlib_operation_linear_friction:
				{
					do
					{
						s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
						linear_friction_limit = OPERATION_FLOAT(op, s_physlib_friction_limit_operation, maximum);
						float row_error = row->linear.m128_f32[k_physlib_row_error_lane];
						float impulse = (row_error * step->friction_scale
							- linear_row_velocity(row, body_a, body_b) * step->velocity_scale)
							* row->a.m128_f32[k_physlib_row_mass_lane];
						float magnitude = (float)fabs(impulse);
						if (magnitude > linear_friction_limit)
						{
							float kept_share = linear_friction_limit / magnitude;
							impulse *= kept_share;
							row->linear.m128_f32[k_physlib_row_error_lane] *= kept_share;
						}
						add_linear_impulse_to_bodies(impulse, row, body_pair);
						*total_impulse += impulse;

						terms += k_physlib_linear_row_vectors;
						++total_impulse;
						op += k_physlib_friction_limit_operation_size;
					} while (*op == _physlib_operation_linear_friction);
					break;
				}

				// The range of a distance along an axis: one linear row, which pushes up below the minimum and down
				// above the maximum. As with angles, the error falls as the distance grows.
				case _physlib_operation_linear_limits:
				{
					do
					{
						s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
						float velocity = linear_row_velocity(row, body_a, body_b) * step->velocity_scale;
						float velocity_change_to_minimum =
							(row->linear.m128_f32[k_physlib_row_error_lane]
								- OPERATION_FLOAT(op, s_physlib_linear_limit_operation, minimum))
							* step->error_scale - velocity;
						if (velocity_change_to_minimum > 0.0f)
						{
							float impulse = velocity_change_to_minimum * row->a.m128_f32[k_physlib_row_mass_lane];
							add_linear_impulse_to_bodies(impulse, row, body_pair);
							*total_impulse += impulse;
						}
						float velocity_change_to_maximum =
							(row->linear.m128_f32[k_physlib_row_error_lane]
								- OPERATION_FLOAT(op, s_physlib_linear_limit_operation, maximum))
							* step->error_scale - velocity;
						if (velocity_change_to_maximum < 0.0f)
						{
							float impulse = velocity_change_to_maximum * row->a.m128_f32[k_physlib_row_mass_lane];
							add_linear_impulse_to_bodies(impulse, row, body_pair);
							*total_impulse += impulse;
						}

						terms += k_physlib_linear_row_vectors;
						++total_impulse;
						op += k_physlib_linear_limit_operation_size;
					} while (*op == _physlib_operation_linear_limits);
					break;
				}

				// One linear row whose impulse stays between the two limits of the operation. The loop is made of a
				// label and a goto and goes on to the next row by a call, to match the original's code.
				case _physlib_operation_bounded_linear:
				{
				next_bounded_linear:
					{
						s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
						float velocity = linear_row_velocity(row, body_a, body_b);
						float row_error = row->linear.m128_f32[k_physlib_row_error_lane];
						float impulse = bounded_error_impulse(row_error - velocity, step, op,
							row->a.m128_f32[k_physlib_row_mass_lane]);
						add_linear_impulse_to_bodies(impulse, row, body_pair);
						*total_impulse += impulse;

						terms = (__m128 *)((s_physlib_linear_row_cursor *)terms)->offset(1);
						++total_impulse;
						op += k_physlib_bounded_impulse_operation_size;
					}
					if (*op == _physlib_operation_bounded_linear)
						goto next_bounded_linear;
					break;
				}

				// Other scales for the errors and velocities of the operations that follow. The step's own are kept for
				// the next case. It has no row.
				case _physlib_operation_set_scales:
				{
					// The cast is there to match the original's code.
					s_physlib_solver_step *settings = ((s_physlib_solver_step *const &)step);
					saved_velocity_scale = settings->velocity_scale;
					saved_error_scale = settings->error_scale;
					settings->velocity_scale = OPERATION_FLOAT(op, s_physlib_scales_operation, velocity_scale);
					settings->error_scale = OPERATION_FLOAT(op, s_physlib_scales_operation, error_scale);
					op += k_physlib_scales_operation_size;
					break;
				}

				// Puts the kept scales back. It has no row.
				case _physlib_operation_restore_scales:
					step->error_scale = saved_error_scale;
					step->velocity_scale = saved_velocity_scale;
					op += k_physlib_plain_operation_size;
					break;

				// Calls a function with the address of the next row and of the data that lies in the operation, for
				// example to change the masses for one contact.
				case _physlib_operation_callback:
					(*(t_physlib_solver_row_callback *)(op +
						(long)offsetof(s_physlib_callback_operation, function)))(terms,
						op + (long)offsetof(s_physlib_callback_operation, data));
					op += op[k_physlib_operation_size_byte];
					break;
				}
			}
		next_header:
			;
		}
	operations_done:

		// Second pass: the velocities. The first iteration starts their sums, the others add to them. Inside the switch
		// a loop runs over the bodies, to match the original's code.
		if (iteration == 0)
		{
			for (s_physlib_solver_velocity_accumulator *body = bodies;;)
			{
				switch ((signed char)body->kind)
				{
				case k_physlib_solver_body_end_kind:
					goto bodies_done;

				case k_physlib_solver_body_kind:
					do
					{
						body->accumulated_angular = body->angular;
						body->accumulated_linear = body->linear;
						++body;
					} while (body->kind == k_physlib_solver_body_kind);
					break;
				}
			}
		}
		else
		{
			for (s_physlib_solver_velocity_accumulator *body = bodies;;)
			{
				switch ((signed char)body->kind)
				{
				case k_physlib_solver_body_end_kind:
					goto bodies_done;

				case k_physlib_solver_body_kind:
					do
					{
						body->accumulated_angular = _mm_add_ps(body->accumulated_angular, body->angular);
						body->accumulated_linear = _mm_add_ps(body->accumulated_linear, body->linear);
						++body;
					} while (body->kind == k_physlib_solver_body_kind);
					break;
				}
			}
		}
	bodies_done:

		// Third pass: the errors. Every row's error loses what the bodies now move along the row, before the next
		// iteration. Here only the rows of an operation count, not its kind.
		{
			// This pass has a body B of its own, to match the original's code.
			s_physlib_solver_velocity_accumulator *body_b;
			op = operations;

			// The impulses are counted along and not used, to match the original's code.
			total_impulse = impulses;

			for (;;)
			{
				s_physlib_constraint_operation_header *header = (s_physlib_constraint_operation_header *)op;
				body_a = header->bodies.a;
				body_b = header->bodies.b;
				terms = header->terms;
				op += k_physlib_operation_header_size;
				for (;;)
				{
					signed char kind = op[k_physlib_operation_rows_byte];
				error_dispatch:
					switch (kind)
					{
					case _physlib_rows_end:
						goto errors_done;

					case _physlib_rows_header:
						goto next_error_header;

					case _physlib_rows_linear_pair:
					{
						// Up to two pairs of linear rows. Contact friction often follows and is the next case.
						reduce_error_pair(terms, body_a, body_b);
						terms += k_linear_pair_vectors;
						total_impulse += 2;
						op += op[k_physlib_operation_size_byte];
						kind = op[k_physlib_operation_rows_byte];
						if (kind != _physlib_rows_linear_pair)
							goto error_dispatch;

						reduce_error_pair(terms, body_a, body_b);
						terms += k_linear_pair_vectors;
						total_impulse += 2;
						op += op[k_physlib_operation_size_byte];
						if (op[k_physlib_operation_rows_byte] != _physlib_rows_linear_pair_and_angular)
							break;
					}

					// Contact friction with spin.
					case _physlib_rows_linear_pair_and_angular:
					{
						{
							reduce_error_pair(terms, body_a, body_b);
							s_physlib_angular_jacobian_row *spin =
								(s_physlib_angular_jacobian_row *)(terms + k_linear_pair_vectors);
							AS_VECTOR(spin->b).w() -= angular_row_velocity(spin, body_a, body_b);
							terms += k_contact_friction_vectors;
							total_impulse += 3;
							op += op[k_physlib_operation_size_byte];
						}
						// This looks at the kind and not at the rows, to match the original's code.
						if (*op == _physlib_operation_header)
							goto next_error_header;
						break;
					}

					case _physlib_rows_linear:
					{
						// linear_row_velocity, written out in another order to match the original's code.
						s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
						do
						{
							s_solver_vector angular_a;
							s_solver_vector linear;
							s_solver_vector angular_b;
							angular_a.set_mul(AS_CONST_VECTOR(body_a->angular), AS_CONST_VECTOR(row->a));
							linear.set_sub(AS_CONST_VECTOR(body_a->linear), AS_CONST_VECTOR(body_b->linear));
							linear.mul(AS_CONST_VECTOR(row->linear));
							angular_b.set_mul(AS_CONST_VECTOR(body_b->angular), AS_CONST_VECTOR(row->b));
							angular_a.add(angular_b);
							angular_a.add(linear);
							AS_VECTOR(row->linear).w() -= angular_a.sum3();
							++row;
							++total_impulse;
							op += op[k_physlib_operation_size_byte];
						} while (op[k_physlib_operation_rows_byte] == _physlib_rows_linear);

						terms = (__m128 *)row;
						break;
					}

					case _physlib_rows_angular:
					{
						s_physlib_angular_jacobian_row *row = (s_physlib_angular_jacobian_row *)terms;
						do
						{
							AS_VECTOR(row->b).w() -= angular_row_velocity(row, body_a, body_b);
							++row;
							++total_impulse;
							op += op[k_physlib_operation_size_byte];
						} while (op[k_physlib_operation_rows_byte] == _physlib_rows_angular);

						terms = (__m128 *)row;
						break;
					}

					case _physlib_rows_none:
						op += op[k_physlib_operation_size_byte];
						break;
					}
				}
			next_error_header:
				;
			}
		}
	errors_done:
		;
	}

	// Fourth pass: the results. Each row gives the sum of its impulses and its error, which the time of an iteration
	// turns back into a distance or an angle. They go where the header says, except for contact friction, whose
	// operation has an address of its own.
	float *total_impulse = impulses;
	unsigned char *op = operations;
	__m128 *terms;
	unsigned char *destination;
	float const *substep_time_pointer;

	for (;;)
	{
		s_physlib_constraint_operation_header *header = (s_physlib_constraint_operation_header *)op;
		long header_stride = header->result_stride;
		terms = header->terms;
		destination = header->results;
		result_stride = header_stride;
		op += k_physlib_operation_header_size;
		for (;;)
		{
			// run_kind stays for the loops over rows of one kind. The two locals match the original's code.
			int kind = *(signed char *)op;
			run_kind = kind;
			switch (kind)
			{
			case _physlib_operation_header:
				goto next_result_header;

			case _physlib_operation_contact_normal_pair:
			{
				s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;

				// The stride is read twice and the time through its address, to match the original's code.
				long first_stride = result_stride;
				RESULT_IMPULSE(destination) = total_impulse[0];
				float const &substep_time = substep_time_of(step);
				RESULT_ERROR(destination) = row[0].linear.m128_f32[k_physlib_row_error_lane] * substep_time;
				destination += first_stride;
				RESULT_IMPULSE(destination) = total_impulse[1];
				long second_stride = result_stride;
				RESULT_ERROR(destination) = row[1].linear.m128_f32[k_physlib_row_error_lane] * substep_time;
				destination += second_stride;

				terms = (__m128 *)((s_physlib_linear_row_cursor *)terms)->offset(2);
				total_impulse += 2;
				op += k_physlib_normal_pair_operation_size;
				break;
			}

			case _physlib_operation_contact_normal:
			case _physlib_operation_bounded_linear:
			case _physlib_operation_linear_friction:
			case _physlib_operation_linear_limits:
			case _physlib_operation_linear_correction:
			{
				// The first vector of a linear row holds its error. The pointer to the time and the call of offset are
				// there to match the original's code, here and in the cases below.
				substep_time_pointer = &step->substep_time;
				do
				{
					RESULT_IMPULSE(destination) = *total_impulse;
					RESULT_ERROR(destination) =
						terms[0].m128_f32[k_physlib_row_error_lane] * *substep_time_pointer;
					destination += result_stride;

					terms = (__m128 *)((s_physlib_linear_row_cursor *)terms)->offset(1);
					++total_impulse;
					op += op[k_physlib_operation_size_byte];
				} while (*(signed char *)op == run_kind);
				break;
			}

			case _physlib_operation_bounded_angular:
			case _physlib_operation_angular_friction:
			case _physlib_operation_angular_limits:
			case _physlib_operation_angular_correction:
			{
				// The second vector of an angular row holds its error.
				substep_time_pointer = &step->substep_time;
				do
				{
					RESULT_IMPULSE(destination) = *total_impulse;
					RESULT_ERROR(destination) =
						terms[1].m128_f32[k_physlib_row_error_lane] * *substep_time_pointer;
					destination += result_stride;

					terms = (__m128 *)((s_physlib_angular_row_cursor *)terms)->offset(1);
					++total_impulse;
					op += op[k_physlib_operation_size_byte];
				} while (*(signed char *)op == run_kind);
				break;
			}

			case _physlib_operation_contact_friction:
			{
				unsigned char *friction_result =
					*(unsigned char **)(op + (long)offsetof(s_physlib_contact_friction_operation, results));
				// A reference: the stride is read again after each result, to match the original's code.
				long const &friction_stride =
					*(long const *)(op + (long)offsetof(s_physlib_contact_friction_operation, result_stride));
				s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
				RESULT_IMPULSE(friction_result) = total_impulse[0];
				RESULT_ERROR(friction_result) =
					row[0].linear.m128_f32[k_physlib_row_error_lane] * step->substep_time;
				substep_time_pointer = &step->substep_time;
				friction_result += friction_stride;
				RESULT_IMPULSE(friction_result) = total_impulse[1];
				RESULT_ERROR(friction_result) =
					row[1].linear.m128_f32[k_physlib_row_error_lane] * *substep_time_pointer;

				terms = (__m128 *)((s_physlib_linear_row_cursor *)terms)->offset(2);
				total_impulse += 2;
				op += k_physlib_contact_friction_operation_size;
				break;
			}

			case _physlib_operation_contact_friction_with_spin:
			{
				unsigned char *friction_result =
					*(unsigned char **)(op + (long)offsetof(s_physlib_contact_friction_operation, results));
				// A reference: the stride is read again after each result, to match the original's code.
				long const &friction_stride =
					*(long const *)(op + (long)offsetof(s_physlib_contact_friction_operation, result_stride));
				s_physlib_linear_jacobian_row *row = (s_physlib_linear_jacobian_row *)terms;
				RESULT_IMPULSE(friction_result) = total_impulse[0];
				RESULT_ERROR(friction_result) =
					row[0].linear.m128_f32[k_physlib_row_error_lane] * step->substep_time;
				substep_time_pointer = &step->substep_time;

				// Nothing goes to the header's results after the friction. The line is there to match the original's
				// code.
				destination = 0;
				friction_result += friction_stride;
				RESULT_IMPULSE(friction_result) = total_impulse[1];
				RESULT_ERROR(friction_result) =
					row[1].linear.m128_f32[k_physlib_row_error_lane] * *substep_time_pointer;

				friction_result += friction_stride;
				RESULT_IMPULSE(friction_result) = total_impulse[2];
				RESULT_ERROR(friction_result) =
					terms[k_spin_error_vector].m128_f32[k_physlib_row_error_lane] * *substep_time_pointer;

				terms = (__m128 *)((s_physlib_angular_row_cursor *)(terms + k_linear_pair_vectors))->offset(1);
				total_impulse += 3;
				op += k_physlib_spin_friction_operation_size;
				break;
			}

			case _physlib_operation_end:
				return 1;

			case _physlib_operation_callback:
			case _physlib_operation_set_scales:
			case _physlib_operation_restore_scales:
				op += op[k_physlib_operation_size_byte];
				break;
			}
		}
	next_result_header:
		;
	}
}
