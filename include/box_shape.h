#ifndef BOX_SHAPE_H
#define BOX_SHAPE_H

#include "convex_shape_queries.h"

struct c_box_shape : c_convex_shape
{
	__m128 half_extents;

	c_box_shape(word references) : c_convex_shape(references) {}
	c_box_shape(void *owner) : c_convex_shape(owner) {}

	virtual void *v3();
	virtual long shape_kind() const { return 6; }
	virtual void get_bounds(void const *query, float tolerance, box_2fcba0 *out) const;
	virtual hit_2fcc80 cast_ray(ray_input_2fcc80 const *input, ray_output_2fcc80 *output) const;
	virtual descriptor_2fcb50 get_descriptor() const;
	virtual __m128 *get_vertices(__m128 *out) const;
	virtual void get_support(const __m128 *direction, __m128 *out) const;
	virtual void gather(const unsigned short *tags, int count, __m128 *out) const;
	virtual long vertex_count() const { return -1; }
};

typedef char assert_box_extents[(offsetof(c_box_shape, half_extents) == 0x10) ? 1 : -1];
typedef char assert_box_shape_size[(sizeof(c_box_shape) == 0x20) ? 1 : -1];

#endif
