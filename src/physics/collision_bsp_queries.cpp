// @flags /O2 /arch:SSE /Gr
/* Queries of a collision BSP, the tree of planes whose leaves lead to the surfaces of a level or a model: the
   outline of a surface, the first surface that a segment hits, and what a sphere touches.
   Each split puts points on its plane in the front child. An open leaf lists planes
   whose 2D trees locate candidate surfaces. NONE in the 3D tree means solid space.
   Start at collision_bsp_trace_segment or collision_bsp_sphere_gather_hits near the end. */

#include "base_definitions.h"
#include "segment_sphere.h"
#include "real_math_types.h"
#include "globals.h"
#include "projection_axis.h"
#include <limits.h>
#include <xmmintrin.h>
#include "collision_bsp_queries.h"
#include "bit_vector.h"
#include "collision_flags.h"
#include "collision_bsp2d.h"
#include "collision_shape_tests.h"
#include "structure_geometry.h"
#include "port_differences.h"

#define k_bsp_leaf_two_sided_flag 1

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

struct s_bsp_collision_leaf
{
	byte flags;
	byte plane_reference_count;
	word first_plane_reference;
};

/* A leaf's surface plane and 2D tree root. Bit 15 marks the back of the plane.
   The tree gives a candidate surface or NONE without checking the outline. */
struct s_bsp_plane_reference
{
	short plane_index;
	short bsp2d_node_index;
};

/* The collision queries read s_bsp3d as eight counts paired with pointers.
   This view names the leaf and boundary arrays. A surface stores its plane and
   first edge as unsigned words. Each node's plane field indexes planes. */
struct s_bsp_collision_tree
{
	long node_count;
	s_bsp3d_node *nodes;
	long plane_count;
	plane3f *planes;
	long leaf_count;
	s_bsp_collision_leaf *leaf_cells;
	long plane_reference_count;
	s_bsp_plane_reference *plane_references;
	s_collision_bsp2d_tree bsp2d;
	long surface_count;
	s_bsp_collision_surface *surfaces;
	long edge_count;
	s_collision_bsp_edge *edges;
	long vertex_count;
	s_collision_bsp_vertex *vertices;
};

CHECK_SIZE(s_bsp_collision_tree, 0x40);
CHECK_OFFSET(s_bsp_collision_tree, nodes, 4);
CHECK_OFFSET(s_bsp_collision_tree, planes, 0xc);
CHECK_OFFSET(s_bsp_collision_tree, leaf_cells, 0x14);
CHECK_OFFSET(s_bsp_collision_tree, plane_references, 0x1c);
CHECK_OFFSET(s_bsp_collision_tree, bsp2d, 0x20);
CHECK_OFFSET(s_bsp_collision_tree, bsp2d.nodes, 0x24);
CHECK_OFFSET(s_bsp_collision_tree, surfaces, 0x2c);
CHECK_OFFSET(s_bsp_collision_tree, edges, 0x34);
CHECK_OFFSET(s_bsp_collision_tree, vertices, 0x3c);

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
	s_bsp_collision_tree const *geometry = (s_bsp_collision_tree const *)bsp;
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
	s_bsp_collision_tree const *geometry = (s_bsp_collision_tree const *)bsp;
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

		// The projected vertices run counterclockwise. A point to the right of any edge is outside.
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

// Returns true if the plane normal points along the positive side of the projection axis.
PRIVATE inline bool plane3f_axis_positive(plane3f const *plane, short axis)
{
	return plane->n.n[axis] > 0.0f;
}

// Finds the surface of a leaf that the segment hits as it crosses a plane, and returns its index or NONE.
// The segment crosses the plane crossed_plane_index at fraction. Only the leaf's references to that plane
// count, and each 2D lookup returns a candidate surface index or NONE.
// With must_be_inside, each lookup must return a valid surface index.
// With must_be_inside, a candidate must also pass collision_bsp_is_inside_surface, which checks the outline
// and any applicable intact bit. Without it, the first matching reference decides, even if its lookup
// returns NONE.
// @retail 0x1dea00
long collision_bsp_find_leaf_surface(s_bsp3d const *bsp, long leaf_index, point3f const *origin,
	vector3f const *segment_offset, short breakable_surface_count, dword const *intact_surface_mask,
	long crossed_plane_index, real fraction, bool must_be_inside)
{
	s_bsp_collision_tree const *geometry = (s_bsp_collision_tree const *)bsp;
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
			long surface_index = collision_bsp2d_find_surface((s_collision_bsp2d_tree *)&geometry->bsp2d,
				reference->bsp2d_node_index, &projected_point);
			// The outline test assumes the lookup found a surface.
			if (!must_be_inside || collision_bsp_is_inside_surface(intact_surface_mask, bsp, breakable_surface_count,
				surface_index, projection_axis, is_positive_side, &projected_point))
				return surface_index;
		}
	}
	return NONE;
}

// Returns the signed 24-bit index of the back child for side 0 or the front child for side 1.
// The value 0xffffff becomes NONE, the solid side of a boundary.
// The load starts one byte before the child so that the shift drops the extra byte and extends the sign.
PRIVATE __forceinline long bsp3d_node_get_child(s_bsp3d_node const *node, long side)
{
	return *(long const *)&node->children[side * (k_bsp3d_child_storage_size / 2) - 1] >> CHAR_BIT;
}

/* Returns the dot product of the two vectors.
   The operands and terms of the dot product are in this order to match the original's code. */
PRIVATE __forceinline real vector3f_dot_product(vector3f const *a, vector3f const *b)
{
	return a->k * b->k + a->j * b->j + a->i * b->i;
}

// Traces the segment interval near side first and returns true at the first accepted hit.
// Bits 0 and 1 test entry into and exit from solid space (child index NONE). Bit 2 skips crossings
// between two leaves marked for two-sided surfaces. Bit 3 skips surfaces with
// k_surface_shot_pass_through_flag and bit 4 breakable surfaces.
// @retail 0x1de6d0
bool __stdcall collision_bsp_trace_node(s_bsp_trace_context *context, long node_index, real start_fraction, real end_fraction)
{
	// Descend internal nodes, recursing into the near child first when the segment crosses a split plane.
	while (!(node_index & k_bsp3d_child_is_leaf_flag))
	{
		s_bsp3d_node const *node = &context->geometry->nodes[node_index & k_bsp3d_leaf_index_mask];
		plane3f const *dividing_plane = &context->geometry->planes[node->plane];
		real origin_distance = dividing_plane->k * context->origin->z + dividing_plane->j * context->origin->y + dividing_plane->i * context->origin->x - dividing_plane->d;
		real distance_change = vector3f_dot_product(&dividing_plane->n, context->segment_offset);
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
			context->crossing_plane_index = node->plane;
			start_fraction = crossing_fraction;
			node_index = bsp3d_node_get_child(node, far_side);
		}
		else
			node_index = bsp3d_node_get_child(node, starts_in_front);
	}

	// Classify the space reached here. Inside and two_sided mean open space, outside means solid (NONE).
	// Then choose the leaf whose surfaces to test, the one on the open side of the crossing. Between two leaves
	// marked for two-sided surfaces, the flags decide. NONE means that this crossing needs no test.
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
			if (!((surface->flags & (int)k_surface_shot_pass_through_flag) && (test_flags & k_bsp_trace_skip_shot_pass_through_flag)) &&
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

	// List open leaves, replacing the last entry after 256. Save the current state for the next crossing.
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
   projected_center belong to the plane whose surfaces are being tested. The projection
   drops the axis with the largest absolute normal component and orders the other two
   so the outline runs counterclockwise. */
struct s_bsp_sphere_query
{
	s_bsp_collision_tree const *geometry;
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

// Records a vertex once. A full list drops further indices.
PRIVATE inline void collision_bsp_record_vertex(s_bsp_sphere_hits *hits, long vertex_index)
{
	for (short i = 0; i < hits->vertices.count; ++i)
		if (hits->vertices.indices[i] == vertex_index)
			return;
	if (hits->vertices.count < k_collision_bsp_index_capacity)
		hits->vertices.indices[hits->vertices.count++] = vertex_index;
}

// Records an edge once, if there is room.
PRIVATE inline void collision_bsp_record_edge(s_bsp_sphere_hits *hits, long edge_index)
{
	for (short i = 0; i < hits->edges.count; ++i)
		if (hits->edges.indices[i] == edge_index)
			return;
	if (hits->edges.count < k_collision_bsp_index_capacity)
		hits->edges.indices[hits->edges.count++] = edge_index;
}

// Records a surface once, if there is room.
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

// Records the surface, edges and vertices the sphere hits unless the mask marks the surface broken.
// A vertex on the sphere counts, but a grazing edge does not. If both tests miss,
// the projected center must lie on or inside the outline.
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

	// Record edges that start inside the sphere or enter it before their far endpoint.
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

// Returns true and records the first accepted hit before maximum_fraction.
// The walk goes no farther than maximum_fraction clamped to [0, 1].
// After a miss, result->fraction holds maximum_fraction, or zero if that is negative.
// The leaf list keeps the first 255 open leaves and the last.
// Only crossings between two leaves marked for two-sided surfaces check the intact mask.
// @retail 0x1de630
bool collision_bsp_trace_segment(dword test_flags, s_bsp3d *bsp, s_bsp_trace_result *result,
	real maximum_fraction, long breakable_count, byte const *intact_surface_mask, point3f const *segment_start, vector3f const *segment_offset)
{
	/* The addresses are taken to match the original's code. */
	(void)&breakable_count;
	(void)&intact_surface_mask;
	(void)&segment_start;
	(void)&segment_offset;
	s_bsp_trace_context context;
	context.flags = test_flags;
	// The trace uses the tree's leaf and projection tables, starting at node zero.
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

/* Returns true if the walk takes the requested side of a plane the sphere straddles.
   Pass the sign-extended plane reference. Bit 15 selects the back side. */
PRIVATE __forceinline bool collision_bsp_query_has_plane(s_bsp_sphere_query const *query, long packed_plane_index)
{
	for (short i = 0; i < query->straddled_plane_count; ++i)
		if (query->plane_stack[i] == packed_plane_index)
			return true;
	return false;
}

// Searches open leaves for surface hits and lists up to 256 leaves and 256 of each kind of hit.
// Each split tests the whole sphere, so a visited leaf can lie outside it.
// With stop_at_first_leaf, lists only the first open leaf and skips surface tests.
// @retail 0x1ddea0
void __stdcall collision_bsp_walk_sphere(s_bsp_sphere_query *query, long node_index)
{
	/* The addresses are taken to match the original's code. */
	(void)&query;
	(void)&node_index;
	s_bsp_collision_tree const *tree = query->geometry;
	if (!(node_index & k_bsp3d_child_is_leaf_flag))
	{
		// Prefetch non-solid children and visit both sides if the sphere straddles the plane.
		// The prefetch instruction takes the byte address of a node or leaf.
		s_bsp3d_node const *node = &tree->nodes[node_index];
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
		plane3f const *dividing_plane = &tree->planes[node->plane];
		real split_distance = dividing_plane->k * query->center->z + dividing_plane->j * query->center->y + dividing_plane->i * query->center->x - dividing_plane->d;
		bool reaches_back = split_distance < query->radius;
		bool reaches_front = split_distance > 0.0f - query->radius;
		if (reaches_front && reaches_back)
		{
			// Extend bit 15 to match the signed plane reference for the back child.
			query->plane_stack[query->straddled_plane_count++] = node->plane | k_bsp_plane_flipped_signed_flag;
			collision_bsp_walk_sphere(query, back_child);
			if (query->stop_at_first_leaf && query->hits->touched_leaves.count > 0)
				return;
			--query->straddled_plane_count;
			query->plane_stack[query->straddled_plane_count++] = (word)node->plane & k_bsp3d_plane_index_mask;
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
		// Record the leaf and test surfaces on the side taken at each plane the sphere straddled.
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
			// The second tree pointer matches the original's code inside the leaf loop.
			s_bsp_collision_tree const *leaf_tree = query->geometry;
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

				// The original tests the axes here in the same order as vector3f_projection_axis. Ties favor Z, then Y.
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

// Returns true if the sphere hits a surface, edge or vertex. Only planes the sphere crosses qualify.
// Lists up to 256 of each feature and 256 visited leaves, which need not overlap the sphere.
// A clear mask bit marks a broken surface. Pass zero for breakable_count with a null mask.
// @retail 0x1dde10
bool collision_bsp_sphere_gather_hits(s_bsp3d const *bsp, short breakable_count, dword const *intact_surface_mask,
	point3f const *sphere_center, real sphere_radius, s_bsp_sphere_hits *sphere_hits)
{
	/* The addresses are taken to match the original's code. */
	(void)&sphere_center;
	(void)&sphere_radius;
	s_bsp_sphere_query query;
	query.geometry = (s_bsp_collision_tree const *)bsp;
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
