// @flags /O2 /GL-
// The convex contact builder turns a separating plane and the closest features into a contact.
// It reverses the plane normal and keeps the signed distance.
#include "havok_convex_pair.h"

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

// Fills in the contact: the plane's normal reversed, its signed distance, a point in the first shape's frame and a
// weight. The weight is the first body's share of the world point.
// The point is the first shape's closest vertex, if its closest feature is a single vertex. Otherwise a single
// vertex of the second shape is projected along the reversed normal. If neither shape has one, the point is the
// closest one on the first edge.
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
		out->point = closest_point_on_first_edge;
		out->weight = 0.5f;
	}
}
