#ifndef CONVEX_HULL_SHAPE_H
#define CONVEX_HULL_SHAPE_H

#include "convex_shape_queries.h"

struct ray_2fd5c0;
struct hit_2fd5c0;
struct descriptor_2fd210;
struct s_2fd230;
struct s_2fd230_source;

class answer_2fd5c0
{
public:
	answer_2fd5c0() {}
	answer_2fd5c0(bool value_) : value((char)value_) {}

	char value;
};

/* Placement reconstruction preserves the saved counts and capacities. */
struct s_shape_vertex_storage
{
	void *data;
	long count;
	dword capacity;
	s_shape_vertex_storage() {}
	s_shape_vertex_storage(void *storage) : data(storage) {}
};

struct s_shape_plane_storage
{
	void *data;
	long count;
	s_shape_plane_storage() {}
	s_shape_plane_storage(void *storage) : data(storage) {}
};

// Four vertices share a block of x, y and z coordinates. Up to three
// such blocks fit in the shape itself. The plane array follows the count.
struct c_shape_array_members : c_model_shape
{
	float radius;
	__m128 extent;
	__m128 center;
	s_shape_vertex_storage vertices;
	byte unknown3c[4];
	byte inline_vertices[0x90];
	union { long point_count; void *data; };
	s_shape_plane_storage planes;

	c_shape_array_members() {}
	c_shape_array_members(void *owner, void *first, void *second)
		: c_model_shape(owner), vertices(first), planes(second) {}

	virtual void *v3();
	virtual long shape_kind() const { return 8; }
	virtual void get_bounds(__m128 const *matrix, float tolerance, __m128 *output) const;
	virtual float reach(__m128 const *direction) const;
	virtual answer_2fd5c0 cast_ray(ray_2fd5c0 const *ray, hit_2fd5c0 *hit) const;
	virtual void collect_hit(void const *query, body_2df110 const *body, collector_2df110 *collector) const;
	virtual descriptor_2fd210 get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_2fd230 *out) const;
	virtual long vertex_count() const { return -1; }
};

typedef char assert_hull_extents[(offsetof(c_shape_array_members, extent) == 0x10) ? 1 : -1];
typedef char assert_hull_blocks[(offsetof(c_shape_array_members, vertices) == 0x30) ? 1 : -1];
typedef char assert_hull_inline[(offsetof(c_shape_array_members, inline_vertices) == 0x40) ? 1 : -1];
typedef char assert_hull_count[(offsetof(c_shape_array_members, point_count) == 0xd0) ? 1 : -1];
typedef char assert_hull_planes[(offsetof(c_shape_array_members, planes) == 0xd4) ? 1 : -1];
typedef char assert_hull_size[(sizeof(c_shape_array_members) == 0xe0) ? 1 : -1];

#endif
