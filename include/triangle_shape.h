/* Triangles used for collision tests against physics models and shapes built during play. */

#ifndef TRIANGLE_SHAPE_H
#define TRIANGLE_SHAPE_H

#include "convex_shape_queries.h"
#include "layout_checks.h"

/* A model stores these corners in its tag. A separately allocated triangle uses the same layout. */
struct c_triangle_shape : c_convex_shape
{
	enum
	{
		k_triangle_corner_count = 3,
		k_havok_triangle_kind = 5
	};

	union
	{
		__m128 corners[k_triangle_corner_count];
		__m128 vertices[k_triangle_corner_count];
	};

	c_triangle_shape() {}
	c_triangle_shape(void *owner) : c_convex_shape(owner) {}

	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return k_havok_triangle_kind; }

	/* Enlarge the transformed bounds by the collision radius plus tolerance. */
	virtual void get_bounds(void const *transform, float tolerance, s_havok_convex_shape_bounds *out) const;

	/* Replace the hit only for a closer crossing. A ray ending on the plane misses. */
	virtual s_havok_convex_ray_result cast_ray(s_havok_convex_ray_input const *input,
		s_havok_convex_ray_output *output) const;

	/* Three local vertices, 16 bytes apart. get_vertices returns out with the radius in each w. */
	virtual s_havok_shape_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;

	/* Write the farthest corner along direction. The low half of its fourth word gives the byte offset. */
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual long vertex_count() const { return k_triangle_corner_count; }
};

CHECK_OFFSET(c_triangle_shape, corners, 0x10);
CHECK_SIZE(c_triangle_shape, 0x40);

#endif
