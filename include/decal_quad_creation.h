/* The last step of placing a decal: its record, and its quads in the vertex cache. */

#ifndef DECAL_QUAD_CREATION_H
#define DECAL_QUAD_CREATION_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "layout_checks.h"

struct s_collision_test_result;
struct s_bitmap_tag;
struct s_bitmap_sequence;
struct s_bitmap_sprite;

/* How far a decal lies off the surface */
#define k_decal_surface_offset 0.00390625f

enum { k_decal_vertex_limit = 1024 };  /* of a decal, before it is made of quads */

/* The rectangle of a decal in space. The corners and the two edges from the first corner are flattened along
   axis, the main axis of the plane; positive tells whether the plane faces the positive way along it. */
struct s_decal_projection_quad
{
	transform4x3f matrix;
	box2f bounds;
	plane3f plane;
	short axis;
	bool positive;
	byte unknown57;
	point2f corners[4];
	vector2f edges[2];
	real inverse_determinant;  /* turns flattened points into texture coordinates */
};

/* The rectangle a decal starts from. orientation_bounds holds the lowest and highest i, then j, then k of the
   normals of all rectangles that were used, the folded ones too. */
struct s_decal_projection_frame
{
	s_decal_projection_quad quad;
	real_bounds orientation_bounds[3];
	real radius;
	transform4x3f matrix;
	box2f bounds;
};

/* What is worked out for a decal before it is made: its rectangle, its sprite and the part of the bitmap
   shown */
struct s_decal_preparation
{
	s_decal_projection_frame projection;
	box2f texture_bounds;
	short sequence_index;
	short frame_index;
	union { short bitmap_index; byte bitmap_index_low; };
	short unknown102;
	s_bitmap_tag *bitmap;
	s_bitmap_sequence *sequence;
	s_bitmap_sprite *frame;
};
CHECK_OFFSET(s_decal_preparation, projection.orientation_bounds, 0x8c);
CHECK_OFFSET(s_decal_preparation, texture_bounds, 0xec);
CHECK_OFFSET(s_decal_preparation, bitmap_index, 0x100);

/* The random choices for a decal, 0 to 1 but for the last two. With reuse set, the next decal of a chain takes the
   same ones. */
struct s_decal_chain_state
{
	bool reuse;
	byte unknown01[3];
	real radius_fraction;
	real color_fraction;
	real lifetime_fraction;
	real fade_time_fraction;
	real angle;  /* radians */
	long sequence_choice;
};

struct s_decal_clipped_vertex
{
	point3f position;
	point2f texture;
};

/* The polygons a decal was cut into: their vertices one after the other, and the size of each */
struct s_decal_clipped_polygons
{
	s_decal_clipped_vertex vertices[k_decal_vertex_limit];
	short vertex_count;
	short polygon_sizes[k_decal_vertex_limit];
	short polygon_count;
};

/* Makes the decal of the polygons, each of which becomes a fan of quads, and returns the tag of the next decal in the
   chain, or NONE. */
long __stdcall decal_create_from_polygons(
	s_decal_preparation const *preparation, transform4x3f const *transform, long tag_index,
	s_collision_test_result const *placement, bool is_permanent, s_decal_clipped_polygons const *polygons,
	s_decal_chain_state *state);

#endif
