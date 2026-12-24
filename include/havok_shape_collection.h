// A Havok shape collection uses keys to find children for bounds and ray queries.
// The key -1 marks the end of the collection.

#ifndef HAVOK_SHAPE_COLLECTION_H
#define HAVOK_SHAPE_COLLECTION_H

#include "collision_instance_markers.h"
#include <xmmintrin.h>

struct s_havok_shape_collection_bounds
{
	union { __m128 lower; __m128 minimum; };
	union { __m128 upper; __m128 maximum; };
};
struct s_havok_collection_ray_input;
struct s_havok_collection_ray_body;
struct s_havok_collection_ray_hit;
class c_havok_collection_child_shape;

class c_havok_ray_test_result
{
public:
	c_havok_ray_test_result() {}
	char value;
};

typedef s_havok_collection_ray_input s_havok_shape_ray_input;

// The children of a collection expose the same two ray queries at slots 8 and 9.
class c_havok_shape_ray_query
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void slot_4() = 0;
	virtual void slot_5() = 0;
	virtual void bounds(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const = 0;
	void box_around(void const *transform, float tolerance, s_havok_shape_collection_bounds *out) const
	{
		bounds(transform, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const = 0;
	virtual c_havok_ray_test_result cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const = 0;
};

class c_havok_collection_child_shape : public c_havok_shape_ray_query
{
public:
	using c_havok_shape_ray_query::cast_ray;
	virtual void cast_ray(s_havok_collection_ray_input const *ray, s_havok_collection_ray_body const *body, void *collector) const = 0;
};

class c_havok_shape_collection : public c_havok_shape_collection_base
{
public:
	virtual long slot_5() const { return 2; }
	virtual void get_bounds(__m128 const *transform, float tolerance, s_havok_shape_collection_bounds *out) const;
	virtual float havok_collection_get_maximum_projection(__m128 const *direction) const;
	virtual c_havok_ray_test_result havok_collection_cast_ray(s_havok_shape_ray_input const *ray, s_havok_collection_ray_hit *hit) const;
	virtual void havok_collection_collect_ray_hits(s_havok_collection_ray_input const *ray, s_havok_collection_ray_body const *body, void *collector) const;
	virtual long child_count();
	virtual long first_key() const = 0;
	virtual dword next_key(dword key) const = 0;
	virtual void const *make_shape(dword key, void *storage) const = 0;
	virtual long slot_14(long key) const { return 0; }

	c_havok_collection_child_shape const *part(long key, char *buffer) const
	{
		return static_cast<c_havok_collection_child_shape const *>(make_shape(key, buffer));
	}
	long first() const { return first_key(); }
	long next(long key) const { return next_key(key); }
};

class c_havok_collection_ray_filter
{
public:
	virtual c_havok_ray_test_result accepts(s_havok_collection_ray_input const *ray, c_havok_shape_collection const *container, long key) const = 0;
};

struct s_havok_collection_ray_input
{
	char unknown0[0x24];
	c_havok_collection_ray_filter *filter;
};

#endif
