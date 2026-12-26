// @flags /O2 /GL-
// The convex contact builder turns a separating plane and the closest features into a contact.
// It reverses the plane normal and keeps the signed distance.
#include <xmmintrin.h>

#define k_float_sign_bit_mask 0x80000000

static __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4] = {k_float_sign_bit_mask, k_float_sign_bit_mask, k_float_sign_bit_mask, k_float_sign_bit_mask};

struct s_havok_separating_plane
{
	__m128 normal;
	float distance()
	{
		return ((float *)&normal)[3];
	}
};

struct s_havok_convex_contact
{
	__m128 normal;
	__m128 point;
	float distance;
	float weight;
};

class c_havok_convex_contact_builder
{
public:
	long first_vertex_count;
	long second_vertex_count;
	char pad_8[0x18];
	__m128 first_point;
	char pad_30[0x70];
	__m128 second_origin;
	char pad_b0[0x80];
	__m128 third_point;

	void havok_convex_extract_contact(void *unused, s_havok_separating_plane *plane, s_havok_convex_contact *out) const;
};

// Return a point in the first shape's frame. A single vertex there takes priority.
// Otherwise project the second shape's vertex along the reversed normal, or use the
// closest point on the first edge. The weight is the first body's share of the world point.
// @retail 0x3032c0
void c_havok_convex_contact_builder::havok_convex_extract_contact(void *unused, s_havok_separating_plane *plane, s_havok_convex_contact *out) const
{
	out->distance = plane->distance();
	__m128 const normal = _mm_xor_ps(plane->normal, *(__m128 const *)g_havok_vector_sign_mask);
	out->normal = normal;
	if (first_vertex_count == 1)
	{
		out->point = first_point;
		out->weight = 1.0f;
	}
	else if (second_vertex_count == 1)
	{
		__m128 const distance_scalar = _mm_set_ss(plane->distance());
		out->point = _mm_add_ps(second_origin, _mm_mul_ps(_mm_shuffle_ps(distance_scalar, distance_scalar, 0), normal));
		out->weight = 0.0f;
	}
	else
	{
		out->point = third_point;
		out->weight = 0.5f;
	}
}
