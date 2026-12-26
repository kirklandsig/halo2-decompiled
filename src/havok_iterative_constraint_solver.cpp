// @flags /O2 /GL-
// The physics solver. The bodies of one island come with their velocities, and each joint or contact between two of
// them comes with rows (havok_solver_rows.h tells what a row holds). An iteration goes once through the stream of
// operations. Each operation gives the two bodies the impulse that brings their velocity along a row to where the row
// wants it. That also changes what earlier rows had set, so the step repeats the iteration as often as the world's
// settings say, each time for an equal part of the step. After each one the solver adds the velocities to their sums
// and takes from every row's error what the bodies now move along it. At the end it writes the impulse and the error
// that is left of each row to the results of its joint or contact.
#include "havok_solver_dispatch.h"
#include "havok_matrix_compare.h"
#include <math.h>
#if GAME_BUILD
#include "float_rounding.h" // PORT_ROUNDED marks the values that the original stores, and so rounds.
#endif

// Sizes in vectors.
#define k_linear_pair_vectors 6
#define k_contact_friction_vectors 8 // Two linear rows and an angular one.
#define k_spin_error_vector 7 // The last of these. Its fourth component is the angular row's error.

// The first pair of contacts reads its two rows from the last of their six vectors. These tell how far back the
// others lie.
#define k_row_0_linear_back 5
#define k_row_0_angular_a_back 4
#define k_row_0_angular_b_back 3
#define k_row_1_linear_back 2
#define k_row_1_angular_a_back 1

// Where the numbers of an operation lie, in bytes from its first word. The checks compare them with the records of
// havok_solver_rows.h.
#define k_pair_coupling_offset 4
#define k_friction_limit_offset 4
#define k_limit_minimum_offset 4
#define k_limit_maximum_offset 8
#define k_limit_softness_offset 12
#define k_contact_friction_results_offset 4
#define k_contact_friction_coupling_offset 8
#define k_contact_friction_maximum_offset 12
#define k_contact_friction_stride_offset 16
#define k_contact_friction_radius_offset 20
#define k_bounded_maximum_offset 4
#define k_bounded_minimum_offset 8
#define k_error_scale_offset 4
#define k_velocity_scale_offset 8
#define k_callback_function_offset 4
#define k_callback_data_offset 8

CHECK_OFFSET(s_havok_normal_pair_operation, coupling, k_pair_coupling_offset);
CHECK_OFFSET(s_havok_friction_limit_operation, value, k_friction_limit_offset);
CHECK_OFFSET(s_havok_linear_limit_operation, minimum, k_limit_minimum_offset);
CHECK_OFFSET(s_havok_linear_limit_operation, maximum, k_limit_maximum_offset);
CHECK_OFFSET(s_havok_angular_limit_operation, minimum, k_limit_minimum_offset);
CHECK_OFFSET(s_havok_angular_limit_operation, maximum, k_limit_maximum_offset);
CHECK_OFFSET(s_havok_angular_limit_operation, softness, k_limit_softness_offset);
CHECK_OFFSET(s_havok_contact_friction_operation, results, k_contact_friction_results_offset);
CHECK_OFFSET(s_havok_contact_friction_operation, coupling, k_contact_friction_coupling_offset);
CHECK_OFFSET(s_havok_contact_friction_operation, maximum, k_contact_friction_maximum_offset);
CHECK_OFFSET(s_havok_contact_friction_operation, result_stride, k_contact_friction_stride_offset);
CHECK_OFFSET(s_havok_contact_friction_operation, radius, k_contact_friction_radius_offset);
CHECK_OFFSET(s_havok_bounded_impulse_operation, maximum, k_bounded_maximum_offset);
CHECK_OFFSET(s_havok_bounded_impulse_operation, minimum, k_bounded_minimum_offset);
CHECK_OFFSET(s_havok_scales_operation, error_scale, k_error_scale_offset);
CHECK_OFFSET(s_havok_scales_operation, velocity_scale, k_velocity_scale_offset);
CHECK_OFFSET(s_havok_callback_operation, function, k_callback_function_offset);
CHECK_OFFSET(s_havok_callback_operation, data, k_callback_data_offset);

// One of the numbers behind the first word of an operation.
static __forceinline float &operation_float(unsigned char *op, long offset)
{
	return *(float *)(op + offset);
}

// Four floats at once. The single steps of its functions are there to match the original's code.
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
	__forceinline void mul(float factor)
	{
		__m128 scalar = _mm_set_ss(factor);
		value = _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, k_havok_splat_x), value);
	}
	__forceinline void set_mul(s_solver_vector const &a, s_solver_vector const &b)
	{
		__m128 result = _mm_mul_ps(a.value, b.value);
		value = result;
	}
	__forceinline void set_mul(float factor, s_solver_vector const &v)
	{
		__m128 scalar = _mm_set_ss(factor);
		value = _mm_mul_ps(_mm_shuffle_ps(scalar, scalar, k_havok_splat_x), v.value);
	}
	__forceinline void set_sub(s_solver_vector const &a, s_solver_vector const &b)
	{
		__m128 result = _mm_sub_ps(a.value, b.value);
		value = result;
	}

	// The sum of the first three components goes into the first.
	__forceinline void set_sum3(s_solver_vector const &v)
	{
		__m128 xy = _mm_add_ss(_mm_shuffle_ps(v.value, v.value, k_havok_splat_y), v.value);
		__m128 xyz = _mm_add_ss(_mm_shuffle_ps(v.value, v.value, k_havok_splat_z), xy);
		value = xyz;
	}

	__forceinline float x() const
	{
		float result;
		_mm_store_ss(&result, value);
		return result;
	}
	__forceinline float &w() { return value.m128_f32[3]; }
	__forceinline float sum3() const
	{
		s_solver_vector sum;
		sum.set_sum3(*this);
		return sum.x();
	}
};

#define AS_VECTOR(x) (*(s_solver_vector *)&(x))
#define AS_CONST_VECTOR(x) (*(s_solver_vector const *)&(x))

// The impulse that makes up for the step's share of an error, held between the two limits of the operation. The
// parameter impulse comes in as the mass of the row.
static __forceinline float bounded_error_impulse(float error, s_havok_solver_step *const &step, unsigned char *op,
	float impulse)
{
	impulse = error * impulse * step->error_scale;
	if (impulse > operation_float(op, k_bounded_maximum_offset))
		impulse = impulse * (operation_float(op, k_bounded_maximum_offset) / impulse);
	else if (impulse < operation_float(op, k_bounded_minimum_offset))
		impulse = impulse * (operation_float(op, k_bounded_minimum_offset) / impulse);
	return impulse;
}

// How fast the two bodies move along a row: the velocity of body A less that of body B along the axis, and what the
// turning of each adds to it.
static __forceinline float linear_row_velocity(s_havok_linear_jacobian_row const *row,
	s_havok_solver_velocity_accumulator *const &body_a, s_havok_solver_velocity_accumulator *const &body_b)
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

// The same for a row that only turns the bodies.
static __forceinline float angular_row_velocity(s_havok_angular_jacobian_row const *row,
	s_havok_solver_velocity_accumulator *const &body_a, s_havok_solver_velocity_accumulator *const &body_b)
{
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	angular_a.set_mul(AS_CONST_VECTOR(body_a->angular), AS_CONST_VECTOR(row->a));
	angular_b.set_mul(AS_CONST_VECTOR(body_b->angular), AS_CONST_VECTOR(row->b));
	angular_a.add(angular_b);
	return angular_a.sum3();
}

// Pushes body A along the row and body B the other way. The inverse inertia turns the impulse into a change of the
// turning and its fourth component, the inverse mass, into a change of the velocity. The row holds the axis of body B
// already reversed, so both changes of the turning are added.
static __forceinline void add_linear_impulse_to_bodies(float impulse, s_havok_linear_jacobian_row const *row,
	s_havok_solver_body_pair bodies)
{
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	s_solver_vector linear_a;
	s_solver_vector linear_b;
	angular_a.set_mul(impulse, AS_CONST_VECTOR(bodies.a->inverse_inertia));
	angular_b.set_mul(impulse, AS_CONST_VECTOR(bodies.b->inverse_inertia));
	linear_a.value = _mm_shuffle_ps(angular_a.value, angular_a.value, k_havok_splat_w);
	linear_b.value = _mm_shuffle_ps(angular_b.value, angular_b.value, k_havok_splat_w);
	linear_a.mul(AS_CONST_VECTOR(row->linear));
	linear_b.mul(AS_CONST_VECTOR(row->linear));
	AS_VECTOR(bodies.a->linear).add(linear_a);
	AS_VECTOR(bodies.b->linear).sub(linear_b);
	angular_a.mul(AS_CONST_VECTOR(row->a));
	angular_b.mul(AS_CONST_VECTOR(row->b));
	AS_VECTOR(bodies.a->angular).add(angular_a);
	AS_VECTOR(bodies.b->angular).add(angular_b);
}

// The same for a row that only turns the bodies.
static __forceinline void add_angular_impulse_to_bodies(float impulse, s_havok_angular_jacobian_row const *row,
	s_havok_solver_body_pair bodies)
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

// Takes from the errors of two linear rows what the bodies now move along them. Both rows are worked out side by side,
// and shared holds first the turning of body B, then the velocity between the bodies, to match the original's code.
static __forceinline void reduce_error_pair(__m128 *const &cursor,
	s_havok_solver_velocity_accumulator *const &body_a, s_havok_solver_velocity_accumulator *const &body_b)
{
	s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)cursor;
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

// These two do what linear_row_velocity and add_linear_impulse_to_bodies do. They take the row's vectors one by one,
// angular pointing at a and b, to match the original's code.
static __forceinline float linear_row_velocity_by_vectors(__m128 const &axis, __m128 const *angular,
	s_havok_solver_velocity_accumulator *const &body_a, s_havok_solver_velocity_accumulator *const &body_b)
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

static __forceinline void apply_linear_impulse_by_vectors(float impulse, __m128 const &axis, __m128 const *angular,
	s_havok_solver_velocity_accumulator *const &body_a, s_havok_solver_velocity_accumulator *const &body_b)
{
	s_solver_vector angular_a;
	s_solver_vector angular_b;
	s_solver_vector linear_a;
	s_solver_vector linear_b;
	angular_a.set_mul(impulse, AS_CONST_VECTOR(body_a->inverse_inertia));
	angular_b.set_mul(impulse, AS_CONST_VECTOR(body_b->inverse_inertia));
	linear_a.value = _mm_shuffle_ps(angular_a.value, angular_a.value, k_havok_splat_w);
	linear_b.value = _mm_shuffle_ps(angular_b.value, angular_b.value, k_havok_splat_w);
	linear_a.mul(AS_CONST_VECTOR(axis));
	linear_b.mul(AS_CONST_VECTOR(axis));
	AS_VECTOR(body_a->linear).add(linear_a);
	AS_VECTOR(body_b->linear).sub(linear_b);
	angular_a.mul(AS_CONST_VECTOR(angular[0]));
	angular_b.mul(AS_CONST_VECTOR(angular[1]));
	AS_VECTOR(body_a->angular).add(angular_a);
	AS_VECTOR(body_b->angular).add(angular_b);
}

// The time is handed out by its address, to match the original's code.
static __forceinline float const &substep_time_of(s_havok_solver_step *const &step)
{
	return step->substep_time;
}

// Runs the iterations over all operations, then writes the results. These forms stand to match the original's code:
// the locals error_1 and mass_1 at the top, the impulses that two cases of the first switch share, the factor of the
// friction with spin before the test that sets it, the jumps back into the switches, and the loop of the bounded linear
// rows, which is made of a label and a goto.
// @retail 0x31c940
long __cdecl havok_solver_execute_constraints(s_havok_solver_step *step, unsigned char *operations,
	s_havok_solver_velocity_accumulator *bodies, float *impulses)
{
	long iteration;
	float saved_error_scale;
	float saved_velocity_scale;
	float contact_friction_limit;
	float linear_friction_limit;
	float angular_friction_limit;
	long result_stride;
	int run_kind;
	float error_1 = 0.0f;
	float mass_1 = 0.0f;

	if (!g_480c60)
	{
		havok_solver_startup();
		if (!g_480c60) return 0;
	}

	for (iteration = 0; iteration < step->iteration_count; ++iteration)
	{
		s_havok_solver_step *initial_parameters = step;
		saved_error_scale = initial_parameters->error_scale;
		saved_velocity_scale = initial_parameters->velocity_scale;
		unsigned char *op = operations;
		__m128 *terms;
		s_havok_solver_velocity_accumulator *body_a;
		s_havok_solver_velocity_accumulator *body_b;
		float *total_impulse = impulses;

		// One turn of this loop takes one header and the operations up to the next.
		for (;;)
		{
			s_havok_constraint_operation_header *header = (s_havok_constraint_operation_header *)op;
			body_a = header->bodies.a;
			body_b = header->bodies.b;
			s_havok_solver_body_pair pair = { body_a, body_b };
			terms = header->terms;
			op += sizeof(*header);

			// Most cases stay with their kind until another one comes.
			for (;;)
			{
				__m128 *last_vector = terms + k_row_0_linear_back;
			dispatch:
				switch (*(signed char *)op)
				{
					float impulse_0;
					float impulse_1;

				case _havok_operation_end:
					goto operations_done;

				case _havok_operation_header:
					goto next_header;

				// One contact. Its row lies along the surface's normal and only pushes: when the bodies already part
				// fast enough, nothing happens.
				case _havok_operation_contact_normal:
				{
					do
					{
						s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
						float error = row->linear.m128_f32[3] * step->error_scale
							- linear_row_velocity(row, body_a, body_b) * step->velocity_scale;
						if (error > 0.0f)
						{
							float impulse = error * row->a.m128_f32[3];
							add_linear_impulse_to_bodies(impulse, row, pair);
							*total_impulse += impulse;
						}

						terms += k_havok_linear_row_vectors;
						++total_impulse;
						op += k_havok_plain_operation_size;
					} while (*op == _havok_operation_contact_normal);
					break;
				}

				// Two contacts of the same bodies, one row each. A push on one also moves the bodies at the other, so
				// the impulses are worked out together: each from its own error, through b's fourth component, and from
				// the other's, through the number in the operation. This case takes up to two pairs. The first reads
				// its rows from the last vector backwards, to match the original's code.
				case _havok_operation_contact_normal_pair:
				{
					{
						float target_0 = last_vector[-k_row_0_linear_back].m128_f32[3];
						float velocity_0 = linear_row_velocity_by_vectors(*terms, last_vector - k_row_0_angular_a_back,
							body_a, body_b);
						float velocity_1 = linear_row_velocity_by_vectors(last_vector[-k_row_1_linear_back],
							last_vector - k_row_1_angular_a_back, body_a, body_b);
						float error_0 = target_0 * step->error_scale - velocity_0 * step->velocity_scale;
						error_1 = last_vector[-k_row_1_linear_back].m128_f32[3] * step->error_scale
							- velocity_1 * step->velocity_scale;
#if GAME_BUILD
						error_0 = PORT_ROUNDED(error_0);
#endif
						float mass_0 = last_vector[-k_row_0_angular_b_back].m128_f32[3];
						impulse_0 = mass_0 * error_0 + error_1 * operation_float(op, k_pair_coupling_offset);
						mass_1 = last_vector[0].m128_f32[3];
						impulse_1 = mass_1 * error_1 + error_0 * operation_float(op, k_pair_coupling_offset);
#if GAME_BUILD
						impulse_0 = PORT_ROUNDED(impulse_0);
						impulse_1 = PORT_ROUNDED(impulse_1);
#endif

						// Neither contact may pull. When one of the two would, the other gets the impulse that it needs
						// by itself, or none when that would pull too.
						if (impulse_0 > 0.0f)
						{
							if (impulse_1 > 0.0f)
							{
								apply_linear_impulse_by_vectors(impulse_0, *terms, last_vector - k_row_0_angular_a_back,
									body_a, body_b);
								total_impulse[0] += impulse_0;
								apply_linear_impulse_by_vectors(impulse_1, last_vector[-k_row_1_linear_back],
									last_vector - k_row_1_angular_a_back, body_a, body_b);
								total_impulse[1] += impulse_1;
								goto first_pair_done;
							}
							goto first_pair_row_0_alone;
						}
						impulse_1 = error_1 * last_vector[-k_row_1_angular_a_back].m128_f32[3];
						if (impulse_1 <= 0.0f)
						{
						first_pair_row_0_alone:
							impulse_0 = error_0 * last_vector[-k_row_0_angular_a_back].m128_f32[3];
							if (impulse_0 > 0.0f)
							{
								apply_linear_impulse_by_vectors(impulse_0, *terms, last_vector - k_row_0_angular_a_back,
									body_a, body_b);
								total_impulse[0] += impulse_0;
							}
							goto first_pair_done;
						}
						apply_linear_impulse_by_vectors(impulse_1, last_vector[-k_row_1_linear_back],
							last_vector - k_row_1_angular_a_back, body_a, body_b);
						total_impulse[1] += impulse_1;
					}
				first_pair_done:
					terms += k_linear_pair_vectors;
					last_vector += k_linear_pair_vectors;
					total_impulse += 2;
					op += k_havok_normal_pair_operation_size;

					// The jump goes behind the line that sets last_vector, which has moved on by itself.
					if (*op != _havok_operation_contact_normal_pair)
						goto dispatch;

					// The second pair, in the same way.
					{
						s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
						float velocity_0 = linear_row_velocity(row, body_a, body_b);
						float velocity_1 = linear_row_velocity(row + 1, body_a, body_b);
						float error_0 = row[0].linear.m128_f32[3] * step->error_scale
							- velocity_0 * step->velocity_scale;
						float error_1 = row[1].linear.m128_f32[3] * step->error_scale
							- velocity_1 * step->velocity_scale;
#if GAME_BUILD
						error_0 = PORT_ROUNDED(error_0);
#endif
						float mass_0 = row[0].b.m128_f32[3];
						float impulse_0 = mass_0 * error_0 + error_1 * operation_float(op, k_pair_coupling_offset);
						float mass_1 = row[1].b.m128_f32[3];
						float impulse_1 = mass_1 * error_1 + error_0 * operation_float(op, k_pair_coupling_offset);
#if GAME_BUILD
						impulse_0 = PORT_ROUNDED(impulse_0);
						impulse_1 = PORT_ROUNDED(impulse_1);
#endif

						// Neither contact may pull. When one of the two would, the other gets the impulse that it needs
						// by itself, or none when that would pull too.
						if (impulse_0 > 0.0f)
						{
							if (impulse_1 > 0.0f)
							{
								add_linear_impulse_to_bodies(impulse_0, row, pair);
								total_impulse[0] += impulse_0;
								add_linear_impulse_to_bodies(impulse_1, row + 1, pair);
								total_impulse[1] += impulse_1;
								goto second_pair_done;
							}
							goto second_pair_row_0_alone;
						}
						impulse_1 = error_1 * row[1].a.m128_f32[3];
						if (impulse_1 <= 0.0f)
						{
						second_pair_row_0_alone:
							impulse_0 = error_0 * row[0].a.m128_f32[3];
							if (impulse_0 > 0.0f)
							{
								add_linear_impulse_to_bodies(impulse_0, row, pair);
								total_impulse[0] += impulse_0;
							}
							goto second_pair_done;
						}
						add_linear_impulse_to_bodies(impulse_1, row + 1, pair);
						total_impulse[1] += impulse_1;
					}
				second_pair_done:
					terms += k_linear_pair_vectors;
					total_impulse += 2;
					op += k_havok_normal_pair_operation_size;

					// The friction of the same contacts often comes next and is the next case.
					if (*op != _havok_operation_contact_friction_with_spin)
						break;
				}

				// The friction of all contacts of the two bodies, at the middle of the contacts: two linear rows along
				// the surface and an angular one, the spin, around its normal. The three impulses share one limit. For
				// that the spin's impulse is a push at the mean distance of the contacts from their middle, and only at
				// the end it is multiplied by that distance.
				case _havok_operation_contact_friction_with_spin:
				{
					s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
					s_havok_angular_jacobian_row *spin = (s_havok_angular_jacobian_row *)(row + 2);
					float factor = 1.0f;
					float spin_mass = spin->a.m128_f32[3];
					float spin_target = spin->b.m128_f32[3];
					float velocity_0 = linear_row_velocity(row, body_a, body_b);
					float velocity_1 = linear_row_velocity(row + 1, body_a, body_b);
					float spin_impulse = (spin_target * step->friction_scale
						- angular_row_velocity(spin, body_a, body_b) * step->velocity_scale) * spin_mass;
					float error_0 = row[0].linear.m128_f32[3] * step->friction_scale
						- velocity_0 * step->velocity_scale;
					float error_1 = row[1].linear.m128_f32[3] * step->friction_scale
						- velocity_1 * step->velocity_scale;
#if GAME_BUILD
					spin_impulse = PORT_ROUNDED(spin_impulse);
					error_0 = PORT_ROUNDED(error_0);
					error_1 = PORT_ROUNDED(error_1);
#endif
					contact_friction_limit = operation_float(op, k_contact_friction_maximum_offset);
					impulse_0 = error_0 * row[0].b.m128_f32[3]
						+ error_1 * operation_float(op, k_contact_friction_coupling_offset);
					impulse_1 = error_1 * row[1].b.m128_f32[3]
						+ error_0 * operation_float(op, k_contact_friction_coupling_offset);
					double length_squared = (double)(spin_impulse * spin_impulse) + impulse_1 * impulse_1
						+ impulse_0 * impulse_0;

					// Beyond the limit the surfaces slip: the impulses are cut to it, and the errors by the same share,
					// so that later iterations and steps do not pull the bodies all the way back.
					if (length_squared > contact_friction_limit * contact_friction_limit)
					{
						factor = operation_float(op, k_contact_friction_maximum_offset) / sqrtf(length_squared);
						impulse_0 *= factor;
						impulse_1 *= factor;
						spin_impulse *= factor;
						row[0].linear.m128_f32[3] *= factor;
						row[1].linear.m128_f32[3] *= factor;
						spin->b.m128_f32[3] *= factor;
					}
					spin_impulse *= operation_float(op, k_contact_friction_radius_offset);
#if GAME_BUILD
					spin_impulse = PORT_ROUNDED(spin_impulse);
#endif
					add_linear_impulse_to_bodies(impulse_0, row, pair);
					total_impulse[0] += impulse_0;
					add_linear_impulse_to_bodies(impulse_1, row + 1, pair);
					total_impulse[1] += impulse_1;
					add_angular_impulse_to_bodies(spin_impulse, spin, pair);
					total_impulse[2] += spin_impulse;

					terms += k_contact_friction_vectors;
					total_impulse += 3;
					op += k_havok_spin_friction_operation_size;
					if (*op != _havok_operation_header)
						break;
					goto next_header;
				}

				// The same without the spin: two linear rows along the surface, whose impulses share one limit.
				case _havok_operation_contact_friction:
				{
					s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
					float velocity_0 = linear_row_velocity(row, body_a, body_b);
					float velocity_1 = linear_row_velocity(row + 1, body_a, body_b);
					float error_0 = row[0].linear.m128_f32[3] * step->friction_scale
						- velocity_0 * step->velocity_scale;
					float error_1 = row[1].linear.m128_f32[3] * step->friction_scale
						- velocity_1 * step->velocity_scale;
#if GAME_BUILD
					error_0 = PORT_ROUNDED(error_0);
					error_1 = PORT_ROUNDED(error_1);
#endif
					float limit = operation_float(op, k_contact_friction_maximum_offset);
					float limit_squared = limit * limit;
#if GAME_BUILD
					limit_squared = PORT_ROUNDED(limit_squared);
#endif
					float mass_0 = row[0].b.m128_f32[3];
					float impulse_0 = mass_0 * error_0
						+ error_1 * operation_float(op, k_contact_friction_coupling_offset);
					float mass_1 = row[1].b.m128_f32[3];
					float impulse_1 = mass_1 * error_1
						+ error_0 * operation_float(op, k_contact_friction_coupling_offset);
					float length_squared = (double)(impulse_0 * impulse_0) + impulse_1 * impulse_1;
					if (length_squared > limit_squared)
					{
						float factor = sqrtf(limit_squared / length_squared);
						impulse_0 *= factor;
						impulse_1 *= factor;
						row[0].linear.m128_f32[3] *= factor;
						row[1].linear.m128_f32[3] *= factor;
					}
					add_linear_impulse_to_bodies(impulse_0, row, pair);
					total_impulse[0] += impulse_0;
					add_linear_impulse_to_bodies(impulse_1, row + 1, pair);
					total_impulse[1] += impulse_1;

					terms += k_linear_pair_vectors;
					total_impulse += 2;
					op += k_havok_contact_friction_operation_size;
					if (*op != _havok_operation_header)
						break;
					goto next_header;
				}

				// The friction of a joint against turning: one angular row with a limit of its own. As above, the error
				// is cut with the impulse.
				case _havok_operation_angular_friction:
				{
					do
					{
						s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
						angular_friction_limit = operation_float(op, k_friction_limit_offset);
						float &target = row->b.m128_f32[3];
						float old_target = target;
						float impulse = (old_target * step->friction_scale
							- angular_row_velocity(row, body_a, body_b) * step->velocity_scale) * row->a.m128_f32[3];
						float magnitude = (float)fabs(impulse);
						if (magnitude > angular_friction_limit)
						{
							float factor = angular_friction_limit / magnitude;
							impulse *= factor;
							target *= factor;
						}
						add_angular_impulse_to_bodies(impulse, row, pair);
						*total_impulse += impulse;

						terms += k_havok_angular_row_vectors;
						++total_impulse;
						op += k_havok_friction_limit_operation_size;
					} while (*op == _havok_operation_angular_friction);
					break;
				}

				// The range of an angle: one angular row. Below the minimum it turns the bodies up, above the maximum
				// down, and between them it leaves them alone.
				case _havok_operation_angular_limits:
				{
					do
					{
						s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
						float velocity = angular_row_velocity(row, body_a, body_b) * step->velocity_scale;
						float error = (row->b.m128_f32[3] - operation_float(op, k_limit_minimum_offset))
							* operation_float(op, k_limit_softness_offset) - velocity;
						if (error > 0.0f)
						{
#if GAME_BUILD
							error = PORT_ROUNDED(error);
#endif
							float impulse = error * row->a.m128_f32[3];
							add_angular_impulse_to_bodies(impulse, row, pair);
							*total_impulse += impulse;
						}
						else
						{
							error = (row->b.m128_f32[3] - operation_float(op, k_limit_maximum_offset))
								* operation_float(op, k_limit_softness_offset) - velocity;
							if (error < 0.0f)
							{
								float impulse = error * row->a.m128_f32[3];
								add_angular_impulse_to_bodies(impulse, row, pair);
								*total_impulse += impulse;
							}
						}

						terms += k_havok_angular_row_vectors;
						++total_impulse;
						op += k_havok_angular_limit_operation_size;
					} while (*op == _havok_operation_angular_limits);
					break;
				}

				// One angular row whose impulse stays between the two limits of the operation. The step's error scale
				// applies to the velocity as well.
				case _havok_operation_bounded_angular:
				{
					do
					{
						s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
						float velocity = angular_row_velocity(row, body_a, body_b);
						float target = row->b.m128_f32[3];
						float impulse = bounded_error_impulse(target - velocity, step, op, row->a.m128_f32[3]);
						add_angular_impulse_to_bodies(impulse, row, pair);
						*total_impulse += impulse;

						terms += k_havok_angular_row_vectors;
						++total_impulse;
						op += k_havok_bounded_impulse_operation_size;
					} while (*op == _havok_operation_bounded_angular);
					break;
				}

				// One angular row that brings an angle to its place, in both directions and without a limit.
				case _havok_operation_angular_correction:
				{
					do
					{
						s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
						float mass = row->a.m128_f32[3];
						float target = row->b.m128_f32[3];
						float velocity = angular_row_velocity(row, body_a, body_b);
						float impulse = mass * (target * step->error_scale - velocity * step->velocity_scale);
						add_angular_impulse_to_bodies(impulse, row, pair);
						*total_impulse += impulse;

						terms += k_havok_angular_row_vectors;
						++total_impulse;
						op += k_havok_plain_operation_size;
					} while (*op == _havok_operation_angular_correction);
					break;
				}

				// One linear row that does so for a distance along an axis, as a joint needs it to hold two points
				// together.
				case _havok_operation_linear_correction:
				{
					do
					{
						s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
						float mass = row->a.m128_f32[3];
						float target = row->linear.m128_f32[3];
						float velocity = linear_row_velocity(row, body_a, body_b);
						float impulse = mass * (target * step->error_scale - velocity * step->velocity_scale);
						add_linear_impulse_to_bodies(impulse, row, pair);
						*total_impulse += impulse;

						terms += k_havok_linear_row_vectors;
						++total_impulse;
						op += k_havok_plain_operation_size;
					} while (*op == _havok_operation_linear_correction);
					break;
				}

				// The friction of a joint against sliding along an axis: one linear row with a limit of its own.
				case _havok_operation_linear_friction:
				{
					do
					{
						s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
						linear_friction_limit = operation_float(op, k_friction_limit_offset);
						float target = row->linear.m128_f32[3];
						float impulse = (target * step->friction_scale
							- linear_row_velocity(row, body_a, body_b) * step->velocity_scale) * row->a.m128_f32[3];
						float magnitude = (float)fabs(impulse);
						if (magnitude > linear_friction_limit)
						{
							float factor = linear_friction_limit / magnitude;
							impulse *= factor;
							row->linear.m128_f32[3] *= factor;
						}
						add_linear_impulse_to_bodies(impulse, row, pair);
						*total_impulse += impulse;

						terms += k_havok_linear_row_vectors;
						++total_impulse;
						op += k_havok_friction_limit_operation_size;
					} while (*op == _havok_operation_linear_friction);
					break;
				}

				// The range of a distance along an axis: one linear row, which pushes up below the minimum and down
				// above the maximum.
				case _havok_operation_linear_limits:
				{
					do
					{
						s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
						float velocity = linear_row_velocity(row, body_a, body_b) * step->velocity_scale;
						float minimum_error = (row->linear.m128_f32[3] - operation_float(op, k_limit_minimum_offset))
							* step->error_scale - velocity;
						if (minimum_error > 0.0f)
						{
							float impulse = minimum_error * row->a.m128_f32[3];
							add_linear_impulse_to_bodies(impulse, row, pair);
							*total_impulse += impulse;
						}
						float maximum_error = (row->linear.m128_f32[3] - operation_float(op, k_limit_maximum_offset))
							* step->error_scale - velocity;
						if (maximum_error < 0.0f)
						{
							float impulse = maximum_error * row->a.m128_f32[3];
							add_linear_impulse_to_bodies(impulse, row, pair);
							*total_impulse += impulse;
						}

						terms += k_havok_linear_row_vectors;
						++total_impulse;
						op += k_havok_linear_limit_operation_size;
					} while (*op == _havok_operation_linear_limits);
					break;
				}

				// One linear row whose impulse stays between the two limits of the operation.
				case _havok_operation_bounded_linear:
				{
				next_bounded_linear:
					{
						s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
						float velocity = linear_row_velocity(row, body_a, body_b);
						float target = row->linear.m128_f32[3];
						float impulse = bounded_error_impulse(target - velocity, step, op, row->a.m128_f32[3]);
						add_linear_impulse_to_bodies(impulse, row, pair);
						*total_impulse += impulse;

						terms = (__m128 *)((s_havok_solver_linear_term *)terms)->offset(1);
						++total_impulse;
						op += k_havok_bounded_impulse_operation_size;
					}
					if (*op == _havok_operation_bounded_linear)
						goto next_bounded_linear;
					break;
				}

				// Other scales for errors and velocities. The step's own are kept until they are asked back. It has no
				// row.
				case _havok_operation_set_scales:
				{
					// The cast is there to match the original's code.
					s_havok_solver_step *parameters = ((s_havok_solver_step *const &)step);
					saved_velocity_scale = parameters->velocity_scale;
					saved_error_scale = parameters->error_scale;
					parameters->velocity_scale = operation_float(op, k_velocity_scale_offset);
					parameters->error_scale = operation_float(op, k_error_scale_offset);
					op += k_havok_scales_operation_size;
					break;
				}

				// The kept scales again.
				case _havok_operation_restore_scales:
					step->error_scale = saved_error_scale;
					step->velocity_scale = saved_velocity_scale;
					op += k_havok_plain_operation_size;
					break;

				// Calls a function with the address of the next row and of the data that lies in the operation, for
				// example to change the masses for one contact.
				case _havok_operation_callback:
					(*(void (__cdecl **)(__m128 *, void *))(op + k_callback_function_offset))(terms,
						op + k_callback_data_offset);
					op += op[k_havok_operation_size_byte];
					break;
				}
			}
		next_header:
			;
		}
	operations_done:

		// The first iteration starts the sums of the velocities, the others add to them. Inside the switch a loop runs
		// over the bodies, to match the original's code.
		if (iteration == 0)
		{
			for (s_havok_solver_velocity_accumulator *body = bodies;;)
			{
				switch ((signed char)body->kind)
				{
				case k_havok_solver_body_end_kind:
					goto bodies_done;

				case k_havok_solver_body_kind:
					do
					{
						body->accumulated_angular = body->angular;
						body->accumulated_linear = body->linear;
						++body;
					} while (body->kind == k_havok_solver_body_kind);
					break;
				}
			}
		}
		else
		{
			for (s_havok_solver_velocity_accumulator *body = bodies;;)
			{
				switch ((signed char)body->kind)
				{
				case k_havok_solver_body_end_kind:
					goto bodies_done;

				case k_havok_solver_body_kind:
					do
					{
						body->accumulated_angular = _mm_add_ps(body->accumulated_angular, body->angular);
						body->accumulated_linear = _mm_add_ps(body->accumulated_linear, body->linear);
						++body;
					} while (body->kind == k_havok_solver_body_kind);
					break;
				}
			}
		}
	bodies_done:

		// Take from every row's error what the bodies now move along it, before the next iteration. Here only the rows
		// of an operation count, not its kind.
		{
			// This pass has a body B of its own, to match the original's code.
			s_havok_solver_velocity_accumulator *body_b;
			op = operations;

			// The impulses are counted along and not used, to match the original's code.
			total_impulse = impulses;

			for (;;)
			{
				s_havok_constraint_operation_header *header = (s_havok_constraint_operation_header *)op;
				body_a = header->bodies.a;
				body_b = header->bodies.b;
				terms = header->terms;
				op += k_havok_operation_header_size;
				for (;;)
				{
					signed char kind = op[k_havok_operation_rows_byte];
				error_dispatch:
					switch (kind)
					{
					case _havok_rows_end:
						goto errors_done;

					case _havok_rows_header:
						goto next_error_header;

					case _havok_rows_linear_pair:
					{
						// Up to two pairs of linear rows. Contact friction often follows and is the next case.
						reduce_error_pair(terms, body_a, body_b);
						terms += k_linear_pair_vectors;
						total_impulse += 2;
						op += op[k_havok_operation_size_byte];
						kind = op[k_havok_operation_rows_byte];
						if (kind != _havok_rows_linear_pair)
							goto error_dispatch;

						reduce_error_pair(terms, body_a, body_b);
						terms += k_linear_pair_vectors;
						total_impulse += 2;
						op += op[k_havok_operation_size_byte];
						if (op[k_havok_operation_rows_byte] != _havok_rows_linear_pair_and_angular)
							break;
					}

					case _havok_rows_linear_pair_and_angular:
					{
						{
							reduce_error_pair(terms, body_a, body_b);
							s_havok_angular_jacobian_row *spin =
								(s_havok_angular_jacobian_row *)(terms + k_linear_pair_vectors);
							AS_VECTOR(spin->b).w() -= angular_row_velocity(spin, body_a, body_b);
							terms += k_contact_friction_vectors;
							total_impulse += 3;
							op += op[k_havok_operation_size_byte];
						}
						// This looks at the kind and not at the rows, to match the original's code.
						if (*op == _havok_operation_header)
							goto next_error_header;
						break;
					}

					case _havok_rows_linear:
					{
						s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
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
							op += op[k_havok_operation_size_byte];
						} while (op[k_havok_operation_rows_byte] == _havok_rows_linear);

						terms = (__m128 *)row;
						break;
					}

					case _havok_rows_angular:
					{
						s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
						do
						{
							AS_VECTOR(row->b).w() -= angular_row_velocity(row, body_a, body_b);
							++row;
							++total_impulse;
							op += op[k_havok_operation_size_byte];
						} while (op[k_havok_operation_rows_byte] == _havok_rows_angular);

						terms = (__m128 *)row;
						break;
					}

					case _havok_rows_none:
						op += op[k_havok_operation_size_byte];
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

	// Write the results of the rows: the sum of the impulses, and the error as a distance or an angle. They go where
	// the header says, except for contact friction, whose operation has an address of its own.
	float *total_impulse = impulses;
	unsigned char *op = operations;
	__m128 *terms;
	unsigned char *destination;
	float const *substep_time_pointer;

	for (;;)
	{
		s_havok_constraint_operation_header *header = (s_havok_constraint_operation_header *)op;
		long header_stride = header->result_stride;
		terms = header->terms;
		destination = header->results;
		result_stride = header_stride;
		op += k_havok_operation_header_size;
		for (;;)
		{
			// run_kind stays for the loops over rows of one kind. The two locals match the original's code.
			int kind = *(signed char *)op;
			run_kind = kind;
			switch (kind)
			{
			case _havok_operation_header:
				goto next_result_header;

			case _havok_operation_contact_normal_pair:
			{
				s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;

				// The stride is read twice and the time through its address, to match the original's code.
				long first_stride = result_stride;
				*(float *)destination = total_impulse[0];
				float const &substep_time = substep_time_of(step);
				*(float *)(destination + k_havok_result_error_offset) = row[0].linear.m128_f32[3] * substep_time;
				destination += first_stride;
				*(float *)destination = total_impulse[1];
				long second_stride = result_stride;
				*(float *)(destination + k_havok_result_error_offset) = row[1].linear.m128_f32[3] * substep_time;
				destination += second_stride;

				terms = (__m128 *)((s_havok_solver_linear_term *)terms)->offset(2);
				total_impulse += 2;
				op += k_havok_normal_pair_operation_size;
				break;
			}

			case _havok_operation_contact_normal:
			case _havok_operation_bounded_linear:
			case _havok_operation_linear_friction:
			case _havok_operation_linear_limits:
			case _havok_operation_linear_correction:
			{
				// The first vector of a linear row holds its error. The pointer to the time is there to match the
				// original's code, here and in the cases below.
				substep_time_pointer = &step->substep_time;
				do
				{
					*(float *)destination = *total_impulse;
					*(float *)(destination + k_havok_result_error_offset) =
						terms[0].m128_f32[3] * *substep_time_pointer;
					destination += result_stride;

					terms = (__m128 *)((s_havok_solver_linear_term *)terms)->offset(1);
					++total_impulse;
					op += op[k_havok_operation_size_byte];
				} while (*(signed char *)op == run_kind);
				break;
			}

			case _havok_operation_bounded_angular:
			case _havok_operation_angular_friction:
			case _havok_operation_angular_limits:
			case _havok_operation_angular_correction:
			{
				// The second vector of an angular row holds its error.
				substep_time_pointer = &step->substep_time;
				do
				{
					*(float *)destination = *total_impulse;
					*(float *)(destination + k_havok_result_error_offset) =
						terms[1].m128_f32[3] * *substep_time_pointer;
					destination += result_stride;

					terms = (__m128 *)((s_havok_angular_term_cursor *)terms)->offset(1);
					++total_impulse;
					op += op[k_havok_operation_size_byte];
				} while (*(signed char *)op == run_kind);
				break;
			}

			case _havok_operation_contact_friction:
			{
				unsigned char *friction_result = *(unsigned char **)(op + k_contact_friction_results_offset);
				// A reference: the stride is read again after each result, to match the original's code.
				long const &friction_stride = *(long const *)(op + k_contact_friction_stride_offset);
				s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
				*(float *)friction_result = total_impulse[0];
				*(float *)(friction_result + k_havok_result_error_offset) =
					row[0].linear.m128_f32[3] * step->substep_time;
				substep_time_pointer = &step->substep_time;
				friction_result += friction_stride;
				*(float *)friction_result = total_impulse[1];
				*(float *)(friction_result + k_havok_result_error_offset) =
					row[1].linear.m128_f32[3] * *substep_time_pointer;

				terms = (__m128 *)((s_havok_solver_linear_term *)terms)->offset(2);
				total_impulse += 2;
				op += k_havok_contact_friction_operation_size;
				break;
			}

			case _havok_operation_contact_friction_with_spin:
			{
				unsigned char *friction_result = *(unsigned char **)(op + k_contact_friction_results_offset);
				// A reference: the stride is read again after each result, to match the original's code.
				long const &friction_stride = *(long const *)(op + k_contact_friction_stride_offset);
				s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
				*(float *)friction_result = total_impulse[0];
				*(float *)(friction_result + k_havok_result_error_offset) =
					row[0].linear.m128_f32[3] * step->substep_time;
				substep_time_pointer = &step->substep_time;

				// Nothing goes to the header's results after the friction. The line is there to match the original's
				// code.
				destination = 0;
				friction_result += friction_stride;
				*(float *)friction_result = total_impulse[1];
				*(float *)(friction_result + k_havok_result_error_offset) =
					row[1].linear.m128_f32[3] * *substep_time_pointer;

				friction_result += friction_stride;
				*(float *)friction_result = total_impulse[2];
				*(float *)(friction_result + k_havok_result_error_offset) =
					terms[k_spin_error_vector].m128_f32[3] * *substep_time_pointer;

				terms = (__m128 *)((s_havok_angular_term_cursor *)(terms + k_linear_pair_vectors))->offset(1);
				total_impulse += 3;
				op += k_havok_spin_friction_operation_size;
				break;
			}

			case _havok_operation_end:
				return 1;

			case _havok_operation_callback:
			case _havok_operation_set_scales:
			case _havok_operation_restore_scales:
				op += op[k_havok_operation_size_byte];
				break;
			}
		}
	next_result_header:
		;
	}
}
