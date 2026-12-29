// @flags /O2 /GL-
// Reads the vertices of a convex hull: the first one, the one farthest along a direction (the support
// vertex) or a list by index. The vertices lie in blocks of four, with a row of x, a row of y and a row of z.
// The first vertex comes from the first lane of each row and has a zero fourth component.
// Support and indexed queries use the same blocks and encode the vertex index there instead.

#include "physlib_shape_vertex_layout.h"
#include "convex_hull_shape.h"
#include "layout_checks.h"
#include "physlib_hull_vertex_queries.h"

// The start of the first block of four vertices: the row of x, the row of y and the first z.
// The coordinates are floats. They stand as long here because the function below only copies their bits.
struct s_physlib_hull_coordinate_rows
{
	long first_x;
	long other_x[3];
	long first_y;
	long other_y[3];
	long first_z;
};

// One vertex, as the bits of four floats.
struct s_physlib_first_shape_vertex
{
	long x;
	long y;
	long z;
	long w;
};

// Writes the first hull vertex with zero in the fourth component.
// Fetching vertex zero by index would put the bits of 0.5 in that component.
// @retail 0x2fd230
void c_physlib_hull_first_vertex::get(s_physlib_first_shape_vertex *out) const
{
	out->x = source->first_x;
	out->y = source->first_y;
	out->z = source->first_z;
	out->w = 0;
}

CHECK_LAYOUT(offsetof(c_physlib_hull_vertex_queries, blocks) == offsetof(c_model_hull_shape, blocks));

// Writes the vertex farthest along direction, with its index in the low bits of the fourth component.
void c_model_hull_shape::get_support(__m128 const *direction, __m128 *out) const
{
	((c_physlib_hull_vertex_queries const *)this)->physlib_hull_get_support_vertex(direction, out);
}

// Writes count vertices in the order of indices, each with its index in the low bits of the fourth component.
void c_model_hull_shape::gather(unsigned short const *indices, int count, __m128 *out) const
{
	((c_physlib_hull_vertex_queries const *)this)->physlib_hull_gather_indexed_vertices(indices, count, out);
}
