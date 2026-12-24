// The triangle shape of Havok (third-party physics library).
#ifndef TRIANGLE_SHAPE_H
#define TRIANGLE_SHAPE_H

#include "convex_shape_queries.h"

// A triangle given by its three corners, which have two names here. The triangles of physics models
// (c_physics_model_triangle) derive from it, and those created at run time (c_havok_allocated_triangle)
// have the same layout and answer the same queries.
struct c_triangle_shape : c_convex_shape
{
	union { __m128 corners[3]; __m128 vertices[3]; };

	c_triangle_shape() {}
	c_triangle_shape(void *owner) : c_convex_shape(owner) {}

	// Returns the type descriptor of triangles, g_havok_triangle_type.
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
