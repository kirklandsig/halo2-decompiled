#ifndef ALLOCATED_HULL_SHAPE_H
#define ALLOCATED_HULL_SHAPE_H

#include "allocated_shape_queries.h"
#include "convex_hull_shape.h"
#include "growable_array_2d91d0.h"

void __cdecl function_1c2560(void *block);

struct bounds_2fdaa0
{
	__m128 lower;
	__m128 upper;
};

struct vector_2fdaa0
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
struct block_2fdaa0
{
	__m128 x;
	__m128 y;
	__m128 z;
};

// the blocks, with room for three in the object itself
struct blocks_2fdaa0
{
	block_2fdaa0 *data;
	long size;
	union { long capacity_and_flags; unsigned long capacity; };
	ELEMENTS_2D91D0_OPERATIONS(block_2fdaa0)
	block_2fdaa0 storage[3];

	blocks_2fdaa0() : data(storage), size(0), capacity_and_flags(3 | 0x80000000) {}
	~blocks_2fdaa0();

	// point i's coordinates in its block (the index taken as unsigned)
	void set_point(unsigned int i, float const *point)
	{
		data[i >> 2].x.m128_f32[i & 3] = point[0];
		data[i >> 2].y.m128_f32[i & 3] = point[1];
		data[i >> 2].z.m128_f32[i & 3] = point[2];
	}
};

// planes given by their address and count
struct plane_list_2fdcf0
{
	__m128 const *planes;
	long count;
};

struct planes_2fdcf0
{
	__m128 *data;
	long size;
	union { unsigned long capacity_and_flags; unsigned long capacity; };

	planes_2fdcf0() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~planes_2fdcf0();

	// a copy of the planes, in storage of exactly that many when there is
	// not room
	__forceinline void assign(plane_list_2fdcf0 const &source)
	{
		long const &count = source.count;
		long capacity = capacity_and_flags & 0x7fffffff;
		if (capacity < count)
		{
			if ((capacity_and_flags & 0x80000000) == 0)
			{
				g_memory_2d88a0->release_block(data, capacity * sizeof(__m128), 0x12);
			}
			long const plane_count = count;
			data = (__m128 *)g_memory_2d88a0->allocate_block(plane_count * sizeof(__m128), 0x12);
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

// The allocated convex prefix adds the radius and the support-vertex slots.
class c_allocated_convex_shape : public c_shape_query_base
{
public:
	float radius;
	explicit c_allocated_convex_shape(radius_info_2de750 const &info)
		: c_shape_query_base(info), radius(info.radius) {}

	virtual void *v3();
	virtual long shape_kind() const { return 1; }
	virtual float reach(__m128 const &direction) const;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;
	virtual descriptor_2fd210 get_descriptor() const = 0;
	virtual __m128 *get_vertices(__m128 *out) const = 0;
	virtual void get_support(__m128 const *direction, __m128 *out) const = 0;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const = 0;
	virtual void get_first_vertex(s_2fd230 *out) const = 0;
	virtual long vertex_limit() const { return -1; }
};

struct c_shape_arrays : c_allocated_convex_shape
{
	typedef c_allocated_convex_shape radius_shape_2de750;
	REFERENCED_NEW_WITH_RELEASE(0x22, void, function_1c2560)
	vector_2fdaa0 half_extents;
	vector_2fdaa0 centre;
	blocks_2fdaa0 blocks;
	long point_count;
	planes_2fdcf0 planes;

	c_shape_arrays(void const *source);
	void function_2fdaa0(float const *points, long stride, long count);
	virtual void *v3();
	virtual long shape_kind() const { return 8; }
	virtual void get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const;
	virtual answer_2fbb70 cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *hit) const;
	virtual descriptor_2fd210 get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_2fd230 *out) const;
};

typedef char assert_allocated_hull_radius[(offsetof(c_shape_arrays, radius) == 0xc) ? 1 : -1];
typedef char assert_allocated_hull_blocks[(offsetof(c_shape_arrays, blocks) == 0x30) ? 1 : -1];
typedef char assert_allocated_hull_inline[(offsetof(c_shape_arrays, blocks) + offsetof(blocks_2fdaa0, storage) == 0x40) ? 1 : -1];
typedef char assert_allocated_hull_count[(offsetof(c_shape_arrays, point_count) == 0xd0) ? 1 : -1];
typedef char assert_allocated_hull_planes[(offsetof(c_shape_arrays, planes) == 0xd4) ? 1 : -1];
typedef char assert_allocated_hull_size[(sizeof(c_shape_arrays) == 0xe0) ? 1 : -1];

typedef char assert_hull_block_stride[sizeof(block_2fdaa0) == 48 ? 1 : -1];
#include "../src/unknown_316da0.cpp"
#include "../src/unknown_309960.cpp"

#endif
