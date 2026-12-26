/* Queries of a collision BSP, the tree of planes whose leaves lead to the surfaces of a level or a model:
   the outline of a surface, the first surface that a segment hits, and what a sphere touches. */

#ifndef COLLISION_BSP_QUERIES_H
#define COLLISION_BSP_QUERIES_H

#include "base_definitions.h"

/* Each list has its own room for this many indices. */
enum { k_collision_bsp_index_capacity = 256 };

struct s_bsp3d;
union point3f;
struct s_collision_surface_list;
struct plane3f;
union vector3f;
struct s_bsp_collision_tree;

/* A segment trace records the leaves it visits even on a miss. Once full, the list keeps the
   first leaves and replaces its last entry with each new leaf. Only a hit supplies a surface. */
struct s_bsp_trace_result
{
	real fraction;
	plane3f const *plane;
	long leaf_index;
	long surface_index;
	long plane_index; /* includes the flag that reverses the plane */
	byte surface_flags;
	byte breakable_index;
	short material_index;
	long leaf_count;
	long leaf_indices[k_collision_bsp_index_capacity];
};

/* The state of a trace. previous_leaf_state: 0 before the first leaf, 1 in a leaf, 2 in a leaf with flag bit
   0, 3 outside all leaves. */
struct s_bsp_trace_context
{
	dword flags; /* BSP test flags, bits 23 through 28 of the query shifted down */
	s_bsp_collision_tree const *geometry;
	short breakable_surface_count;
	dword const *breakable_surface_mask;
	point3f const *origin;
	vector3f const *direction;
	s_bsp_trace_result *hit_output;
	long previous_leaf_index; /* NONE before the first leaf or outside the tree */
	byte previous_leaf_state;
	long crossing_plane_index; /* NONE before the first crossing */
};

/* One kind of feature reached by a sphere query. */
struct s_bsp_index_list
{
	long count;
	long indices[k_collision_bsp_index_capacity];
};

/* A sphere query keeps the leaves separately so callers can also test objects in their clusters. */
struct s_bsp_sphere_hits
{
	s_bsp_index_list surfaces;
	s_bsp_index_list edges;
	s_bsp_index_list vertices;
	s_bsp_index_list touched_leaves;
};

/* Copies the positions of a surface's vertices, in order around it, and returns their number. */
short __fastcall collision_bsp_get_surface_vertices(s_bsp3d const *bsp, long surface_index, point3f *points);

/* Visits the near child first over the given interval of segment fractions. Stops at the first
   accepted crossing or the current hit fraction. Returns true only for a new hit. */
bool __stdcall collision_bsp_trace_node(
	s_bsp_trace_context *context, long node_index, real start_fraction, real end_fraction);

/* Tests segment_start plus a fraction of segment_offset. Traversal stops at maximum_fraction
   clamped to [0, 1]. A miss keeps the nonnegative limit in result, even above 1.
   A clear bit in intact_surface_mask marks a broken surface. NULL supplies no mask. */
bool __fastcall collision_bsp_trace_segment(
	dword test_flags, s_collision_surface_list *bsp, s_bsp_trace_result *result,
	real maximum_fraction, long breakable_count, byte const *intact_surface_mask,
	point3f const *segment_start, vector3f const *segment_offset);

/* Collects touched faces, edges, vertices and leaves. Returns true only for a face, edge or vertex.
   The optional mask has one bit per breakable surface, set while intact. */
bool __fastcall collision_bsp_sphere_gather_hits(
	s_bsp3d const *bsp, short breakable_count, dword const *intact_surface_mask,
	point3f const *sphere_center, real sphere_radius, s_bsp_sphere_hits *sphere_hits);

#endif
