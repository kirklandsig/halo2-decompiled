/* The records used while a decal is placed, and the function that stores the result as quads for drawing.
   Begin with s_decal_preparation. decal_placement.cpp fills it, then clips the decal to the faces of the
   level and writes s_decal_clipped_polygons. decal_create_from_polygons turns those polygons into quads. */

#ifndef DECAL_QUAD_CREATION_H
#define DECAL_QUAD_CREATION_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "layout_checks.h"

/* Moves vertices away from the surface in the coordinates used for clipping. Clipping moves
   surviving corners along the face normal. Quad creation can also move every vertex along a
   common normal when the projection normals are close enough. An instance transform scales
   these offsets along with the vertex positions. */
#define k_decal_surface_offset 0.00390625f

enum
{
	k_decal_vertex_limit = 1024, /* all clipped polygons of one decal */
	k_decal_quad_corner_count = 4,
	k_decal_projection_edge_count = 2,
	k_decal_normal_component_count = 3
};

struct s_collision_test_result;
struct s_bitmap_tag;
struct s_bitmap_sequence;
struct s_bitmap_sprite;

/* The mesh clipper flattens this rectangle along the dominant axis of its plane normal.
   The two edges lead from corner 0 to corners 1 and 3. */
struct s_decal_projection_quad
{
	transform4x3f matrix;
	box2f bounds;
	plane3f plane;
	short axis;
	bool positive; /* sign of the normal along axis */
	byte unknown57;
	point2f corners[k_decal_quad_corner_count];
	vector2f edges[k_decal_projection_edge_count];
	real inverse_determinant;  /* zero if either flattened edge has squared length at most 0.0001 */
};

/* The rectangle a decal starts from. decal_quad_build makes quad from matrix and bounds and copies both into it.
   To fold the decal onto steeper faces, placement turns a copy of the rectangle about one edge of those faces.
   orientation_bounds holds the lowest and highest i, then j, then k of the normals of the first rectangle
   and all turned copies. */
struct s_decal_projection_frame
{
	s_decal_projection_quad quad;
	real_bounds orientation_bounds[k_decal_normal_component_count];
	real radius; /* random radius from the tag's range times the caller's multiplier in clipping coordinates.
	                A zero multiplier counts as one. */
	transform4x3f matrix;
	box2f bounds;
};

/* Placement chooses a projection and a sprite for the clipper. If there is no usable sprite,
   the texture covers the entire bitmap and sequence and frame stay null. */
struct s_decal_preparation
{
	s_decal_projection_frame projection;
	box2f texture_bounds;
	short sequence_index;
	short frame_index;
	union
	{
		short bitmap_index;
		byte bitmap_index_low; /* the live decal stores just this byte */
	};
	short unknown102;
	s_bitmap_tag *bitmap;
	s_bitmap_sequence *sequence;
	s_bitmap_sprite *frame;
};
CHECK_OFFSET(s_decal_preparation, projection.orientation_bounds, 0x8c);
CHECK_OFFSET(s_decal_preparation, texture_bounds, 0xec);
CHECK_OFFSET(s_decal_preparation, bitmap_index, 0x100);

/* The random choices made for one decal, kept for the next decal in its chain. In a chain, each decal's tag
   names the next decal to place on the same hit.
   With reuse set, the next decal in the chain keeps the four random fractions and uses the
   saved angle and sequence choice when it needs them. The hit direction can determine the
   orientation. An explicit sequence takes precedence. A saved sequence choice is limited
   to the sequences available in the new bitmap.
   The four fractions run from 0 to 1, including both ends. */
struct s_decal_chain_state
{
	bool reuse;
	byte unknown01[3];
	real radius_fraction;
	real color_fraction;
	real lifetime_fraction;
	real fade_time_fraction;
	real angle;  /* radians */
	long sequence_choice; /* random sequence index. A fresh draw skips the last sequence if there is more than one. */
};

/* The mesh clipper pairs each surviving position with its texture coordinates. */
struct s_decal_clipped_vertex
{
	point3f position;
	point2f texture;
};

/* The clipper appends vertices in face order. Each polygon size counts consecutive vertices. */
struct s_decal_clipped_polygons
{
	s_decal_clipped_vertex vertices[k_decal_vertex_limit];
	short vertex_count;
	short polygon_sizes[k_decal_vertex_limit];
	short polygon_count;
};

/* Stores each polygon as a fan of quads and links the decal into the clusters it reaches. Each quad
   starts at the polygon's first vertex. An instance supplies a transform to world space.
   Level geometry passes null. Returns the next tag in the chain or NONE at the end, on empty
   input, without a hit cluster or if the original decal or its vertices cannot be stored.
   Failure to allocate a cluster copy stops the spread but still allows the chain to continue. */
long __stdcall decal_create_from_polygons(
	s_decal_preparation const *preparation, transform4x3f const *transform, long tag_index,
	s_collision_test_result const *placement, bool is_permanent, s_decal_clipped_polygons const *polygons,
	s_decal_chain_state *state);

#endif
