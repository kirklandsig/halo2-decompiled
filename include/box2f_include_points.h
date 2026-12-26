/* Grows a box in the plane until it holds a list of points. */

#ifndef BOX2F_INCLUDE_POINTS_H
#define BOX2F_INCLUDE_POINTS_H

struct box2f;
struct point2f;

/* Expands bounds in place to include all the supplied points while keeping the original box inside. */
void __fastcall box2f_include_points(box2f *bounds, point2f const *points, long count);

#endif
