// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "quaternion_and_segment_math.h"
#include "box_points.h"

long box3f_get_corners(box3f const *rectangle,
	long maximum_vertex_count, point3f vertices[]);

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

// Lists the twelve edges of a box as pairs of points.
// @retail 0x11fa40
long box3f_get_edges(box3f const *rectangle,
	long maximum_edge_count, rectangle3d_edge edges[])
{
	long edge_vertices[12][2] =
	{
		{ 0, 2 }, { 2, 3 }, { 3, 1 }, { 1, 0 },
		{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
		{ 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 }
	};
	point3f vertices[8];
	box3f_get_corners(rectangle, 8, vertices);
	/* Retail always emits twelve edges; the capacity argument is unused. */
	for (long i = 0; i < 12; i++)
	{
		edges[i][0] = vertices[edge_vertices[i][0]];
		edges[i][1] = vertices[edge_vertices[i][1]];
	}
	return 12;
}
