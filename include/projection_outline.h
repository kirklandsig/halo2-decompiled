/* PROJECTION_OUTLINE.H: where a projection's view volume cuts the plane at distance 1, as a polygon at the end of the
   projection's record (planar_camera_from_view and light_shape_build_projections fill it, portal_get_projection
   copies it) */

#ifndef PROJECTION_OUTLINE_H
#define PROJECTION_OUTLINE_H

#include "real_math_types.h"

struct s_projection_outline
{
	long count;
	point2f points[4];
};

/* the four corners of a rectangle, in order round it (expanded in planar_camera_from_view and
   light_shape_build_projections) */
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
