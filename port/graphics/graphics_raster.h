/* port/graphics/graphics_raster.h: triangles: put together from vertices, cut and culled
   (graphics_triangles.c), and drawn by the software rasteriser with its queue and threads
   (graphics_raster.c). */
#ifndef PORT_GRAPHICS_RASTER_H
#define PORT_GRAPHICS_RASTER_H

#include <string.h>

#include "graphics_vertex.h"

struct port_lod_planes;      /* graphics_pixel.h */
struct port_pixel_state;     /* graphics_pixel.h */
struct port_target;          /* graphics_target.h */

/* a triangle in the window: its corners' places and colours, and what the
   pixel stage reads at them (the second colour, the texture coordinates) */
struct port_triangle
{
	float x[3], y[3];
	float z[3], w[3];            /* the position output's z and w (the depth test) */
	float color[3][4];
	float specular[3][4];
	float texture[3][4][4];
	float fog[3];                /* the fog output's first part */
};

/* the stipple pattern the game has set (32 rows of 32 pixels), each row's bits turned round, so that a
   column's bit is its number. 1 where a draw made now goes through it: the stipple is on and the pattern
   has a hole. The game keeps it on for all of its objects' draws, nearly all of them under a pattern with
   no hole, which are drawn as without it */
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
		DWORD word = pattern[k];
		word = (word >> 1 & 0x55555555u) | (word & 0x55555555u) << 1;
		word = (word >> 2 & 0x33333333u) | (word & 0x33333333u) << 2;
		word = (word >> 4 & 0x0f0f0f0fu) | (word & 0x0f0f0f0fu) << 4;
		rows[k] = __builtin_bswap32(word);
	}
	return 1;
}

/* a triangle of three vertices, and of the three at these places among VERTICES */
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

/* the triangles of a primitive's vertices (a list, a strip, a fan, a list
   of quads; a list or a strip of lines, each line two triangles a
   stroke_width wide (port_line_triangles); a list of points, each point a
   square of two triangles, with stage 3's texture coordinates across it
   when sprites is set (port_point_triangles)), at most room of them (a
   list of n vertices makes at most 2n) */
unsigned port_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_triangle *out, unsigned room, float stroke_width, int sprites);
/* the kind of a strip of quads, by the graphics unit's own numbers (points
   1, quads 8), which the game's fog layers are given in (weather_layer_draw) */
#define PORT_PRIMITIVE_QUADSTRIP 9
/* whether the cull mode applies to a primitive's kind: triangles and
   quads; lines and points are drawn whichever way they turn */
int port_primitive_culled(D3DPRIMITIVETYPE primitive);
/* the triangles port_assemble makes of the list and the cull leaves, in
   their order, as their three vertices' numbers in it (12 bytes for 348),
   and those dropped counted as the cull counts them; made: how many (0:
   the cull dropped them all). 0, and nothing counted, where a cut could
   touch the draw or it is none of triangles: then port_assemble makes it.
   places has room for room of them (a list of n vertices makes at most
   n) */
int port_assemble_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	unsigned (*places)[3], unsigned room, unsigned *made);
/* the same with the cut triangles too, from the draw's different vertices
   and the order it names them in (graphics_triangles.c says what is answered) */
int port_assemble_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count, struct port_pixel_state const *pixel, int pixel_on, DWORD const rectangle[4],
	unsigned (**places)[3], unsigned made[5]);
unsigned port_named_inside(unsigned made);
int port_named_on(void);
/* the software rasteriser: the triangles into the target's memory, within
   the rectangle x0, y0 to x1, y1 (not included), the colour word's bytes
   that mask covers alone; the pixels written. With a pixel stage (not
   NULL) each pixel goes through it: textures, the pixel program, the
   alpha test and the blend (graphics_pixel.c). */
unsigned long port_raster(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel);
/* the processors the program may run on */
long port_raster_processors(void);
/* graphics_queue.c's wait until every draw port_raster has queued is drawn. The device calls it
   through port_raster_wait before anything reads or writes memory a queued draw may still write, or
   reads what it counts: a software clear, the swizzled target's copy in rows (taken and given
   back), a visibility test's count, the present and the frame file, the locks of a texture, a cube
   map's face, a volume, a palette and a surface, the device's and a resource's busy calls and the
   callbacks, and the backend's reads and writes of the memory */
void port_raster_finish(void);
/* the pixels of the queue's draws already drawn that
   port_target_counts.pixels does not have yet (it takes them at a wait for
   every draw), without a wait, for the notes. The device's thread calls
   it */
unsigned long port_raster_queued_pixels(void);
/* a software clear taken in the queue's order, between the draws
   queued before and after it (1 when it is queued: the device then
   neither waits nor sets the pixels; 0 when it is not: the device waits
   and clears itself), and the wait for the queued draws and clears that
   read or write some memory alone (a resource's, at its busy test) */
int port_raster_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color);
void port_raster_wait_memory(void const *bits, size_t bytes);
/* a target's pixels copied in the queue's order (the present's frame for the
   window, the device's thread going on meanwhile), and the wait until the copy
   is whole */
int port_raster_copy(struct port_target const *target, void *out, unsigned long *ticket);
void port_raster_copy_wait(unsigned long ticket);
/* a visibility test's draw left in the queue and a swizzled
   target's two copies made in the queue's order, so that neither stops the
   device's thread until every queued draw is drawn.
   port_raster_visibility_later: 1 says the device takes a test's count
   after the draw (graphics_visibility.c says so at each test's clear,
   while the software path alone draws); 0, a test's draw is drawn at once
   and port_raster answers its count.
   port_raster_visibility_queued: asked right after port_raster, 1 (once)
   when that draw went into the queue with its count still to come.
   port_raster_visibility_read: the next finished count, in the draws'
   order, with the serial of the test it belongs to (1 when it gave one).
   port_raster_visibility_wait: returns when the last queued draw of the
   test with that serial is drawn (0: of any test).
   port_raster_swizzled_open: the copy of a swizzled target into rows,
   queued; ROWS is then the target to draw on.
   port_raster_swizzled_close: the copy back, queued. Each answers 1 when
   queued and 0 when not: the device then waits and copies itself. */
void port_raster_visibility_later(int on);
int port_raster_visibility_queued(void);
int port_raster_visibility_read(unsigned long *serial, unsigned long *pixels);
void port_raster_visibility_wait(unsigned long serial);
int port_raster_swizzled_open(struct port_target const *swizzled, struct port_target *rows);
int port_raster_swizzled_close(struct port_target const *swizzled, struct port_target const *rows);
/* the triangles the cull mode keeps (D3DRS_CULLMODE: 0 none, 0x901 drops
   those whose corners turn anticlockwise on the screen, 0x900 those that
   turn clockwise), packed to the front; how many are left */
unsigned port_cull(struct port_triangle *triangles, unsigned count, DWORD mode);
/* the triangles cut at the near plane (w at least near): those wholly
   before it dropped, those across it cut into one or two, into out (room
   for twice count); how many are left */
unsigned port_clip_near(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near);
/* the draws with no depth test cut at the eye's plane
   (graphics_triangles.c): 1 when a triangle has a corner of no finite place
   or one not past PORT_EYE_NEAR; the triangles with such a corner left
   out, the rest cut where w reaches PORT_EYE_NEAR, into out (room for
   twice count); how many are left */
#define PORT_EYE_NEAR (1.0f / 65536.0f)
int port_eye_cut_needed(struct port_triangle const *triangles, unsigned count);
unsigned port_clip_eye(struct port_triangle const *triangles, unsigned count, struct port_triangle *out);
/* the triangles cut at the depth range on z, the window z from 0 to largest
   (D3DRS_DEPTHCLIPCONTROL's bit 0 with the depth test on z): the cut is made
   before the division, so every part at or behind the eye goes too; those
   wholly outside dropped, into out (room for four times count) through between
   (room for twice count); how many are left */
unsigned port_clip_depth_range(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	struct port_triangle *between, float largest);
/* the guard lines: a triangle with a corner more than PORT_GUARD pixels
   from the window's first pixel in x or in y is cut there (graphics_triangles.c),
   so the drawing backend's host device, whose viewport reaches
   PORT_HOST_VIEWPORT_HALF pixels each way, cuts none itself.
   port_guard_count: how many of the triangles are cut (each into five at
   most); port_clip_guard: all of them into out (room for count plus four
   times that number), the cut ones as their pieces; how many are left */
#define PORT_HOST_VIEWPORT_HALF 2048
#define PORT_GUARD 2047.0f
unsigned port_guard_count(struct port_triangle const *triangles, unsigned count, float guard);
unsigned port_clip_guard(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float guard);
/* the check's map of close calls (graphics_raster.c; NULL without the check,
   when nothing is kept): a byte for each pixel of a target's first
   PORT_CLOSE_SIDE columns and rows, with a bit set where the software path
   decided a pixel on values close to the other side: its alpha within a step of
   the alpha test's reference (1) or within four (8), its depth within a step of
   the near plane's test (2) or of the far plane (16), its depth a step from the
   depth it was compared with (4); and where it blended a pixel with the
   target's (32: the host device blends in its own steps, so the colour check
   counts the pixels a step apart under it apart). The two paths' filtered
   texels and weighed colours can be one step apart, in places up to four, and
   their depths one, so at such a pixel one path can keep what the other drops.
   A mark is the frame's, not a draw's: any draw of the frame may have set it,
   so the check also counts how many pixels carry each mark (how much a mark
   under a depth that differs can say). It notes whether a depth that differs
   lies on one (graphics_vulkan.c), then clears the map. */
#define PORT_CLOSE_SIDE 1024
#define PORT_CLOSE_ALPHA 1u
#define PORT_CLOSE_CLIP 2u
#define PORT_CLOSE_DEPTH 4u
#define PORT_CLOSE_ALPHA_FOUR 8u
#define PORT_CLOSE_FAR 16u
#define PORT_CLOSE_BLEND 32u
extern unsigned char *port_close_map;
/* whether a triangle's colours and texture coordinates are weighed through
   1/w: every corner before the eye and the three w not all the same */
int port_triangle_perspective(struct port_triangle const *triangle);
/* the draws shared between the drawing threads so far, and the threads
   (0 before the first large draw; graphics_bands.c) */
void port_raster_thread_counts(unsigned long *shared, unsigned *threads);
/* a triangle's texture coordinate planes on the screen: each stage's four
   coordinates' change across one pixel (x, then y), taken through the
   three corners as the rasteriser takes its planes (graphics_planes.c) */
void port_triangle_texture_planes(struct port_triangle const *triangle, float dtdx[4][4], float dtdy[4][4]);
/* a triangle's depth plane with the depth on w, as the rasteriser takes it: one
   over w at the first corner, its change across one pixel (x, then y), and the
   first corner's place less a half (x, y). One over w at the pixel in a column
   and a row is plane[0] + plane[1] * (column - plane[3]) + plane[2] * (row -
   plane[4]), in single precision and in that order; the drawing backend's
   fragment shader works the same sum from the same five numbers. */
void port_triangle_depth_plane(struct port_triangle const *triangle, float plane[5]);
/* the same five numbers with the depth on z: the window z at
   the first corner (moved by the depth offset where it is on), its change
   across one pixel, the first corner's place less a half; the depth at a
   pixel is the same sum, held at 0 and the largest and rounded to the
   24-bit word by both paths */
void port_triangle_z_plane(struct port_triangle const *triangle, struct port_pixel_state const *pixel, float plane[5]);
/* the planes of a triangle: for the stages that are on when it is weighed
   through 1/w, and for the stages a cube map or dot-product read needs;
   0 (nothing per pixel) for any other triangle */
int port_triangle_lod_planes(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes);
/* a triangle's corner to the fixed-point step both rasterisers work in:
   1/256 of a pixel, the pixel's centre at the whole step (the window's
   coordinate less a half, to the nearest step) */
#define PORT_RASTER_STEP 256
/* a colour part exactly half-way between two bytes goes to the lower:
   each part less 1/1024 of a byte's step (1 / (255 * 1024)) before it is
   rounded, in the software rasteriser and in the drawing backend's
   fragment shader alike, so the two agree where their single-precision
   weighing lands either side of the half (the bits: the same float) */
#define PORT_RASTER_NUDGE (1.0f / (255.0f * 1024.0f))
#define PORT_RASTER_NUDGE_BITS 0x36808081u
/* a corner's place in the software rasteriser's steps (PORT_RASTER_STEP
   of a pixel, the pixel's centre on the whole step); 0 for a place too far
   out to have one */
int port_raster_snap(float value, long *out);
/* a triangle's three corners' places in steps at once (each as
   port_raster_snap gives it, the rounding read once for the six); a bit
   for each place that has a step: 1, 2, 4 the corners' x, 8, 16, 32 their
   y */
unsigned port_raster_snap_corners(float const x[3], float const y[3], long step_x[3], long step_y[3]);

#endif
