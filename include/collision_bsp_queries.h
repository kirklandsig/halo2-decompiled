/* Queries of a collision BSP, the tree of planes whose leaves lead to the surfaces of a level or a model:
   the outline of a surface, the first surface that a segment hits, and what a sphere touches. */

#ifndef COLLISION_BSP_QUERIES_H
#define COLLISION_BSP_QUERIES_H

#include "base_definitions.h"

struct s_bsp3d;
union point3f;
struct s_bsp_trace_context;
struct s_slot_entry_list;
struct s_collision_bsp_test_vector_result;
union vector3f;
struct s_bsp_sphere_hits;

/* Copies the positions of a surface's vertices, in order around it, and returns their number. */
short __fastcall collision_bsp_get_surface_vertices(s_bsp3d const *bsp, long surface_index, point3f *points);

/* Traces the segment near side first until a hit. */
bool __stdcall collision_bsp_trace_node(
	s_bsp_trace_context *context, long node_index, real start_fraction, real end_fraction);

/* Traces up to maximum_fraction clamped to [0, 1] and records the first hit and the leaves passed. */
bool __fastcall collision_bsp_trace_segment(
	dword test_flags, s_slot_entry_list *bsp, s_collision_bsp_test_vector_result *result,
	real maximum_fraction, long breakable_count, byte const *intact_surface_mask,
	point3f const *segment_start, vector3f const *segment_offset);

/* Collects the surfaces, edges and vertices of a BSP that a sphere touches and the leaves it reaches, at
   most 256 of each. */
bool __fastcall collision_bsp_sphere_gather_hits(
	s_bsp3d const *bsp, short breakable_count, dword const *intact_surface_mask,
	point3f const *sphere_center, real sphere_radius, s_bsp_sphere_hits *sphere_hits);

#endif
