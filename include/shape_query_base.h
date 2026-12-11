#ifndef SHAPE_QUERY_BASE_H
#define SHAPE_QUERY_BASE_H

#include "counted_shape_collection.h"

struct shape_info_2de750;
struct s_shape_query_range
{
	long field_0;
	long field_4;
};

struct s_shape_query_body
{
	long field_0;
	s_shape_query_range range;
};

// The shared shape prefix holds its user value after the reference header.
// During allocated construction its four shape-specific queries are pure.
class c_shape_query_base : public c_a
{
public:
	long field_8;
	c_shape_query_base() {}
	struct tag_storage {};
	explicit c_shape_query_base(tag_storage) : field_8(0) {}
	explicit c_shape_query_base(word references) : c_a(references) {}
	c_shape_query_base(word references, long value) : c_a(references), field_8(value) {}
	explicit c_shape_query_base(shape_info_2de750 const &info);

	virtual void *v3();
	virtual long shape_kind() const = 0;
	virtual void get_bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const = 0;
	virtual float reach(__m128 const &direction) const;
	virtual answer_2fbb70 cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *hit) const = 0;
	virtual void collect_hit(void const *ray, s_shape_query_body const *body, void *collector) const = 0;
	static void operator delete(void *block)
	{
		g_480118->allocate((long)block, ((c_a *)block)->flags, 0x22);
	}
};

#endif
