/* What the tests of a multisphere against a triangle read from the two bodies. Each shape gives its corners or
   sphere centers in its own space. The placement of the body takes them into world space. */

#ifndef PHYSLIB_MULTISPHERE_TRIANGLE_GEOMETRY_H
#define PHYSLIB_MULTISPHERE_TRIANGLE_GEOMETRY_H

#include <xmmintrin.h>
#include "physlib_shape_type_names.h"
#include "layout_checks.h"
#include "physlib_query_transform.h"

// The radius rounds the triangle: its surface lies that far from the flat face.
struct s_physlib_multisphere_query_triangle
{
	void const *table;
	unsigned short size_and_flags;
	unsigned short reference_count;
	long user_value;
	float radius;
	__m128 corners[k_physlib_triangle_corner_count];
};

// The fourth component of each center vector holds the sphere's radius.
struct s_physlib_multisphere_query_shape
{
	void const *table;
	unsigned short size_and_flags;
	unsigned short reference_count;
	long user_value;
	long count;
	__m128 spheres[k_physlib_multisphere_capacity];
};

// One body of the pair. A collection child's key selects its shape. A wrapper's child inherits
// the wrapper's key. A root body has no parent.
struct s_physlib_multisphere_query_body
{
	void const *shape;
	long key;
	s_physlib_query_placement const *placement;
	s_physlib_multisphere_query_body const *parent;
};

CHECK_OFFSET(s_physlib_multisphere_query_shape, count, 0xc);
CHECK_OFFSET(s_physlib_multisphere_query_shape, spheres, 0x10);
CHECK_SIZE(s_physlib_multisphere_query_shape, 0x90);

#endif
