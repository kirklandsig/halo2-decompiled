/* Queries of a collision BSP, the tree of planes whose leaves lead to the surfaces of a level or a model:
   the outline of a surface, the first surface that a segment hits, and what a sphere touches. */

#ifndef COLLISION_BSP_QUERIES_H
#define COLLISION_BSP_QUERIES_H

#include "base_definitions.h"

struct s_bsp3d;
union point3f;
struct s_bsp_trace_context;
struct s_collision_surface_list;
struct s_bsp_trace_result;
struct plane3f;
union vector3f;
struct s_bsp_collision_tree;

struct s_bsp_trace_result
{
 real fraction;
 plane3f const *plane;
 long leaf_index;
 long surface_index;
 long plane_index;
 byte surface_flags;
 byte breakable_index;
 short material_index;
 long leaf_count;
 long leaf_indices[256];
};

/* The state of a trace. previous_leaf_state: 0 before the first leaf, 1 in a leaf, 2 in a leaf with flag bit
   0, 3 outside all leaves. */
struct s_bsp_trace_context
{
 dword flags;
 s_bsp_collision_tree const *geometry;
 short breakable_surface_count;
 dword const *breakable_surface_mask;
 point3f const *origin;
 vector3f const *direction;
 s_bsp_trace_result *hit_output;
 long previous_leaf_index;
 byte previous_leaf_state;
 long crossing_plane_index;
};
struct s_bsp_index_list
{
 long count;
 long indices[256];
};
struct s_bsp_sphere_hits
{
 s_bsp_index_list surfaces;
 s_bsp_index_list edges;
 s_bsp_index_list vertices;
 s_bsp_index_list touched_leaves;
};
struct s_collision_surface_list;

/* Copies the positions of a surface's vertices, in order around it, and returns their number. */
short __fastcall collision_bsp_get_surface_vertices(s_bsp3d const *bsp, long surface_index, point3f *points);

/* Traces the segment near side first until a hit. */
bool __stdcall collision_bsp_trace_node(
	s_bsp_trace_context *context, long node_index, real start_fraction, real end_fraction);

/* Traces up to maximum_fraction clamped to [0, 1] and records the first hit and the leaves passed. */
bool __fastcall collision_bsp_trace_segment(
	dword test_flags, s_collision_surface_list *bsp, s_bsp_trace_result *result,
	real maximum_fraction, long breakable_count, byte const *intact_surface_mask,
	point3f const *segment_start, vector3f const *segment_offset);

/* Collects the surfaces, edges and vertices of a BSP that a sphere touches and the leaves it reaches, at
   most 256 of each. */
bool __fastcall collision_bsp_sphere_gather_hits(
	s_bsp3d const *bsp, short breakable_count, dword const *intact_surface_mask,
	point3f const *sphere_center, real sphere_radius, s_bsp_sphere_hits *sphere_hits);

#endif
