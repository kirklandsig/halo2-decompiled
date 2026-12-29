// @flags /O2 /GL-
// Two queries on a convex hull. havok_hull_cast_ray finds where a ray enters it, from the planes of its faces.
// havok_hull_get_vertices unpacks its points from blocks of four into individual vectors.
// The methods of c_model_hull_shape at the end call the two.
#include "havok_matrix_compare.h"
#include "convex_hull_shape.h"
#include "havok_shape_collection.h"
#include "havok_hull_vertex_queries.h"

// A ray from one point to another, in the hull's coordinates.
struct s_havok_hull_ray
{
	__m128 from;
	__m128 to;
};

// Four vertices, with their x, y and z in separate rows.
struct s_havok_hull_vertex_group
{
	float x[k_havok_hull_vertex_block_size];
	float y[k_havok_hull_vertex_block_size];
	float z[k_havok_hull_vertex_block_size];
};

// This view of c_model_hull_shape in convex_hull_shape.h gives the blocks and the planes their types.
class c_havok_hull_geometry_view
{
public:
	char shape_header[0xc];
	float radius;
	char box_half_extents_and_centre[0x20];
	s_havok_hull_vertex_group *vertex_blocks;
	char block_count_and_inline_vertices[0x9c];
	long vertex_count;
	__m128 *planes;
	long planes_used;

	c_havok_hull_ray_result havok_hull_cast_ray(s_havok_hull_ray const *ray, s_havok_collection_ray_hit *hit) const;
	__m128 *havok_hull_get_vertices(__m128 *out) const;
};

// Return the signed distance to the plane. A positive value puts the point outside the hull.
// The caller copies the plane's fourth component into offset.
inline float havok_hull_plane_distance(__m128 const &plane, __m128 const &offset, __m128 const &point)
{
	__m128 const product = _mm_mul_ps(plane, point);
	float result;
	_mm_store_ss(&result, _mm_add_ps(
		_mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_y), product),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_havok_splat_z), offset)));
	return result;
}

// Tests whether the ray enters the hull at or before the incoming hit fraction.
// A hit writes the entry normal and fraction and sets the shape key to NONE.
// The last inward crossing must come no later than the first exit. A ray starting strictly inside misses.
// @retail 0x2fd5c0
c_havok_hull_ray_result c_havok_hull_geometry_view::havok_hull_cast_ray(s_havok_hull_ray const *ray, s_havok_collection_ray_hit *hit) const
{
	float enter = -1.0f;
	float leave = hit->fraction;
	__m128 normal;
	for (int index = planes_used - 1; index >= 0; index--)
	{
		__m128 const plane = planes[index];
		__m128 const offset = _mm_shuffle_ps(plane, plane, k_havok_splat_w);
		float const from_distance = havok_hull_plane_distance(plane, offset, ray->from);
		float const to_distance = havok_hull_plane_distance(plane, offset, ray->to);
		if (from_distance >= 0.0f)
		{
			if (to_distance >= 0.0f)
			{
				return false;
			}
			float const fraction = from_distance / (from_distance - to_distance);
			// The planes run backwards, so equal entry fractions favor the lower plane index.
			if (enter <= fraction)
			{
				enter = fraction;
				normal = plane;
			}
		}
		else
		{
			if (!(to_distance >= 0.0f))
			{
				continue;
			}
			float const fraction = from_distance / (from_distance - to_distance);
			if (!(leave < fraction))
			{
				leave = fraction;
			}
		}
		if (leave < enter)
		{
			return false;
		}
	}
	if (enter < 0.0f)
	{
		return false;
	}
	hit->normal = normal;
	hit->fraction = enter;
	hit->key = NONE;
	return true;
}

// Packs one vertex and its hull radius into a vector.
inline void havok_hull_set_vertex(__m128 &vector, float x, float y, float z, float w)
{
	// The vector is filled one float at a time.
	vector.m128_f32[0] = x;
	vector.m128_f32[1] = y;
	vector.m128_f32[2] = z;
	vector.m128_f32[3] = w;
}

struct s_havok_expanded_hull_vertex
{
	__m128 value;

	void copy(__m128 const &vector)
	{
		value = vector;
	}
};

// Unpacks vertex_count vertices into the caller's buffer and returns that buffer.
// Each output vector carries the hull radius in its fourth component. The last block may be partial.
// @retail 0x2fd730
__m128 *c_havok_hull_geometry_view::havok_hull_get_vertices(__m128 *out) const
{
	s_havok_hull_vertex_group const *block = vertex_blocks;
	// Each copy writes one vector in the caller's array.
	s_havok_expanded_hull_vertex *next = (s_havok_expanded_hull_vertex *)out;
	__m128 vertex;
	int remaining_minus_one = vertex_count - 1;
	for (; remaining_minus_one >= k_havok_hull_vertex_block_size - 1; remaining_minus_one -= k_havok_hull_vertex_block_size)
	{
		havok_hull_set_vertex(vertex, block->x[0], block->y[0], block->z[0], radius);
		(next++)->copy(vertex);
		havok_hull_set_vertex(vertex, block->x[1], block->y[1], block->z[1], radius);
		(next++)->copy(vertex);
		havok_hull_set_vertex(vertex, block->x[2], block->y[2], block->z[2], radius);
		(next++)->copy(vertex);
		havok_hull_set_vertex(vertex, block->x[3], block->y[3], block->z[3], radius);
		(next++)->copy(vertex);
		block++;
	}
	if (remaining_minus_one >= 0)
	{
		havok_hull_set_vertex(vertex, block->x[0], block->y[0], block->z[0], radius);
		(next++)->copy(vertex);
	}
	if (remaining_minus_one >= 1)
	{
		havok_hull_set_vertex(vertex, block->x[1], block->y[1], block->z[1], radius);
		(next++)->copy(vertex);
	}
	if (remaining_minus_one >= 2)
	{
		havok_hull_set_vertex(vertex, block->x[2], block->y[2], block->z[2], radius);
		next->copy(vertex);
	}
	return out;
}

// Returns true if the ray enters the hull at or before the incoming hit fraction.
c_havok_hull_ray_result c_model_hull_shape::cast_ray(s_havok_hull_ray const *ray, s_havok_collection_ray_hit *hit) const
{
	return ((c_havok_hull_geometry_view const *)this)->havok_hull_cast_ray(ray, hit);
}

// Unpacks the hull's vertices into the supplied buffer and returns that buffer.
__m128 *c_model_hull_shape::get_vertices(__m128 *out) const
{
	return ((c_havok_hull_geometry_view const *)this)->havok_hull_get_vertices(out);
}
