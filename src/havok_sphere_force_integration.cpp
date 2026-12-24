// @flags /O2 /GL-
#include "sphere_motion.h"
// Havok (third-party physics library): a push at a point; accumulating a vector and setting
// its w to one; and a step of a body's velocities: the accumulated push and
// turn applied and cleared, gravity added, then both velocities damped.
#include <xmmintrin.h>

// a vector of four copies of a float
inline __m128 havok_sphere_step_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

inline float havok_sphere_damping_maximum(float a, float b)
{
	return a > b ? a : b;
}

// the cross product of two vectors
inline __m128 havok_sphere_force_cross(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xc9), _mm_shuffle_ps(b, b, 0xd2)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, 0xd2), _mm_shuffle_ps(b, b, 0xc9)));
}

// a push at a point: the push, and the turn it gives about the position
// @retail 0x319c20
void c_havok_sphere_motion::push_at(const __m128 &force, const __m128 &point)
{
	push = _mm_add_ps(push, force);
	__m128 const &here = position;
	add(havok_sphere_force_cross(_mm_sub_ps(point, here), force));
}
// @retail 0x319ca0
void c_havok_sphere_motion::add_torque(const __m128 &vector)
{
	sum = _mm_add_ps(sum, vector);
	sum.components[3] = 1.0f;
}

// @retail 0x319cd0
void c_havok_sphere_motion::apply_accumulated(float const *step, __m128 const *gravity)
{
	float const t = *step;
	linear_velocity.add_product(havok_sphere_step_splat(t * inverse_mass), push);
	linear_velocity.add_product(havok_sphere_step_splat(t), *gravity);
	linear_velocity.scale(havok_sphere_step_splat(havok_sphere_damping_maximum(0.0f, 1.0f - t * linear_damping)));
	push = _mm_setzero_ps();
	angular_velocity.add_product(havok_sphere_step_splat(t * inverse_inertia), sum);
	sum = _mm_setzero_ps();
	angular_velocity.scale(havok_sphere_step_splat(havok_sphere_damping_maximum(0.0f, 1.0f - t * angular_damping)));
}

// A point force adds its torque directly, using the same operation as slot 28.
inline void c_havok_sphere_motion::add(__m128 const &vector)
{
	c_havok_sphere_motion::add_torque(vector);
}

void c_havok_sphere_motion::add_force(__m128 const &vector)
{
	((c_motion_solver_view *)this)->add(vector);
}

void *c_havok_sphere_motion::write_state(s_havok_motion_step const *step, __m128 const *gravity, s_havok_motion_output *out)
{
	return ((c_motion_solver_view *)this)->write_state(step, gravity, out);
}
