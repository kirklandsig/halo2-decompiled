/* Declares the library's functions that answer queries about spheres, capsules and transform shapes.
   A sphere, a capsule or a transform in tag data has the layout of the library's own shape, so the shapes in
   physics_part_tables.cpp pass their queries on to these functions. */

#ifndef PHYSLIB_TAG_SHAPE_QUERIES_H
#define PHYSLIB_TAG_SHAPE_QUERIES_H

#include <xmmintrin.h>
#include "physlib_shape_type_names.h"
#include "physlib_shape_vertex_layout.h"

struct s_physlib_sphere_type;
struct s_physlib_sphere_placement;

struct c_physlib_sphere_type_source
{
	s_physlib_sphere_type *physlib_sphere_get_type();
};

class c_physlib_centered_sphere
{
public:
	long vtable;
	long size_flags_and_reference_count;
	long user_value;
	float radius;

	/* Returns a one-vertex, 16-byte-stride layout using caller storage. */
	s_physlib_shape_vertex_layout get_descriptor() const;
	/* The sphere's only support vertex is its center at the local origin.
	   Writes zero in all four lanes to out and ignores direction_address. */
	void physlib_sphere_get_support_vertex(long direction_address, __m128 *out) const;
	/* Writes count zero vectors starting at out. Ignores indices_address. */
	void physlib_sphere_gather_vertices(long indices_address, int count, __m128 *out) const;
	/* Writes zero in all four lanes to out. */
	void physlib_sphere_get_first_vertex(__m128 *out) const;
	/* Writes the minimum corner to out[0] and the maximum corner to out[1], expanding the sphere
	   center by radius plus tolerance on each side. */
	void get_bounds(const s_physlib_sphere_placement *transform, float tolerance, __m128 *out) const;
};

/* Separate view of the same sphere layout for physlib_sphere_get_vertices. */
class c_physlib_sphere_vertex_source
{
public:
	long vtable;
	long size_flags_and_reference_count;
	long user_value;
	float radius;

	/* Writes the local origin with radius in the fourth lane to out and returns out. */
	__m128 *physlib_sphere_get_vertices(__m128 *out) const;
};

struct s_physlib_capsule_type;
struct s_physlib_sphere_cast_answer;
struct s_physlib_segment;
struct s_physlib_sphere_ray_hit;

struct c_physlib_capsule_type_source
{
	s_physlib_capsule_type *physlib_capsule_get_type();
};

class c_physlib_capsule_cast_view
{
public:
	long vtable;
	long size_flags_and_reference_count;
	long user_value;
	float radius;
	__m128 vertices[k_capsule_endpoint_count];

	/* Returns true if the segment hits the capsule and writes the hit fraction, outward normal
	   and part (NONE) to hit. A segment starting inside misses. The side accepts fraction 1
	   and tangencies. The end caps exclude both. */
	s_physlib_sphere_cast_answer physlib_capsule_cast_segment(
		s_physlib_segment const *segment, s_physlib_sphere_ray_hit *hit);
};

struct s_physlib_transform_shape_type;

struct c_physlib_transform_type_source
{
	s_physlib_transform_shape_type *physlib_transform_shape_get_type();
};

struct c_physlib_transform_shape_kind
{
	long physlib_transform_shape_get_kind();
};

#endif
