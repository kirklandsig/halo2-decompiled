/* Finds where a sphere meets a rounded box: a box whose faces, edges and corners are moved out by a
   radius. Start at havok_sphere_box_compute_contact. It works in the box's frame. For a centre outside
   the box the nearest point of the box gives the normal, for one inside the nearest face does.
   The masks at the top pick the sign or the magnitude of a float and the x, y and z lanes of a vector.
   Many other Havok files include this header only for them. */

#ifndef SPHERE_BOX_CONTACT_H
#define SPHERE_BOX_CONTACT_H

#include "havok_query_transform.h"

#include <xmmintrin.h>

#define k_havok_float_sign_mask 0x80000000
#define k_havok_float_magnitude_mask 0x7fffffff
#define k_havok_vector_xyz_mask 7

enum
{
	k_havok_box_query_lanes = 4,
	k_havok_model_shape_size = 0xc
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

/* One side of the pair passed to the collision agent. */
struct s_havok_sphere_box_body
{
	void const *shape;
	long key; // Child key in the parent shape, -1 for a standalone shape.
	s_havok_query_placement const *motion;
};

/* The settings of a query. This one reads only the tolerance, the largest gap that still counts as contact. */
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

/* Rotate the box normal into world space without translating it. Each shuffle copies one component of
   direction to all four lanes. */
__forceinline __m128 havok_sphere_box_rotate_normal(c_query_transform const *transform, __m128 const &direction)
{
	__m128 z = _mm_mul_ps(transform->axes[2], _mm_shuffle_ps(direction, direction, _MM_SHUFFLE(2, 2, 2, 2)));
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(direction, direction, _MM_SHUFFLE(1, 1, 1, 1)));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(direction, direction, _MM_SHUFFLE(0, 0, 0, 0)));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

/* Return one over the square root of value's first lane in all four lanes. One Newton step refines the
   processor's estimate. */
__forceinline __m128 havok_sphere_box_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate),
		_mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, _MM_SHUFFLE(0, 0, 0, 0));
}

/* Copy the scalar to all four lanes. */
inline __m128 havok_sphere_box_broadcast_scalar(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, _MM_SHUFFLE(0, 0, 0, 0));
}

/* Write the contact of the sphere and the rounded box and return true, or return false and leave
   contact untouched if the gap between their surfaces exceeds the tolerance. Each body is an
   s_havok_sphere_box_body and query an s_havok_sphere_box_input.
   The centre is tested against the box before rounding. Outside, the gap is the distance to the
   nearest point less both radii. Inside or on the box there is always a contact, on the nearest
   rounded face. */
__forceinline bool havok_sphere_box_compute_contact(void const *sphere_body, void const *box_body,
	void const *query, s_havok_sphere_box_contact &contact)
{
	s_havok_sphere_box_body const *sphere_instance = (s_havok_sphere_box_body const *)sphere_body;
	s_havok_sphere_box_body const *box_instance = (s_havok_sphere_box_body const *)box_body;
	s_havok_sphere_box_input const *input = (s_havok_sphere_box_input const *)query;
	c_query_point local;
	__m128 magnitude;
	__m128 const *centre = &sphere_instance->motion->transform.position;
	local.inverse_transform(&box_instance->motion->transform, centre);
	s_havok_rounded_box_geometry const *box = (s_havok_rounded_box_geometry const *)box_instance->shape;
	s_havok_sphere_radius_view const *sphere = (s_havok_sphere_radius_view const *)sphere_instance->shape;
	magnitude = _mm_and_ps(local.value, *(__m128 const *)g_havok_magnitude_mask);
	__m128 const outside = _mm_sub_ps(_mm_min_ps(magnitude, box->half_extents), magnitude);
	float separation;
	if (_mm_movemask_ps(outside) & k_havok_vector_xyz_mask)
	{
		float const radius = box->radius + sphere->radius;
		__m128 const squares = _mm_mul_ps(outside, outside);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, _MM_SHUFFLE(2, 2, 2, 2)),
			_mm_add_ss(_mm_shuffle_ps(squares, squares, _MM_SHUFFLE(1, 1, 1, 1)), squares));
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
		contact.normal = havok_sphere_box_rotate_normal(&box_instance->motion->transform,
			_mm_xor_ps(direction, *(__m128 const *)g_havok_negate_mask));
	}
	else
	{
		// Inside the box all three distances are nonpositive. The largest picks the nearest face.
		float const dx = magnitude.m128_f32[0] - box->half_extents.m128_f32[0];
		float const dy = magnitude.m128_f32[1] - box->half_extents.m128_f32[1];
		float const dz = magnitude.m128_f32[2] - box->half_extents.m128_f32[2];
		int axis;
		float signed_face_distance;
		if (dx > dy)
		{
			if (dx > dz)
			{
				signed_face_distance = dx;
				axis = 0;
				contact.normal = box_instance->motion->transform.axes[0];
			}
			else
			{
				signed_face_distance = dz;
				axis = 2;
				contact.normal = box_instance->motion->transform.axes[2];
			}
		}
		else if (dy > dz)
		{
			signed_face_distance = dy;
			axis = 1;
			contact.normal = box_instance->motion->transform.axes[1];
		}
		else
		{
			signed_face_distance = dz;
			axis = 2;
			contact.normal = box_instance->motion->transform.axes[2];
		}
		if (local.value.m128_f32[axis] < 0.0f)
		{
			contact.normal = _mm_xor_ps(contact.normal, *(__m128 const *)g_havok_negate_mask);
		}
		separation = signed_face_distance - box->radius - sphere->radius;
	}
	contact.point = _mm_add_ps(*centre,
		_mm_mul_ps(havok_sphere_box_broadcast_scalar(-separation - sphere->radius), contact.normal));
	contact.point.m128_f32[3] = separation;
	return true;
}

#endif
