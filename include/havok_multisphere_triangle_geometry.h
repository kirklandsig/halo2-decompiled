#ifndef HAVOK_MULTISPHERE_TRIANGLE_GEOMETRY_H
#define HAVOK_MULTISPHERE_TRIANGLE_GEOMETRY_H

#include <xmmintrin.h>
#include "havok_shape_type_names.h"
#include "layout_checks.h"

struct s_havok_multisphere_query_transform
{
	__m128 axes[3];
	__m128 position;
};

struct s_havok_multisphere_query_placement
{
	__m128 previous_position;
	__m128 current_position;
	s_havok_multisphere_query_transform transform;
};

struct s_havok_multisphere_query_triangle
{
	void const *table;
	long field_4;
	long user_value;
	float radius;
	__m128 corners[k_havok_triangle_corner_count];
};

// The fourth component of each center vector holds the sphere's radius.
struct s_havok_multisphere_query_shape
{
	void const *table;
	long field_4;
	long user_value;
	long count;
	__m128 spheres[k_havok_multisphere_capacity];
};

// The key identifies the part of the parent body used in this query.
struct s_havok_multisphere_query_body
{
	void const *shape;
	long key;
	s_havok_multisphere_query_placement const *placement;
	s_havok_multisphere_query_body const *parent;
};

struct s_havok_multisphere_query_input
{
	long field_0;
	long field_4;
	float tolerance;
};

CHECK_OFFSET(s_havok_multisphere_query_placement, transform, 0x20);
CHECK_OFFSET(s_havok_multisphere_query_shape, count, 0xc);
CHECK_OFFSET(s_havok_multisphere_query_shape, spheres, 0x10);
CHECK_SIZE(s_havok_multisphere_query_shape, 0x90);

#endif
