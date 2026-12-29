/* Draw the band around a hill or bomb site. Its texture scrolls with game time.
   The band fades with distance from the camera. */

#ifndef HILL_RING_DRAWING_H
#define HILL_RING_DRAWING_H

#include "base_definitions.h"

struct point2f;
union point3f;

/* Draw a vertical band from center->z up by height in world units. The draw repeats the first vertex
   to close the ring. A material_tag of NONE selects the default material for the pass. The program lookup
   in material_pass_select still uses the supplied material_tag. group selects a level of detail and stage
   selects a render mode (render_modes.h). Count stage from the group's first stage and pass from that
   stage's first pass. sort_record is the render queue's record for this draw. The function
   reads it as an s_sorted_draw_record_view to get the material variant. perimeter is the sum of the edge
   lengths and sets the number of texture repeats. Horizontal distance from the camera to the center sets
   the fade range, and distance to each vertex controls the opacity there. */
void __fastcall hill_ring_draw(
	long material_tag, long group, long stage, long pass, void *sort_record, point2f const *vertices, long count,
	point3f const *center, real radius, real perimeter, point3f const *ring_color, real height);

#endif
