/* Collision boxes and sets of spheres built from shape descriptions. They share layouts and
   queries with c_box_shape and c_sphere_set_shape in physics models. */

#ifndef ALLOCATED_PRIMITIVE_SHAPES_H
#define ALLOCATED_PRIMITIVE_SHAPES_H

#include "allocated_hull_shape.h"
#include "physlib_shape_type_names.h"
#include "box_shape.h"
#include "sphere_set_shape.h"
#include "layout_checks.h"

/* Description used to construct a c_physlib_allocated_sphere_set. Its constructor copies count spheres
   from points without checking the capacity. */
struct s_physlib_sphere_set_info : s_physlib_shape_description_header
{
	__m128 const *points;
	long count;
};

/* Up to eight spheres, each a center with the radius in the fourth component. */
class c_physlib_allocated_sphere_set : public c_shape_query_base
{
public:
	/* The constructor uses this alias. The class of the same name in physlib_shape_base.h is distinct. */
	typedef c_shape_query_base c_physlib_shape_base;
	PHYSLIB_REFERENCED_NEW(_physlib_memory_tag_shape)

	long count;
	__m128 points[k_physlib_multisphere_capacity];
	c_physlib_allocated_sphere_set(s_physlib_sphere_set_info const &info);

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_multisphere; }

	/* Enclose the transformed shape with the given extra tolerance. */
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const;

	/* Return whether the ray hits sooner than the fraction in the hit record. */
	virtual c_physlib_ray_test_result cast_ray(
		s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *out) const;

	/* Report only the nearest sphere entry before the collector's cutoff, with the sphere index,
	   the body and the surface normal in world space. */
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const;

	/* Return a vertex layout with the sphere count and byte stride. */
	virtual s_physlib_shape_vertex_layout get_descriptor() const;

	/* Return the address of the first sphere regardless of index. */
	virtual long *get_vertex_storage(long index);
};

/* A box around the origin. The fourth component of half_extents holds the smallest of the three. */
class c_physlib_allocated_box : public c_allocated_convex_shape
{
public:
	/* The constructor uses this alias. The class of the same name in physlib_shape_base.h is distinct. */
	typedef c_allocated_convex_shape c_physlib_rounded_shape_base;
	PHYSLIB_REFERENCED_NEW(_physlib_memory_tag_shape)

	__m128 half_extents; /* copied from info.first, with the minimum extent in w */
	c_physlib_allocated_box(s_physlib_rounded_primitive_settings const &info);

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_box; }

	/* Enclose the transformed shape with the given extra tolerance. */
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_shape_collection_bounds *out) const;

	/* Return true for an entry at or before the incoming hit fraction. A ray starting strictly
	   inside misses. The test uses the half extents without the rounding radius. */
	virtual c_physlib_ray_test_result cast_ray(
		s_physlib_shape_ray_input const *ray, s_physlib_collection_ray_hit *out) const;

	virtual s_physlib_hull_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual void gather(unsigned short const *indices, int count, __m128 *out) const;
	virtual void get_first_vertex(s_physlib_first_shape_vertex *out) const;
};

CHECK_LAYOUT(offsetof(c_physlib_allocated_sphere_set, count) == offsetof(c_sphere_set_shape, sphere_count));
CHECK_LAYOUT(offsetof(c_physlib_allocated_sphere_set, points) == offsetof(c_sphere_set_shape, spheres));
CHECK_SIZE(c_physlib_allocated_sphere_set, 0x90);
CHECK_LAYOUT(offsetof(c_physlib_allocated_box, half_extents) == offsetof(c_box_shape, half_extents));
CHECK_SIZE(c_physlib_allocated_box, 0x20);

#endif
