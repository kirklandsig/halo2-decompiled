/* Expands an axis-aligned box to include points and lists its edges. */

#ifndef BOX3F_POINTS_AND_EDGES_H
#define BOX3F_POINTS_AND_EDGES_H

struct box3f;
union point3f;

typedef point3f rectangle3d_edge[2];
enum { k_box3f_edge_count = 12 };

/* Widens a box until it holds all the given points, and returns it. */
box3f *__fastcall box3f_include_points(box3f *rectangle, long point_count, point3f const points[]);

/* Always writes all twelve edges, regardless of maximum_edge_count. */
long __fastcall box3f_get_edges(box3f const *rectangle, long maximum_edge_count, rectangle3d_edge edges[]);

#endif
