/* port/graphics/graphics_triangles_internal.h: triangle assembly, clipping, culling and rounding
   shared with graphics_target_draw.c, which sends the triangles to either drawing path.

     graphics_triangles.c        the list of whole triangles: assembly, lines,
                                 points, the cull
     graphics_triangles_cut.c    the cuts: near plane, eye, depth range, guard
                                 lines
     graphics_triangles_named.c  the same list as its corners' numbers, which
                                 nearly every draw takes

   The list of whole triangles and the list of corners' numbers must hold the same triangles. The first way
   tests whole triangles, the second tests each vertex early, so both use the tests below. */

#ifndef PORT_GRAPHICS_TRIANGLES_INTERNAL_H
#define PORT_GRAPHICS_TRIANGLES_INTERNAL_H

#include "graphics_stages.h"

/* what port_pixel_state's depth holds (D3DRS_ZENABLE): no depth test, or a test on the window z.
   The third value, D3DZB_USEW, is a test on w */
enum { PORT_DEPTH_DISABLED = 0, PORT_DEPTH_WINDOW_Z = 1 };

/* whether every corner has a finite place */
static inline __attribute__((always_inline)) int port_triangle_placed(struct port_triangle const *t)
{
	int i;
	for (i = 0; i < 3; i++)
		if (!isfinite(t->w[i]) || !isfinite(t->x[i]) || !isfinite(t->y[i]) || !isfinite(t->z[i]))
			return 0;
	return 1;
}

/* A triangle lies wholly in front of the eye only when every w is positive. */
static inline __attribute__((always_inline)) int port_triangle_in_front(struct port_triangle const *t)
{
	return t->w[0] > 0.0f && t->w[1] > 0.0f && t->w[2] > 0.0f;
}

/* Mark the corners at or beyond the plane where w is NEAR and return 1 if all three are inside.
   A NaN fails the comparison even when the other corners are inside. */
static inline __attribute__((always_inline)) int port_triangle_at_or_beyond(struct port_triangle const *t,
	float near, int inside[3])
{
	inside[0] = t->w[0] >= near;
	inside[1] = t->w[1] >= near;
	inside[2] = t->w[2] >= near;
	return inside[0] && inside[1] && inside[2];
}

/* Round window coordinates to the raster grid relative to the pixel center. */
static inline __attribute__((always_inline)) __m128 port_corner_stepped(__m128 at)
{
	__m128 const half = _mm_set1_ps(0.5f);
	__m128 const steps = _mm_mul_ps(_mm_sub_ps(at, half), _mm_set1_ps((float)PORT_RASTER_STEP));
	__m128 const rounded = _mm_cvtepi32_ps(_mm_cvtps_epi32(steps));
	return _mm_add_ps(_mm_mul_ps(rounded, _mm_set1_ps(1.0f / PORT_RASTER_STEP)), half);
}

/* Round window coordinates to the raster grid as port_corner_stepped does.
   Keep those outside port_snap_with's conversion range, including NaN, unchanged. */
static inline __attribute__((always_inline)) __m128 port_step_in_range(__m128 at)
{
	__m128 const near = _mm_cmplt_ps(_mm_andnot_ps(_mm_set1_ps(-0.0f), at), _mm_set1_ps(PORT_RASTER_COORDINATE_LIMIT));
	return _mm_or_ps(_mm_and_ps(near, port_corner_stepped(at)), _mm_andnot_ps(near, at));
}

/* Return twice the signed area, positive for clockwise triangles in window coordinates. */
static inline __attribute__((always_inline)) float port_triangle_signed_double_area(float x0, float y0, float x1,
	float y1, float x2, float y2)
{
	return (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
}

/* Returns 1 if the cull mode drops a triangle with these corners.
   The test uses window coordinates, with y increasing downward.
   The game draws text with mode 0x901 (interface_quad_set_material in
   render_device.cpp). Its fans run clockwise on the screen, from top
   left to top right, bottom right and bottom left (text_draw_glyph_quad).
   Since those appear on screen, 0x901 drops triangles that do not turn
   clockwise. Mode 0x900 drops clockwise triangles (cloth_draw_pass
   writes D3DCULL_CW). */
static inline __attribute__((always_inline)) int port_cull_drops(float x0, float y0, float x1, float y1, float x2,
	float y2, DWORD mode)
{
	float area = port_triangle_signed_double_area(x0, y0, x1, y1, x2, y2);
	int clockwise = area > 0.0f;
	return mode == (clockwise ? D3DCULL_CW : D3DCULL_CCW);
}

/* Return 1 for zero area with two coincident corners. Keep three distinct
   collinear corners. The game joins strips with repeated corners, accounting
   for more than two in five triangles left after culling in a level frame.
   Dropping them here saves a queue copy and a bounding box calculation. */
static inline __attribute__((always_inline)) int port_cull_coincident_corners(float x0, float y0, float x1,
	float y1, float x2, float y2)
{
	float area = port_triangle_signed_double_area(x0, y0, x1, y1, x2, y2);
	return area == 0.0f && ((x0 == x1 && y0 == y1) || (x1 == x2 && y1 == y2) || (x2 == x0 && y2 == y0));
}

/* Returns a corner's distance from one bound of the depth range. The corner is
   inside where the distance is not below 0. LO 1 takes the bound at 0, LO 0
   the one at LARGEST. The section on the depth range in
   graphics_triangles_cut.c says why it is z times w. */
static inline __attribute__((always_inline)) float port_depth_bound_distance(float z, float w, int lo, float largest)
{
	float zw = z * w;
	return lo ? zw : largest * w - zw;
}

#endif
