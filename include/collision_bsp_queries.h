/* Queries of a collision BSP, the tree of planes whose leaves lead to the surfaces of a level or a model:
   the outline of a surface, the first surface that a segment hits, and what a sphere touches. */

#ifndef COLLISION_BSP_QUERIES_H
#define COLLISION_BSP_QUERIES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* Each list has its own room for this many indices. */
enum { k_collision_bsp_index_capacity = 256 };

struct s_bsp3d;
union point3f;
struct s_collision_surface_list;
struct plane3f;
union vector3f;
struct s_bsp_collision_tree;

// Surface walks read both indices unsigned. The signed view is s_collision_bsp_surface_view in structure_geometry.h.
// s_bsp_part in breakable_surface_effects.cpp uses a signed plane index, an array of sides
// and a long for the first edge of a vertex. Here that edge occupies a word followed by padding.
struct s_bsp_collision_surface
{
	word plane_index;
	word first_edge_index;
	byte flags;
	byte breakable_index;
	short material_index;
};

CHECK_SIZE(s_bsp_collision_surface, 8);

/* An edge between two surfaces. Seen from the first it runs from endpoints[0] to endpoints[1], and from
   reverse_surface_index the other way; next_edge_indices has the edge that follows it on each of the two.
   s_decal_mesh_view in decal_placement.cpp walks these edges by side. */
struct s_collision_bsp_edge
{
	word endpoints[2];
	word next_edge_indices[2];
	short forward_surface_index;
	short reverse_surface_index;
};

struct s_collision_bsp_vertex
{
	point3f position;
	word first_edge_index;
	word pad_0e;
};

CHECK_SIZE(s_collision_bsp_edge, 0xc);
CHECK_OFFSET(s_collision_bsp_edge, forward_surface_index, 8);
CHECK_SIZE(s_collision_bsp_vertex, 0x10);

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

enum e_bsp_trace_leaf_state
{
	_bsp_trace_leaf_none = 0,
	_bsp_trace_leaf_inside,
	_bsp_trace_leaf_two_sided,
	_bsp_trace_leaf_outside
};

/* The state of a segment trace. previous_leaf_state is 0 initially, 1 in an ordinary leaf,
   2 in a leaf marked for two-sided surfaces and 3 in solid space. */
struct s_bsp_trace_context
{
	/* Normally these are bits 23 through 28 of the query shifted down. Evasion passes the query directly.
	   Bit 0 tests entry into solid space and bit 1 tests exit. Bit 2 skips crossings between two
	   leaves marked for two-sided surfaces. Bit 3 skips surfaces with flag bit 1. Bit 4 skips
	   breakable surfaces. The BSP trace ignores bit 5. */
	dword flags;
	s_bsp_collision_tree const *geometry;
	short breakable_surface_count;
	dword const *breakable_surface_mask;
	point3f const *origin;
	vector3f const *segment_offset; /* From origin to the endpoint at fraction 1. */
	s_bsp_trace_result *hit_output;
	long previous_leaf_index; /* NONE initially or in solid space */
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

/* Copies vertex positions in order around the surface and returns the number copied.
   points must have room for every vertex. The PC version stops after eight vertices.
   The original console code can write a ninth vertex past the caller's eight slots. */
short __fastcall collision_bsp_get_surface_vertices(s_bsp3d const *bsp, long surface_index, point3f *points);

/* Traces the given interval of segment fractions and returns true if it records a new hit.
   Visits the near child first. Stops at the first accepted crossing or the current hit fraction. */
bool __stdcall collision_bsp_trace_node(
	s_bsp_trace_context *context, long node_index, real start_fraction, real end_fraction);

/* Returns true if the segment hits an accepted surface before maximum_fraction.
   Records the first such hit in result. A crossing exactly at the limit does not count.
   The result identifies the leaf, surface, plane and material. The hit point is segment_start
   plus result->fraction times segment_offset. The trace lists leaves even on a miss.
   test_flags uses the low bits described in s_bsp_trace_context.
   Traversal stops at maximum_fraction clamped to [0, 1]. A miss keeps the nonnegative limit in
   result->fraction, even above 1.
   Only crossings between two leaves marked for two-sided surfaces check the outline and the
   optional intact_surface_mask. A clear bit below breakable_count marks a broken surface. */
bool __fastcall collision_bsp_trace_segment(
	dword test_flags, s_collision_surface_list *bsp, s_bsp_trace_result *result,
	real maximum_fraction, long breakable_count, byte const *intact_surface_mask,
	point3f const *segment_start, vector3f const *segment_offset);

/* Returns true if the sphere query records a face, edge or vertex.
   The sphere must cross a splitting plane for the walk to test its faces. A tangent alone does not count.
   Lists the faces, edges, vertices and leaves it reaches. Each full list drops further indices.
   The mask has one bit per breakable surface, set while intact. Pass zero for breakable_count
   with a NULL mask. */
bool __fastcall collision_bsp_sphere_gather_hits(
	s_bsp3d const *bsp, short breakable_count, dword const *intact_surface_mask,
	point3f const *sphere_center, real sphere_radius, s_bsp_sphere_hits *sphere_hits);

#endif
