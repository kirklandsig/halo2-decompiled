/* A sphere, a capsule or a transform in tag data has the layout of the library's own shape. The shapes in
   physics_part_tables.cpp pass these queries on to the library. */

#ifndef HAVOK_TAG_SHAPE_QUERIES_H
#define HAVOK_TAG_SHAPE_QUERIES_H

#include <xmmintrin.h>
#include "havok_shape_type_names.h"
#include "havok_shape_vertex_layout.h"

struct s_havok_sphere_type;
struct s_havok_sphere_placement;

struct c_havok_sphere_type_source
{
	s_havok_sphere_type *havok_sphere_get_type();
};

class c_havok_centered_sphere
{
public:
	long vtable;
	long size_flags_and_reference_count;
	long user_value;
	float radius;

	s_havok_shape_vertex_layout get_descriptor() const;
	void havok_sphere_get_support_vertex(long direction_address, __m128 *out) const;
	void havok_sphere_gather_vertices(long indices_address, int count, __m128 *out) const;
	void havok_sphere_get_first_vertex(__m128 *out) const;
	void get_bounds(const s_havok_sphere_placement *transform, float tolerance, __m128 *out) const;
};

class c_havok_sphere_vertex_source
{
public:
	long vtable;
	long size_flags_and_reference_count;
	long user_value;
	float radius;

	__m128 *havok_sphere_get_vertices(__m128 *out) const;
};

struct s_havok_capsule_type;
struct s_havok_sphere_cast_answer;
struct s_havok_segment;
struct s_havok_sphere_ray_hit;

struct c_havok_capsule_type_source
{
	s_havok_capsule_type *havok_capsule_get_type();
};

class c_havok_capsule_cast_view
{
public:
	long vtable;
	long size_flags_and_reference_count;
	long user_value;
	float radius;
	__m128 vertices[k_capsule_endpoint_count];

	s_havok_sphere_cast_answer havok_capsule_cast_segment(
		s_havok_segment const *segment, s_havok_sphere_ray_hit *hit);
};

struct s_havok_transform_shape_type;

struct c_havok_transform_type_source
{
	s_havok_transform_shape_type *havok_transform_shape_get_type();
};

struct c_havok_transform_shape_kind
{
	long havok_transform_shape_get_kind();
};

#endif
