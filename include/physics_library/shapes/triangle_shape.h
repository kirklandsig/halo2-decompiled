/* Triangles used for collision tests against physics models and shapes built during play. */

#ifndef TRIANGLE_SHAPE_H
#define TRIANGLE_SHAPE_H

#include "physlib_shape_type_names.h"
#include "convex_shape_queries.h"
#include "layout_checks.h"

/* A triangle by its three corners in local space. A model stores this record in its tag, and a separately
   allocated triangle uses the same layout. */
struct c_triangle_shape : c_convex_shape
{
	enum
	{
		k_triangle_corner_count = 3
	};

	__m128 corners[k_triangle_corner_count];

	c_triangle_shape() {}
	c_triangle_shape(void *owner) : c_convex_shape(owner) {}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_triangle; }

	/* Write the axis-aligned box around the transformed triangle.
	   Extend it on each side by the collision radius plus tolerance. */
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_convex_shape_bounds *out) const;

	/* Return true and replace the hit if the ray hits either face at a smaller fraction.
	   Ignore the collision radius. A ray leaving the plane can hit at fraction zero.
	   A ray ending on the plane misses. */
	virtual s_physlib_convex_ray_result cast_ray(s_physlib_convex_ray_input const *input,
		s_physlib_convex_ray_output *output) const;

	/* Describe three local vertices, 16 bytes apart, in storage supplied by the caller. */
	virtual s_physlib_shape_vertex_layout get_descriptor() const;
	/* Copy the three corners into out, put the collision radius in each w and return out. */
	virtual __m128 *get_vertices(__m128 *out) const;

	/* Write the farthest corner along direction. The low 16 bits of the fourth lane give its byte
	   offset from the first corner. Ties favor corner 1, then 2, then 0. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual long vertex_limit() const { return k_triangle_corner_count; }
};

CHECK_OFFSET(c_triangle_shape, corners, 0x10);
CHECK_SIZE(c_triangle_shape, 0x40);

#endif
