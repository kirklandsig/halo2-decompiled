/* The outline of a camera view or a light beam on the plane one unit in front of it. */

#ifndef PROJECTION_OUTLINE_H
#define PROJECTION_OUTLINE_H

#include "real_math_types.h"

enum { k_projection_outline_capacity = 4 };

/* The visibility search and light projections keep these corners in order around the outline. */
struct s_projection_outline
{
	long count;
	point2f points[k_projection_outline_capacity];
};

/* Writes the four corners of the rectangle into corners in order around its edges,
   starting at (x0, y0) and continuing to (x1, y0). */
static inline void rectangle_corners(box2f const *rectangle, point2f *corners)
{
	corners[0].x = rectangle->x0;
	corners[0].y = rectangle->y0;
	corners[1].x = rectangle->x1;
	corners[1].y = rectangle->y0;
	corners[2].x = rectangle->x1;
	corners[2].y = rectangle->y1;
	corners[3].x = rectangle->x0;
	corners[3].y = rectangle->y1;
}

#endif
