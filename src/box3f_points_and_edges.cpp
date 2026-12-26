// @flags /O2 /arch:SSE /Gr
/* Operations on boxes along the axes: growing one until it holds a set of points, and listing its edges. */
#include "base_definitions.h"
#include "quaternion_and_segment_math.h"
#include "box_points.h"
#include "box3f_points_and_edges.h"

enum
{
	k_box3f_corner_count = 8,
	k_box3f_edge_count = 12
};

typedef point3f rectangle3d_edge[2];

// Widens a box until it holds all the given points, and returns it.
// @retail 0x11f770
box3f *box3f_include_points(box3f *rectangle,
	long point_count, point3f const points[])
{
	for (long i = 0; i < point_count; i++)
	{
		box3f_include_point(rectangle, &points[i]);
	}
	return rectangle;
}

// Lists the twelve edges of a box as pairs of points and returns their number. It always writes all twelve;
// maximum_edge_count is not used.
// @retail 0x11fa40
long box3f_get_edges(box3f const *rectangle,
	long maximum_edge_count, rectangle3d_edge edges[])
{
	/* corners as box3f_get_corners numbers them: bit 0 is the high x, bit 1 the high y, bit 2 the high z */
	long edge_vertices[k_box3f_edge_count][2] =
	{
		{ 0, 2 }, { 2, 3 }, { 3, 1 }, { 1, 0 },
		{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
		{ 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 }
	};
	point3f vertices[k_box3f_corner_count];
	box3f_get_corners(rectangle, k_box3f_corner_count, vertices);
	for (long i = 0; i < k_box3f_edge_count; i++)
	{
		edges[i][0] = vertices[edge_vertices[i][0]];
		edges[i][1] = vertices[edge_vertices[i][1]];
	}
	return k_box3f_edge_count;
}
