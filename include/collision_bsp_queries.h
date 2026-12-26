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

/* A segment trace lists the leaves passed before the accepted crossing, even on a miss.
   Once full, the list replaces only its last entry. On a hit, leaf_index names the leaf
   that owns the surface. The plane pointer gives the plane before any reversal. */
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

/* The state of a segment trace. previous_leaf_state is 0 initially, 1 in an ordinary leaf,
   2 in a leaf marked for two-sided surfaces and 3 outside all leaves. */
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

/* Copies the positions in order around the surface and returns their number.
   points must have room for every vertex. */
short __fastcall collision_bsp_get_surface_vertices(s_bsp3d const *bsp, long surface_index, point3f *points);

/* Visits the near child first over the given interval of segment fractions. Stops at the first
   accepted crossing or the current hit fraction. Returns true only for a new hit. */
bool __stdcall collision_bsp_trace_node(
	s_bsp_trace_context *context, long node_index, real start_fraction, real end_fraction);

/* Tests segment_start plus a fraction of segment_offset. test_flags uses the low bits described
   in s_bsp_trace_context. Traversal stops at maximum_fraction clamped to [0, 1]. A miss keeps
   the nonnegative limit in result, even above 1.
   Only crossings between two leaves marked for two-sided surfaces check the outline and the
   optional intact_surface_mask. A clear bit below breakable_count marks a broken surface. */
bool __fastcall collision_bsp_trace_segment(
	dword test_flags, s_collision_surface_list *bsp, s_bsp_trace_result *result,
	real maximum_fraction, long breakable_count, byte const *intact_surface_mask,
	point3f const *segment_start, vector3f const *segment_offset);

/* Collects touched faces, edges, vertices and leaves. Returns true only for a face, edge or vertex.
   The mask has one bit per breakable surface, set while intact. Pass zero for breakable_count
   with a NULL mask. Each full list drops further indices. */
bool __fastcall collision_bsp_sphere_gather_hits(
	s_bsp3d const *bsp, short breakable_count, dword const *intact_surface_mask,
	point3f const *sphere_center, real sphere_radius, s_bsp_sphere_hits *sphere_hits);

#endif
