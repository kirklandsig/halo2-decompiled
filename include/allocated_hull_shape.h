/* A heap-allocated collision hull owns its points and planes. It answers the same queries as
   a hull stored in a physics model (c_shape_array_members in convex_hull_shape.h). */

#ifndef ALLOCATED_HULL_SHAPE_H
#define ALLOCATED_HULL_SHAPE_H

#include "allocated_shape_queries.h"
#include "convex_hull_shape.h"
#include "havok_growable_array.h"
#include "layout_checks.h"

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_hull_block_lane_mask 3
#define k_hull_block_index_shift 2

enum
{
	k_hull_inline_block_count = 3,
	_havok_allocation_tag_array = 0x12,
	_havok_memory_tag_shape = 0x22,
	_havok_shape_kind_convex = 1,
	_havok_shape_kind_convex_hull = 8
};

/* The shapes below release their storage using the allocation size in the block header. */
void __cdecl havok_shape_block_free(void *block);

/* The two corners give the minimum and maximum coordinates of the hull points. */
struct s_havok_hull_bounds
{
	__m128 lower;
	__m128 upper;
};

/* The hull builds its centre and half extents from the two corners. */
struct s_havok_hull_bounds_vector
{
	__m128 value;

	void set_add(__m128 const &first, __m128 const &second)
	{
		value = _mm_add_ps(first, second);
	}

	void set_sub(__m128 const &first, __m128 const &second)
	{
		value = _mm_sub_ps(first, second);
	}

	void scale(float factor)
	{
		__m128 const single = _mm_set_ss(factor);
		value = _mm_mul_ps(_mm_shuffle_ps(single, single, 0), value);
	}
};

/* Each vector holds one coordinate for all four points in the block. */
struct s_havok_hull_point_block
{
	__m128 x;
	__m128 y;
	__m128 z;
};

/* The blocks of points, with room for three in the object itself. The top bit of the capacity says that the
   array does not own its storage. */
struct s_havok_hull_vertex_array
{
	s_havok_hull_point_block *data;
	long size; /* blocks of four points, including the last partial block */
	union
	{
		long capacity_and_flags;
		unsigned long capacity;
	};
	HAVOK_GROWABLE_ARRAY_OPERATIONS(s_havok_hull_point_block)
	s_havok_hull_point_block storage[k_hull_inline_block_count];

	s_havok_hull_vertex_array() : data(storage), size(0),
		capacity_and_flags(k_hull_inline_block_count | k_havok_array_unowned_flag) {}
	~s_havok_hull_vertex_array();

	void set_point(unsigned int vertex_index, float const *point)
	{
		data[vertex_index >> k_hull_block_index_shift].x.m128_f32[vertex_index & k_hull_block_lane_mask] =
			point[0];
		data[vertex_index >> k_hull_block_index_shift].y.m128_f32[vertex_index & k_hull_block_lane_mask] =
			point[1];
		data[vertex_index >> k_hull_block_index_shift].z.m128_f32[vertex_index & k_hull_block_lane_mask] =
			point[2];
	}
};

/* Planes borrowed from the description until the hull copies them. */
struct s_havok_hull_plane_view
{
	__m128 const *planes;
	long count;
};

/* The hull owns a copy of the planes. The capacity uses the same top bit as s_havok_hull_vertex_array. */
struct s_havok_hull_plane_array
{
	__m128 *data;
	long size;
	union
	{
		unsigned long capacity_and_flags;
		unsigned long capacity;
	};

	s_havok_hull_plane_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_hull_plane_array();

	/* If the planes do not fit, the new allocation holds exactly the source count. */
	__forceinline void assign(s_havok_hull_plane_view const &source)
	{
		long const &count = source.count;
		long capacity = capacity_and_flags & k_havok_array_capacity_mask;
		if (capacity < count)
		{
			if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
			{
				g_havok_block_allocator->release_block(
					data, capacity * sizeof(__m128), _havok_allocation_tag_array);
			}
			long const plane_count = count;
			data = (__m128 *)g_havok_block_allocator->allocate_block(
				plane_count * sizeof(__m128), _havok_allocation_tag_array);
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

/* Heap-allocated convex shapes share a rounding radius and queries for their vertices. */
class c_allocated_convex_shape : public c_shape_query_base
{
public:
	float radius;
	explicit c_allocated_convex_shape(s_havok_rounded_primitive_settings const &info)
		: c_shape_query_base(info), radius(info.radius) {}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _havok_shape_kind_convex; }

	/* Largest vertex projection along direction plus the rounding radius. */
	virtual float reach(__m128 const &direction) const;

	/* Pass a ray hit to the collector with the body it struck. */
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	/* The descriptor gives the vertex count and byte stride. get_vertices writes that many vectors
	   to out, puts the rounding radius in each fourth component and returns out. */
	virtual s_havok_hull_vertex_layout get_descriptor() const = 0;
	virtual __m128 *get_vertices(__m128 *out) const = 0;

	/* get_support finds the farthest vertex along direction. gather retrieves vertices by their
	   indices. Both encode each vertex's index in the low bits of its fourth component. */
	virtual void get_support(__m128 const *direction, __m128 *out) const = 0;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const = 0;
	virtual void get_first_vertex(s_havok_first_shape_vertex *out) const = 0;
	virtual long vertex_limit() const { return NONE; }
};

/* The hull keeps a local bounding box as well as its points and planes. */
struct c_shape_arrays : c_allocated_convex_shape
{
	typedef c_allocated_convex_shape c_havok_rounded_shape_base;
	REFERENCED_NEW_WITH_RELEASE(_havok_memory_tag_shape, void, havok_shape_block_free)
	s_havok_hull_bounds_vector half_extents;
	s_havok_hull_bounds_vector centre;
	s_havok_hull_vertex_array blocks;
	long point_count; /* excludes copies that fill the last block */
	s_havok_hull_plane_array planes;

	/* Copy the points and planes from s_havok_hull_creation_info in havok_convex_hull_construction.cpp.
	   The points are 16 bytes apart. */
	c_shape_arrays(void const *description);

	/* Read xyz at each byte stride and repeat the last vertex to fill the final block.
	   The bounds calculation reads the first point even when count is zero. */
	void havok_hull_set_vertices(float const *points, long stride_bytes, long count);
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _havok_shape_kind_convex_hull; }

	/* Enclose the transformed shape with the given extra tolerance. */
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const;

	/* Return true for an entry at or before the incoming hit fraction. A ray starting strictly
	   inside misses. A hit writes the entry normal, fraction and key NONE. */
	virtual c_havok_ray_test_result cast_ray(
		s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const;
	virtual s_havok_hull_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_havok_first_shape_vertex *out) const;
};

CHECK_OFFSET(c_shape_arrays, radius, 0xc);
CHECK_OFFSET(c_shape_arrays, blocks, 0x30);
CHECK_LAYOUT(offsetof(c_shape_arrays, blocks) + offsetof(s_havok_hull_vertex_array, storage) == 0x40);
CHECK_OFFSET(c_shape_arrays, point_count, 0xd0);
CHECK_OFFSET(c_shape_arrays, planes, 0xd4);
CHECK_SIZE(c_shape_arrays, 0xe0);

CHECK_SIZE(s_havok_hull_point_block, 48);

/* Both array destructors are defined inline. */
#include "../src/havok_hull_block_release.cpp"
#include "../src/havok_hull_plane_storage_release.cpp"

#endif
