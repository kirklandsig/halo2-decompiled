/* port/graphics/graphics_triangles_internal.h: what the three files that turn
   a draw's vertices into triangles share:

     graphics_triangles.c        the list of whole triangles: assembly, lines,
                                 points, the cull
     graphics_triangles_cut.c    the cuts: near plane, eye, depth range, guard
                                 lines
     graphics_triangles_named.c  the same list as its corners' numbers, which
                                 nearly every draw takes

   Each test that decides about a triangle stands here once. The shorter ways
   ask it early and the longer one late, and both must get the same answer. */

#ifndef PORT_GRAPHICS_TRIANGLES_INTERNAL_H
#define PORT_GRAPHICS_TRIANGLES_INTERNAL_H

#include "graphics_stages.h"

/* the cull mode: the game draws its text and its screen rectangles with
   0x901 (interface_quad_set_material, render_visibility_lists.cpp) as quads and fans whose corners
   go round clockwise on the screen (text_draw_glyph_quad: top left, top right,
   bottom right, bottom left; solid_rectangle_draw the same), and those are
   drawn: so 0x901 drops the triangles that turn the other way, and 0x900
   (cloth_draw_pass writes it as 0x901 - 1) those that turn clockwise. The
   turn is taken from the corners in the window, y downwards. 1 when the mode
   drops a triangle with these corners */
static inline __attribute__((always_inline)) int port_cull_drops(float x0, float y0, float x1, float y1, float x2,
	float y2, DWORD mode)
{
	float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
	int clockwise = area > 0.0f;
	return (mode == D3DCULL_CCW && !clockwise) || (mode == D3DCULL_CW && clockwise);
}

/* 1 for a triangle with two corners at one place, whose area (0 for each of
   them) covers nothing. The game's strips are stitched together with them: more
   than two in five of the triangles the cull leaves in a level's frame, each of
   which would be copied into the queue and looked at for its box */
static inline __attribute__((always_inline)) int port_cull_no_area(float x0, float y0, float x1, float y1, float x2,
	float y2)
{
	float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
	return area == 0.0f && ((x0 == x1 && y0 == y1) || (x1 == x2 && y1 == y2) || (x2 == x0 && y2 == y0));
}

/* a corner's distance from a bound of the depth range, inside where it is not
   below 0: LO 1 the bound at 0, LO 0 the one at LARGEST (port_clip_depth_range
   says why it is z times w) */
static inline __attribute__((always_inline)) float port_depth_bound_distance(float z, float w, int lo, float largest)
{
	float zw = z * w;
	return lo ? zw : largest * w - zw;
}

#endif
