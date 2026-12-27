/* Expands an axis-aligned box to include points and lists its edges. */

#ifndef BOX3F_POINTS_AND_EDGES_H
#define BOX3F_POINTS_AND_EDGES_H

struct box3f;
union point3f;

/* The two ends of an edge. */
typedef point3f box3f_edge[2];
enum { k_box3f_edge_count = 12 };

/* Widens a box until it holds all the given points, and returns it. */
box3f *__fastcall box3f_include_points(box3f *box, long point_count, point3f const points[]);

/* Writes the twelve edges of the box and returns their count. The caller must provide room for all twelve
   regardless of maximum_edge_count. */
long __fastcall box3f_get_edges(box3f const *box, long maximum_edge_count, box3f_edge edges[]);

#endif
