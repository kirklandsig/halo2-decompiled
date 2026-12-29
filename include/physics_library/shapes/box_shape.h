/* The box shape of the physics library. Corner and ray tests use the half extents of the box. Its bounds also include a
   radius around it. */

#ifndef BOX_SHAPE_H
#define BOX_SHAPE_H

#include "convex_shape_queries.h"
#include "physlib_shape_type_names.h"
#include "layout_checks.h"

/* A box around the origin, held by a physics model or constructed for a query. Each corner has a tag from 0 to 7.
   Bits 0, 1 and 2 of the tag select the negative x, y and z ends respectively. */
struct c_box_shape : c_convex_shape
{
	__m128 half_extents; /* Distances from the center along the three local axes. */

	c_box_shape(word references) : c_convex_shape(references) {}
	c_box_shape(void *owner) : c_convex_shape(owner) {}

	/* Returns the shared g_physlib_box_shape_type descriptor. */
	virtual void *get_type_descriptor();
	virtual long shape_kind() const { return _physlib_shape_type_box; }

	/* Expands the transformed bounds by tolerance plus the box radius. */
	virtual void get_bounds(void const *transform, float tolerance, s_physlib_convex_shape_bounds *out) const;

	/* Tests whether a segment enters the box. The caller sets output->fraction to the greatest acceptable
	   fraction of the segment. A hit replaces it with the entry fraction and writes the face normal and a
	   key of NONE. A start strictly inside misses. A start on a face moving inward can hit at zero. */
	virtual s_physlib_convex_ray_result cast_ray(
		s_physlib_convex_ray_input const *input, s_physlib_convex_ray_output *output) const;

	/* Describes eight corners stored as consecutive 16-byte vectors. */
	virtual s_physlib_shape_vertex_layout get_descriptor() const;

	/* Fills out with the eight corners in tag order and returns it. The radius is in the fourth component. */
	virtual __m128 *get_vertices(__m128 *out) const;

	/* Writes the farthest corner along direction with its tag in the low bits of the fourth component.
	   The caller must supply separate vectors for direction and out. */
	virtual void get_support(const __m128 *direction, __m128 *out) const;

	/* Writes the count corners that the tags name, with each tag packed as in get_support. */
	virtual void gather(const unsigned short *tags, int count, __m128 *out) const;

	/* The box sets no limit on how many corners the closest-point search can add.
	   The vertex layout supplies the corner count. */
	virtual long vertex_limit() const { return NONE; }
};

CHECK_OFFSET(c_box_shape, half_extents, k_convex_shape_header_size);
CHECK_SIZE(c_box_shape, 0x20);

// Whether a cast hit. It is a struct with a constructor to match the original's code, which returns it
// through a hidden pointer.
struct s_physlib_box_cast_result
{
	char value;

	s_physlib_box_cast_result(bool value_) : value((char)value_) {}
};

struct s_physlib_segment;
struct s_physlib_collection_ray_hit;

// This view of c_box_shape holds the function behind c_box_shape::cast_ray.
// The cast uses the half extents of c_box_shape and ignores its rounding radius.
class c_physlib_box_ray_query
{
public:
	char shape_header[k_convex_shape_header_size];
	__m128 half_extents;

	s_physlib_box_cast_result physlib_box_cast_ray(s_physlib_segment const *segment,
		s_physlib_collection_ray_hit *hit) const;
};
CHECK_OFFSET(c_physlib_box_ray_query, half_extents, offsetof(c_box_shape, half_extents));

#endif
