// @flags /O2 /GL-
// The penetration hull starts as a tetrahedron. Each expansion joins a new apex to the
// horizon, the loop of edges around the faces being replaced.

#include <xmmintrin.h>
#include "havok_referenced_objects.h"

#define k_havok_hull_face_edge_count 3

enum
{
	k_havok_tetrahedron_face_count = 4,
	k_havok_tetrahedron_edge_count = 12
};

enum
{
	_havok_hull_face_mark_unvisited = 0
};

enum
{
	_havok_hull_result_ok = 0,
	_havok_hull_result_failed = 2
};

enum
{
	k_shuffle_yyyy = 0x55,
	k_shuffle_zzzz = 0xaa
};

struct s_havok_hull_half_edge;
struct s_havok_penetration_hull_face;

// Each horizon vertex points to the outgoing edge that leads to the next vertex in the loop.
struct s_havok_hull_fan_vertex
{
	__m128 position;
	s_havok_hull_half_edge *horizon_edge;
	char unknown14[0xc];
};

struct s_havok_hull_half_edge
{
	s_havok_hull_fan_vertex const *vertex;
	s_havok_hull_half_edge *next;
	s_havok_hull_half_edge *twin;
	s_havok_penetration_hull_face *face;
};

struct s_havok_penetration_hull_face
{
	__m128 normal;
	float distance;
	s_havok_hull_half_edge edges[k_havok_hull_face_edge_count];
	char mark;

	void havok_hull_compute_face_plane();
};

struct s_havok_hull_fan_faces
{
	s_havok_penetration_hull_face **faces;
	int count;
};

// Each entry gives byte offsets to the starting vertex, the face across the edge and the
// twin edge within that face.
struct s_havok_tetrahedron_edge_layout
{
	long vertex_offset;
	long twin_face_offset;
	long twin_edge_offset;
};

static s_havok_tetrahedron_edge_layout const g_havok_tetrahedron_edges[k_havok_tetrahedron_edge_count] =
{
	{0 * (long)sizeof(s_havok_hull_fan_vertex), 2 * (long)sizeof(s_havok_penetration_hull_face), 2 * (long)sizeof(s_havok_hull_half_edge)},
	{2 * (long)sizeof(s_havok_hull_fan_vertex), 3 * (long)sizeof(s_havok_penetration_hull_face), 0 * (long)sizeof(s_havok_hull_half_edge)},
	{1 * (long)sizeof(s_havok_hull_fan_vertex), 1 * (long)sizeof(s_havok_penetration_hull_face), 0 * (long)sizeof(s_havok_hull_half_edge)},
	{0 * (long)sizeof(s_havok_hull_fan_vertex), 0 * (long)sizeof(s_havok_penetration_hull_face), 2 * (long)sizeof(s_havok_hull_half_edge)},
	{1 * (long)sizeof(s_havok_hull_fan_vertex), 3 * (long)sizeof(s_havok_penetration_hull_face), 2 * (long)sizeof(s_havok_hull_half_edge)},
	{3 * (long)sizeof(s_havok_hull_fan_vertex), 2 * (long)sizeof(s_havok_penetration_hull_face), 0 * (long)sizeof(s_havok_hull_half_edge)},
	{0 * (long)sizeof(s_havok_hull_fan_vertex), 1 * (long)sizeof(s_havok_penetration_hull_face), 2 * (long)sizeof(s_havok_hull_half_edge)},
	{3 * (long)sizeof(s_havok_hull_fan_vertex), 3 * (long)sizeof(s_havok_penetration_hull_face), 1 * (long)sizeof(s_havok_hull_half_edge)},
	{2 * (long)sizeof(s_havok_hull_fan_vertex), 0 * (long)sizeof(s_havok_penetration_hull_face), 0 * (long)sizeof(s_havok_hull_half_edge)},
	{1 * (long)sizeof(s_havok_hull_fan_vertex), 0 * (long)sizeof(s_havok_penetration_hull_face), 1 * (long)sizeof(s_havok_hull_half_edge)},
	{2 * (long)sizeof(s_havok_hull_fan_vertex), 2 * (long)sizeof(s_havok_penetration_hull_face), 1 * (long)sizeof(s_havok_hull_half_edge)},
	{3 * (long)sizeof(s_havok_hull_fan_vertex), 1 * (long)sizeof(s_havok_penetration_hull_face), 1 * (long)sizeof(s_havok_hull_half_edge)},
};

class c_havok_penetration_hull
{
public:
	char unknown0[0x1b0];
	s_havok_penetration_hull_face *faces;
	int face_count;
	char unknown1b8[0x2100 - 0x1b8];
	s_havok_hull_fan_vertex *vertices;
	int vertex_count;

	s_havok_penetration_hull_face *faces_end()
	{
		return faces + face_count;
	}

	void clear_marks();
	int havok_hull_link_horizon_fan(s_havok_hull_fan_faces const *new_faces, void const *unused, s_havok_hull_half_edge *horizon, s_havok_hull_fan_vertex const *const *apex);
	void havok_hull_build_initial_tetrahedron();
	int havok_hull_expand_with_vertex(long count, s_havok_hull_half_edge *horizon, __m128 const *position);
};

// Each triangle shares its base with a horizon edge and its sides with the adjacent triangles.
// The function fails if an edge is missing or the walk fails to close at the starting edge.
// Failure leaves completed links in place and clears the horizon.
// @retail 0x30ac50
int c_havok_penetration_hull::havok_hull_link_horizon_fan(s_havok_hull_fan_faces const *new_faces, void const *unused, s_havok_hull_half_edge *horizon, s_havok_hull_fan_vertex const *const *apex)
{
	int result = _havok_hull_result_ok;
	s_havok_hull_half_edge *edge = horizon;
	for (int i = 0; i < new_faces->count; i++)
	{
		if (edge == 0)
		{
			result = _havok_hull_result_failed;
			break;
		}
		s_havok_penetration_hull_face *face = new_faces->faces[i];
		s_havok_penetration_hull_face *following = i + 1 < new_faces->count ? new_faces->faces[i + 1] : new_faces->faces[0];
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
		face->havok_hull_compute_face_plane();
		s_havok_hull_fan_vertex *next_vertex = (s_havok_hull_fan_vertex *)edge->next->vertex;
		edge = next_vertex->horizon_edge;
		next_vertex->horizon_edge = 0;
	}
	clear_marks();
	return horizon != edge ? _havok_hull_result_failed : result;
}

// If the first vertex lies in front of the opposite face, swap the first two vertices
// throughout the tetrahedron so that all four faces point outward.
// @retail 0x30ad20
void c_havok_penetration_hull::havok_hull_build_initial_tetrahedron()
{
	s_havok_penetration_hull_face *const first_face = faces;
	// The loop recomputes its end through these references to match the original's code.
	s_havok_penetration_hull_face *const &base = faces;
	int &count = face_count;
	face_count = k_havok_tetrahedron_face_count;
	s_havok_tetrahedron_edge_layout const *entry = g_havok_tetrahedron_edges;
	for (s_havok_penetration_hull_face *face = first_face; face != base + count; face++)
	{
		s_havok_hull_half_edge *const last = face->edges + k_havok_hull_face_edge_count;
		face->edges[0].next = &face->edges[1];
		face->edges[1].next = &face->edges[2];
		face->mark = _havok_hull_face_mark_unvisited;
		face->edges[2].next = &face->edges[0];
		for (s_havok_hull_half_edge *edge = face->edges; edge < last; edge++, entry++)
		{
			edge->face = face;
			edge->vertex = (s_havok_hull_fan_vertex const *)(entry->vertex_offset + (char *)vertices);
			edge->twin = (s_havok_hull_half_edge *)((char *)faces->edges + entry->twin_face_offset + entry->twin_edge_offset);
		}
	}

	// Face 3 contains vertices 1, 2 and 3, so vertex 0 determines its orientation.
	faces[3].havok_hull_compute_face_plane();
	s_havok_hull_fan_vertex const *corners = vertices;
	s_havok_penetration_hull_face *tetrahedron = faces;
	__m128 const dot_terms = _mm_mul_ps(_mm_sub_ps(corners[0].position, corners[1].position), tetrahedron[3].normal);
	float side;
	_mm_store_ss(&side, _mm_add_ss(
		_mm_shuffle_ps(dot_terms, dot_terms, k_shuffle_zzzz),
		_mm_add_ss(_mm_shuffle_ps(dot_terms, dot_terms, k_shuffle_yyyy), dot_terms)));
	if (side > 0.0f)
	{
		tetrahedron[2].edges[0].vertex = &corners[1];
		tetrahedron[1].edges[0].vertex = &corners[1];
		tetrahedron[0].edges[0].vertex = &corners[1];
		s_havok_hull_fan_vertex const *const first_vertex = vertices;
		tetrahedron[3].edges[0].vertex = first_vertex;
		tetrahedron[1].edges[1].vertex = first_vertex;
		tetrahedron[0].edges[2].vertex = first_vertex;
	}
	s_havok_penetration_hull_face *face = faces;
	for (int remaining = k_havok_tetrahedron_face_count; remaining != 0; remaining--)
	{
		face->havok_hull_compute_face_plane();
		face++;
	}
}
