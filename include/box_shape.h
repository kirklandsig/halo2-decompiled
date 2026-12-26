/* Havok uses the half extents of a box for corner and ray tests and adds a radius around the box for bounds. */

#ifndef BOX_SHAPE_H
#define BOX_SHAPE_H

#include "convex_shape_queries.h"
#include "layout_checks.h"

/* A convex shape held by a physics model or constructed for a query. */
struct c_box_shape : c_convex_shape
{
	enum { _havok_shape_kind_box = 6 };

	__m128 half_extents; /* Distances from the center along the three local axes. */

	c_box_shape(word references) : c_convex_shape(references) {}
	c_box_shape(void *owner) : c_convex_shape(owner) {}

	/* Returns the shared g_havok_box_shape_type descriptor. */
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _havok_shape_kind_box; }

	/* Expands the transformed bounds by tolerance plus the box radius. */
	virtual void get_bounds(void const *transform, float tolerance, s_havok_convex_shape_bounds *out) const;

	/* Set output->fraction to the greatest acceptable fraction of the segment. A hit replaces it
	   with the entry fraction and writes the face normal and a key of NONE. A start strictly inside
	   misses. A start on a face moving inward can hit at zero. */
	virtual s_havok_convex_ray_result cast_ray(
		s_havok_convex_ray_input const *input, s_havok_convex_ray_output *output) const;

	/* Describes eight corners stored as consecutive 16-byte vectors. */
	virtual s_havok_shape_vertex_layout get_descriptor() const;

	/* Fills and returns out in tag order, with the radius in the fourth component. */
	virtual __m128 *get_vertices(__m128 *out) const;

	/* Writes the farthest corner along direction with its tag in the low bits of the fourth component. */
	virtual void get_support(const __m128 *direction, __m128 *out) const;

	/* Writes count corners in the order of the tags, with each tag packed as in get_support.
	   Tags run from 0 to 7. Bits 0, 1 and 2 select the negative x, y and z ends respectively. */
	virtual void gather(const unsigned short *tags, int count, __m128 *out) const;

	/* Returns NONE here. The vertex layout supplies the corner count. */
	virtual long vertex_count() const { return NONE; }
};

CHECK_OFFSET(c_box_shape, half_extents, 0x10);
CHECK_SIZE(c_box_shape, 0x20);

// Whether a cast hit. It is a struct with a constructor to match the original's code, which returns it
// through a hidden pointer.
struct s_havok_box_cast_result
{
	char value;

	s_havok_box_cast_result(bool value_) : value((char)value_) {}
};

struct s_havok_box_cast_segment;
struct s_havok_collection_ray_hit;

// The cast uses the half extents of c_box_shape and ignores its rounding radius.
class c_havok_box_ray_query
{
public:
	char unknown0[0x10];
	__m128 half_extents;

	s_havok_box_cast_result havok_box_cast_ray(s_havok_box_cast_segment const *segment, s_havok_collection_ray_hit *hit) const;
};

#endif
