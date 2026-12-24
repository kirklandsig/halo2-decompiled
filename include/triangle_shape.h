#ifndef TRIANGLE_SHAPE_H
#define TRIANGLE_SHAPE_H

#include "convex_shape_queries.h"

// The tag triangle at 0x456048 and the allocated triangle at 0x455e78
// use the same three corners and query slots.
struct c_triangle_shape : c_convex_shape
{
	union { __m128 corners[3]; __m128 vertices[3]; };

	c_triangle_shape() {}
	c_triangle_shape(void *owner) : c_convex_shape(owner) {}

	virtual void *v3();
	virtual long shape_kind() const { return 5; }
	virtual void get_bounds(void const *transform, float tolerance, s_havok_convex_shape_bounds *out) const;
	virtual s_havok_convex_ray_result cast_ray(s_havok_convex_ray_input const *input, s_havok_convex_ray_output *output) const;
	virtual s_havok_shape_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(__m128 const *direction, __m128 *out) const;
	virtual long vertex_count() const { return 3; }
};

typedef char assert_triangle_corners[(offsetof(c_triangle_shape, corners) == 0x10) ? 1 : -1];
typedef char assert_triangle_shape_size[(sizeof(c_triangle_shape) == 0x40) ? 1 : -1];

#endif
