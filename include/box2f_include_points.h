/* Grows a box in the plane until it holds a list of points. */

#ifndef BOX2F_INCLUDE_POINTS_H
#define BOX2F_INCLUDE_POINTS_H

struct box2f;
struct point2f;

/* The result includes the original box as well as the supplied points. */
void __fastcall box2f_include_points(box2f *bounds, point2f const *points, long count);

#endif
