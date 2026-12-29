/* A heap-allocated collision hull owns its points and planes. It answers the same queries as
   a hull stored in a physics model (c_model_hull_shape in convex_hull_shape.h).
   Begin at c_shape_arrays, the hull itself. Its base, c_allocated_convex_shape, is also the base
   of the box in allocated_primitive_shapes.h. */

#ifndef ALLOCATED_HULL_SHAPE_H
#define ALLOCATED_HULL_SHAPE_H

#include "allocated_shape_queries.h"
#include "physlib_shape_type_names.h"
#include "convex_hull_shape.h"
#include "physlib_growable_array.h"
#include "layout_checks.h"

/* A hull stores its points in blocks of four. The low two bits of a point's index select its lane in a block and
   the bits above them the block. */
#define k_hull_block_lane_mask 3
#define k_hull_block_index_shift 2

enum
{
	_physlib_memory_tag_shape = 0x22
};

/* Frees a shape's storage if construction fails. The block header supplies the allocation size. */
void __cdecl physlib_shape_block_free(void *block);

/* The center or the half extents of the hull's bounding box. They are half the sum and half the
   difference of the box's lowest and highest corners. */
struct s_physlib_hull_bounds_vector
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
		/* Shuffle control 0 copies the low component to all four lanes. */
		value = _mm_mul_ps(_mm_shuffle_ps(single, single, 0), value);
	}
};

/* Each vector holds one coordinate for all four points in the block. */
struct s_physlib_hull_point_block
{
	__m128 x;
	__m128 y;
	__m128 z;
};

/* The blocks of points, with room for three in the object itself. The top bit of the capacity says that the
   array does not own its storage. */
struct s_physlib_hull_vertex_array
{
	s_physlib_hull_point_block *data;
	long size; /* blocks of four points, including the last partial block */
	long capacity_and_flags;
	PHYSLIB_GROWABLE_ARRAY_OPERATIONS(s_physlib_hull_point_block)
	s_physlib_hull_point_block storage[k_physlib_hull_inline_blocks];

	s_physlib_hull_vertex_array() : data(storage), size(0),
		capacity_and_flags(k_physlib_hull_inline_blocks | k_physlib_array_unowned_flag) {}
	~s_physlib_hull_vertex_array();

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
struct s_physlib_hull_plane_view
{
	__m128 const *planes;
	long count;
};

/* The hull owns a copy of the planes. The capacity uses the same top bit as s_physlib_hull_vertex_array. */
struct s_physlib_hull_plane_array
{
	__m128 *data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_hull_plane_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_hull_plane_array();

	/* Copies the source planes into the hull's array. If they do not fit, the new allocation
	   holds exactly the source count. */
	__forceinline void assign(s_physlib_hull_plane_view const &source)
	{
		long const &count = source.count;
		long capacity = capacity_and_flags & k_physlib_array_capacity_mask;
		if (capacity < count)
		{
			if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
			{
				g_physlib_block_allocator->release_block(
					data, capacity * sizeof(__m128), k_physlib_array_block_tag);
			}
			long const plane_count = count;
			data = (__m128 *)g_physlib_block_allocator->allocate_block(
				plane_count * sizeof(__m128), k_physlib_array_block_tag);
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

/* Heap-allocated convex shapes share a rounding radius and queries for their vertices.
   The radius is a distance that reach and get_bounds add beyond the vertices. The ray casts of
   the hull and the box ignore it. */
class c_allocated_convex_shape : public c_shape_query_base
{
public:
	float radius;
	explicit c_allocated_convex_shape(s_physlib_rounded_primitive_settings const &info)
		: c_shape_query_base(info), radius(info.radius) {}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_convex; }

	/* Returns the largest vertex projection along direction plus the rounding radius. */
	virtual float reach(__m128 const &direction) const;

	/* Casts the ray up to the collector's current fraction. A hit gives the collector the body,
	   its shape key, the hit fraction and the normal in world space. */
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	/* The descriptor gives the vertex count and byte stride. get_vertices writes that many vectors
	   to out, puts the rounding radius in each fourth component and returns out. */
	virtual s_physlib_hull_vertex_layout get_descriptor() const = 0;
	virtual __m128 *get_vertices(__m128 *out) const = 0;

	/* get_support finds the farthest vertex along direction. gather retrieves vertices by their
	   indices. Both encode each vertex's index in the low bits of its fourth component. */
	virtual void get_support(__m128 const *direction, __m128 *out) const = 0;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const = 0;
	virtual void get_first_vertex(s_physlib_first_shape_vertex *out) const = 0;
	/* NONE means that this shape sets no limit of its own on the vertices in the convex search. */
	virtual long vertex_limit() const { return NONE; }
};

/* The heap-allocated convex hull. It owns the arrays of its points and planes and keeps a local bounding box. */
struct c_shape_arrays : c_allocated_convex_shape
{
	/* The constructor uses this alias. The class of the same name in physlib_shape_base.h is distinct. */
	typedef c_allocated_convex_shape c_physlib_rounded_shape_base;
	PHYSLIB_REFERENCED_NEW(_physlib_memory_tag_shape)
	s_physlib_hull_bounds_vector half_extents;
	s_physlib_hull_bounds_vector centre;
	s_physlib_hull_vertex_array blocks;
	long point_count; /* excludes copies that fill the last block */
	s_physlib_hull_plane_array planes;

	/* Copies the points and planes from s_physlib_hull_creation_info in physlib_convex_hull_construction.cpp.
	   The points are 16 bytes apart. */
	c_shape_arrays(void const *description);

	/* Packs the points into blocks and computes the bounding box. Reads xyz at each byte stride and repeats
	   the last vertex to fill the final block. The box reads the first point even when count is zero. */
	void physlib_hull_set_vertices(float const *points, long stride_bytes, long count);
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_convex_hull; }

	/* Writes the box that encloses the transformed hull with its radius and the given extra tolerance. */
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const;

	/* Tells whether the ray enters the hull at or before the incoming hit fraction. A ray starting strictly
	   inside misses. A hit writes the entry normal, fraction and key NONE. */
	virtual c_physlib_ray_test_result cast_ray(
		s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *hit) const;
	virtual s_physlib_hull_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_physlib_first_shape_vertex *out) const;
};

CHECK_OFFSET(c_shape_arrays, radius, 0xc);
CHECK_OFFSET(c_shape_arrays, blocks, 0x30);
CHECK_LAYOUT(offsetof(c_shape_arrays, blocks) + offsetof(s_physlib_hull_vertex_array, storage) == 0x40);
CHECK_OFFSET(c_shape_arrays, point_count, 0xd0);
CHECK_OFFSET(c_shape_arrays, planes, 0xd4);
CHECK_SIZE(c_shape_arrays, 0xe0);

CHECK_SIZE(s_physlib_hull_point_block, 48);

/* Both array destructors are defined inline. */
#include "physlib_hull_block_release.cpp"
#include "physlib_hull_plane_storage_release.cpp"

#endif
