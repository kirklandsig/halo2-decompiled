/* Convex shapes answer collision queries about bounds, support vertices and ray hits.
   A support vertex is the vertex farthest along a given direction. A lane is one of the four
   components of a vector. */

#ifndef CONVEX_SHAPE_QUERIES_H
#define CONVEX_SHAPE_QUERIES_H

#include "havok_object_base.h"
#include "havok_shape_vertex_layout.h"
#include <xmmintrin.h>
#include "layout_checks.h"

enum { k_convex_shape_header_size = 0x10 };

/* The user value at +8 starts at zero unless the caller supplies an owner. For a physics model
   the owner is the tag element that contains the shape. */
struct c_model_shape : c_havok_object_base
{
	long user_value;

	c_model_shape() : user_value(0) {}
	c_model_shape(word references) { reference_count = references; user_value = 0; }
	c_model_shape(void *owner) : user_value((long)owner) {}
};

struct s_havok_convex_shape_bounds;
struct s_havok_convex_ray_input;
struct s_havok_convex_ray_output;
struct s_havok_hit_body_view;
class c_havok_ray_hit_collector;

/* A ray cast returns this flag and writes the hit separately. */
struct s_havok_convex_ray_result
{
	bool value;
};

/* The first vector holds a triangle's first corner or a box's half extents. For a sphere set,
   the same offset marks the start of the vertex data. */
struct c_shape_first_vector
{
	char header[k_convex_shape_header_size];
	union
	{
		__m128 half_extents;
		long vertex_storage;
	};

	void get_first_vertex(__m128 *out) const;
	/* Returns the start of the whole block regardless of index. */
	long *get_vertex_storage(long index);
};

/* A convex shape carries a collision radius around its vertices. */
struct __declspec(novtable) c_convex_shape : c_model_shape
{
	float radius;

	c_convex_shape() {}
	c_convex_shape(word references) : c_model_shape(references) {}
	c_convex_shape(void *owner) : c_model_shape(owner) {}

	virtual long shape_kind() const = 0;
	/* Writes the shape's bounding box after applying the transform.
	   Boxes and triangles expand each side by the collision radius plus tolerance. */
	virtual void get_bounds(void const *transform, float tolerance, s_havok_convex_shape_bounds *out) const = 0;
	/* Returns how far the shape reaches along a unit direction: the largest vertex projection plus the radius. */
	virtual float reach(__m128 const *direction) const;

	/* Tests the ray against the shape and returns a true flag for a hit.
	   The incoming fraction in output limits the cast. A hit writes the fraction along
	   the segment and the local normal. */
	virtual s_havok_convex_ray_result cast_ray(s_havok_convex_ray_input const *input,
		s_havok_convex_ray_output *output) const = 0;
	/* Casts up to the collector's current fraction. Reports a hit with the body's shape key and a world normal. */
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body,
		c_havok_ray_hit_collector *collector) const;
	virtual s_havok_shape_vertex_layout get_descriptor() const = 0;
	/* Fills and returns out, with the collision radius in each vertex's fourth lane. */
	virtual __m128 *get_vertices(__m128 *out) const = 0;
	/* Writes the farthest vertex along direction, with its ID in the low 16 bits of the fourth lane. */
	virtual void get_support(__m128 const *direction, __m128 *out) const = 0;
	/* Retrieves vertices by ID. The base implementation uses byte offsets from the end of the header.
	   Boxes override it to read three-bit corner tags. */
	virtual void gather(unsigned short const *vertex_ids, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	/* Limits how many vertices the closest-point search can add. NONE means no limit, as for a box. */
	virtual long vertex_limit() const = 0;
};

CHECK_OFFSET(c_convex_shape, radius, 0xc);
CHECK_SIZE(c_convex_shape, k_convex_shape_header_size);

/* This view computes how far a convex shape reaches using its farthest vertex and collision radius.
   support calls get_support, the thirteenth virtual method of c_convex_shape.
   slot_0 to slot_11 hold the places of the twelve methods before it. */
class c_havok_convex_reach_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10() {}
	virtual void slot_11() {}
	virtual void support(__m128 const *direction, __m128 *out) const {}

	char unknown4[8];
	float radius;

	float reach(__m128 const *direction) const;
};

CHECK_LAYOUT(offsetof(c_havok_convex_reach_view, radius) == offsetof(c_convex_shape, radius));

#endif
