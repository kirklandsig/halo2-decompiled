// The convex hull shape of the physics library: the points and planes of the hull, and the functions that
// answer queries about its bounds, its support points and the rays that hit it.

#ifndef CONVEX_HULL_SHAPE_H
#define CONVEX_HULL_SHAPE_H

#include "convex_shape_queries.h"

struct s_havok_hull_ray;
struct s_havok_hull_ray_hit;
struct s_havok_hull_vertex_layout;
struct s_havok_first_shape_vertex;
struct s_havok_hull_coordinate_rows;

// whether a ray hits the hull
class c_havok_hull_ray_result
{
public:
	c_havok_hull_ray_result() {}
	c_havok_hull_ray_result(bool value_) : value((char)value_) {}

	char value;
};

// The blocks of points. The constructor with a pointer leaves the count and the capacity as they are in
// memory, because the shapes of a physics model are constructed on top of their saved data.
struct s_shape_vertex_storage
{
	void *data;
	long count;
	dword capacity;
	s_shape_vertex_storage() {}
	s_shape_vertex_storage(void *storage) : data(storage) {}
};

// The planes of the hull; its constructors work in the same way.
struct s_shape_plane_storage
{
	void *data;
	long count;
	s_shape_plane_storage() {}
	s_shape_plane_storage(void *storage) : data(storage) {}
};

// The points lie in blocks of four: their x, their y and their z coordinates. inline_vertices has room for
// three blocks in the shape itself. extent is half the size of the box around the points, and center its
// middle.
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
	virtual c_havok_hull_ray_result cast_ray(s_havok_hull_ray const *ray, s_havok_hull_ray_hit *hit) const;
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const;
	virtual s_havok_hull_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_havok_first_shape_vertex *out) const;
	virtual long vertex_count() const { return -1; }
};

typedef char assert_hull_extents[(offsetof(c_shape_array_members, extent) == 0x10) ? 1 : -1];
typedef char assert_hull_blocks[(offsetof(c_shape_array_members, vertices) == 0x30) ? 1 : -1];
typedef char assert_hull_inline[(offsetof(c_shape_array_members, inline_vertices) == 0x40) ? 1 : -1];
typedef char assert_hull_count[(offsetof(c_shape_array_members, point_count) == 0xd0) ? 1 : -1];
typedef char assert_hull_planes[(offsetof(c_shape_array_members, planes) == 0xd4) ? 1 : -1];
typedef char assert_hull_size[(sizeof(c_shape_array_members) == 0xe0) ? 1 : -1];

#endif
