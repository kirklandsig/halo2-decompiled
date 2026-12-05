#ifndef SPHERE_SET_SHAPE_H
#define SPHERE_SET_SHAPE_H

#include "convex_shape_queries.h"

struct transform_2fc890;
struct bounds_2fc890;
struct body_2fc980;
class collector_2fc980;

struct answer_2fc670
{
	char value;

	answer_2fc670(bool value_) : value((char)value_) {}
};

// Each entry holds a centre and a radius in its fourth component.
struct c_sphere_set_shape : c_model_shape
{
	union { long count; long field_c; };
	__m128 spheres[8];

	c_sphere_set_shape() {}
	c_sphere_set_shape(void *owner) : c_model_shape(owner) {}

	virtual void *v3();
	virtual long shape_kind() const { return 9; }
	virtual void get_bounds(transform_2fc890 const *transform, float tolerance, bounds_2fc890 *out) const;
	virtual float reach(__m128 const &direction) const;
	virtual answer_2fc670 find_point(void const *query, __m128 *out) const;
	virtual void collect_hit(void const *query, body_2fc980 const *body, collector_2fc980 *collector) const;
	virtual descriptor_2fcb50 get_descriptor() const;
	virtual long *get_vertex_storage(long index);
};

struct c_1ea960 : c_sphere_set_shape
{
	c_1ea960() { unknown06 = 0x80; }
	c_1ea960(void *owner) : c_sphere_set_shape(owner) { unknown06 = 0x80; }
	virtual ~c_1ea960();
};

typedef char assert_sphere_set_count[(offsetof(c_sphere_set_shape, count) == 0xc) ? 1 : -1];
typedef char assert_sphere_set_data[(offsetof(c_sphere_set_shape, spheres) == 0x10) ? 1 : -1];
typedef char assert_sphere_set_size[(sizeof(c_1ea960) == 0x90) ? 1 : -1];

#endif
