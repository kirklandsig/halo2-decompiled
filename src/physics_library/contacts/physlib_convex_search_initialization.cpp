// @flags /O2 /GL-
// The start of a search for the closest points of two convex shapes. It gives the search its first vertices, which
// physlib_convex_feature_search.cpp then replaces by better ones. The support vertex of a shape is the one that lies
// farthest along a direction.
// s_physlib_convex_search_state::start serves two shapes of any kind, and physlib_convex_start_triangle_search
// a shape and a triangle.

#include <xmmintrin.h>
#include "physlib_dot_products.h"
#include "physlib_collection_queries.h"
#include "physlib_query_transform.h"
#include "physlib_convex_search.h"
#include "physlib_shuffle_orders.h"
#include "physlib_shape_type_names.h"
#include "physlib_text_stream.h"

enum
{
	k_physlib_unused_vertex_id = 0xffff
};

// The mask flips the sign in all four lanes.
__declspec(align(16)) static const unsigned long direction_sign_mask[4] = {
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask,
	k_physlib_float_sign_bit_mask, k_physlib_float_sign_bit_mask
};

// This view of c_physlib_pair_support_shape in physlib_convex_pair.h has the slots for support queries to match
// the original's code. Only support, get_first_vertex and vertex_limit are called through it. The others hold the
// places of the functions that c_convex_shape in convex_shape_queries.h declares with their arguments.
#define c_physlib_pair_support_query_view c_physlib_pair_support_shape
class c_physlib_pair_support_query_view
{
public:
	virtual void destroy() {}
	virtual void copy_name() {}
	virtual void set_name() {}
	virtual void get_type_descriptor() {}
	virtual void add_referenced_object() {}
	virtual void shape_kind() {}
	virtual void get_bounds() {}
	virtual void reach() {}
	virtual void cast_ray() {}
	virtual void collect_hit() {}
	virtual void get_descriptor() {}
	virtual void get_vertices() {}
	virtual void support(__m128 const *direction, s_physlib_tagged_support_vertex *out) const {}
	virtual void gather() {}
	// Writes the shape's first vertex. For a box this is the positive corner.
	virtual void get_first_vertex(__m128 *out) const {}
	// Returns the maximum number of vertices the search can keep from this shape.
	// A sphere returns 1, a capsule 2 and a triangle 3. A return value of -1 means there is no limit.
	virtual signed char vertex_limit() const { return 0; }
};
#undef c_physlib_pair_support_query_view

// The triangle's three corners follow a 16-byte header.
struct s_physlib_pair_search_triangle
{
	char unknown0[0x10];
	__m128 corners[k_physlib_triangle_corner_count];
};

// A corner of the triangle in the frame of the first shape.
struct s_physlib_transformed_triangle_corner
{
	__m128 value;

	void set_transformed(c_query_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// Returns the cross product of the first three lanes.
inline __m128 physlib_convex_seed_cross3(__m128 const &a, __m128 const &b)
{
	return _mm_sub_ps(
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_yzx), _mm_shuffle_ps(b, b, k_shuffle_zxy)),
		_mm_mul_ps(_mm_shuffle_ps(a, a, k_shuffle_zxy), _mm_shuffle_ps(b, b, k_shuffle_yzx)));
}

// Starts the closest-point search with one support vertex from each shape.
// The first query follows the line between the shapes' first vertices. The second searches back
// from the second shape's first vertex toward the support point just found.
// @retail 0x2fefd0
void s_physlib_convex_search_state::start(c_physlib_pair_support_shape const *first, c_physlib_pair_support_shape const *second, c_query_transform const *transform)
{
	__m128 first_reference_vertex;
	first->get_first_vertex(&first_reference_vertex);
	__m128 second_reference_vertex;
	second->get_first_vertex(&second_reference_vertex);
	c_transformed_point second_reference_in_first;
	second_reference_in_first.transform(transform, &second_reference_vertex);
	__m128 direction = _mm_sub_ps(second_reference_in_first.value, first_reference_vertex);
	s_physlib_tagged_support_vertex first_vertex;
	first->support(&direction, &first_vertex);
	vertex_id_0 = first_vertex.vertex.id;
	direction = _mm_sub_ps(second_reference_in_first.value, first_vertex.point);
	s_physlib_turned_direction local_direction;
	local_direction.inverse_rotate(transform, &direction);
	local_direction.value = _mm_xor_ps(local_direction.value, *(__m128 const *)direction_sign_mask);
	s_physlib_tagged_support_vertex second_vertex;
	second->support(&local_direction.value, &second_vertex);
	vertex_id_1 = second_vertex.vertex.id;
	vertex_id_2 = k_physlib_unused_vertex_id;
	vertex_id_3 = k_physlib_unused_vertex_id;
	first_count = 1;
	second_count = 1;
	first_vertex_limit = first->vertex_limit();
	second_vertex_limit = second->vertex_limit();
}

// Starts the closest-point search with the triangle's corners and one support vertex from the first shape.
// The search turns the triangle normal toward that shape's first vertex and queries support along it.
// This gives the vertex farthest out on that side of the triangle, not the one nearest the triangle.
// start differs here. It queries the first shape along the direction toward the other shape.
// Corner IDs are byte offsets.
// @retail 0x2ff0c0
void s_physlib_convex_search_state::physlib_convex_start_triangle_search(c_physlib_pair_support_shape const *first, s_physlib_pair_search_triangle const *triangle, c_query_transform const *transform)
{
	vertex_id_1 = 0;
	vertex_id_2 = sizeof(__m128);
	vertex_id_3 = 2 * sizeof(__m128);
	s_physlib_transformed_triangle_corner corners[k_physlib_triangle_corner_count];
	__m128 const *corner = triangle->corners;
	s_physlib_transformed_triangle_corner *placed = corners;
	for (int count = k_physlib_triangle_corner_count; count != 0; count--)
	{
		placed->set_transformed(transform, corner);
		placed++;
		corner++;
	}
	__m128 const edge_01 = _mm_sub_ps(corners[1].value, corners[0].value);
	__m128 const edge_12 = _mm_sub_ps(corners[2].value, corners[1].value);
	__m128 normal = physlib_convex_seed_cross3(edge_01, edge_12);

	__m128 first_reference_vertex;
	first->get_first_vertex(&first_reference_vertex);
	__m128 const product = _mm_mul_ps(_mm_sub_ps(first_reference_vertex, corners[0].value), normal);
	// A negative dot product means that the normal points away from the first shape.
	// The sign test also reverses the normal for negative zero.
	if (_mm_movemask_ps(_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product))) & k_first_lane_sign_mask)
	{
		normal = _mm_xor_ps(normal, *(__m128 const *)direction_sign_mask);
	}
	s_physlib_tagged_support_vertex vertex;
	first->support(&normal, &vertex);
	vertex_id_0 = vertex.vertex.id;
	first_count = 1;
	second_count = k_physlib_triangle_corner_count;
	first_vertex_limit = first->vertex_limit();
	second_vertex_limit = k_physlib_triangle_corner_count;
}
