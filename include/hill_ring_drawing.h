/* Draws the band that marks the edge of a hill or of a bomb site, and that scrolls and fades with the distance. */

#ifndef HILL_RING_DRAWING_H
#define HILL_RING_DRAWING_H

#include "base_definitions.h"

struct point2f;
union point3f;

/* Draw a vertical band from center->z up by height in world units. The draw repeats the first vertex
   to close the ring. A tag of NONE selects the default material. Count stage from the group's first
   stage and pass from that stage's first pass. Horizontal distance from the camera to the center sets
   the fade range, and distance to each vertex controls the opacity there. */
void __fastcall hill_ring_draw(
	long tag, long group, long stage, long pass, void *sort_record, point2f const *vertices, long count,
	point3f const *center, real radius, real perimeter, point3f const *color, real height);

#endif
