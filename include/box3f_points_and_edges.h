/* Operations on boxes along the axes: growing one until it holds a set of points, and listing its edges. */

#ifndef BOX3F_POINTS_AND_EDGES_H
#define BOX3F_POINTS_AND_EDGES_H

struct box3f;
union point3f;

/* Widens a box until it holds all the given points, and returns it. */
box3f *__fastcall box3f_include_points(box3f *rectangle, long point_count, point3f const points[]);

#endif
