#ifndef UNKNOWN_1C3B20_H
#define UNKNOWN_1C3B20_H
#include "unknown_1eb350.h"
#include "havok_reference.h"
#include <xmmintrin.h>
#include <stddef.h>
struct transform_2df220;
struct bounds_2df220;
struct s_surface_key_array;
struct c_query_transform;
struct s_query_bounds;
struct object_480504;
extern object_480504 g_480504;
struct c_shape_owner : c_shape_library_base_a
{
	c_havok_reference_counted *object;
	c_shape_owner(c_havok_reference_counted *arg_0, long arg_1);
	virtual ~c_shape_owner();
	// Retail 0x456160. The tree queries follow the common shape interface.
	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3() { return &g_480504; }
	virtual void v4(void *) {}
	virtual long v5() { return 0x13; }
	virtual void get_bounds(transform_2df220 const &transform, float tolerance, bounds_2df220 &bounds) const;
	virtual float reach(__m128 const &direction) const;
	virtual result_2df6e0 cast_ray(void const *ray, void *output);
	virtual void collect_hits(s_244980_ray const *ray, s_244980_output *output, c_244c10 *callback);
	virtual void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	virtual void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);
	virtual void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};
typedef char assert_shape_owner_child[offsetof(c_shape_owner, field_8) + 4 == 0xc ? 1 : -1];
typedef char assert_shape_owner_reference[offsetof(c_shape_owner, object) == 0x14 ? 1 : -1];
#endif
