// @flags /O2 /GL-
// Reads the vertices of a convex hull: the first one, the one farthest along a direction (the support
// vertex) or a list by index. The vertices lie in blocks of four, with a row of x, a row of y and a row of z.
// The first vertex comes from the first lane of each row and has a zero fourth component.
// Support and indexed queries use the same blocks and encode the vertex index there instead.

#include "havok_shape_vertex_layout.h"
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

// Write the first hull vertex with zero in the fourth component.
// Both records hold the coordinates as long, so the copy moves the raw bits of the floats.
// Fetching vertex zero by index would put the bits of 0.5 in that component.
// @retail 0x2fd230
void c_havok_hull_first_vertex::get(s_havok_first_shape_vertex *out) const
{
	out->x = source->first_x;
	out->y = source->first_y;
	out->z = source->first_z;
	out->w = 0;
}

CHECK_LAYOUT(offsetof(c_havok_hull_vertex_queries, blocks) == offsetof(c_model_hull_shape, blocks));

void c_model_hull_shape::get_support(__m128 const *direction, __m128 *out) const
{
	((c_havok_hull_vertex_queries const *)this)->havok_hull_get_support_vertex(direction, out);
}

void c_model_hull_shape::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_havok_hull_vertex_queries const *)this)->havok_hull_gather_indexed_vertices(indices, count, out);
}
