// @flags /O2 /arch:SSE /Gr
/* Queries of a collision BSP, the tree of planes whose leaves lead to the surfaces of a level or a model: the
   outline of a surface, the first surface that a segment hits, and what a sphere touches.
   Start at collision_bsp_trace_segment or collision_bsp_sphere_gather_hits near the end. */

#include "base_definitions.h"
#include "segment_sphere.h"
#include "real_math_types.h"
#include "globals.h"
#include "projection_axis.h"
#include <xmmintrin.h>
#include "collision_bsp_queries.h"
#include "bit_vector.h"
#include "collision_flags.h"
#include "collision_bsp2d.h"
#include "collision_shape_tests.h"
#include "structure_geometry.h"
#include "port_differences.h"

#define k_bsp_leaf_two_sided_flag 1

#define k_bsp_trace_entering_solid_flag 1
#define k_bsp_trace_leaving_solid_flag 2
#define k_bsp_trace_skip_two_sided_flag 4
/* Shot and sight traces skip surfaces with bit 1 set. Decals cannot attach to them. */
#define k_bsp_trace_skip_surface_bit_1_flag 8
#define k_bsp_trace_skip_breakable_flag 0x10

#define k_bsp_plane_flipped_signed_flag 0xffff8000

enum e_projection_axis
{
	_projection_axis_x = 0,
	_projection_axis_y,
	_projection_axis_z
};

enum
{
	k_bsp_sphere_plane_stack_limit = 128
};

/* Three views of s_bsp3d share the same counts and pointers. Surface walks need unsigned
   edge indices, leaf lookups need signed plane references and traces also need the split nodes. */
struct s_bsp_surface_geometry
{
	byte nodes_planes_leaves_and_references[0x20];
	s_collision_bsp2d_tree bsp2d;
	long surface_count;
	s_bsp_collision_surface *surfaces;
	long edge_count;
	s_collision_bsp_edge *edges;
	long vertex_count;
	s_collision_bsp_vertex *vertices;
};

CHECK_OFFSET(s_bsp_surface_geometry, bsp2d.nodes, 0x24);
CHECK_OFFSET(s_bsp_surface_geometry, surfaces, 0x2c);
CHECK_SIZE(s_bsp_surface_geometry, 0x40);

// Copies vertex positions in order around the surface and returns the number copied.
// The caller must provide room for every vertex. The PC build stops after eight vertices.
// The console build can write a ninth vertex past the caller's eight slots.
// @retail 0x1ddda0
short collision_bsp_get_surface_vertices(s_bsp3d const *bsp, long surface_index, point3f *points)
{
	/* The addresses are taken to match the original's code. */
	(void)&surface_index;
	(void)&points;
	short point_count = 0;
	s_bsp_surface_geometry const *geometry = (s_bsp_surface_geometry const *)bsp;
	long start_edge_index = geometry->surfaces[surface_index].first_edge_index;
	long edge_index = start_edge_index;
	do
	{
		PORT_BREAK_IF(point_count >= k_prism_vertex_limit); // the caller has room for 8 corners
		s_collision_bsp_edge const *edge = &geometry->edges[edge_index];
		bool is_reversed = edge->reverse_surface_index == surface_index;
		points[point_count++] = geometry->vertices[edge->endpoints[is_reversed]].position;
		edge_index = edge->next_edge_indices[is_reversed];
	} while (edge_index != start_edge_index);
	return point_count;
}

// Returns true if the projected point lies inside the surface or on its boundary.
// projection_axis and is_positive_side select the coordinate order in g_projection_axis_order_table.
// A breakable surface contains no point if its breakable_index is below breakable_surface_count
// and the corresponding bit in the supplied mask is clear.
// @retail 0x1debd0
bool collision_bsp_is_inside_surface(dword const *intact_surface_mask, s_bsp3d const *bsp, short breakable_surface_count, long surface_index,
	short projection_axis, bool is_positive_side, point2f const *projected_point)
{
	s_bsp_surface_geometry const *geometry = (s_bsp_surface_geometry const *)bsp;
	s_bsp_collision_surface const *surface = &geometry->surfaces[surface_index];
	if (intact_surface_mask && (surface->flags & (int)k_surface_breakable_flag) &&
		(short)surface->breakable_index < breakable_surface_count &&
		!(intact_surface_mask[surface->breakable_index >> k_bit_vector_dword_shift] &
			(1 << (surface->breakable_index & k_bit_vector_dword_mask))))
		return false;

	long start_edge_index = surface->first_edge_index;
	long edge_index = start_edge_index;
	do
	{
		s_collision_bsp_edge const *edge = &geometry->edges[edge_index];
		bool is_reversed = edge->reverse_surface_index == surface_index;
		point3f const *edge_start = &geometry->vertices[edge->endpoints[is_reversed]].position;
		point3f const *edge_end = &geometry->vertices[edge->endpoints[!is_reversed]].position;
		point2f projected_start = {
			edge_start->n[g_projection_axis_order_table[projection_axis * (long)k_prism_projection_side_count + is_positive_side][0]],
			edge_start->n[g_projection_axis_order_table[projection_axis * (long)k_prism_projection_side_count + is_positive_side][1]]
		};
		point2f projected_end = {
			edge_end->n[g_projection_axis_order_table[projection_axis * (long)k_prism_projection_side_count + is_positive_side][0]],
			edge_end->n[g_projection_axis_order_table[projection_axis * (long)k_prism_projection_side_count + is_positive_side][1]]
		};

		// The projection preserves the winding. A point to the right of any edge is outside.
		point2f point_offset;
		vector2d_from_points2d(&projected_start, projected_point, &point_offset);
		point2f edge_offset;
		vector2d_from_points2d(&projected_start, &projected_end, &edge_offset);
		if (point_offset.x * edge_offset.y - edge_offset.x * point_offset.y > 0.0f)
			return false;
		edge_index = edge->next_edge_indices[is_reversed];
	} while (edge_index != start_edge_index);
	return true;
}

struct s_bsp_collision_leaf
{
	byte flags;
	byte plane_reference_count;
	word first_plane_reference;
};

/* A plane on which a leaf has surfaces, with bit 15 of plane_index set if they face its back, and the tree
   that finds the surface for a point of the plane. */
struct s_bsp_plane_reference
{
	short plane_index;
	short bsp2d_node_index;
};

struct s_bsp_leaf_planes
{
	byte node_data[8];
	long plane_count;
	plane3f *planes;
	long leaf_count;
	s_bsp_collision_leaf *leaf_cells;
	long plane_reference_count;
	s_bsp_plane_reference *plane_references;
};

CHECK_SIZE(s_bsp_leaf_planes, 0x20);

PRIVATE inline bool plane3f_axis_positive(plane3f const *plane, short axis)
{
	return plane->n.n[axis] > 0.0f;
}

// Finds the leaf surface at the plane crossing given by fraction, or returns NONE. Only must_be_inside
// requires the crossing to lie within the outline and checks the intact bits covered by a supplied mask.
// @retail 0x1dea00
long collision_bsp_find_leaf_surface(s_bsp3d const *bsp, long leaf_index, point3f const *origin,
	vector3f const *segment_offset, short breakable_surface_count, dword const *intact_surface_mask,
	long crossed_plane_index, real fraction, bool must_be_inside)
{
	s_bsp_leaf_planes const *geometry = (s_bsp_leaf_planes const *)bsp;
	s_bsp_collision_leaf const *leaf = &geometry->leaf_cells[leaf_index];
	long reference_index = leaf->first_plane_reference;
	long end_reference_index = reference_index + leaf->plane_reference_count;
	for (; reference_index < end_reference_index; ++reference_index)
	{
		s_bsp_plane_reference const *reference = &geometry->plane_references[reference_index];
		long packed_plane_index = reference->plane_index;
		if ((packed_plane_index & k_bsp3d_plane_index_mask) == crossed_plane_index)
		{
			plane3f const *plane = &geometry->planes[crossed_plane_index];
			short projection_axis = vector3f_projection_axis(&plane->n);
			bool is_positive_side = plane3f_axis_positive(plane, projection_axis) !=
				((packed_plane_index & k_bsp3d_plane_is_reversed_flag) != 0);
			point3f crossing_point;
			crossing_point.x = segment_offset->i * fraction + origin->x;
			crossing_point.y = segment_offset->j * fraction + origin->y;
			crossing_point.z = segment_offset->k * fraction + origin->z;
			point2f projected_point = {
				crossing_point.n[g_projection_axis_order_table[projection_axis * (long)k_prism_projection_side_count + is_positive_side][0]],
				crossing_point.n[g_projection_axis_order_table[projection_axis * (long)k_prism_projection_side_count + is_positive_side][1]]
			};
			// The 2D lookup takes a mutable tree but only reads its nodes.
			long surface_index = collision_bsp2d_find_surface(
				(s_collision_bsp2d_tree *)&((s_bsp_surface_geometry const *)bsp)->bsp2d,
				reference->bsp2d_node_index, &projected_point);
			// The outline test assumes the lookup found a surface.
			if (!must_be_inside || collision_bsp_is_inside_surface(intact_surface_mask, bsp, breakable_surface_count,
				surface_index, projection_axis, is_positive_side, &projected_point))
				return surface_index;
		}
	}
	return NONE;
}

/* The back and front children are signed 24-bit indices. The child 0xffffff becomes NONE. */
struct s_bsp_collision_node
{
	short plane_index;
	byte children[k_bsp3d_child_storage_size];
};

// Returns the signed 24-bit index of the back child for side 0 or the front child for side 1.
// The load starts one byte before the child so that the shift drops the extra byte and extends the sign.
PRIVATE __forceinline long bsp3d_node_get_child(s_bsp_collision_node const *node, long side)
{
	return *(long const *)&node->children[side * (k_bsp3d_child_storage_size / 2) - 1] >> 8;
}

struct s_bsp_collision_tree
{
	long node_count;
	s_bsp_collision_node *nodes;
	long plane_count;
	plane3f *planes;
	long leaf_count;
	s_bsp_collision_leaf *leaf_cells;
	long plane_reference_count;
	s_bsp_plane_reference *plane_references;
	s_collision_bsp2d_tree bsp2d;
	long surface_count;
	s_bsp_collision_surface *surfaces;
};

CHECK_OFFSET(s_bsp_collision_tree, bsp2d, 0x20);
CHECK_OFFSET(s_bsp_collision_tree, surfaces, 0x2c);

/* Returns the dot product of the two vectors.
   The operands and terms of the dot product are in this order to match the original's code. */
PRIVATE __forceinline real vector3f_dot_product(vector3f const *a, vector3f const *b)
{
	return a->k * b->k + a->j * b->j + a->i * b->i;
}

// Traces the segment and returns true if it records a new hit.
// Visits the near side first and stops at the first accepted hit.
// A child index of NONE represents solid space. Bit 0 tests entry into solid space from a leaf.
// Bit 1 tests the reverse crossing. Bit 2 skips crossings between two leaves marked for two-sided
// surfaces. Bit 3 skips surfaces with flag bit 1, as shot and sight queries do. These surfaces
// also reject decals. Bit 4 skips breakable surfaces.
// @retail 0x1de6d0
bool __stdcall collision_bsp_trace_node(s_bsp_trace_context *context, long node_index, real start_fraction, real end_fraction)
{
	// Descend internal nodes, recursing into the near child first when the segment crosses a split plane.
	while (!(node_index & k_bsp3d_child_is_leaf_flag))
	{
		s_bsp_collision_node const *node = &context->geometry->nodes[node_index & k_bsp3d_leaf_index_mask];
		plane3f const *split_plane = &context->geometry->planes[node->plane_index];
		real origin_distance = split_plane->k * context->origin->z + split_plane->j * context->origin->y + split_plane->i * context->origin->x - split_plane->d;
		real distance_change = vector3f_dot_product(&split_plane->n, context->segment_offset);
		real start_distance = distance_change * start_fraction + origin_distance;
		real end_distance = distance_change * end_fraction + origin_distance;
		bool starts_in_front = start_distance >= 0.0f;
		bool ends_in_front = end_distance >= 0.0f;
		if (starts_in_front != ends_in_front)
		{
			bool far_side = distance_change > 0.0f;
			bool near_side = !far_side;
			real crossing_fraction = -(origin_distance / distance_change);
			if (collision_bsp_trace_node(context, bsp3d_node_get_child(node, near_side),
				start_fraction, crossing_fraction))
				return true;
			if (crossing_fraction >= context->hit_output->fraction)
				return false;
			context->crossing_plane_index = node->plane_index;
			start_fraction = crossing_fraction;
			node_index = bsp3d_node_get_child(node, far_side);
		}
		else
			node_index = bsp3d_node_get_child(node, starts_in_front);
	}

	// Classify the reached leaf and choose which side owns the crossed boundary surface, if any.
	// Inside means inside an open leaf. Outside means solid space, where the child index is NONE.
	long current_leaf_index = NONE;
	byte current_leaf_state = _bsp_trace_leaf_outside;
	bool must_be_inside = false;
	if (node_index != NONE)
	{
		current_leaf_index = node_index & k_bsp3d_leaf_index_mask;
		current_leaf_state = (context->geometry->leaf_cells[current_leaf_index].flags & k_bsp_leaf_two_sided_flag)
			? _bsp_trace_leaf_two_sided
			: _bsp_trace_leaf_inside;
	}
	dword test_flags = context->flags;
	long tested_leaf_index = NONE;
	if ((test_flags & k_bsp_trace_entering_solid_flag) &&
		(context->previous_leaf_state == _bsp_trace_leaf_inside || context->previous_leaf_state == _bsp_trace_leaf_two_sided) &&
		current_leaf_state == _bsp_trace_leaf_outside)
		tested_leaf_index = context->previous_leaf_index;
	else if ((test_flags & k_bsp_trace_leaving_solid_flag) &&
		context->previous_leaf_state == _bsp_trace_leaf_outside &&
		(current_leaf_state == _bsp_trace_leaf_inside || current_leaf_state == _bsp_trace_leaf_two_sided))
		tested_leaf_index = current_leaf_index;
	// Two leaves with two-sided surfaces can share a surface open on both sides, so the crossing needs a polygon test.
	else if (!(test_flags & k_bsp_trace_skip_two_sided_flag) &&
		context->previous_leaf_state == _bsp_trace_leaf_two_sided &&
		current_leaf_state == _bsp_trace_leaf_two_sided)
	{
		tested_leaf_index = (test_flags & k_bsp_trace_entering_solid_flag) ? context->previous_leaf_index : current_leaf_index;
		must_be_inside = true;
	}

	// Look up the crossed surface and record the hit if allowed by the flags.
	if (tested_leaf_index != NONE)
	{
		long hit_surface_index = collision_bsp_find_leaf_surface((s_bsp3d const *)context->geometry,
			tested_leaf_index, context->origin, context->segment_offset,
			context->breakable_surface_count, context->breakable_surface_mask,
			context->crossing_plane_index, start_fraction, must_be_inside);
		if (hit_surface_index != NONE)
		{
			s_bsp_collision_surface const *surface = &context->geometry->surfaces[hit_surface_index];
			if (!((surface->flags & (int)k_surface_bit_1_flag) && (test_flags & k_bsp_trace_skip_surface_bit_1_flag)) &&
				!((surface->flags & (int)k_surface_breakable_flag) && (test_flags & k_bsp_trace_skip_breakable_flag)))
			{
				context->hit_output->fraction = start_fraction;
				context->hit_output->plane = &context->geometry->planes[context->crossing_plane_index];
				context->hit_output->leaf_index = tested_leaf_index;
				context->hit_output->surface_index = hit_surface_index;
				context->hit_output->plane_index = (short)surface->plane_index;
				context->hit_output->surface_flags = surface->flags;
				context->hit_output->breakable_index = surface->breakable_index;
				context->hit_output->material_index = surface->material_index;
				return true;
			}
		}
	}

	// Append the visited leaf and advance the previous-leaf state for the next crossing.
	// After 256 leaves, each new leaf replaces the last one in the list.
	if (current_leaf_index != NONE)
	{
		if (context->hit_output->leaf_count < k_collision_bsp_index_capacity)
			context->hit_output->leaf_indices[context->hit_output->leaf_count++] = current_leaf_index;
		else
			context->hit_output->leaf_indices[k_collision_bsp_index_capacity - 1] = current_leaf_index;
	}
	context->previous_leaf_index = current_leaf_index;
	context->previous_leaf_state = current_leaf_state;
	return false;
}

/* The state of a search with a sphere. plane_stack holds the planes that the sphere cuts on the way to a
   leaf, in the form of s_bsp_plane_reference::plane_index. dominant_axis, projection_side and
   projected_center belong to the plane whose surfaces are being tested. */
struct s_bsp_sphere_query
{
	s_bsp_surface_geometry const *geometry;
	short breakable_surface_count;
	dword const *breakable_surface_mask;
	point3f const *center;
	real radius;
	s_bsp_sphere_hits *hits;
	long straddled_plane_count;
	long plane_stack[k_bsp_sphere_plane_stack_limit];
	short dominant_axis;
	char projection_side;
	bool stop_at_first_leaf;
	point2f projected_center;
};

// Record a vertex, edge or surface in its hit list. Each list stores an index only once
// and drops new entries when full.
PRIVATE inline void collision_bsp_record_vertex(s_bsp_sphere_hits *hits, long vertex_index)
{
	for (short i = 0; i < hits->vertices.count; ++i)
		if (hits->vertices.indices[i] == vertex_index)
			return;
	if (hits->vertices.count < k_collision_bsp_index_capacity)
		hits->vertices.indices[hits->vertices.count++] = vertex_index;
}

PRIVATE inline void collision_bsp_record_edge(s_bsp_sphere_hits *hits, long edge_index)
{
	for (short i = 0; i < hits->edges.count; ++i)
		if (hits->edges.indices[i] == edge_index)
			return;
	if (hits->edges.count < k_collision_bsp_index_capacity)
		hits->edges.indices[hits->edges.count++] = edge_index;
}

PRIVATE inline void collision_bsp_record_surface(s_bsp_sphere_hits *hits, long surface_index)
{
	for (short i = 0; i < hits->surfaces.count; ++i)
		if (hits->surfaces.indices[i] == surface_index)
			return;
	if (hits->surfaces.count < k_collision_bsp_index_capacity)
		hits->surfaces.indices[hits->surfaces.count++] = surface_index;
}

// Returns the squared distance between two points.
// After squaring, lanes 0, 2 and 3 hold the squared X, Y and Z differences.
// The sum starts with X squared. Shuffles 0x0e and 0x39 bring Y squared and Z squared into the low lane in turn.
PRIVATE inline real point3f_distance_squared(point3f const *first_point, point3f const *second_point)
{
	real distance_squared;
	real *distance_squared_address = &distance_squared;
	__asm
	{
		mov eax, distance_squared_address
		mov ecx, first_point
		movss xmm0, dword ptr [ecx]
		movhps xmm0, qword ptr [ecx + 4]
		mov ecx, second_point
		movss xmm1, dword ptr [ecx]
		movhps xmm1, qword ptr [ecx + 4]
		subps xmm0, xmm1
		mulps xmm0, xmm0
		movss xmm2, xmm0
		shufps xmm0, xmm0, 0x0e
		addss xmm2, xmm0
		shufps xmm0, xmm0, 0x39
		addss xmm2, xmm0
		movss dword ptr [eax], xmm2
	}
	return distance_squared;
}

/* Writes the projected point to out and returns out.
   Drops the coordinate along axis and uses side to order the other two. */
real *point3f_project_along_axis(real const *point, short axis, byte side, real *out);

// Records the intact surface, edges and vertices the sphere hits. A vertex on the sphere counts, but a grazing
// edge does not. If neither test finds a hit, the projected center must lie inside the surface for it to count.
// The volatile accesses are written this way to match the original's code.
// @retail 0x1de2c0
void collision_bsp_collect_surface_hits(s_bsp_sphere_query *query, long surface_index)
{
	s_bsp_collision_surface const *surface = &query->geometry->surfaces[surface_index];
	if ((surface->flags & (int)k_surface_breakable_flag) && (short)surface->breakable_index < query->breakable_surface_count &&
		!(query->breakable_surface_mask[surface->breakable_index >> k_bit_vector_dword_shift] &
			(1 << (surface->breakable_index & k_bit_vector_dword_mask))))
		return;

	// Record vertices that lie within the sphere.
	bool touches_outline = false;
	real radius_squared = query->radius * query->radius;
	long edge_index = surface->first_edge_index;
	do
	{
		s_collision_bsp_edge const *vertex_edge = &query->geometry->edges[edge_index];
		bool vertex_edge_reversed = vertex_edge->reverse_surface_index == surface_index;
		long vertex_index = vertex_edge->endpoints[vertex_edge_reversed];
		point3f const *vertex_position = &query->geometry->vertices[vertex_index].position;
		if (point3f_distance_squared(vertex_position, query->center) <= radius_squared)
		{
			collision_bsp_record_vertex(query->hits, vertex_index);
			touches_outline = true;
		}
		edge_index = vertex_edge->next_edge_indices[vertex_edge_reversed];
	} while (edge_index != surface->first_edge_index);

	// Record edges whose segment intersects the sphere.
	edge_index = surface->first_edge_index;
	do
	{
		s_collision_bsp_edge const *segment_edge = &query->geometry->edges[edge_index];
		bool segment_edge_reversed = segment_edge->reverse_surface_index == surface_index;
		point3f const *segment_start = &query->geometry->vertices[segment_edge->endpoints[segment_edge_reversed]].position;
		point3f const *segment_end = &query->geometry->vertices[segment_edge->endpoints[!segment_edge_reversed]].position;
		vector3f segment_offset;
		segment_offset.i = segment_end->x - segment_start->x;
		segment_offset.j = segment_end->y - segment_start->y;
		segment_offset.k = segment_end->z - segment_start->z;
		if (segment_intersects_sphere(segment_start, &segment_offset, query->center, query->radius))
		{
			collision_bsp_record_edge(query->hits, edge_index);
			touches_outline = true;
		}
		edge_index = segment_edge->next_edge_indices[segment_edge_reversed];
	} while (edge_index != surface->first_edge_index);

	// If the sphere misses the outline, keep the surface only when the projected center lies inside it.
	if (!touches_outline)
	{
		long start_edge_index = surface->first_edge_index;
		s_collision_bsp_edge const *all_edges = query->geometry->edges;
		s_collision_bsp_vertex const *all_vertices = query->geometry->vertices;
		long outline_edge_index = start_edge_index;
		do
		{
			s_collision_bsp_edge const *outline_edge = &all_edges[outline_edge_index];
			bool outline_edge_reversed = outline_edge->reverse_surface_index == surface_index;
			// Volatile keeps the side index in a stack slot as in the original build.
			volatile long edge_side_index = outline_edge_reversed;
			byte side = query->projection_side;
			real const *outline_start = all_vertices[outline_edge->endpoints[outline_edge_reversed]].position.n;
			real const *outline_end = all_vertices[outline_edge->endpoints[!outline_edge_reversed]].position.n;
			long axis_order_index = *(short const volatile *)&query->dominant_axis * (long)k_prism_projection_side_count + side;
			point2f projected_start = {
				outline_start[g_projection_axis_order_table[axis_order_index][0]],
				outline_start[g_projection_axis_order_table[axis_order_index][1]]
			};
			point2f projected_end;
			point3f_project_along_axis(outline_end, query->dominant_axis, query->projection_side, &projected_end.x);
			point2f start_offset;
			point2f end_offset;
			vector2d_from_points2d(&query->projected_center, &projected_start, &start_offset);
			vector2d_from_points2d(&query->projected_center, &projected_end, &end_offset);
			if (start_offset.x * end_offset.y - end_offset.x * start_offset.y < 0.0f)
				return;
			outline_edge_index = outline_edge->next_edge_indices[edge_side_index];
		} while (outline_edge_index != start_edge_index);
	}
	collision_bsp_record_surface(query->hits, surface_index);
}

// Walks the two-dimensional tree of a plane and tests each surface that may lie within the sphere's radius.
// Every leaf reached here must name a surface.
// @retail 0x1de220
void __stdcall collision_bsp_walk_projected_sphere(s_bsp_sphere_query *query, long node_index)
{
	while (!(node_index & k_bsp2d_leaf_flag))
	{
		s_collision_bsp2d_node const *node =
			&query->geometry->bsp2d.nodes[node_index & k_bsp2d_index_mask];
		// The volatile read fixes the order of the plane calculation for the original compiler.
		real center_distance = node->normal_y * query->projected_center.y +
			node->normal_x * *(real const volatile *)&query->projected_center.x - node->distance;
		bool reaches_negative_side = center_distance <= query->radius;
		bool reaches_positive_side = center_distance >= 0.0f - query->radius;
		if (reaches_negative_side)
			collision_bsp_walk_projected_sphere(query, node->children[_bsp2d_child_negative]);
		if (!reaches_positive_side)
			return;
		node_index = node->children[_bsp2d_child_positive];
	}
	collision_bsp_collect_surface_hits(query, node_index & k_bsp2d_index_mask);
}

// Returns true if the segment hits an accepted surface before maximum_fraction.
// Records the first such hit and lists the leaves passed even on a miss.
// Traversal stops at maximum_fraction clamped to [0, 1].
// On a miss the returned fraction keeps values above 1 but replaces negative values with 0.
// Only crossings between two leaves marked for two-sided surfaces check the intact mask.
// @retail 0x1de630
bool collision_bsp_trace_segment(dword test_flags, s_collision_surface_list *bsp, s_bsp_trace_result *result,
	real maximum_fraction, long breakable_count, byte const *intact_surface_mask, point3f const *segment_start, vector3f const *segment_offset)
{
	/* The addresses are taken to match the original's code. */
	(void)&breakable_count;
	(void)&intact_surface_mask;
	(void)&segment_start;
	(void)&segment_offset;
	s_bsp_trace_context context;
	context.flags = test_flags;
	// The surface list starts with the 3D tree. Its root is node zero.
	context.geometry = (s_bsp_collision_tree const *)bsp;
	context.breakable_surface_count = (short)breakable_count;
	// The mask arrives as bytes. The surface test indexes it in 32-bit words.
	context.breakable_surface_mask = (dword const *)intact_surface_mask;
	context.origin = segment_start;
	context.segment_offset = segment_offset;
	context.hit_output = result;
	result->fraction = maximum_fraction < 0.0f ? 0.0f : maximum_fraction;
	result->leaf_count = 0;
	context.previous_leaf_index = NONE;
	context.previous_leaf_state = _bsp_trace_leaf_none;
	context.crossing_plane_index = NONE;
	real end_fraction = maximum_fraction < 0.0f ? 0.0f : (maximum_fraction > 1.0f ? 1.0f : maximum_fraction);
	return collision_bsp_trace_node(&context, 0, 0.0f, end_fraction);
}

/* Returns true if the sphere cuts this plane and the walk takes the side named by
   packed_plane_index on the way to this leaf. The index includes the side in bit 15. */
PRIVATE __forceinline bool collision_bsp_query_has_plane(s_bsp_sphere_query const *query, long packed_plane_index)
{
	for (short i = 0; i < query->straddled_plane_count; ++i)
		if (query->plane_stack[i] == packed_plane_index)
			return true;
	return false;
}

// Walks the tree to every leaf that the sphere reaches, lists the first 256 and tests each leaf's surfaces
// on the planes that the sphere cuts. With stop_at_first_leaf it only lists the first leaf.
// @retail 0x1ddea0
void __stdcall collision_bsp_walk_sphere(s_bsp_sphere_query *query, long node_index)
{
	/* The addresses are taken to match the original's code. */
	(void)&query;
	(void)&node_index;
	s_bsp_collision_tree const *tree = (s_bsp_collision_tree const *)query->geometry;
	if (!(node_index & k_bsp3d_child_is_leaf_flag))
	{
		// Prefetch both children and descend into whichever side or sides the sphere reaches.
		s_bsp_collision_node const *node = &tree->nodes[node_index];
		long back_child = bsp3d_node_get_child(node, 0);
		long front_child = bsp3d_node_get_child(node, 1);
		if (!(back_child & k_bsp3d_child_is_leaf_flag))
			_mm_prefetch((char const *)&tree->nodes[back_child], _MM_HINT_NTA);
		else if (back_child != NONE)
			_mm_prefetch((char const *)&tree->leaf_cells[back_child & k_bsp3d_leaf_index_mask], _MM_HINT_NTA);
		if (!(front_child & k_bsp3d_child_is_leaf_flag))
			_mm_prefetch((char const *)&tree->nodes[front_child], _MM_HINT_NTA);
		else if (front_child != NONE)
			_mm_prefetch((char const *)&tree->leaf_cells[front_child & k_bsp3d_leaf_index_mask], _MM_HINT_NTA);
		plane3f const *split_plane = &tree->planes[node->plane_index];
		real split_distance = split_plane->k * query->center->z + split_plane->j * query->center->y + split_plane->i * query->center->x - split_plane->d;
		bool reaches_back = split_distance < query->radius;
		bool reaches_front = split_distance > 0.0f - query->radius;
		if (reaches_front && reaches_back)
		{
			// Extend bit 15 to match the signed plane reference for the back child.
			query->plane_stack[query->straddled_plane_count++] = node->plane_index | k_bsp_plane_flipped_signed_flag;
			collision_bsp_walk_sphere(query, back_child);
			if (query->stop_at_first_leaf && query->hits->touched_leaves.count > 0)
				return;
			--query->straddled_plane_count;
			query->plane_stack[query->straddled_plane_count++] = (word)node->plane_index & k_bsp3d_plane_index_mask;
			collision_bsp_walk_sphere(query, front_child);
			if (query->stop_at_first_leaf && query->hits->touched_leaves.count > 0)
				return;
			--query->straddled_plane_count;
		}
		else
		{
			collision_bsp_walk_sphere(query, bsp3d_node_get_child(node, reaches_front));
			/* This test has no effect. Written this way to match the original's code. */
			if (query->stop_at_first_leaf && query->hits->touched_leaves.count > 0)
				return;
		}
	}
	else if (node_index != NONE)
	{
		// Record the leaf and test its surfaces on planes that the sphere straddled on the way down.
		long leaf_index = node_index & k_bsp3d_leaf_index_mask;
		s_bsp_collision_leaf const *leaf = &tree->leaf_cells[leaf_index];
		if (query->hits->touched_leaves.count < k_collision_bsp_index_capacity)
			query->hits->touched_leaves.indices[query->hits->touched_leaves.count++] = leaf_index;
		if (query->stop_at_first_leaf)
			return;

		for (long reference_index = leaf->first_plane_reference;
			reference_index < leaf->first_plane_reference + leaf->plane_reference_count;
			++reference_index)
		{
			s_bsp_collision_tree const *leaf_tree = (s_bsp_collision_tree const *)query->geometry;
			s_bsp_plane_reference const *reference = &leaf_tree->plane_references[reference_index];
			if (collision_bsp_query_has_plane(query, reference->plane_index))
			{
				plane3f const *surface_plane = &leaf_tree->planes[reference->plane_index & k_bsp3d_plane_index_mask];
				real surface_distance = surface_plane->k * query->center->z + surface_plane->j * query->center->y + surface_plane->i * query->center->x - surface_plane->d;
				real offset_to_plane = 0.0f - surface_distance;
				point3f point_on_plane;
				point_on_plane.x = offset_to_plane * surface_plane->i + query->center->x;
				point_on_plane.y = offset_to_plane * surface_plane->j + query->center->y;
				point_on_plane.z = surface_plane->k * offset_to_plane + query->center->z;
				real absolute_i = (real)fabs(surface_plane->i);
				real absolute_j = (real)fabs(surface_plane->j);
				real absolute_k = (real)fabs(surface_plane->k);
				short axis;
				if (absolute_k >= absolute_j && absolute_k >= absolute_i)
					axis = _projection_axis_z;
				else if (absolute_j >= absolute_i)
					axis = _projection_axis_y;
				else
					axis = _projection_axis_x;
				query->dominant_axis = axis;
				query->projection_side = plane3f_axis_positive(surface_plane, axis) !=
					((reference->plane_index & k_bsp3d_plane_is_reversed_flag) != 0);
				point3f_project_along_axis(point_on_plane.n, axis, query->projection_side, &query->projected_center.x);
				collision_bsp_walk_projected_sphere(query, reference->bsp2d_node_index);
			}
		}
	}
}

// Returns true if the sphere query records a surface, edge or vertex.
// The sphere must cross a splitting plane for the walk to test its surfaces. A tangent alone does not count.
// Lists the surfaces, edges and vertices it hits and the leaves it reaches, at most 256 of each.
// A clear bit in the mask marks a broken surface. Pass zero for breakable_count with a null mask.
// @retail 0x1dde10
bool collision_bsp_sphere_gather_hits(s_bsp3d const *bsp, short breakable_count, dword const *intact_surface_mask,
	point3f const *sphere_center, real sphere_radius, s_bsp_sphere_hits *sphere_hits)
{
	/* The addresses are taken to match the original's code. */
	(void)&sphere_center;
	(void)&sphere_radius;
	s_bsp_sphere_query query;
	query.geometry = (s_bsp_surface_geometry const *)bsp;
	query.breakable_surface_count = breakable_count;
	query.breakable_surface_mask = intact_surface_mask;
	query.center = sphere_center;
	query.radius = sphere_radius;
	query.hits = sphere_hits;
	query.straddled_plane_count = 0;
	query.stop_at_first_leaf = false;
	sphere_hits->touched_leaves.count = 0;
	sphere_hits->surfaces.count = 0;
	sphere_hits->edges.count = 0;
	sphere_hits->vertices.count = 0;
	collision_bsp_walk_sphere(&query, 0);
	return sphere_hits->surfaces.count > 0 || sphere_hits->edges.count > 0 || sphere_hits->vertices.count > 0;
}
