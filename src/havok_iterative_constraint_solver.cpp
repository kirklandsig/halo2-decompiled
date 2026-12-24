// @flags /O2 /GL-
// Iterative constraint solving, residual updates, and result writeback.
#include "havok_solver_dispatch.h"
#include <math.h>
#if GAME_BUILD
#include "float_rounding.h"  // PORT_ROUNDED marks the values that the original stores, and so rounds.
#endif

// Keep the SSE reduction in a scalar result object before x87 arithmetic.
struct s_havok_solver_scalar { float value; };

// Construct the scalar in its consumer's storage. This avoids the integer
// copies introduced by returning the plain scalar aggregate above.
struct s_havok_solver_projection
{
	float value;
	__forceinline explicit s_havok_solver_projection(__m128 const &v) { _mm_store_ss(&value, v); }
};

// The output view retains the scalar destination across the SSE reduction.
// Its copy keeps the next projection's input reads after the first store.
struct s_havok_projection_destination
{
	float *address;
	__forceinline explicit s_havok_projection_destination(float &value) : address(&value) {}
	__forceinline s_havok_projection_destination(s_havok_projection_destination const &other) : address(other.address) {}
	__forceinline void store(__m128 const &value) const { _mm_store_ss(address, value); }
};

static __forceinline float &operation_float(unsigned char *op, long offset)
{
	return *(float *)(op + offset);
}

struct solver_vec
{
	__m128 q;
	__forceinline solver_vec() {}
	__forceinline solver_vec(solver_vec const &v) : q(v.q) {}
	__forceinline void operator=(solver_vec const &v) { q = v.q; }
	__forceinline void add(solver_vec const &v) { q = _mm_add_ps(q, v.q); }
	__forceinline void sub(solver_vec const &v) { __m128 r = _mm_sub_ps(q, v.q); q = r; }
	__forceinline void mul(solver_vec const &v) { q = _mm_mul_ps(q, v.q); }
	__forceinline void mul(float s) { __m128 t = _mm_set_ss(s); q = _mm_mul_ps(_mm_shuffle_ps(t, t, 0), q); }
	__forceinline void set_mul(solver_vec const &a, solver_vec const &b) { __m128 r = _mm_mul_ps(a.q, b.q); q = r; }
	__forceinline void set_mul(float s, solver_vec const &v) { __m128 t = _mm_set_ss(s); q = _mm_mul_ps(_mm_shuffle_ps(t, t, 0), v.q); }
	__forceinline void set_sub(solver_vec const &a, solver_vec const &b) { __m128 r = _mm_sub_ps(a.q, b.q); q = r; }
	__forceinline void set_sum3(solver_vec const &v) { __m128 xy = _mm_add_ss(_mm_shuffle_ps(v.q, v.q, 0x55), v.q); __m128 xyz = _mm_add_ss(_mm_shuffle_ps(v.q, v.q, 0xaa), xy); q = xyz; }
	__forceinline float x() const { float r; _mm_store_ss(&r, q); return r; }
	__forceinline float &w() { return q.m128_f32[3]; }
	__forceinline float sum3() const
	{
		solver_vec s;
		s.set_sum3(*this);
		return s.x();
	}
};
#define VV(x) (*(solver_vec *)&(x))
#define CV(x) (*(solver_vec const *)&(x))

static __forceinline float bounded_error_impulse(float error, s_havok_solver_step *const &step, unsigned char *op, float mass)
{
	mass = error * mass * step->error_scale;
	if (mass > operation_float(op, 4))
		mass = mass * (operation_float(op, 4) / mass);
	else if (mass < operation_float(op, 8))
		mass = mass * (operation_float(op, 8) / mass);
	return mass;
}
static __forceinline float lin_vel(s_havok_linear_jacobian_row const *row, s_havok_solver_velocity_accumulator *const &a, s_havok_solver_velocity_accumulator *const &b)
{
	solver_vec r, v, w;
	r.set_sub(CV(a->linear), CV(b->linear));
	v.set_mul(CV(a->angular), CV(row->a));
	w.set_mul(CV(b->angular), CV(row->b));
	r.mul(CV(row->linear));
	v.add(w);
	v.add(r);
	return v.sum3();
}
static __forceinline float ang_vel(s_havok_angular_jacobian_row const *row, s_havok_solver_velocity_accumulator *const &a, s_havok_solver_velocity_accumulator *const &b)
{
	solver_vec v, w;
	v.set_mul(CV(a->angular), CV(row->a));
	w.set_mul(CV(b->angular), CV(row->b));
	v.add(w);
	return v.sum3();
}
static __forceinline void lin_apply(float impulse, s_havok_linear_jacobian_row const *row, s_havok_solver_body_pair bodies)
{
	solver_vec i, j, k, l;
	i.set_mul(impulse, CV(bodies.a->inverse_inertia));
	j.set_mul(impulse, CV(bodies.b->inverse_inertia));
	k.q = _mm_shuffle_ps(i.q, i.q, 0xff);
	l.q = _mm_shuffle_ps(j.q, j.q, 0xff);
	k.mul(CV(row->linear));
	l.mul(CV(row->linear));
	VV(bodies.a->linear).add(k);
	VV(bodies.b->linear).sub(l);
	i.mul(CV(row->a));
	j.mul(CV(row->b));
	VV(bodies.a->angular).add(i);
	VV(bodies.b->angular).add(j);
}
static __forceinline void ang_apply(float impulse, s_havok_angular_jacobian_row const *row, s_havok_solver_body_pair bodies)
{
	solver_vec i, j;
	i.set_mul(impulse, CV(bodies.a->inverse_inertia));
	j.set_mul(impulse, CV(bodies.b->inverse_inertia));
	i.mul(CV(row->a));
	j.mul(CV(row->b));
	VV(bodies.a->angular).add(i);
	VV(bodies.b->angular).add(j);
}

static __forceinline void update_residual_pair(__m128 *const &cursor, s_havok_solver_velocity_accumulator *const &a, s_havok_solver_velocity_accumulator *const &b)
{
	s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)cursor;
	solver_vec v1 = CV(a->angular), r1, v0, w0, w1;
	v0.set_mul(v1, CV(row[0].a));
	v1.mul(CV(row[1].a));
	r1.set_sub(CV(a->linear), CV(b->linear));
	solver_vec t = CV(b->angular);
	w0.set_mul(t, CV(row[0].b));
	w1.set_mul(t, CV(row[1].b));
	t = r1;
	v0.add(w0);
	t.mul(CV(row[0].linear));
	v0.add(t);
	v1.add(w1);
	r1.mul(CV(row[1].linear));
	v1.add(r1);
	solver_vec s1;
	s1.set_sum3(v1);
	VV(row[0].linear).w() -= v0.sum3();
	VV(row[1].linear).w() -= s1.x();
}

static __forceinline float lin_vel_axes(__m128 const &linear, __m128 const *axes, s_havok_solver_velocity_accumulator *const &a, s_havok_solver_velocity_accumulator *const &b)
{
	solver_vec r, v, w;
	r.set_sub(CV(a->linear), CV(b->linear));
	v.set_mul(CV(a->angular), CV(axes[0]));
	w.set_mul(CV(b->angular), CV(axes[1]));
	r.mul(CV(linear));
	v.add(w);
	v.add(r);
	return v.sum3();
}
static __forceinline void lin_apply_axes(float impulse, __m128 const &linear, __m128 const *axes, s_havok_solver_velocity_accumulator *const &a, s_havok_solver_velocity_accumulator *const &b)
{
	solver_vec i, j, k, l;
	i.set_mul(impulse, CV(a->inverse_inertia));
	j.set_mul(impulse, CV(b->inverse_inertia));
	k.q = _mm_shuffle_ps(i.q, i.q, 0xff);
	l.q = _mm_shuffle_ps(j.q, j.q, 0xff);
	k.mul(CV(linear));
	l.mul(CV(linear));
	VV(a->linear).add(k);
	VV(b->linear).sub(l);
	i.mul(CV(axes[0]));
	j.mul(CV(axes[1]));
	VV(a->angular).add(i);
	VV(b->angular).add(j);
}

// Solver state stays together through the iterations. Result publication then
// reuses its storage for the result stride and current operation kind.
union u_havok_solver_phase_state
{
	struct
	{
		s_havok_solver_velocity_accumulator *a_home;
		float saved_velocity;
		long iteration;
		float saved_error;
		float spin_limit;
		float linear_limit;
		float angular_limit;
	} solving;
	struct
	{
		long stride;
		int kind;
	} writing;
};

static __forceinline float const &capture_writeback_time(s_havok_solver_step *const &step)
{
	return step->inverse_time;
}
// Matches retail. Pair 1's error/mass and the impulses shared by op3 and op8 are declared
// once, case 8 names its factor, and the gotos back into the switches and case 5's goto loop
// give retail's block layout (case 5's loop label is what aligns its multiply).
// @retail 0x31c940
long __cdecl havok_solver_execute_constraints(s_havok_solver_step *step, unsigned char *operations,
	s_havok_solver_velocity_accumulator *bodies, float *impulses)
{
	long iteration;
	float saved_error;
	float saved_velocity;
	float spin_limit, linear_limit, angular_limit;
	long written_stride;
	int written_kind;
	float error_1 = 0.0f, mass_1 = 0.0f;

	if (!g_480c60)
	{
		havok_solver_startup();
		if (!g_480c60) return 0;
	}
	for (iteration = 0; iteration < step->iterations; ++iteration)
	{
		s_havok_solver_step *initial_parameters = step;
		saved_error = initial_parameters->error_scale;
		saved_velocity = initial_parameters->velocity_scale;
		unsigned char *op = operations;
		__m128 *terms;
		s_havok_solver_velocity_accumulator *a;

		s_havok_solver_velocity_accumulator *b;
		float *result = impulses;
		for (;;)
		{
			s_havok_constraint_operation_header *header = (s_havok_constraint_operation_header *)op;
			a = header->bodies.a; b = header->bodies.b;
			s_havok_solver_body_pair pair = { a, b };
			terms = header->terms;
			op += sizeof(*header);
			for (;;)
			{
			__m128 *normal_axes = terms + 5;
			dispatch:
			switch (*(signed char *)op)
			{
				float impulse_0, impulse_1;
			case 0:
				goto solved;
			case 1:
				goto next_header;
			// A single unilateral linear row.
			case 2:
			{
				do
				{
					s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
					float error = row->linear.m128_f32[3] * step->error_scale - lin_vel(row, a, b) * step->velocity_scale;
					if (error > 0.0f)
					{
						float impulse = error * row->a.m128_f32[3];
						lin_apply(impulse, row, pair);
						*result += impulse;
					}
					terms += 3; ++result; op += 4;
				} while (*op == 2);
				break;
			}
			// Retail groups up to two coupled normal pairs, then checks directly
			// for the three-axis friction record. Longer runs redispatch here.
			case 3:
			{
					{
						float target_0 = normal_axes[-5].m128_f32[3];
						float velocity_0 = lin_vel_axes(*terms, normal_axes - 4, a, b);
						float velocity_1 = lin_vel_axes(normal_axes[-2], normal_axes - 1, a, b);
						float error_0 = target_0 * step->error_scale - velocity_0 * step->velocity_scale;
						error_1 = normal_axes[-2].m128_f32[3] * step->error_scale - velocity_1 * step->velocity_scale;
#if GAME_BUILD
						error_0 = PORT_ROUNDED(error_0);
#endif
						float mass_0 = normal_axes[-3].m128_f32[3];
						impulse_0 = mass_0 * error_0 + error_1 * operation_float(op, 4);
						mass_1 = normal_axes[0].m128_f32[3];
						impulse_1 = mass_1 * error_1 + error_0 * operation_float(op, 4);
#if GAME_BUILD
						impulse_0 = PORT_ROUNDED(impulse_0);
						impulse_1 = PORT_ROUNDED(impulse_1);
#endif
						if (impulse_0 > 0.0f)
						{
							if (impulse_1 > 0.0f)
							{
								lin_apply_axes(impulse_0, *terms, normal_axes - 4, a, b);
								result[0] += impulse_0;
								lin_apply_axes(impulse_1, normal_axes[-2], normal_axes - 1, a, b);
								result[1] += impulse_1;
								goto first_done;
							}
							goto first_fallback;
						}
						impulse_1 = error_1 * normal_axes[-1].m128_f32[3];
						if (impulse_1 <= 0.0f)
						{
						first_fallback:
							impulse_0 = error_0 * normal_axes[-4].m128_f32[3];
							if (impulse_0 > 0.0f)
							{
								lin_apply_axes(impulse_0, *terms, normal_axes - 4, a, b);
								result[0] += impulse_0;
							}
							goto first_done;
						}
						lin_apply_axes(impulse_1, normal_axes[-2], normal_axes - 1, a, b);
						result[1] += impulse_1;
					}
				first_done:
					terms += 6; normal_axes += 6; result += 2; op += 8;
				if (*op != 3) goto dispatch;
					{
						s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
						float velocity_0 = lin_vel(row, a, b);
						float velocity_1 = lin_vel(row + 1, a, b);
						float error_0 = row[0].linear.m128_f32[3] * step->error_scale - velocity_0 * step->velocity_scale;
						float error_1 = row[1].linear.m128_f32[3] * step->error_scale - velocity_1 * step->velocity_scale;
#if GAME_BUILD
						error_0 = PORT_ROUNDED(error_0);
#endif
						float mass_0 = row[0].b.m128_f32[3];
						float impulse_0 = mass_0 * error_0 + error_1 * operation_float(op, 4);
						float mass_1 = row[1].b.m128_f32[3];
						float impulse_1 = mass_1 * error_1 + error_0 * operation_float(op, 4);
#if GAME_BUILD
						impulse_0 = PORT_ROUNDED(impulse_0);
						impulse_1 = PORT_ROUNDED(impulse_1);
#endif
						if (impulse_0 > 0.0f)
						{
							if (impulse_1 > 0.0f)
							{
								lin_apply(impulse_0, row, pair);
								result[0] += impulse_0;
								lin_apply(impulse_1, row + 1, pair);
								result[1] += impulse_1;
								goto second_done;
							}
							goto second_fallback;
						}
						impulse_1 = error_1 * row[1].a.m128_f32[3];
						if (impulse_1 <= 0.0f)
						{
						second_fallback:
							impulse_0 = error_0 * row[0].a.m128_f32[3];
							if (impulse_0 > 0.0f)
							{
								lin_apply(impulse_0, row, pair);
								result[0] += impulse_0;
							}
							goto second_done;
						}
						lin_apply(impulse_1, row + 1, pair);
						result[1] += impulse_1;
					}
				second_done:
					terms += 6; result += 2; op += 8;
				if (*op != 8) break;
			}
			// Two tangential rows and a spinning row share one friction limit.
			// Two tangential rows and a spinning row share one friction limit.
			case 8:
			{
				s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
				s_havok_angular_jacobian_row *spin = (s_havok_angular_jacobian_row *)(row + 2);
				float factor = 1.0f;
				float spin_mass = spin->a.m128_f32[3];
				float spin_target = spin->b.m128_f32[3];
				float velocity_0 = lin_vel(row, a, b);
				float velocity_1 = lin_vel(row + 1, a, b);
				float spin_impulse = (spin_target * step->friction_scale - ang_vel(spin, a, b) * step->velocity_scale) * spin_mass;
				float error_0 = row[0].linear.m128_f32[3] * step->friction_scale - velocity_0 * step->velocity_scale;
				float error_1 = row[1].linear.m128_f32[3] * step->friction_scale - velocity_1 * step->velocity_scale;
#if GAME_BUILD
				spin_impulse = PORT_ROUNDED(spin_impulse);
				error_0 = PORT_ROUNDED(error_0);
				error_1 = PORT_ROUNDED(error_1);
#endif
				spin_limit = operation_float(op, 12);
				impulse_0 = error_0 * row[0].b.m128_f32[3] + error_1 * operation_float(op, 8);
				impulse_1 = error_1 * row[1].b.m128_f32[3] + error_0 * operation_float(op, 8);
				double norm = (double)(spin_impulse * spin_impulse) + impulse_1 * impulse_1 + impulse_0 * impulse_0;
				if (norm > spin_limit * spin_limit)
				{
					factor = operation_float(op, 12) / sqrtf(norm);
					impulse_0 *= factor;
					impulse_1 *= factor;
					spin_impulse *= factor;
					row[0].linear.m128_f32[3] *= factor;
					row[1].linear.m128_f32[3] *= factor;
					spin->b.m128_f32[3] *= factor;
				}
				spin_impulse *= operation_float(op, 20);
#if GAME_BUILD
				spin_impulse = PORT_ROUNDED(spin_impulse);
#endif
				lin_apply(impulse_0, row, pair);
				result[0] += impulse_0;
				lin_apply(impulse_1, row + 1, pair);
				result[1] += impulse_1;
				ang_apply(spin_impulse, spin, pair);
				result[2] += spin_impulse;
				terms += 8; result += 3; op += 24;
				if (*op != 1) break;
				goto next_header;
			}
			// Two tangential rows share a circular friction limit.
			case 7:
			{
				s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
				float velocity_0 = lin_vel(row, a, b);
				float velocity_1 = lin_vel(row + 1, a, b);
				float error_0 = row[0].linear.m128_f32[3] * step->friction_scale - velocity_0 * step->velocity_scale;
				float error_1 = row[1].linear.m128_f32[3] * step->friction_scale - velocity_1 * step->velocity_scale;
#if GAME_BUILD
				error_0 = PORT_ROUNDED(error_0);
				error_1 = PORT_ROUNDED(error_1);
#endif
				float maximum = operation_float(op, 12);
				float maximum_squared = maximum * maximum;
#if GAME_BUILD
				maximum_squared = PORT_ROUNDED(maximum_squared);
#endif
				float mass_0 = row[0].b.m128_f32[3];
				float impulse_0 = mass_0 * error_0 + error_1 * operation_float(op, 8);
				float mass_1 = row[1].b.m128_f32[3];
				float impulse_1 = mass_1 * error_1 + error_0 * operation_float(op, 8);
				float norm = (double)(impulse_0 * impulse_0) + impulse_1 * impulse_1;
				if (norm > maximum_squared)
				{
					float factor = sqrtf(maximum_squared / norm);
					impulse_0 *= factor;
					impulse_1 *= factor;
					row[0].linear.m128_f32[3] *= factor;
					row[1].linear.m128_f32[3] *= factor;
				}
				lin_apply(impulse_0, row, pair);
				result[0] += impulse_0;
				lin_apply(impulse_1, row + 1, pair);
				result[1] += impulse_1;
				terms += 6; result += 2; op += 20;
				if (*op != 1) break;
				goto next_header;
			}
			// Angular friction with a scalar limit.
			case 9:
			{
				do
				{
					s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
					angular_limit = operation_float(op, 4);
					float &target = row->b.m128_f32[3];
					float value = target;
					float impulse = (value * step->friction_scale - ang_vel(row, a, b) * step->velocity_scale) * row->a.m128_f32[3];
					float magnitude = (float)fabs(impulse);
					if (magnitude > angular_limit)
					{
						float factor = angular_limit / magnitude;
						impulse *= factor;
						target *= factor;
					}
					ang_apply(impulse, row, pair);
					*result += impulse;
					terms += 2; ++result; op += 8;
				} while (*op == 9);
				break;
			}
			// Angular limits.
			case 10:
			{
				do
				{
					s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
					float velocity = ang_vel(row, a, b) * step->velocity_scale;
					float error = (row->b.m128_f32[3] - operation_float(op, 4)) * operation_float(op, 12) - velocity;
					if (error > 0.0f)
					{
#if GAME_BUILD
						error = PORT_ROUNDED(error);
#endif
						float impulse = error * row->a.m128_f32[3];
						ang_apply(impulse, row, pair);
						*result += impulse;
					}
					else
					{
						error = (row->b.m128_f32[3] - operation_float(op, 8)) * operation_float(op, 12) - velocity;
						if (error < 0.0f)
						{
							float impulse = error * row->a.m128_f32[3];
							ang_apply(impulse, row, pair);
							*result += impulse;
						}
					}
					terms += 2; ++result; op += 16;
				} while (*op == 10);
				break;
			}
			// A bounded angular impulse.
			case 4:
			{
				do
				{
					s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
					float velocity = ang_vel(row, a, b);
					float target = row->b.m128_f32[3];
					float impulse = bounded_error_impulse(target - velocity, step, op, row->a.m128_f32[3]);
					ang_apply(impulse, row, pair);
					*result += impulse;
					terms += 2; ++result; op += 16;
				} while (*op == 4);
				break;
			}
			// Angular error correction.
			case 12:
			{
				do
				{
					s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
					float mass = row->a.m128_f32[3];
					float target = row->b.m128_f32[3];
					float velocity = ang_vel(row, a, b);
					float impulse = mass * (target * step->error_scale - velocity * step->velocity_scale);
					ang_apply(impulse, row, pair);
					*result += impulse;
					terms += 2; ++result; op += 4;
				} while (*op == 12);
				break;
			}
			// Linear error correction.
			case 13:
			{
				do
				{
					s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
					float mass = row->a.m128_f32[3];
					float target = row->linear.m128_f32[3];
					float velocity = lin_vel(row, a, b);
					float impulse = mass * (target * step->error_scale - velocity * step->velocity_scale);
					lin_apply(impulse, row, pair);
					*result += impulse;
					terms += 3; ++result; op += 4;
				} while (*op == 13);
				break;
			}
			// Linear friction with a scalar limit.
			case 6:
			{
				do
				{
					s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
					linear_limit = operation_float(op, 4);
					float target = row->linear.m128_f32[3];
					float impulse = (target * step->friction_scale - lin_vel(row, a, b) * step->velocity_scale) * row->a.m128_f32[3];
					float magnitude = (float)fabs(impulse);
					if (magnitude > linear_limit)
					{
						float factor = linear_limit / magnitude;
						impulse *= factor;
						row->linear.m128_f32[3] *= factor;
					}
					lin_apply(impulse, row, pair);
					*result += impulse;
					terms += 3; ++result; op += 8;
				} while (*op == 6);
				break;
			}
			// Independent lower and upper linear limits.
			case 11:
			{
				do
				{
					s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
					float velocity = lin_vel(row, a, b) * step->velocity_scale;
					float low = (row->linear.m128_f32[3] - operation_float(op, 4)) * step->error_scale - velocity;
					if (low > 0.0f)
					{
						float impulse = low * row->a.m128_f32[3];
						lin_apply(impulse, row, pair);
						*result += impulse;
					}
					float high = (row->linear.m128_f32[3] - operation_float(op, 8)) * step->error_scale - velocity;
					if (high < 0.0f)
					{
						float impulse = high * row->a.m128_f32[3];
						lin_apply(impulse, row, pair);
						*result += impulse;
					}
					terms += 3; ++result; op += 12;
				} while (*op == 11);
				break;
			}
			// A bounded linear impulse.
			case 5:
			{
			next_bounded_linear:
				{
					s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
					float velocity = lin_vel(row, a, b);
					float target = row->linear.m128_f32[3];
					float impulse = bounded_error_impulse(target - velocity, step, op, row->a.m128_f32[3]);
					lin_apply(impulse, row, pair);
					*result += impulse;
					terms = (__m128 *)((s_havok_solver_linear_term *)terms)->offset(1);
					++result; op += 16;
				}
				if (*op == 5)
					goto next_bounded_linear;
				break;
			}
			case 15:
			{
				s_havok_solver_step *parameters = ((s_havok_solver_step *const &)step);
				saved_velocity = parameters->velocity_scale;
				saved_error = parameters->error_scale;
				parameters->velocity_scale = operation_float(op, 8);
				parameters->error_scale = operation_float(op, 4);
				op += 12;
				break;
			}
			case 16:
				step->error_scale = saved_error; step->velocity_scale = saved_velocity;
				op += 4;
				break;
			case 14:
				(*(void (__cdecl **)(__m128 *, void *))(op + 4))(terms, op + 8);
				op += op[1];
				break;
			}
		}
		next_header:
		;
		}
		solved:

		// Save the first iteration's velocities, then accumulate later ones.
		// Retail consumes consecutive kind-2 bodies before checking the sentinel.
		if (iteration == 0)
		{
			for (s_havok_solver_velocity_accumulator *body = bodies;;)
			{
				switch ((signed char)body->kind)
				{
				case 3:
					goto bodies_done;
				case 2:
					do
					{
						body->accumulated_angular = body->angular;
						body->accumulated_linear = body->linear;
						++body;
					} while (body->kind == 2);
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
				case 3:
					goto bodies_done;
				case 2:
					do
					{
						body->accumulated_angular = _mm_add_ps(body->accumulated_angular, body->angular);
						body->accumulated_linear = _mm_add_ps(body->accumulated_linear, body->linear);
						++body;
					} while (body->kind == 2);
					break;
				}
			}
		}
		bodies_done:
		// The third operation byte classifies the residual row layout.
		{
		// This pass keeps B in a register across consecutive residual rows.
		s_havok_solver_velocity_accumulator *b;
		op = operations;
		// Retail advances the impulse cursor with each residual row, while
		// this pass writes the remaining errors back into the row stream.
		result = impulses;
		for (;;)
		{
		s_havok_constraint_operation_header *header = (s_havok_constraint_operation_header *)op;
		a = header->bodies.a; b = header->bodies.b; terms = header->terms; op += 24;
		for (;;)
		{
			signed char kind = op[2];
		residual_dispatch:
			switch (kind)
			{
			case 0:
				goto published;
			case 1:
				goto next_residual_header;
			case 5:
			{
				// Consume up to two paired records, then join the friction path.
				update_residual_pair(terms, a, b); terms += 6; result += 2; op += op[1];
				kind = op[2];
				if (kind != 5) goto residual_dispatch;
				update_residual_pair(terms, a, b); terms += 6; result += 2; op += op[1];
				if (op[2] != 6) break;
			}
			case 6:
			{
				{
					update_residual_pair(terms, a, b);
					s_havok_angular_jacobian_row *spin = (s_havok_angular_jacobian_row *)(terms + 6);
					VV(spin->b).w() -= ang_vel(spin, a, b);
					terms += 8;
					result += 3;
					op += op[1];
				}
				// The header opcode takes precedence over its classification byte.
				if (*op == 1) goto next_residual_header;
				break;
			}
			case 3:
			{
				s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
				do
				{
					solver_vec v, r, w;
					v.set_mul(CV(a->angular), CV(row->a));
					r.set_sub(CV(a->linear), CV(b->linear));
					r.mul(CV(row->linear));
					w.set_mul(CV(b->angular), CV(row->b));
					v.add(w);
					v.add(r);
					VV(row->linear).w() -= v.sum3();
					++row; ++result; op += op[1];
				} while (op[2] == 3);
				terms = (__m128 *)row;
				break;
			}
			case 4:
			{
				s_havok_angular_jacobian_row *row = (s_havok_angular_jacobian_row *)terms;
				do
				{
					VV(row->b).w() -= ang_vel(row, a, b);
					++row; ++result; op += op[1];
				} while (op[2] == 4);
				terms = (__m128 *)row;
				break;
			}
			case 2: op += op[1]; break;
			}
		}
		next_residual_header:
		;
		}
		}
		published:
		;
	}

	// Publish impulses and remaining error using each header's destination and
	// result stride. Contact friction records carry a separate result destination.
	float *result = impulses;
	unsigned char *op = operations;
	__m128 *terms;
	unsigned char *destination;
	float const *inverse_time_pointer;
	for (;;)
	{
	s_havok_constraint_operation_header *header = (s_havok_constraint_operation_header *)op;
	long captured_stride = header->result_stride;
	terms = header->terms;
	destination = header->results;
	written_stride = captured_stride;
	op += 24;
	for (;;)
	{
		// Retain the dispatch value while publishing its home for repeated rows.
		int current_kind = *(signed char *)op;
		written_kind = current_kind;
		switch (current_kind)
		{
		case 1:
			goto next_output_header;
		case 3:
		{
			s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;

			// Keep each stride read in retail order and retain the coefficient
			// address through both outputs, which may overlap the input buffers.
			long first_stride = written_stride;
			*(float *)destination = result[0];
			float const &inverse_time = capture_writeback_time(step);
			*(float *)(destination + 4) = row[0].linear.m128_f32[3] * inverse_time;
			destination += first_stride;
			*(float *)destination = result[1];
			long second_stride = written_stride;
			*(float *)(destination + 4) = row[1].linear.m128_f32[3] * inverse_time;
			destination += second_stride;
			terms = (__m128 *)((s_havok_solver_linear_term *)terms)->offset(2);
			result += 2; op += 8; break;
		}
		case 2: case 5: case 6: case 11: case 13:
		{
			// Keep the coefficient address across the cursor calls.
			inverse_time_pointer = &step->inverse_time;
			do
			{
				*(float *)destination = *result;
				*(float *)(destination + 4) = terms[0].m128_f32[3] * *inverse_time_pointer;
				destination += written_stride;
				terms = (__m128 *)((s_havok_solver_linear_term *)terms)->offset(1);
				++result; op += op[1];
			} while (*(signed char *)op == written_kind);
			break;
		}
		case 4: case 9: case 10: case 12:
		{
			inverse_time_pointer = &step->inverse_time;
			do
			{
				*(float *)destination = *result;
				*(float *)(destination + 4) = terms[1].m128_f32[3] * *inverse_time_pointer;
				destination += written_stride;
				terms = (__m128 *)((s_havok_angular_term_cursor *)terms)->offset(1);
				++result; op += op[1];
			} while (*(signed char *)op == written_kind);
			break;
		}
		case 7:
		{
			unsigned char *friction_result = *(unsigned char **)(op + 4);
			// Earlier output may replace this word; read it after each store.
			long const &friction_stride = *(long const *)(op + 16);
			s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
			*(float *)friction_result = result[0];
			*(float *)(friction_result + 4) = row[0].linear.m128_f32[3] * step->inverse_time;
			inverse_time_pointer = &step->inverse_time;
			friction_result += friction_stride;
			*(float *)friction_result = result[1];
			*(float *)(friction_result + 4) = row[1].linear.m128_f32[3] * *inverse_time_pointer;
			terms = (__m128 *)((s_havok_solver_linear_term *)terms)->offset(2);
			result += 2; op += 20; break;
		}
		case 8:
		{
			unsigned char *friction_result = *(unsigned char **)(op + 4);
			// Earlier output may replace this word; read it after each store.
			long const &friction_stride = *(long const *)(op + 16);
			s_havok_linear_jacobian_row *row = (s_havok_linear_jacobian_row *)terms;
			*(float *)friction_result = result[0];
			*(float *)(friction_result + 4) = row[0].linear.m128_f32[3] * step->inverse_time;
			inverse_time_pointer = &step->inverse_time;
			destination = 0;
			friction_result += friction_stride;
			*(float *)friction_result = result[1];
			*(float *)(friction_result + 4) = row[1].linear.m128_f32[3] * *inverse_time_pointer;

			friction_result += friction_stride;

			*(float *)friction_result = result[2];
			*(float *)(friction_result + 4) = terms[7].m128_f32[3] * *inverse_time_pointer;
			terms = (__m128 *)((s_havok_angular_term_cursor *)(terms + 6))->offset(1);

			result += 3; op += 24;
			break;
		}
		case 0: return 1;
		case 14: case 15: case 16: op += op[1]; break;
		}
	}
	next_output_header:
	;
	}
}
