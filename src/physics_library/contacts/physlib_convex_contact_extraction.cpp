// @flags /O2 /GL-
// The convex contact builder turns a separating plane and the closest vertices, edges or faces into a contact.
// It reverses the plane normal and keeps the signed distance.
#include "physlib_convex_pair.h"
#include "physlib_collection_queries.h"

static __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4] =
{
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask
};

struct s_physlib_separating_plane
{
	__m128 normal; // The search packs the signed distance after x, y and z.
	float distance()
	{
		return normal.m128_f32[3];
	}
};

// Fills in the contact: the plane's normal reversed, its signed distance, a point in the first shape's frame and a
// weight. For saved contacts, physlib_contact_manifold_refresh blends both surface points into one world point.
// The weight is the first body's share of it: 1 takes the first body's point, 0 the second body's.
// The point is the first shape's closest vertex, if its closest feature is a single vertex. Otherwise a single
// vertex of the second shape is projected along the reversed normal. If neither shape has one, the point is the
// closest one on the first edge.
// @retail 0x3032c0
void c_physlib_convex_contact_builder::physlib_convex_extract_contact(void *unused, s_physlib_separating_plane *plane, s_physlib_convex_contact *out) const
{
	out->distance = plane->distance();
	__m128 const normal = _mm_xor_ps(plane->normal, *(__m128 const *)g_physlib_vector_sign_mask);
	out->normal = normal;
	if (first_vertex_count == 1)
	{
		out->point = first_point;
		out->weight = 1.0f;
	}
	else if (second_vertex_count == 1)
	{
		__m128 const distance_scalar = _mm_set_ss(plane->distance());
		out->point = _mm_add_ps(second_vertex_in_first_frame,
			_mm_mul_ps(_mm_shuffle_ps(distance_scalar, distance_scalar, k_pair_shuffle_splat_x), normal));
		out->weight = 0.0f;
	}
	else
	{
		out->point = closest_point_on_first_edge;
		out->weight = 0.5f;
	}
}
