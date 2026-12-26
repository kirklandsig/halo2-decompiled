#ifndef HAVOK_TREE_SHAPE_KEY_QUERIES_H
#define HAVOK_TREE_SHAPE_KEY_QUERIES_H

#include <xmmintrin.h>

struct c_query_transform;

/* The queries append the keys of the children that they find. A capacity word follows the count. */
struct s_surface_key_array
{
	unsigned long *keys;
	long count;
};

struct s_query_bounds
{
	__m128 minimum, maximum;
};

// Ray casts use the same tree pointer at offset 0x10.
struct c_surface_query_library
{
	char unknown0[0x10];
	void const *tree;

	void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	void query_box(const c_query_transform *matrix, const __m128 *extent, float tolerance, s_surface_key_array *keys);
	void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

#endif
