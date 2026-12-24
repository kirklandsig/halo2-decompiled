#ifndef SPHERE_BOX_CONTACT_H
#define SPHERE_BOX_CONTACT_H
// Havok (third-party physics library): the contact between a sphere and a box. The sphere's centre is carried
// into the frame of the box. From outside, the contact lies on the line to the nearest point of the box, if
// it is within the tolerance. From inside, it lies along the axis whose face is nearest.
#include <xmmintrin.h>

static __declspec(align(16)) const unsigned long g_havok_sign_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};
// the same bits, for reversing a direction; two constants, to match the original's code
static __declspec(align(16)) const unsigned long g_havok_negate_mask[4] = {0x80000000, 0x80000000, 0x80000000, 0x80000000};
static __declspec(align(16)) const unsigned long g_havok_magnitude_mask[4] = {0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff};

// three axes and a position
struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// a point, and the function that takes it into the frame of a transform
struct c_query_point
{
	__m128 value;
	void inverse_transform(const c_query_transform *matrix, const __m128 *point);
};

struct s_havok_sphere_radius_view
{
	char unknown0[0xc];
	float radius;
};

// a box: its radius and its half extents
struct s_havok_rounded_box_geometry
{
	char unknown0[0xc];
	float radius;
	__m128 half_extents;
};

struct s_havok_sphere_box_placement
{
	char unknown0[0x20];
	c_query_transform transform;
};

struct s_havok_sphere_box_body
{
	void const *shape;
	long key;
	s_havok_sphere_box_placement const *motion;
};

struct s_havok_sphere_box_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// where two shapes touch: the point, with the separation in its fourth lane,
// and the normal
struct s_havok_sphere_box_contact
{
	__m128 point;
	__m128 normal;
};

// a direction turned by a transform
__forceinline __m128 havok_sphere_box_rotate_normal(c_query_transform const *transform, __m128 const &d)
{
	__m128 z = _mm_mul_ps(transform->axes[2], _mm_shuffle_ps(d, d, 0xaa));
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(d, d, 0x55));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(d, d, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// one over the square root of the first lane, refined by a Newton step, in all four lanes
__forceinline __m128 havok_sphere_box_inverse_sqrt(__m128 const &value)
{
	__m128 const estimate = _mm_rsqrt_ss(value);
	__m128 const product = _mm_mul_ss(_mm_mul_ss(value, estimate), estimate);
	__m128 const refined = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), estimate), _mm_sub_ss(_mm_set_ss(3.0f), product));
	return _mm_shuffle_ps(refined, refined, 0);
}

// a vector of four copies of a float
inline __m128 havok_sphere_box_broadcast_scalar(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

// Finds the point on rounded box b_ and the outward normal toward sphere a_ when its centre is
// outside the box. Only this case tests the separation against tolerance. Inside, the nearest face
// supplies the outward normal. Negative separation means overlap.
__forceinline bool havok_sphere_box_compute_contact(void const *a_, void const *b_, void const *input_, s_havok_sphere_box_contact &contact)
{
	s_havok_sphere_box_body const *a = (s_havok_sphere_box_body const *)a_;
	s_havok_sphere_box_body const *b = (s_havok_sphere_box_body const *)b_;
	s_havok_sphere_box_input const *input = (s_havok_sphere_box_input const *)input_;
	c_query_point local;
	__m128 magnitude;
	__m128 const *centre = &a->motion->transform.position;
	local.inverse_transform(&b->motion->transform, centre);
	s_havok_rounded_box_geometry const *box = (s_havok_rounded_box_geometry const *)b->shape;
	s_havok_sphere_radius_view const *sphere = (s_havok_sphere_radius_view const *)a->shape;
	magnitude = _mm_and_ps(local.value, *(__m128 const *)g_havok_magnitude_mask);
	__m128 const outside = _mm_sub_ps(_mm_min_ps(magnitude, box->half_extents), magnitude);
	float separation;
	if (_mm_movemask_ps(outside) & 7)
	{
		float const radius = box->radius + sphere->radius;
		__m128 const squares = _mm_mul_ps(outside, outside);
		__m128 const length_squared = _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares));
		__m128 const inverse = havok_sphere_box_inverse_sqrt(length_squared);
		float length;
		_mm_store_ss(&length, _mm_mul_ss(length_squared, inverse));
		separation = length - radius;
		if (separation > input->tolerance)
		{
			return false;
		}
		// The normal is the offset to the nearest point of the box, with the signs of the centre in the frame
		// of the box. It is reversed to point at the centre and turned out of that frame.
		__m128 const sign = _mm_and_ps(local.value, *(__m128 const *)g_havok_sign_mask);
		__m128 const direction = _mm_xor_ps(_mm_mul_ps(inverse, outside), sign);
		contact.normal = havok_sphere_box_rotate_normal(&b->motion->transform, _mm_xor_ps(direction, *(__m128 const *)g_havok_negate_mask));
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
	contact.point = _mm_add_ps(*centre, _mm_mul_ps(havok_sphere_box_broadcast_scalar(-separation - sphere->radius), contact.normal));
	contact.point.m128_f32[3] = separation;
	return true;
}

#endif
