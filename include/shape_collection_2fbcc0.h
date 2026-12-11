#ifndef SHAPE_COLLECTION_2FBCC0_H
#define SHAPE_COLLECTION_2FBCC0_H

#include "unknown_244980.h"
#include <xmmintrin.h>

struct bounds_2fbcc0
{
	union { __m128 lower; __m128 minimum; };
	union { __m128 upper; __m128 maximum; };
};
struct ray_2fbe90;
struct body_2fbe90;
struct hit_2fbb70;
class part_2fbcc0;

class answer_2fbb70
{
public:
	answer_2fbb70() {}
	char value;
};

typedef ray_2fbe90 ray_2fbb70;

// The children of a collection expose the same two ray queries at slots 8 and 9.
class shape_ray_2fbb70
{
public:
	virtual void slot_0() = 0;
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void slot_4() = 0;
	virtual void slot_5() = 0;
	virtual void bounds(void const *transform, float tolerance, bounds_2fbcc0 *out) const = 0;
	void box_around(void const *transform, float tolerance, bounds_2fbcc0 *out) const
	{
		bounds(transform, tolerance, out);
	}
	virtual float reach(__m128 const *direction) const = 0;
	virtual answer_2fbb70 cast_ray(ray_2fbb70 const *ray, hit_2fbb70 *hit) const = 0;
};

class part_2fbcc0 : public shape_ray_2fbb70
{
public:
	using shape_ray_2fbb70::cast_ray;
	virtual void cast_ray(ray_2fbe90 const *ray, body_2fbe90 const *body, void *collector) const = 0;
};

class container_2fbcc0 : public c_244980_base
{
public:
	virtual long slot_5() const { return 2; }
	virtual void get_bounds(__m128 const *transform, float tolerance, bounds_2fbcc0 *out) const;
	virtual float function_2fbdc0(__m128 const *direction) const;
	virtual answer_2fbb70 function_2fbb70(ray_2fbb70 const *ray, hit_2fbb70 *hit) const;
	virtual void function_2fbe90(ray_2fbe90 const *ray, body_2fbe90 const *body, void *collector) const;
	virtual long child_count();
	virtual long first_key() const = 0;
	virtual dword next_key(dword key) const = 0;
	virtual void const *make_shape(dword key, void *storage) const = 0;
	virtual long slot_14(long key) const { return 0; }

	part_2fbcc0 const *part(long key, char *buffer) const
	{
		return static_cast<part_2fbcc0 const *>(make_shape(key, buffer));
	}
	long first() const { return first_key(); }
	long next(long key) const { return next_key(key); }
};

class ray_filter_2fbe90
{
public:
	virtual answer_2fbb70 accepts(ray_2fbe90 const *ray, container_2fbcc0 const *container, long key) const = 0;
};

struct ray_2fbe90
{
	char unknown0[0x24];
	ray_filter_2fbe90 *filter;
};

#endif
