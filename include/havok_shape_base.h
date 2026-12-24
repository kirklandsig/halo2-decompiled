#ifndef HAVOK_SHAPE_BASE_H
#define HAVOK_SHAPE_BASE_H
// Havok (third-party physics library): reference-counted objects with a user
// value at +8: a radius-carrying kind (vtable 0x455388) and two of its
// derived kinds, and a kind that places a child object by a transform.
#include "havok_referenced_objects.h"
#include <xmmintrin.h>

// the start of every kind's description
struct s_havok_shape_description_header
{
	long user_value;
};

class c_havok_shape_base : public c_havok_referenced_object
{
public:
	long user_value;

	c_havok_shape_base()
	{
		user_value = 0;
	}
	c_havok_shape_base(s_havok_shape_description_header const &info)
	{
		user_value = info.user_value;
	}
};

struct s_havok_rounded_primitive_settings : s_havok_shape_description_header
{
	float radius;
	long unknown8;
	long unknownc;
	__m128 first;
	__m128 second;
};

class c_havok_rounded_shape_base : public c_havok_shape_base
{
public:
	float radius;

	c_havok_rounded_shape_base(s_havok_rounded_primitive_settings const &info) : c_havok_shape_base(info)
	{
		radius = info.radius;
	}
	c_havok_rounded_shape_base(float radius_)
	{
		radius = radius_;
	}
};

#endif
