// @flags /O2 /GL-
// The horizon separates faces to replace from those that stay on the penetration hull.
// Each boundary vertex records its outgoing edge so the new triangles can follow the loop.

#include <xmmintrin.h>

struct s_havok_hull_face_mark
{
	char unknown0[0x44];
	bool flag;
	char unknown45[0xb];
};

struct s_havok_hull_vertex_mark
{
	char unknown0[0x10];
	long horizon_edge;
	char unknown14[0xc];
};

struct s_havok_penetration_hull_face;

struct s_havok_hull_half_edge
{
	__m128 const *vertex;
	s_havok_hull_half_edge const *next;
	s_havok_hull_half_edge const *twin;
	s_havok_penetration_hull_face *face;
};

// A zero mark means the face is unvisited. The search saves the plane test result on each visit.
struct s_havok_penetration_hull_face
{
	__m128 normal;
	float distance;
	s_havok_hull_half_edge edges[3];
	char mark;
};

struct s_havok_hull_boundary_vertex
{
	__m128 position;
	s_havok_hull_half_edge const *edge;
};

class c_havok_hull_clipping_plane
{
public:
	int havok_hull_clip_projection_interval(__m128 const *point, float *low, float *high) const;
};

class c_havok_penetration_hull
{
public:
	float low;
	float high;
	s_havok_penetration_hull_face **face_pointers;
	int face_pointer_count;
	char unknown10[0x1b0 - 0x10];
	s_havok_hull_face_mark *faces;
	int face_count;
	char unknown1b8[0x2100 - 0x1b8];
	s_havok_hull_vertex_mark *vertices;
	int vertex_count;

	void clear_marks();
	int havok_hull_collect_horizon_edges(int *count, s_havok_hull_half_edge const **found, s_havok_penetration_hull_face *face, __m128 const *point);
};

// Reset both the face marks and the outgoing horizon edges before another walk.
// @retail 0x30a810
void c_havok_penetration_hull::clear_marks()
{
	int i;
	for (i = 0; i < face_count; i++)
	{
		faces[i].flag = false;
	}
	for (i = 0; i < vertex_count; i++)
	{
		vertices[i].horizon_edge = 0;
	}
}

// Follow faces marked 1 and collect edges on their neighbors marked 2. Mark 4 means the
// projection interval is empty and ends the search with result 2. The last edge found
// serves as the starting edge for the new triangles.
// @retail 0x30a880
int c_havok_penetration_hull::havok_hull_collect_horizon_edges(int *count, s_havok_hull_half_edge const **found, s_havok_penetration_hull_face *face, __m128 const *point)
{
	int result = 0;
	for (int i = 0; i < 3; i++)
	{
		s_havok_hull_half_edge const *twin = face->edges[i].twin;
		s_havok_penetration_hull_face *next = twin->face;
		if (!next->mark)
		{
			char const mark = (char)((c_havok_hull_clipping_plane const *)next)->havok_hull_clip_projection_interval(point, &low, &high);
			next->mark = mark;
			if (mark == 1)
			{
				result = havok_hull_collect_horizon_edges(count, found, next, point);
				if (result == 2)
				{
					break;
				}
			}
			else if (mark == 4)
			{
				result = 2;
				break;
			}
		}
		if (next->mark == 2)
		{
			((s_havok_hull_boundary_vertex *)twin->vertex)->edge = twin;
			(*count)++;
			*found = twin;
		}
	}
	// Give discarded faces the largest distance and return them to the pool for reuse.
	face->distance = 3.40282347e+38f;
	face_pointers[face_pointer_count] = face;
	face_pointer_count++;
	return result;
}
