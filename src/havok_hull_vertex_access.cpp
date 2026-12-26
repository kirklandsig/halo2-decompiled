// @flags /O2 /GL-
// The first hull vertex comes from the first lane of each coordinate row and has a zero fourth
// component. Support and indexed queries use the same blocks and encode the vertex index instead.

#include "havok_vertex_id.h"
#include "convex_hull_shape.h"
#include "layout_checks.h"
#include "havok_hull_vertex_queries.h"

struct s_havok_hull_coordinate_rows
{
	long first_x;
	long unknown4[3];
	long first_y;
	long unknown14[3];
	long first_z;
};

struct s_havok_first_shape_vertex
{
	long x;
	long y;
	long z;
	long w;
};

class c_havok_hull_first_vertex
{
public:
	char unknown0[0x30];
	s_havok_hull_coordinate_rows *source;

	void get(s_havok_first_shape_vertex *out) const;
};

// Fetching vertex zero by index would put the bits of 0.5 in the fourth component.
// @retail 0x2fd230
void c_havok_hull_first_vertex::get(s_havok_first_shape_vertex *out) const
{
	out->x = source->first_x;
	out->y = source->first_y;
	out->z = source->first_z;
	out->w = 0;
}

CHECK_LAYOUT(offsetof(c_havok_hull_vertex_queries, blocks) == offsetof(c_shape_array_members, blocks));

void c_shape_array_members::get_support(__m128 const *direction, __m128 *out) const
{
	((c_havok_hull_vertex_queries const *)this)->havok_hull_get_support_vertex(direction, out);
}

void c_shape_array_members::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_havok_hull_vertex_queries const *)this)->havok_hull_gather_indexed_vertices(indices, count, out);
}
