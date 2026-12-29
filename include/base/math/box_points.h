/* Small inline operations on boxes along the axes: growing one to hold a point, and finding its center. */

#ifndef BOX_POINTS_H
#define BOX_POINTS_H

#include "real_math_types.h"
#include "quaternion_and_segment_math.h"

/* Grows the box to hold the point. box2f_include_points does this for a list of points. */
static inline void box2f_include_point(box2f *box, point2f const *point)
{
	if (box->x0 > point->x)
		box->x0 = point->x;
	if (point->x > box->x1)
		box->x1 = point->x;
	if (box->y0 > point->y)
		box->y0 = point->y;
	if (point->y > box->y1)
		box->y1 = point->y;
}

/* Grows the box to hold the point. box3f_include_points does this for a list of points. */
static inline void box3f_include_point(box3f *box, point3f const *point)
{
	if (box->x0 > point->x)
		box->x0 = point->x;
	if (point->x > box->x1)
		box->x1 = point->x;
	if (box->y0 > point->y)
		box->y0 = point->y;
	if (point->y > box->y1)
		box->y1 = point->y;
	if (box->z0 > point->z)
		box->z0 = point->z;
	if (point->z > box->z1)
		box->z1 = point->z;
}

static inline void box3f_center(box3f const *box, point3f *center)
{
	center->x = (box->x1 + box->x0) * 0.5f;
	center->y = (box->y1 + box->y0) * 0.5f;
	center->z = (box->z1 + box->z0) * 0.5f;
}

#endif
