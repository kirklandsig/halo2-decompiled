// @flags /O2 /GL-
// The penetration hull starts as a tetrahedron. Each expansion joins a new apex to the
// horizon, the loop of edges around the faces being replaced.

#include "physlib_matrix_compare.h"
#include "physlib_penetration_hull.h"
#include "physlib_referenced_objects.h"

enum
{
	k_physlib_tetrahedron_face_count = 4,
	k_physlib_tetrahedron_edge_count = 12
};

enum
{
	_physlib_hull_result_ok = 0,
	_physlib_hull_result_failed = 2
};

// Each entry gives byte offsets to the starting vertex, the face across the edge and the
// twin edge within that face.
struct s_physlib_tetrahedron_edge_layout
{
	long vertex_offset;
	long twin_face_offset;
	long twin_edge_offset;
};

static s_physlib_tetrahedron_edge_layout const g_physlib_tetrahedron_edges[k_physlib_tetrahedron_edge_count] =
{
	{0 * (long)sizeof(s_physlib_hull_fan_vertex), 2 * (long)sizeof(s_physlib_penetration_hull_face), 2 * (long)sizeof(s_physlib_hull_half_edge)},
	{2 * (long)sizeof(s_physlib_hull_fan_vertex), 3 * (long)sizeof(s_physlib_penetration_hull_face), 0 * (long)sizeof(s_physlib_hull_half_edge)},
	{1 * (long)sizeof(s_physlib_hull_fan_vertex), 1 * (long)sizeof(s_physlib_penetration_hull_face), 0 * (long)sizeof(s_physlib_hull_half_edge)},
	{0 * (long)sizeof(s_physlib_hull_fan_vertex), 0 * (long)sizeof(s_physlib_penetration_hull_face), 2 * (long)sizeof(s_physlib_hull_half_edge)},
	{1 * (long)sizeof(s_physlib_hull_fan_vertex), 3 * (long)sizeof(s_physlib_penetration_hull_face), 2 * (long)sizeof(s_physlib_hull_half_edge)},
	{3 * (long)sizeof(s_physlib_hull_fan_vertex), 2 * (long)sizeof(s_physlib_penetration_hull_face), 0 * (long)sizeof(s_physlib_hull_half_edge)},
	{0 * (long)sizeof(s_physlib_hull_fan_vertex), 1 * (long)sizeof(s_physlib_penetration_hull_face), 2 * (long)sizeof(s_physlib_hull_half_edge)},
	{3 * (long)sizeof(s_physlib_hull_fan_vertex), 3 * (long)sizeof(s_physlib_penetration_hull_face), 1 * (long)sizeof(s_physlib_hull_half_edge)},
	{2 * (long)sizeof(s_physlib_hull_fan_vertex), 0 * (long)sizeof(s_physlib_penetration_hull_face), 0 * (long)sizeof(s_physlib_hull_half_edge)},
	{1 * (long)sizeof(s_physlib_hull_fan_vertex), 0 * (long)sizeof(s_physlib_penetration_hull_face), 1 * (long)sizeof(s_physlib_hull_half_edge)},
	{2 * (long)sizeof(s_physlib_hull_fan_vertex), 2 * (long)sizeof(s_physlib_penetration_hull_face), 1 * (long)sizeof(s_physlib_hull_half_edge)},
	{3 * (long)sizeof(s_physlib_hull_fan_vertex), 1 * (long)sizeof(s_physlib_penetration_hull_face), 1 * (long)sizeof(s_physlib_hull_half_edge)},
};

// Links one triangle per horizon edge into a fan around the apex and returns zero on success.
// A missing edge or a walk that fails to close at the starting edge returns 2.
// Failure leaves completed links in place and clears the horizon.
// @retail 0x30ac50
int c_physlib_penetration_hull::physlib_hull_link_horizon_fan(s_physlib_hull_fan_faces const *new_faces, void const *unused_horizon_edge_count, s_physlib_hull_half_edge *horizon, s_physlib_hull_fan_vertex const *const *apex)
{
	int result = _physlib_hull_result_ok;
	s_physlib_hull_half_edge *edge = horizon;
	for (int i = 0; i < new_faces->count; i++)
	{
		if (edge == 0)
		{
			result = _physlib_hull_result_failed;
			break;
		}
		s_physlib_penetration_hull_face *face = new_faces->faces[i];
		s_physlib_penetration_hull_face *following = i + 1 < new_faces->count ? new_faces->faces[i + 1] : new_faces->faces[0];
		face->edges[0].face = face;
		face->edges[1].face = face;
		face->edges[2].face = face;
		face->edges[1].next = &face->edges[2];
		face->edges[2].next = &face->edges[0];
		face->edges[0].next = &face->edges[1];

		// Edge 0 runs opposite the surviving horizon edge. Edges 1 and 2 run to and from the apex.
		face->edges[0].vertex = edge->next->vertex;
		face->edges[1].vertex = edge->vertex;
		face->edges[2].vertex = *apex;
		edge->twin = &face->edges[0];
		face->edges[0].twin = edge;
		following->edges[1].twin = &face->edges[2];
		face->edges[2].twin = &following->edges[1];
		face->physlib_hull_compute_face_plane();
		// The edge holds a const vertex pointer, but the hull owns the temporary horizon links.
		s_physlib_hull_fan_vertex *next_vertex = (s_physlib_hull_fan_vertex *)edge->next->vertex;
		edge = next_vertex->horizon_edge;
		next_vertex->horizon_edge = 0;
	}
	clear_face_marks_and_horizon_edges();
	return horizon != edge ? _physlib_hull_result_failed : result;
}

// Builds the four faces of the tetrahedron, links their edges and computes their planes.
// If the first vertex lies in front of the opposite face, the first two vertices
// trade places throughout the tetrahedron so that all four faces point outward.
// @retail 0x30ad20
void c_physlib_penetration_hull::physlib_hull_build_initial_tetrahedron()
{
	s_physlib_penetration_hull_face *const first_face = faces;
	// The loop recomputes its end through these references to match the original's code.
	s_physlib_penetration_hull_face *const &base = faces;
	int &count = face_count;
	face_count = k_physlib_tetrahedron_face_count;
	s_physlib_tetrahedron_edge_layout const *entry = g_physlib_tetrahedron_edges;
	for (s_physlib_penetration_hull_face *face = first_face; face != base + count; face++)
	{
		s_physlib_hull_half_edge *const last = face->edges + k_physlib_hull_face_edge_count;
		face->edges[0].next = &face->edges[1];
		face->edges[1].next = &face->edges[2];
		face->mark = _physlib_hull_face_mark_unvisited;
		face->edges[2].next = &face->edges[0];
		for (s_physlib_hull_half_edge *edge = face->edges; edge < last; edge++, entry++)
		{
			edge->face = face;
			edge->vertex = (s_physlib_hull_fan_vertex const *)(entry->vertex_offset + (char *)vertices);
			edge->twin = (s_physlib_hull_half_edge *)((char *)faces->edges + entry->twin_face_offset + entry->twin_edge_offset);
		}
	}

	// Face 3 contains vertices 1, 2 and 3, so vertex 0 determines its orientation.
	faces[3].physlib_hull_compute_face_plane();
	s_physlib_hull_fan_vertex const *corners = vertices;
	s_physlib_penetration_hull_face *tetrahedron = faces;
	__m128 const dot_terms = _mm_mul_ps(_mm_sub_ps(corners[0].position, corners[1].position), tetrahedron[3].normal);
	float side;
	_mm_store_ss(&side, _mm_add_ss(
		_mm_shuffle_ps(dot_terms, dot_terms, k_physlib_splat_z),
		_mm_add_ss(_mm_shuffle_ps(dot_terms, dot_terms, k_physlib_splat_y), dot_terms)));
	if (side > 0.0f)
	{
		tetrahedron[2].edges[0].vertex = &corners[1];
		tetrahedron[1].edges[0].vertex = &corners[1];
		tetrahedron[0].edges[0].vertex = &corners[1];
		s_physlib_hull_fan_vertex const *const first_vertex = vertices;
		tetrahedron[3].edges[0].vertex = first_vertex;
		tetrahedron[1].edges[1].vertex = first_vertex;
		tetrahedron[0].edges[2].vertex = first_vertex;
	}
	s_physlib_penetration_hull_face *face = faces;
	for (int remaining = k_physlib_tetrahedron_face_count; remaining != 0; remaining--)
	{
		face->physlib_hull_compute_face_plane();
		face++;
	}
}
