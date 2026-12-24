/* The base classes of the convex shapes of Havok (third-party physics library): what every shape can be asked
   for (its kind, bounds, reach, vertices and the hit of a ray) and the small types that carry the answers. */
#ifndef CONVEX_SHAPE_QUERIES_H
#define CONVEX_SHAPE_QUERIES_H

#include "havok_bsp_surface_keys.h"
#include <xmmintrin.h>
#include <stddef.h>

/* The user value at +8 starts at zero unless the caller supplies an owner. For a physics model
   the owner is the tag element that contains the shape. */
struct c_model_shape : c_a
{
	union { long element; long user_value; };

	c_model_shape() : element(0) {}
	c_model_shape(word references) { reference_count = references; element = 0; }
	c_model_shape(void *owner) : element((long)owner) {}
};

struct s_havok_convex_shape_bounds;
struct s_havok_convex_ray_input;
struct s_havok_convex_ray_output;
struct s_havok_hit_body_view;
class c_havok_ray_hit_collector;

struct s_havok_convex_ray_result
{
	bool value;
};

struct s_havok_shape_vertex_layout
{
	long kind;
	bool flag;
	long stride;

	s_havok_shape_vertex_layout(long kind_, long stride_, bool flag_)
	{
		kind = kind_;
		stride = stride_;
		flag = flag_;
	}
};

// The first vector after the header holds a triangle's first corner or a box's half extents.
// For a sphere set, the same offset marks the start of the vertex data.
struct c_shape_first_vector
{
	char header[0x10];
	union { __m128 half_extents; long vertex_storage; };

	void get_first_vertex(__m128 *out) const;
	long *get_vertex_storage(long index);
};

// The convex shapes share the queries and the radius at +0xc, which is added around the shape. A derived
// shape gives the support vertex, the one farthest along a direction, that reach works with.
struct __declspec(novtable) c_convex_shape : c_model_shape
{
	union { float radius; long collision_radius; };

	c_convex_shape() {}
	c_convex_shape(word references) : c_model_shape(references) {}
	c_convex_shape(void *owner) : c_model_shape(owner) {}

	virtual long shape_kind() const = 0;
	virtual void get_bounds(void const *transform, float tolerance, s_havok_convex_shape_bounds *out) const = 0;
	virtual float reach(__m128 const *direction) const;
	virtual s_havok_convex_ray_result cast_ray(s_havok_convex_ray_input const *input, s_havok_convex_ray_output *output) const = 0;
	virtual void collect_hit(void const *query, s_havok_hit_body_view const *body, c_havok_ray_hit_collector *collector) const;
	virtual s_havok_shape_vertex_layout get_descriptor() const = 0;
	virtual __m128 *get_vertices(__m128 *out) const = 0;
	virtual void get_support(__m128 const *direction, __m128 *out) const = 0;
	virtual void gather(unsigned short const *offsets, int count, __m128 *out) const;
	virtual void get_first_vertex(__m128 *out) const;
	virtual long vertex_count() const = 0;
};

typedef char assert_convex_shape_radius[(offsetof(c_convex_shape, radius) == 0xc) ? 1 : -1];
typedef char assert_convex_shape_header[(sizeof(c_convex_shape) == 0x10) ? 1 : -1];

#endif
