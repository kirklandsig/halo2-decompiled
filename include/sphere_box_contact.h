/* Havok finds where a sphere meets a rounded box. In the box's frame the nearest point
   gives the normal outside the box. Inside, the nearest face gives the normal. */

#ifndef SPHERE_BOX_CONTACT_H
#define SPHERE_BOX_CONTACT_H

#include <xmmintrin.h>

#define k_havok_float_sign_mask 0x80000000
#define k_havok_float_magnitude_mask 0x7fffffff
#define k_havok_vector_xyz_mask 7

enum
{
	k_havok_box_axis_count = 3,
	k_havok_box_query_lanes = 4,
	k_havok_model_shape_size = 0xc
};

/* The query uses the body's three orthonormal axes and world position. */
struct c_query_transform
{
	__m128 axes[k_havok_box_axis_count];
	__m128 position;
};

/* The query stores the sphere centre in box coordinates here. */
struct c_query_point
{
	__m128 value;

	/* Subtract the translation, then project the world point onto the three box axes. */
	void inverse_transform(const c_query_transform *matrix, const __m128 *point);
};

/* The sphere shape supplies the radius. Its body supplies the centre. */
struct s_havok_sphere_radius_view
{
	char model_shape[k_havok_model_shape_size]; // c_model_shape includes the user value.
	float radius;
};

/* The box shape stores the half extents before rounding and the radius of the rounded edges. */
struct s_havok_rounded_box_geometry
{
	char model_shape[k_havok_model_shape_size]; // c_model_shape includes the user value.
	float radius;
	__m128 half_extents;
};

/* Each body's motion supplies its current transform. */
struct s_havok_sphere_box_placement
{
	char previous_and_current_positions[0x20]; // Two vectors before the transform. A placed query uses its bounds here.
	c_query_transform transform;
};

/* One side of the pair passed to the collision agent. */
struct s_havok_sphere_box_body
{
	void const *shape;
	long key; // Child key in the parent shape, -1 for a standalone shape.
	s_havok_sphere_box_placement const *motion;
};

/* Only the maximum gap between surfaces matters to this query. */
struct s_havok_sphere_box_input
{
	long dispatcher;
	long filter;
	float tolerance; // World units.
};

/* The collector receives a world point on the box and the outward normal. */
struct s_havok_sphere_box_contact
{
	__m128 point; // Fourth lane holds the signed gap. Negative means overlap.
	__m128 normal;
};

static __declspec(align(16)) const unsigned long g_havok_sign_mask[k_havok_box_query_lanes] =
{
	k_havok_float_sign_mask, k_havok_float_sign_mask,
	k_havok_float_sign_mask, k_havok_float_sign_mask
};

/* The same bits, for reversing a direction. Both constants are needed to match the original code. */
static __declspec(align(16)) const unsigned long g_havok_negate_mask[k_havok_box_query_lanes] =
{
	k_havok_float_sign_mask, k_havok_float_sign_mask,
	k_havok_float_sign_mask, k_havok_float_sign_mask
};

static __declspec(align(16)) const unsigned long g_havok_magnitude_mask[k_havok_box_query_lanes] =
{
	k_havok_float_magnitude_mask, k_havok_float_magnitude_mask,
	k_havok_float_magnitude_mask, k_havok_float_magnitude_mask
};

/* Rotate the box normal into world space without translating it. */
__forceinline __m128 havok_sphere_box_rotate_normal(c_query_transform const *transform, __m128 const &direction)
{
	__m128 z = _mm_mul_ps(transform->axes[2], _mm_shuffle_ps(direction, direction, 0xaa));
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(direction, direction, 0x55));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(direction, direction, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

/* Refine the reciprocal square root of the first lane once and copy it to all four lanes. */
__forceinline __m128 havok_sphere_box_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate),
		_mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, 0);
}

/* Copy the scalar to all four lanes. */
inline __m128 havok_sphere_box_broadcast_scalar(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

/* Test the centre against the box before rounding. Outside, subtract both radii from the
   distance to the nearest point. Return false and leave contact untouched if this gap exceeds
   the tolerance. Inside or on the box, always return a contact on the nearest rounded face. */
__forceinline bool havok_sphere_box_compute_contact(void const *sphere_body, void const *box_body,
	void const *query, s_havok_sphere_box_contact &contact)
{
	s_havok_sphere_box_body const *a = (s_havok_sphere_box_body const *)sphere_body;
	s_havok_sphere_box_body const *b = (s_havok_sphere_box_body const *)box_body;
	s_havok_sphere_box_input const *input = (s_havok_sphere_box_input const *)query;
	c_query_point local;
	__m128 magnitude;
	__m128 const *centre = &a->motion->transform.position;
	local.inverse_transform(&b->motion->transform, centre);
	s_havok_rounded_box_geometry const *box = (s_havok_rounded_box_geometry const *)b->shape;
	s_havok_sphere_radius_view const *sphere = (s_havok_sphere_radius_view const *)a->shape;
	magnitude = _mm_and_ps(local.value, *(__m128 const *)g_havok_magnitude_mask);
	__m128 const outside = _mm_sub_ps(_mm_min_ps(magnitude, box->half_extents), magnitude);
	float separation;
	if (_mm_movemask_ps(outside) & k_havok_vector_xyz_mask)
	{
		float const radius = box->radius + sphere->radius;
		__m128 const squares = _mm_mul_ps(outside, outside);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
		__m128 const inverse = havok_sphere_box_inverse_sqrt(length_squared);
		float length;
		_mm_store_ss(&length, _mm_mul_ss(length_squared, inverse));
		separation = length - radius;
		if (separation > input->tolerance)
		{
			return false;
		}
		// Restore the signs of the local coordinates to get the direction from the centre to the box.
		// Reverse it to point out of the box, then rotate it into world space.
		__m128 const sign = _mm_and_ps(local.value, *(__m128 const *)g_havok_sign_mask);
		__m128 const direction = _mm_xor_ps(_mm_mul_ps(inverse, outside), sign);
		contact.normal = havok_sphere_box_rotate_normal(&b->motion->transform,
			_mm_xor_ps(direction, *(__m128 const *)g_havok_negate_mask));
	}
	else
	{
		float const dx = magnitude.m128_f32[0] - box->half_extents.m128_f32[0];
		float const dy = magnitude.m128_f32[1] - box->half_extents.m128_f32[1];
		float const dz = magnitude.m128_f32[2] - box->half_extents.m128_f32[2];
		int axis;
		float depth;
		if (dx > dy)
		{
			if (dx > dz)
			{
				depth = dx;
				axis = 0;
				contact.normal = b->motion->transform.axes[0];
			}
			else
			{
				depth = dz;
				axis = 2;
				contact.normal = b->motion->transform.axes[2];
			}
		}
		else if (dy > dz)
		{
			depth = dy;
			axis = 1;
			contact.normal = b->motion->transform.axes[1];
		}
		else
		{
			depth = dz;
			axis = 2;
			contact.normal = b->motion->transform.axes[2];
		}
		if (local.value.m128_f32[axis] < 0.0f)
		{
			contact.normal = _mm_xor_ps(contact.normal, *(__m128 const *)g_havok_negate_mask);
		}
		separation = depth - box->radius - sphere->radius;
	}
	contact.point = _mm_add_ps(*centre,
		_mm_mul_ps(havok_sphere_box_broadcast_scalar(-separation - sphere->radius), contact.normal));
	contact.point.m128_f32[3] = separation;
	return true;
}

#endif
