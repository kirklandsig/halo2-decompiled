#ifndef UNKNOWN_1EB350_H
#define UNKNOWN_1EB350_H

#include "unknown_11c920.h"
#include "unknown_1efac0.h"
#include "havok_reference.h"
#include "globals.h"
#include <xmmintrin.h>

struct s_244980_ray;
struct s_244980_output;
class c_244c10;
struct transform_2df220;
struct bounds_2df220;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;
struct object_480504;
extern object_480504 g_480504;
struct child_info_2df7d0;
class class_3009c0;

struct result_2df6e0
{
	result_2df6e0() {}

	bool hit;
};

#include "shape_2de750.h"
struct c_shape_reference_base : c_a
{
	c_shape_reference_base() : c_a(1)
	{
		field_8_long = 0;
	}
	__forceinline c_shape_reference_base(shape_info_2de750 const &info) : c_a(1)
	{
		field_8_long = info.user_value;
	}

	union
	{
		long field_8_long;
		byte field_8[4];
	};
};

struct c_shape_reference : c_shape_reference_base
{
	c_shape_reference() {}
	__forceinline c_shape_reference(c_havok_reference_counted *child_)
		: object(child_)
	{
		child_->reference_count++;
	}
	__forceinline c_shape_reference(child_info_2df7d0 const &info);

	c_havok_reference_counted *object;
	virtual ~c_shape_reference();
	virtual void *v3();
	virtual long v5() { return 3; }
	virtual void get_bounds(transform_2df220 const &transform, float tolerance, bounds_2df220 &bounds) const = 0;
	virtual float reach(__m128 const &direction) const;
	virtual result_2df6e0 cast_ray(void const *ray, void *output) = 0;
	virtual void collect_hits(s_244980_ray const *ray, s_244980_output *output, c_244c10 *callback) = 0;
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys) = 0;
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys) = 0;
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys) = 0;
	void operator delete(void *block)
	{
		g_480118->allocate((long)block, ((c_a *)block)->flags, 0x22);
	}
};

struct c_shape_library_base_a : c_shape_reference
{
	c_shape_library_base_a() {}
	c_shape_library_base_a(c_havok_reference_counted *arg_0, long arg_1);
	c_shape_library_base_a(child_info_2df7d0 const &info);
	virtual ~c_shape_library_base_a();
	virtual void *v3() { return &g_480504; }
	virtual void v4(dword) {}
	virtual long v5() { return 0x13; }
	virtual void get_bounds(transform_2df220 const &transform, float tolerance, bounds_2df220 &bounds) const;
	virtual float reach(__m128 const &direction) const;
	virtual result_2df6e0 cast_ray(void const *ray, void *output) { return function_2df6e0(ray, output); }
	virtual void collect_hits(s_244980_ray const *ray, s_244980_output *output, c_244c10 *callback) { function_2df720(ray, output, callback); }
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);

	union
	{
		long handle;
		class_3009c0 *counted;
		void const *tree;
	};
	result_2df6e0 function_2df6e0(void const *ray, void *output);
	void function_2df720(s_244980_ray const *ray, s_244980_output *output, c_244c10 *callback);

	void operator delete(void *block)
	{
		g_480118->allocate((long)block, ((c_a *)block)->flags, 0x22);
	}
};

#endif
