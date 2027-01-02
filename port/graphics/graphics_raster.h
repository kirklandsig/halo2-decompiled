/* port/graphics/graphics_raster.h: triangles, from a draw's vertices to the software drawing.
   Start with struct port_triangle. port_assemble makes a draw's triangles, and port_raster_list draws or queues them.
   The parts in their order, with the files that have them:
   - a triangle and the stipple pattern (here);
   - triangles put together, cut and culled (graphics_triangles.c, graphics_triangles_cut.c, graphics_triangles_named.c);
   - a triangle's numbers (graphics_planes.c);
   - what goes through the software path's queue: draws (graphics_queue.c), clears, copies and swizzled targets
     (graphics_queue_rows.c) and the draws of visibility tests (graphics_queue_visibility.c);
   - a pixel's color and what the backend's check asks of it (graphics_raster_plain.c). */
#ifndef PORT_GRAPHICS_RASTER_H
#define PORT_GRAPHICS_RASTER_H

#include <string.h>

#include "graphics_vertex.h"

struct port_lod_planes;      /* graphics_pixel.h */
struct port_pixel_state;     /* graphics_pixel.h */
struct port_target;          /* graphics_target.h */

/* a triangle in the window: its corners' places and colors, and what the
   pixel stage reads at them (the second color, the texture coordinates) */
struct port_triangle
{
	float x[3], y[3];
	float z[3], w[3];            /* the position output's z and w (the depth test) */
	float color[3][4];
	float specular[3][4];
	float texture[3][4][4];
	float fog[3];                /* the fog output's first part */
};

/* Writes the triangle with the corners A, B and C into OUT.
   port_triangle_of_places takes the corners by their three indices in VERTICES instead. */
static inline void port_triangle_of(struct port_triangle *out, struct port_vertex_out const *a,
	struct port_vertex_out const *b, struct port_vertex_out const *c)
{
	struct port_vertex_out const *corner[3];
	int i;
	corner[0] = a;
	corner[1] = b;
	corner[2] = c;
	for (i = 0; i < 3; i++)
	{
		out->x[i] = corner[i]->x;
		out->y[i] = corner[i]->y;
		out->z[i] = corner[i]->z;
		out->w[i] = corner[i]->w;
		memcpy(out->color[i], corner[i]->color, sizeof(out->color[i]));
		memcpy(out->specular[i], corner[i]->specular, sizeof(out->specular[i]));
		memcpy(out->texture[i], corner[i]->texture, sizeof(out->texture[i]));
		out->fog[i] = corner[i]->fog;
	}
}

static inline void port_triangle_of_places(struct port_triangle *out, struct port_vertex_out const *vertices,
	unsigned const place[3])
{
	port_triangle_of(out, &vertices[place[0]], &vertices[place[1]], &vertices[place[2]]);
}

/* Returns 1 and fills ROWS if a draw made now goes through the stipple pattern the game has set: the
   stipple is on and the pattern has a hole. Returns 0 otherwise and leaves ROWS as it is.
   The pattern is 32 rows of 32 pixels, the lowest row first. In each word the lowest byte is the leftmost,
   and in each byte the highest bit. ROWS begins with the top row, and a column's bit is its number.
   The game enables stippling for the sorted transparent queue and five render mode passes.
   A pattern with no hole is drawn as without it. */
static inline int port_stipple_rows(DWORD rows[32])
{
	DWORD const *pattern = port_graphics.stipple;
	DWORD all = ~(DWORD)0;
	int k;
	if (!pattern || !D3D__RenderState[D3DRS_STIPPLEENABLE])
		return 0;
	for (k = 0; k < 32; k++)
		all &= pattern[k];
	if (all == ~(DWORD)0)
		return 0;
	for (k = 0; k < 32; k++)
	{
		DWORD word = pattern[31 - k];
		word = (word >> 1 & 0x55555555u) | (word & 0x55555555u) << 1;
		word = (word >> 2 & 0x33333333u) | (word & 0x33333333u) << 2;
		word = (word >> 4 & 0x0f0f0f0fu) | (word & 0x0f0f0f0fu) << 4;
		rows[k] = word;
	}
	return 1;
}

/* ---- triangles from vertices (graphics_triangles.c, and by their corners' numbers graphics_triangles_named.c) ---- */

/* Builds triangles from the vertices of a primitive and returns the number
   written to out. It accepts triangle lists, strips and fans, and quad
   lists and strips. A positive line_near clips lines before widening.
   A visible segment makes two triangles unless its endpoints
   coincide after rounding down to sixteenths of a pixel or the
   width rounds to zero. It rounds stroke_width to eighths of a pixel, 511 at
   most, and takes 1 pixel for a negative width or NaN.
   Each point becomes a square of two triangles
   unless its size is zero, negative or NaN.
   When sprites is set, stage 3's texture coordinates run across the square
   (port_point_triangles). The function writes at most room triangles.
   A list of n vertices makes at most 2n triangles. */
unsigned port_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_triangle *out, unsigned room, float stroke_width, int sprites, float line_near);
/* the kind of a strip of quads, by the graphics unit's own numbers (points
   1, quads 8), which the game's fog layers are given in (weather_layer_draw) */
#define PORT_PRIMITIVE_QUADSTRIP 9
/* whether the cull mode applies to a primitive's kind: triangles and
   quads; lines and points are drawn whichever way they turn */
int port_primitive_culled(D3DPRIMITIVETYPE primitive);
/* the triangles of a draw, each as its corners' numbers among the draw's vertices */
struct port_named_triangles
{
	unsigned (*corners)[3];  /* in memory of its own, until the next draw's */
	unsigned count;
	unsigned used;           /* the draw's vertices, those that a cut added among them */
	unsigned before_guard;   /* how many the cull left, before the guard lines cut them */
	unsigned past;           /* triangles in count with all three corners more than one pixel past the same side */
	int nowhere;             /* 1 if a texture coordinate on an active stage is NaN or infinite at a vertex that has
	                            all its results. port_named_finish adds the vertices that it finishes */
};
/* Works out the results that the vertices of the first COUNT triangles still lack, such as colors, texture coordinates
   and fog (port_vertices_finish). Sets NOWHERE if one of those coordinates on an active stage is NaN or infinite.
   Call it after port_assemble_named and before anything reads more of a vertex than x, y, z and w. It does nothing for a
   draw whose vertices came whole */
void port_named_finish(struct port_named_triangles *named, unsigned count, struct port_vertex_out *vertices,
	struct port_pixel_state const *pixel, int pixel_on);
/* Builds the draw's triangles as indices into vertices. With two-sided
   lighting off, the result matches port_assemble followed by clipping,
   culling and rounding to steps of 1/256 of a pixel.

   order gives the vertex indices in drawing order. NULL uses each vertex
   once in array order. room is the capacity of vertices. Clipping adds
   vertices after the first used entries. pixel holds the draw's pixel
   state. pixel_on says whether the pixel stage runs. rectangle gives
   the left, top, right and bottom bounds.

   The vertices may have x, y, z and w alone (port_vertices_unfinished). Those
   of a triangle that needs a cut are finished here, the others are the caller's
   to finish with port_named_finish.

   Returns 1 with the triangles in out, the vertex positions rounded to
   steps and the clipping and culling counts updated.
   Returns 0 with the original vertex positions and counts restored.
   Some unfinished vertices may now have their other results. The caller
   must then use port_assemble, after port_vertices_finish_all if the
   vertices came unfinished. This happens for lines, points, a list
   with no triangle, insufficient room or a failed allocation. It also
   happens with depth on w for a nonfinite x, y, z or w at any corner
   unless the triangle lies wholly before the near plane. With depth on z
   and no depth range clipping, a nonfinite x, y, z or w or a corner at
   or behind the eye also requires the fallback. See graphics_triangles_named.c. */
int port_assemble_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count, struct port_pixel_state const *pixel, int pixel_on, DWORD const rectangle[4],
	struct port_named_triangles *out);
/* Removes triangles whose three corners lie more than one pixel past
   the same side of the rectangle. Packs the last draw's list in place
   and returns the number left. */
unsigned port_named_inside(struct port_named_triangles const *named);
/* what is counted while a draw's triangles are made (graphics_pixel.h says what
   each is), read and put back: for a list that is given up, or made twice */
struct port_triangle_counts
{
	unsigned long culled, near_cut, depth_range_cut, eye_cut, eye_placeless, guard_cut;
};
void port_triangle_counts_read(struct port_triangle_counts *to);
void port_triangle_counts_set(struct port_triangle_counts const *from);
/* Removes the triangles that the cull mode drops and those with two corners
   at one place. Packs the rest to the front and returns how many are left.
   MODE is D3DRS_CULLMODE: 0 drops none, 0x901 those whose corners do not
   turn clockwise on the screen, 0x900 those that do. Only the triangles that
   the mode drops are counted. */
unsigned port_cull(struct port_triangle *triangles, unsigned count, DWORD mode);

/* The cuts (graphics_triangles_cut.c). Each puts what is left of the triangles into out and answers how
   many that is: those wholly outside go, those across the cut may become several.

   At the near plane (w at least near): out has room for twice count */
unsigned port_clip_near(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near);
/* at the eye's plane, where w reaches PORT_EYE_NEAR, for draws with no depth
   test and before the depth range cut on z. Both paths clip before culling.
   Projection mirrors corners behind the eye through the screen center, so
   joining projected corners across the eye draws the wrong part of the screen.
   A nonfinite x, y, z or w at any corner rules out the whole triangle.
   Out has room for twice count. port_eye_cut_needed: 1 when any triangle
   has a corner of either kind */
#define PORT_EYE_NEAR (1.0f / 65536.0f)
int port_eye_cut_needed(struct port_triangle const *triangles, unsigned count);
unsigned port_clip_eye(struct port_triangle const *triangles, unsigned count, struct port_triangle *out);
/* Clips the triangles to the window's z range from zero to largest and returns the number left.
   It cuts at the eye's plane first, then at both depth bounds before division.
   Out needs room for eight triangles per input triangle and between for four. */
unsigned port_clip_depth_range(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	struct port_triangle *between, float largest);
/* at the guard lines, PORT_GUARD pixels from the window's first pixel in x
   and in y, so that the drawing backend's host device, whose viewport reaches
   PORT_HOST_VIEWPORT_HALF pixels each way, cuts none itself.
   port_guard_count: how many of the triangles are cut (each into five at
   most); port_clip_guard: out has room for count plus four times that number */
#define PORT_HOST_VIEWPORT_HALF 2048
#define PORT_GUARD 2047.0f
unsigned port_guard_count(struct port_triangle const *triangles, unsigned count, float guard);
unsigned port_clip_guard(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float guard);

/* ---- a triangle's numbers (graphics_planes.c) ---- */

/* Both rasterizers use 256 steps per pixel. Subtract half a pixel from
   the window coordinate so pixel centers fall at whole pixel positions.
   Round to a whole step in the current rounding mode, normally to the
   nearest step with ties to even. */
#define PORT_RASTER_STEP 256
/* a triangle's three corners in those steps; a bit for each place that is not
   too far out to have one: 1, 2, 4 the corners' x, 8, 16, 32 their y */
unsigned port_raster_snap_corners(float const x[3], float const y[3], long step_x[3], long step_y[3]);
/* whether a triangle's colors and texture coordinates are weighed through
   1/w: every corner before the eye and the three w not all the same */
int port_triangle_perspective(struct port_triangle const *triangle);
/* a triangle's texture coordinate planes on the screen: each stage's four
   coordinates' change across one pixel, in x and in y */
void port_triangle_texture_planes(struct port_triangle const *triangle, float dtdx[4][4], float dtdy[4][4]);
/* a triangle's depth plane with the depth on w: one over w at the first
   corner, its change across one pixel (x, then y), and the first corner's
   place less a half (x, y). One over w at the pixel in a column and a row is
   plane[0] + plane[1] * (column - plane[3]) + plane[2] * (row - plane[4]), in
   single precision and in that order; the drawing backend's fragment shader
   works the same sum from the same five numbers */
void port_triangle_depth_plane(struct port_triangle const *triangle, float plane[5]);
/* the same five numbers with the depth on z: the window z in the place of
   one over w, moved by the depth offset where that is on. Both paths hold the
   depth at a pixel at 0 and the largest and round it to the 24-bit word */
void port_triangle_z_plane(struct port_triangle const *triangle, struct port_pixel_state const *pixel, float plane[5]);
/* the planes from which a triangle's level of detail is worked out at each
   pixel: for the stages that are on when it is weighed through 1/w, and for
   the stages a cube map or dot-product read needs; 0 (nothing per pixel) for
   any other triangle */
int port_triangle_lod_planes(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes);

/* ---- the software path's draws (graphics_queue.c, graphics_queue_rows.c, graphics_queue_visibility.c) ----

   The device's thread calls all of these. Drawing threads process each
   band's work in queue order. A waiting thread can help them (graphics_queue.h).
   A call that queues a clear
   or copy answers 1. With 0 nothing was queued, and the device waits and
   does that work itself. */

/* a draw's triangles for the path that draws them: written out, or (triangles
   NULL) by their corners' numbers among its vertices */
struct port_triangle_list
{
	struct port_triangle const *triangles;
	struct port_vertex_out const *vertices;
	unsigned const (*corners)[3];
	unsigned count;
	unsigned used;           /* how many vertices there are; not read with the triangles written out */
};
/* Draws the triangles into the target within [x0, x1) by [y0, y1).
   The mask selects the color bytes to update. Half-resolution drawing
   can copy the whole resulting word to neighboring pixels.
   If pixel is not NULL,
   the pixel stage handles textures, the pixel program, the alpha test
   and blending (graphics_pixel.c).
   Returns the visibility count for an immediate draw or a queued draw
   that this call waits for to get its count. Passing pixels count even
   if nothing is written. A draw with a deferred count returns 0.
   Its pixels count at the next wait for all queued draws. The visibility
   check can make that wait here and still return 0. */
unsigned long port_raster_list(struct port_target const *target, struct port_triangle_list const *list,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel);
/* Draws an array of triangles into the target's rectangle, writing only the color bytes covered by mask.
   Returns the number of pixels that pass the tests even if nothing is written,
   or zero when the count is deferred (see port_raster_list above). */
static inline unsigned long port_raster(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_triangle_list const list = { triangles, NULL, NULL, count, 0 };
	return port_raster_list(target, &list, x0, y0, x1, y1, mask, pixel);
}
/* the wait until every queued draw is drawn. The device calls it through
   port_raster_wait (graphics_target.c) where it needs every draw finished
   before it touches the memory or reads the counts. A clear or copy may
   itself be queued. A resource's lock or busy test may wait for its memory
   alone, a visibility test for its draws and the present or frame file for
   its copy */
void port_raster_finish(void);
/* Returns 1 if no drawing thread has started and the cache has never kept a texture level or a written range.
   A draw that runs on the device's thread with the cache off can leave this true.
   Asking counts as a wait. From the first one on, draws may be queued. */
int port_raster_unused(void);
/* Waits through the last queued draw, clear or copy that touches the
   specified memory. A resource lock or busy test uses this wait.
   NULL or zero bytes waits for all queued work. */
void port_raster_wait_memory(void const *bits, size_t bytes);
/* the pixels of the queue's draws already drawn that
   port_target_counts.pixels does not have yet (it takes them at a wait for
   every draw), without a wait, for the notes */
unsigned long port_raster_queued_pixels(void);
/* a clear of a rectangle, queued: the bytes that mask covers set to color's.
   A return of 1 means the queue handles the clear in draw order.
   On 0 the device waits for queued draws and clears the rectangle itself. */
int port_raster_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color);
/* Queues a copy of the presented frame for the window or the frame file.
   OUT must have room for all the target's pixels at four bytes per pixel.
   Returns 1 and sets TICKET on success. The queue owns OUT until
   port_raster_copy_wait returns for that ticket.
   Returns 0 if the copy cannot be queued. The caller must then wait for
   queued draws before reading the target itself. */
int port_raster_copy(struct port_target const *target, void *out, unsigned long *ticket);
void port_raster_copy_wait(unsigned long ticket);
/* a visibility test's draws, queued with their counts to come.
   port_raster_visibility_later: 1 lets the queue defer a test's count
   if the setting and the draw allow it. graphics_visibility.c asks for
   this at each test's clear while the software path alone draws.
   With 0, port_raster_list waits for the count if it queues the draw.
   port_raster_visibility_queued: asked after port_raster_list, 1 (once)
   when that draw went into the queue with its count still to come.
   port_raster_visibility_read: the next finished count, in the draws'
   order, with the serial of the test it belongs to (1 when it gave one).
   port_raster_visibility_wait: returns when the last queued draw of the
   test with that serial is drawn (0: of any test) */
void port_raster_visibility_later(int on);
int port_raster_visibility_queued(void);
int port_raster_visibility_read(unsigned long *serial, unsigned long *pixels);
void port_raster_visibility_wait(unsigned long serial);
/* a swizzled target's pixels copied into rows, queued, ROWS then the target
   to draw on; and the copy back, queued */
int port_raster_swizzled_open(struct port_target const *swizzled, struct port_target *rows);
int port_raster_swizzled_close(struct port_target const *swizzled, struct port_target const *rows);
/* the processors the calling thread may run on, or the host's online
   processor count if that is unknown (graphics_threads.c), the draws
   retired so far that used more than one band, and the drawing threads
   (0 before the queue starts its threads, graphics_bands.c) */
long port_raster_processors(void);
void port_raster_thread_counts(unsigned long *shared, unsigned *threads);
/* The device's thread says so before it sleeps until a blank of the display (1) and when it has woken (0).
   If the queue has a spare drawing thread, it lets that thread work meanwhile (graphics_threads.c). */
void port_raster_device_sleeps(int asleep);
/* The calling thread's x87 control word and whether both x87 and SSE round to nearest (graphics_planes.c).
   On other processors the port builds the x87 word from the current rounding mode. */
unsigned short port_raster_x87_control(void);
int port_raster_both_nearest(void);

/* ---- a pixel's color and the backend's check (graphics_raster_plain.c) ---- */

/* With rounding to nearest, a color part halfway between two bytes goes to the lower:
   each part less 1/1024 of a byte's step (1 / (255 * 1024)) before it is
   rounded, in the software rasterizer and in the drawing backend's
   fragment shader alike, so the two agree where their single-precision
   weighing lands either side of the half */
#define PORT_RASTER_NUDGE (1.0f / (255.0f * 1024.0f))

/* The check's map of close calls: a byte for each pixel of a target's first
   PORT_CLOSE_SIDE columns and rows (NULL without the check). The two paths'
   filtered texels and weighed colors can be one step apart, in places up to
   four, and their depths one, so where the software path decided a pixel on a
   value close to the other side, one path can keep what the other drops.
   A bit can be set before the test runs, by any draw of the frame.
   The color check clears the blend marks. For depths more than a step
   apart the depth check notes the first matching mark, if any. It counts
   pixels with each depth or alpha mark, then clears the map (vulkan/check.h). */
#define PORT_CLOSE_SIDE 1024
#define PORT_CLOSE_ALPHA 1u        /* the alpha within a step of the alpha test's reference */
#define PORT_CLOSE_CLIP 2u         /* the depth within a step of the near plane's test */
#define PORT_CLOSE_DEPTH 4u        /* the depth a step from the stored depth before testing */
#define PORT_CLOSE_ALPHA_FOUR 8u   /* the alpha two to four steps from the reference */
#define PORT_CLOSE_FAR 16u         /* the depth within a step of the far plane */
#define PORT_CLOSE_BLEND 32u       /* software blended the color, even if a later test rejects it */
extern unsigned char *port_close_map;

#endif
