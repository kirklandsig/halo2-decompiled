// The box shape of Havok (third-party physics library): half extents around its center, and a radius that is
// added around it.
#ifndef BOX_SHAPE_H
#define BOX_SHAPE_H

#include "convex_shape_queries.h"

struct c_box_shape : c_convex_shape
{
	__m128 half_extents;

	c_box_shape(word references) : c_convex_shape(references) {}
	c_box_shape(void *owner) : c_convex_shape(owner) {}

	// returns the descriptor of the type, g_havok_box_shape_type
	virtual void *v3();
	virtual long shape_kind() const { return 6; }
	virtual void get_bounds(void const *query, float tolerance, s_havok_convex_shape_bounds *out) const;
	virtual s_havok_convex_ray_result cast_ray(s_havok_convex_ray_input const *input, s_havok_convex_ray_output *output) const;
	virtual s_havok_shape_vertex_layout get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(const __m128 *direction, __m128 *out) const;
	// Gets corners by their tags: bit 0 set means the low x, bit 1 the low y, bit 2 the low z.
	virtual void gather(const unsigned short *tags, int count, __m128 *out) const;
	virtual long vertex_count() const { return -1; }
};

typedef char assert_box_extents[(offsetof(c_box_shape, half_extents) == 0x10) ? 1 : -1];
typedef char assert_box_shape_size[(sizeof(c_box_shape) == 0x20) ? 1 : -1];

#endif
