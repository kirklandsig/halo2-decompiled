// @flags /O2 /GL-
// Havok (third-party physics library): building triangle faces on a hull, a
// fan of new faces from an apex over a loop of horizon edges, and the four
// faces of the starting tetrahedron.
#include <xmmintrin.h>
#include "reference_counted_2d88a0.h"

struct s_havok_hull_half_edge;
struct s_havok_penetration_hull_face;

// a hull vertex: its position, and a horizon edge leaving it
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
	s_havok_hull_half_edge edges[3];
	char mark;

	void havok_hull_compute_face_plane();
};

struct s_havok_hull_fan_faces
{
	s_havok_penetration_hull_face **faces;
	int count;
};

// one edge of the starting tetrahedron, as byte offsets: of its vertex in
// the vertex array, and of its twin's face and of the twin within that face
struct s_havok_tetrahedron_edge_layout
{
	long vertex_offset;
	long twin_face_offset;
	long twin_edge_offset;
};

// vertex, face and edge sizes are 0x20, 0x50 and 0x10 bytes
static s_havok_tetrahedron_edge_layout const g_tetrahedron_edges_413700[12] =
{
	{0 * 0x20, 2 * 0x50, 2 * 0x10},
	{2 * 0x20, 3 * 0x50, 0 * 0x10},
	{1 * 0x20, 1 * 0x50, 0 * 0x10},
	{0 * 0x20, 0 * 0x50, 2 * 0x10},
	{1 * 0x20, 3 * 0x50, 2 * 0x10},
	{3 * 0x20, 2 * 0x50, 0 * 0x10},
	{0 * 0x20, 1 * 0x50, 2 * 0x10},
	{3 * 0x20, 3 * 0x50, 1 * 0x10},
	{2 * 0x20, 0 * 0x50, 0 * 0x10},
	{1 * 0x20, 0 * 0x50, 1 * 0x10},
	{2 * 0x20, 2 * 0x50, 1 * 0x10},
	{3 * 0x20, 1 * 0x50, 1 * 0x10},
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

// each new face gets one horizon edge, the next horizon edge's start and the
// apex; its sides are joined to the neighbouring new faces. Returns 2 when
// the horizon runs out or doesn't close back on its first edge.
// @retail 0x30ac50
int c_havok_penetration_hull::havok_hull_link_horizon_fan(s_havok_hull_fan_faces const *new_faces, void const *unused, s_havok_hull_half_edge *horizon, s_havok_hull_fan_vertex const *const *apex)
{
	int result = 0;
	s_havok_hull_half_edge *edge = horizon;
	for (int i = 0; i < new_faces->count; i++)
	{
		if (edge == 0)
		{
			result = 2;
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
	return horizon != edge ? 2 : result;
}

// the four faces over the first four vertices, wound outwards: when the
// first vertex lies in front of the last face, three corners swap vertices
// the faces and the face count are read through references, so that the end
// of the loop is built from the members again on every pass
// @retail 0x30ad20
void c_havok_penetration_hull::havok_hull_build_initial_tetrahedron()
{
	s_havok_penetration_hull_face *const first_face = faces;
	s_havok_penetration_hull_face *const &base = faces;
	int &count = face_count;
	face_count = 4;
	s_havok_tetrahedron_edge_layout const *entry = g_tetrahedron_edges_413700;
	for (s_havok_penetration_hull_face *face = first_face; face != base + count; face++)
	{
		s_havok_hull_half_edge *const last = face->edges + 3;
		face->edges[0].next = &face->edges[1];
		face->edges[1].next = &face->edges[2];
		face->mark = 0;
		face->edges[2].next = &face->edges[0];
		for (s_havok_hull_half_edge *edge = face->edges; edge < last; edge++, entry++)
		{
			edge->face = face;
			edge->vertex = (s_havok_hull_fan_vertex const *)(entry->vertex_offset + (char *)vertices);
			edge->twin = (s_havok_hull_half_edge *)((char *)faces->edges + entry->twin_face_offset + entry->twin_edge_offset);
		}
	}
	faces[3].havok_hull_compute_face_plane();
	s_havok_hull_fan_vertex const *corners = vertices;
	s_havok_penetration_hull_face *tetrahedron = faces;
	__m128 const offset = _mm_mul_ps(_mm_sub_ps(corners[0].position, corners[1].position), tetrahedron[3].normal);
	float side;
	_mm_store_ss(&side, _mm_add_ss(_mm_shuffle_ps(offset, offset, 0xaa), _mm_add_ss(_mm_shuffle_ps(offset, offset, 0x55), offset)));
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
	for (int count = 4; count != 0; count--)
	{
		face->havok_hull_compute_face_plane();
		face++;
	}
}
