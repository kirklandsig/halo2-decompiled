// @flags /O2 /GL-
// Ray casts use the planes of a convex hull. Vertex queries unpack the same hull's points
// from blocks of four into individual vectors.
#include "convex_hull_shape.h"

#define k_havok_hull_vertex_block_size 4

enum
{
	k_shuffle_yyyy = 0x55,
	k_shuffle_zzzz = 0xaa,
	k_shuffle_wwww = 0xff
};

struct s_havok_hull_ray
{
	__m128 from;
	__m128 to;
};

struct s_havok_hull_ray_hit
{
	__m128 normal;
	long key;
	float fraction;
};

struct s_havok_hull_vertex_group
{
	float x[k_havok_hull_vertex_block_size];
	float y[k_havok_hull_vertex_block_size];
	float z[k_havok_hull_vertex_block_size];
};

class c_havok_hull_geometry_view
{
public:
	char unknown0[0xc];
	float radius;
	char unknown10[0x20];
	s_havok_hull_vertex_group *vertex_blocks;
	char unknown34[0x9c];
	long vertex_count;
	__m128 *planes;
	long planes_used;

	c_havok_hull_ray_result havok_hull_cast_ray(s_havok_hull_ray const *ray, s_havok_hull_ray_hit *hit) const;
	__m128 *havok_hull_get_vertices(__m128 *out) const;
};

// The fourth component of the plane supplies the offset for the signed distance.
inline float havok_hull_plane_distance(__m128 const &plane, __m128 const &offset, __m128 const &point)
{
	__m128 const product = _mm_mul_ps(plane, point);
	float result;
	_mm_store_ss(&result, _mm_add_ps(
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_yyyy), product),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_zzzz), offset)));
	return result;
}

// The incoming hit fraction limits the segment. The last inward crossing gives the entry normal
// and fraction if it comes no later than the first exit. A ray starting strictly inside misses.
// @retail 0x2fd5c0
c_havok_hull_ray_result c_havok_hull_geometry_view::havok_hull_cast_ray(s_havok_hull_ray const *ray, s_havok_hull_ray_hit *hit) const
{
	float enter = -1.0f;
	float leave = hit->fraction;
	__m128 normal;
	for (int index = planes_used - 1; index >= 0; index--)
	{
		__m128 const plane = planes[index];
		__m128 const offset = _mm_shuffle_ps(plane, plane, k_shuffle_wwww);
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

inline void havok_hull_set_vertex(__m128 &vector, float x, float y, float z, float w)
{
	float *terms = (float *)&vector;
	terms[0] = x;
	terms[1] = y;
	terms[2] = z;
	terms[3] = w;
}

struct s_havok_expanded_hull_vertex
{
	__m128 value;

	void copy(__m128 const &vector)
	{
		value = vector;
	}
};

// Each output vector carries the hull radius in its fourth component. The last block may be partial.
// @retail 0x2fd730
__m128 *c_havok_hull_geometry_view::havok_hull_get_vertices(__m128 *out) const
{
	s_havok_hull_vertex_group const *block = vertex_blocks;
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

c_havok_hull_ray_result c_shape_array_members::cast_ray(s_havok_hull_ray const *ray, s_havok_hull_ray_hit *hit) const
{
	return ((c_havok_hull_geometry_view const *)this)->havok_hull_cast_ray(ray, hit);
}

__m128 *c_shape_array_members::get_vertices(__m128 *out) const
{
	return ((c_havok_hull_geometry_view const *)this)->havok_hull_get_vertices(out);
}
