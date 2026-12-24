#ifndef HAVOK_MOTION_INTEGRATION_H
#define HAVOK_MOTION_INTEGRATION_H
// Havok (third-party physics library): a rigid motion's step: the velocities
// kept, the position moved by the linear velocity, the rotation turned by the
// angular velocity (the angle turned kept in the old position's last lane)
// and normalized, and the transform rebuilt from them. 0x319f70 is the step
// itself; the motions' other methods (0x31a0d0, 0x31a500, havok_mean_velocity_motion_advance) inline it.
#include "havok_motion_base.h"

// the factor that starts the angle's product: retail multiplies on the float
// unit and rounds once, at the store
#if GAME_BUILD
#define MOTION_UNROUNDED (double)
#else
#define MOTION_UNROUNDED
#endif

// the game's quaternion normalization (src/havok_quaternion_normalization.cpp)
struct s_havok_rotation_quaternion
{
	__m128 field_0;
	void havok_quaternion_normalize();
};

class c_havok_rotation_quaternion
{
public:
	__m128 vector;

	// this = a * b
	void havok_quaternion_multiply(c_havok_rotation_quaternion const &a, c_havok_rotation_quaternion const &b);
};

// a quaternion, and a vector it turns (src/havok_quaternion_rotation.cpp)
struct s_havok_quaternion
{
	__m128 v;
};

struct s_havok_quaternion_rotated_vector
{
	__m128 v;

	void havok_quaternion_rotate_vector(s_havok_quaternion const &rotation, s_havok_quaternion_rotated_vector const &vector);
};

// the first three lanes
#ifdef MOTION_STEP_LOCAL_MASK
static __declspec(align(16)) const unsigned long g_havok_motion_xyz_mask[4] = {0xffffffff, 0xffffffff, 0xffffffff, 0};
#else
extern __declspec(align(16)) const unsigned long g_havok_motion_xyz_mask[4];
#endif

// all four lanes set to one value
inline __m128 havok_motion_broadcast_scalar(float value)
{
	__m128 single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// a vector turned by a rotation matrix
inline __m128 havok_motion_rotate_vector(s_havok_motion_rotation_matrix const &rotation, __m128 const &vector)
{
	__m128 z = _mm_mul_ps(rotation.column[2], _mm_shuffle_ps(vector, vector, 0xaa));
	__m128 y = _mm_mul_ps(rotation.column[1], _mm_shuffle_ps(vector, vector, 0x55));
	__m128 x = _mm_mul_ps(rotation.column[0], _mm_shuffle_ps(vector, vector, 0));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// a vector worked on in place; its lanes are reached by reference
struct s_havok_motion_vector
{
	__m128 v;

	void set_mul(__m128 const &a, __m128 const &b) { v = _mm_mul_ps(a, b); }
	void add_mul(__m128 const &a, __m128 const &b) { v = _mm_add_ps(v, _mm_mul_ps(a, b)); }
	void set_and(__m128 const &mask) { v = _mm_and_ps(v, mask); }
	float &operator()(int i) { return v.m128_f32[i]; }
	float xyz_length() const
	{
		__m128 squares = _mm_mul_ps(v, v);
		__m128 sum = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
		float length;
		_mm_store_ss(&length, _mm_sqrt_ss(sum));
		return length;
	}
};

inline s_havok_motion_vector &havok_motion_as_vector(__m128 &v)
{
	return *(s_havok_motion_vector *)&v;
}

// the step's methods, for a class with the fields of 0x3114d0 and the
// velocities kept in saved_40 and saved_50: havok_motion_integrate_pose keeps the
// velocities, moves the position and turns and normalizes the rotation,
// rebuilding its matrix; havok_motion_step_with_matrix then takes the transform's position from
// the rotation matrix, havok_motion_step_with_quaternion from the quaternion
#define MOTION_STEP_319F70 \
	__forceinline void havok_motion_integrate_pose(float const *step) \
	{ \
		saved_40 = world_linear_velocity; \
		saved_50 = world_angular_velocity; \
		previous_centre_and_sweep = world_centre_and_fraction; \
		havok_motion_as_vector(world_centre_and_fraction).add_mul(havok_motion_broadcast_scalar(*step), world_linear_velocity); \
		havok_motion_as_vector(previous_centre_and_sweep)(3) = MOTION_UNROUNDED sweep_radius * *step * havok_motion_as_vector(world_angular_velocity).xyz_length(); \
		c_havok_rotation_quaternion spin; \
		havok_motion_as_vector(spin.vector).set_mul(havok_motion_broadcast_scalar(0.5f), world_angular_velocity); \
		spin.vector = _mm_and_ps(spin.vector, *(__m128 const *)g_havok_motion_xyz_mask); \
		c_havok_rotation_quaternion change; \
		change.havok_quaternion_multiply(spin, *(c_havok_rotation_quaternion const *)&rotation); \
		rotation = _mm_add_ps(rotation, _mm_mul_ps(havok_motion_broadcast_scalar(*step), change.vector)); \
		((s_havok_rotation_quaternion *)&rotation)->havok_quaternion_normalize(); \
		transform_rotation.havok_rotation_from_quaternion(&rotation); \
	} \
	__forceinline void havok_motion_step_with_matrix(float const *step) \
	{ \
		havok_motion_integrate_pose(step); \
		transform_translation = _mm_sub_ps(world_centre_and_fraction, havok_motion_rotate_vector(transform_rotation, local_centre_inverse_mass)); \
		havok_motion_as_vector(world_centre_and_fraction)(3) = 1.0f; \
	} \
	__forceinline void havok_motion_step_with_quaternion(float const *step) \
	{ \
		havok_motion_integrate_pose(step); \
		{ \
			s_havok_quaternion_rotated_vector centre; \
			centre.havok_quaternion_rotate_vector(*(s_havok_quaternion const *)&rotation, *(s_havok_quaternion_rotated_vector const *)&local_centre_inverse_mass); \
			transform_translation = _mm_sub_ps(world_centre_and_fraction, centre.v); \
		} \
		havok_motion_as_vector(world_centre_and_fraction)(3) = 1.0f; \
	}

#endif
