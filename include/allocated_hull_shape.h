// Havok (third-party physics library): a convex hull shape made on the heap, with its own copies of the
// hull's points and planes. It has the layout of c_shape_array_members (convex_hull_shape.h) and answers its
// queries with that class's functions.
#ifndef ALLOCATED_HULL_SHAPE_H
#define ALLOCATED_HULL_SHAPE_H

#include "allocated_shape_queries.h"
#include "convex_hull_shape.h"
#include "havok_growable_array.h"

void __cdecl havok_shape_block_free(void *block);

// the lowest and the highest corner of the box around the points
struct s_havok_hull_bounds
{
	__m128 lower;
	__m128 upper;
};

struct s_havok_hull_bounds_vector
{
	__m128 value;

	void set_add(__m128 const &a, __m128 const &b)
	{
		value = _mm_add_ps(a, b);
	}

	void set_sub(__m128 const &a, __m128 const &b)
	{
		value = _mm_sub_ps(a, b);
	}

	void scale(float s)
	{
		__m128 const single = _mm_set_ss(s);
		value = _mm_mul_ps(_mm_shuffle_ps(single, single, 0), value);
	}
};

// four points: their x, their y and their z
struct s_havok_hull_point_block
{
	__m128 x;
	__m128 y;
	__m128 z;
};

// The blocks of points, with room for three in the object itself. The top bit of the capacity says that the
// array does not own its storage.
struct s_havok_hull_vertex_array
{
	s_havok_hull_point_block *data;
	long size;
	union { long capacity_and_flags; unsigned long capacity; };
	ELEMENTS_2D91D0_OPERATIONS(s_havok_hull_point_block)
	s_havok_hull_point_block storage[3];

	s_havok_hull_vertex_array() : data(storage), size(0), capacity_and_flags(3 | 0x80000000) {}
	~s_havok_hull_vertex_array();

	// stores the coordinates of point i in its block
	void set_point(unsigned int i, float const *point)
	{
		data[i >> 2].x.m128_f32[i & 3] = point[0];
		data[i >> 2].y.m128_f32[i & 3] = point[1];
		data[i >> 2].z.m128_f32[i & 3] = point[2];
	}
};

// planes given by their address and count
struct s_havok_hull_plane_view
{
	__m128 const *planes;
	long count;
};

// the hull's own planes; the top bit of the capacity is as in s_havok_hull_vertex_array
struct s_havok_hull_plane_array
{
	__m128 *data;
	long size;
	union { unsigned long capacity_and_flags; unsigned long capacity; };

	s_havok_hull_plane_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_hull_plane_array();

	// copies the planes, into new storage for exactly that many when there is not enough room
	__forceinline void assign(s_havok_hull_plane_view const &source)
	{
		long const &count = source.count;
		long capacity = capacity_and_flags & 0x7fffffff;
		if (capacity < count)
		{
			if ((capacity_and_flags & 0x80000000) == 0)
			{
				g_havok_block_allocator->release_block(data, capacity * sizeof(__m128), 0x12);
			}
			long const plane_count = count;
			data = (__m128 *)g_havok_block_allocator->allocate_block(plane_count * sizeof(__m128), 0x12);
			capacity_and_flags = count;
		}
		__m128 *const out = data;
		size = count;
		long const n = count;
		__m128 const *const in = source.planes;
		for (int i = 0; i < n; i++)
		{
			out[i] = in[i];
		}
	}
};

// The base of the convex shapes made on the heap: the radius around the shape and the queries for its
// vertices.
class c_allocated_convex_shape : public c_shape_query_base
{
public:
	float radius;
	explicit c_allocated_convex_shape(s_havok_rounded_primitive_settings const &info)
		: c_shape_query_base(info), radius(info.radius) {}

	virtual void *v3();
	virtual long shape_kind() const { return 1; }
	virtual float reach(__m128 const &direction) const;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;
	virtual s_havok_hull_vertex_layout get_descriptor() const = 0;
	virtual __m128 *get_vertices(__m128 *out) const = 0;
	virtual void get_support(__m128 const *direction, __m128 *out) const = 0;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const = 0;
	virtual void get_first_vertex(s_havok_first_shape_vertex *out) const = 0;
	virtual long vertex_limit() const { return -1; }
};

// The hull: the box around its points (centre and half extents), the points and the planes.
struct c_shape_arrays : c_allocated_convex_shape
{
	typedef c_allocated_convex_shape c_havok_rounded_shape_base;
	REFERENCED_NEW_WITH_RELEASE(0x22, void, havok_shape_block_free)
	s_havok_hull_bounds_vector half_extents;
	s_havok_hull_bounds_vector centre;
	s_havok_hull_vertex_array blocks;
	long point_count;
	s_havok_hull_plane_array planes;

	c_shape_arrays(void const *source);
	void havok_hull_set_vertices(float const *points, long stride, long count);
	virtual void *v3();
	virtual long shape_kind() const { return 8; }
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const;
	virtual s_havok_hull_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_havok_first_shape_vertex *out) const;
};

typedef char assert_allocated_hull_radius[(offsetof(c_shape_arrays, radius) == 0xc) ? 1 : -1];
typedef char assert_allocated_hull_blocks[(offsetof(c_shape_arrays, blocks) == 0x30) ? 1 : -1];
typedef char assert_allocated_hull_inline[(offsetof(c_shape_arrays, blocks) + offsetof(s_havok_hull_vertex_array, storage) == 0x40) ? 1 : -1];
typedef char assert_allocated_hull_count[(offsetof(c_shape_arrays, point_count) == 0xd0) ? 1 : -1];
typedef char assert_allocated_hull_planes[(offsetof(c_shape_arrays, planes) == 0xd4) ? 1 : -1];
typedef char assert_allocated_hull_size[(sizeof(c_shape_arrays) == 0xe0) ? 1 : -1];

typedef char assert_hull_block_stride[sizeof(s_havok_hull_point_block) == 48 ? 1 : -1];

// the inline destructors of the two arrays
#include "../src/havok_hull_block_release.cpp"
#include "../src/havok_hull_plane_storage_release.cpp"

#endif
