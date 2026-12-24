// Havok (third-party physics library): the sphere set and the box as shapes made on the heap. They have the
// layouts of c_sphere_set_shape and c_box_shape and answer their queries with the functions of those classes.
#ifndef ALLOCATED_PRIMITIVE_SHAPES_H
#define ALLOCATED_PRIMITIVE_SHAPES_H

#include "allocated_hull_shape.h"
#include "box_shape.h"
#include "sphere_set_shape.h"

// the description that a sphere set is made from
struct s_havok_sphere_set_info : s_havok_shape_description_header
{
	__m128 const *points;
	long count;
};

// Up to eight spheres, each a centre with the radius in the fourth component.
class c_havok_allocated_sphere_set : public c_shape_query_base
{
public:
	typedef c_shape_query_base c_havok_shape_base;
	REFERENCED_NEW_WITH_RELEASE(0x22, void, havok_shape_block_free)

	long count;
	__m128 points[8];
	c_havok_allocated_sphere_set(s_havok_sphere_set_info const &info);

	virtual void *v3();
	virtual long shape_kind() const { return 9; }
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *out) const;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;
	virtual s_havok_shape_vertex_layout get_descriptor() const;
	virtual long *get_vertex_storage(long index);
};

// A box around the origin. The fourth component of half_extents holds the smallest of the three.
class c_havok_allocated_box : public c_allocated_convex_shape
{
public:
	typedef c_allocated_convex_shape c_havok_rounded_shape_base;
	REFERENCED_NEW_WITH_RELEASE(0x22, void, havok_shape_block_free)

	__m128 half_extents;
	c_havok_allocated_box(s_havok_rounded_primitive_settings const &info);

	virtual void *v3();
	virtual long shape_kind() const { return 6; }
	virtual void get_bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *out) const;
	virtual s_havok_hull_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_havok_first_shape_vertex *out) const;
};

typedef char assert_allocated_sphere_count[offsetof(c_havok_allocated_sphere_set, count) == offsetof(c_sphere_set_shape, count) ? 1 : -1];
typedef char assert_allocated_sphere_data[offsetof(c_havok_allocated_sphere_set, points) == offsetof(c_sphere_set_shape, spheres) ? 1 : -1];
typedef char assert_allocated_sphere_size[sizeof(c_havok_allocated_sphere_set) == 0x90 ? 1 : -1];
typedef char assert_allocated_box_data[offsetof(c_havok_allocated_box, half_extents) == offsetof(c_box_shape, half_extents) ? 1 : -1];
typedef char assert_allocated_box_size[sizeof(c_havok_allocated_box) == 0x20 ? 1 : -1];

#endif
