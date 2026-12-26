// @flags /O2 /arch:SSE /Gr
/* Operations on boxes whose sides run along the axes: growing one until it holds a set of points, and listing
   its edges. */
#include "quaternion_and_segment_math.h"
#include "box_points.h"
#include "box3f_points_and_edges.h"

enum
{
	k_box3f_corner_count = 8
};

// Widens a box until it holds all the given points, and returns it.
// @retail 0x11f770
box3f *box3f_include_points(box3f *box,
	long point_count, point3f const points[])
{
	for (long i = 0; i < point_count; i++)
	{
		box3f_include_point(box, &points[i]);
	}
	return box;
}

// Lists the twelve edges of a box, each as its two corners, and returns their number. It writes all
// twelve regardless of maximum_edge_count. The rows below trace the bottom face, join it to the top
// and trace the top face.
// @retail 0x11fa40
long box3f_get_edges(box3f const *box,
	long maximum_edge_count, box3f_edge edges[])
{
	// Corner bits 0, 1 and 2 select the high x, y and z coordinates respectively.
	long edge_vertices[k_box3f_edge_count][2] =
	{
		{ 0, 2 }, { 2, 3 }, { 3, 1 }, { 1, 0 },
		{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
		{ 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 }
	};
	point3f vertices[k_box3f_corner_count];
	box3f_get_corners(box, k_box3f_corner_count, vertices);
	for (long i = 0; i < k_box3f_edge_count; i++)
	{
		edges[i][0] = vertices[edge_vertices[i][0]];
		edges[i][1] = vertices[edge_vertices[i][1]];
	}
	return k_box3f_edge_count;
}
