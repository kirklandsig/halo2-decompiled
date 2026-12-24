/* port/graphics/graphics_raster.c: the triangles of a draw. A primitive's
   vertices, as the vertex stage left them (graphics_program.c), become
   triangles in the window, and the software rasteriser draws them into a
   target's memory: the headless device's drawing, and the reference the
   drawing backend's pipeline is checked against (graphics_vulkan.c draws
   the same triangles, and with HALO2_PORT_GRAPHICS_CHECK every frame is
   compared byte for byte).

   The rules both follow, the common ones of the public graphics
   interfaces (the backend's device follows them itself):
   - A pixel is drawn when its centre is inside the triangle. The game's
     programs put a pixel's centre at its corner plus a half: render_view_set_constants
     adds 0.5 to the window offset it gives the program (register -85).
   - A corner's place is taken to 1/256 of a pixel (the nearest step,
     ties to the even one), as the backend's software device does.
   - A centre exactly on an edge is drawn for the triangle whose top or
     left edge it is, so two triangles that share an edge draw each pixel
     along it once.
   - The colour is the corners' colours, weighed by where the centre lies
     (plane equations through the three corners, taken from the first
     corner, in single precision), as a byte: the value times 255 to the
     nearest whole number, a value exactly half-way going to the lower
     (PORT_RASTER_NUDGE, graphics.h). The backend's device weighs in its
     own way; where the two land either side of a rounding point the byte
     differs by one (the test's frame of 300 random triangles and 21
     blended polygons: one pixel in 307,200), which the check counts apart
     from real differences.
   - A triangle whose corners have different w (a 3D draw: the game's
     programs leave w in the position output) has its colours and texture
     coordinates weighed through 1/w: each corner's share of the pixel on
     the screen times its 1/w, over the sum of the three, so a texture
     lies still on a surface that goes into the depth. The shares come
     from the same edge values that decide the pixel, so a pixel never
     gets a value from outside the triangle. With one w at all three
     corners (the text, the screen rectangles) the planes above are used.
   - A triangle with a corner far outside the window is cut at the guard
     lines first, for both paths (port_clip_guard below), so the
     backend's device is never given one it would cut itself.
   Without the pixel stage each pixel gets the colour; with it (a pixel
   program, a blend, the alpha test, the depth or the stencil test set:
   graphics_pixel.c) the stencil and depth tests come first (after the
   pixel's alpha when a failing test would change the stencil and the
   alpha test is on), the colour goes through the textures and the
   program, then the alpha test and the blend with the pixel already
   there; a pixel that passes writes its depth and its stencil operation.
   Then the colour word's bytes the game's write mask covers alone
   (D3DRS_COLORWRITEENABLE: one bit per byte of the word, 0x1010101 the
   four, 0x10101 the three colours without the alpha at the top).

   The draws are drawn on other threads than the device's, by rows: a
   target's rows are dealt round to bands, a block of PORT_RASTER_BAND_ROWS
   rows each, and a band's pixels are worked by one thread at a time, which
   goes through every triangle of the draw in order and works its own rows
   alone, with its own copy of the draw's pixel state, its own counts (added
   up after the draw) and the drawing thread's floating-point environment.
   So each pixel is worked exactly as by one thread, its tests, blend and
   writes in the draws' order, and the target's bytes are the same. A draw
   drawn at once shares its bands among the threads it wakes
   (port_raster_draw); a queued one goes to the bands' own threads ("the
   draws queued behind the device's thread" and "the queued draws drawn band
   by band" below). The threads: HALO2_PORT_RASTER_THREADS (1 for none),
   else as many as the processors this process may run on, at most
   PORT_RASTER_THREADS_AT_MOST for a draw drawn at once and
   PORT_PIPE_THREADS_AT_MOST for the queued ones, those past the sixteenth
   at work only while the host has processors for them. */

#define _GNU_SOURCE
/* this file includes itself three times at its end, with PORT_WIDE_LANES the
   width of the part after the #else there (the band walk's rows that many
   columns at a time); this is the file itself */
#ifndef PORT_WIDE_LANES

#include <fenv.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <xmmintrin.h>
#include <emmintrin.h>   /* the list copy's streaming stores */
#if defined(__i386__) || defined(__x86_64__)
#include <immintrin.h>   /* the band walk eight columns at a time */
#include <tmmintrin.h>   /* (on Windows clang's immintrin.h leaves these four out) */
#include <smmintrin.h>
#include <avxintrin.h>
#include <avx2intrin.h>
#define PORT_WIDE_EIGHT 1
#else
#define PORT_WIDE_EIGHT 0
#endif

#include "graphics.h"
#include "../runtime/host_faults.h" /* port_host_fault_stack */

/* a check's last counts at the end of a run. The port's end of a run
   (port/link/start.cpp) ends the process before the image's destructors
   run, so in the whole game a destructor of this file never does; a
   function given to atexit once the game has started does. Each check
   gives its own when its switch is first read; TOLD keeps two threads that
   read it at once from giving it twice */
static void port_raster_at_end(void (*report)(void), int *told)
{
	if (!__atomic_exchange_n(told, 1, __ATOMIC_RELAXED))
		atexit(report);
}

/* four floats, four whole numbers */
typedef float port_raster_vec __attribute__((vector_size(16)));
typedef int port_raster_ivec __attribute__((vector_size(16)));

/* ---- assembling ---- */

static void port_triangle_of(struct port_triangle *out, struct port_vertex_out const *a, struct port_vertex_out const *b,
	struct port_vertex_out const *c)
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

/* the cull mode: the game draws its text and its screen rectangles with
   0x901 (interface_quad_set_material, function_043a40) as quads and fans whose corners
   go round clockwise on the screen (text_draw_glyph_quad: top left, top right,
   bottom right, bottom left; solid_rectangle_draw the same), and those are
   drawn: so 0x901 drops the triangles that turn the other way, and 0x900
   (cloth_draw_pass writes it as 0x901 - 1) those that turn clockwise. The
   turn is taken from the corners in the window, y downwards. */
/* (the turn's test as a call of its own, the cull's and the assembly's: 1
   when the mode drops a triangle with these corners) */
static inline __attribute__((always_inline)) int port_cull_drops(float x0, float y0, float x1, float y1, float x2,
	float y2, DWORD mode)
{
	float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
	int clockwise = area > 0.0f;
	return (mode == D3DCULL_CCW && !clockwise) || (mode == D3DCULL_CW && clockwise);
}

/* 1 for a triangle with two corners at one place, whose AREA
   (port_cull_drops's, 0 for each of them) covers nothing. The game's
   strips are stitched together with them: more than two in five of the
   triangles the cull leaves in a level's frame, each of which would be
   copied into the queue and looked at for its box. port_early_drops leaves
   them out of a draw's list as it does the culled ones, under the same
   conditions (no cut can touch one). */
static inline __attribute__((always_inline)) int port_cull_no_area(float x0, float y0, float x1, float y1, float x2,
	float y2)
{
	float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
	return area == 0.0f && ((x0 == x1 && y0 == y1) || (x1 == x2 && y1 == y2) || (x2 == x0 && y2 == y0));
}

/* ---- the cull at the assembly ----

   port_assemble puts a draw's triangles together from its vertices (348
   bytes each), and the cull drops about half of them in a level's frame.
   So port_assemble leaves out, as it goes, a triangle the cull would drop:
   it is never written, and the kept ones are never moved down over it. The
   test is the cull's own (port_cull_drops, on the vertices' places, which
   are the triangle's corners bit for bit). Between the assembly and the
   cull the device may cut the list (graphics_target.c: at the near plane
   with the depth test on w, at the depth range on z with
   D3DRS_DEPTHCLIPCONTROL's bit 0, at the eye's plane with no depth test)
   and counts the triangles on z with a corner at or behind the eye. Each
   cut takes a triangle wholly inside its bound as it is, in its place in
   the order, so a triangle left out here is one that:
   - has every corner's x, y, z and w finite (the eye's cut leaves out the
     others first and counts them apart);
   - has every w at or past the eye's plane (PORT_EYE_NEAR, so above 0:
     not one of those counted on z) and, with D3DRS_ZENABLE 2, at or past
     the near plane the device will cut at (the device's plane as
     port_pixel_clip_planes reads it, 1 where it has none);
   - with D3DRS_ZENABLE 1 and the depth clip's bit set, has every corner
     inside both bounds of the depth range (port_depth_bound_distance, the
     cut's own test).
   Such a triangle reaches the cull unchanged whichever cut comes, and the
   cull drops it; left out here, the list the cull leaves is the same,
   triangle for triangle. The states are read here as the device reads
   them a few lines later, on the same thread with no call of the game's
   between. Where a list would come out empty its first triangle is put
   back for the cull to drop, so the device takes the same path for it (a
   draw with no triangle put together is counted apart). The triangles left
   out here are added to the count of culled ones.

   With the depth test on w it leaves out a second kind too: a triangle
   whose three corners all lie before the near plane, which port_clip_w
   counts and drops whole. A level's large meshes reach behind the player,
   and a draw of 3,000 such triangles that ends in no pixel was a megabyte
   written and read again. That a cut on w comes at all is port_pixel_begin's
   to say (it needs a depth target it can read, else the draw has no depth
   test), so the same is asked here. They are added to the count of those
   the near plane cut, and where nothing else is left the first of them is
   put back for the cut to drop.

   HALO2_PORT_RASTER_CULL: unset or 1, this; 0, every triangle put
   together and the cull alone drops; check, every triangle put together,
   the ones this would leave out kept beside the list, and at the cull
   each of them looked for, in order, among the triangles the cull drops:
   one not found there bit for bit is counted and told on the error output
   ("graphics: raster cull check: ..."; the counts are also in the
   "raster cull:" line of the queue's notes). */
struct port_early_cull
{
	int on;             /* 0 off, 1 leaves out, 2 the check */
	DWORD mode;         /* D3DRS_CULLMODE */
	float w_least;      /* every corner's w at least this */
	int z_range;        /* the cut at the depth range may come */
	unsigned left;      /* triangles left out so far in this list */
	unsigned none;      /* and those of them with two corners at one place */
	struct port_vertex_out const *first[3];   /* the first one left out */
	int cuts_w;         /* the cut on w comes, at the plane NEAR */
	float near;
	unsigned before;    /* triangles wholly before it left out so far */
	struct port_vertex_out const *first_before[3];
};

static int port_early_mode_value = -1;
/* the triangles left out at the assembly; the check's: those compared at
   the cull, and those of them the cull did not drop as they were */
static unsigned long port_early_left, port_early_checked, port_early_different;
/* the triangles left out with two corners at one place (the check counts
   them among those compared, and those with an area after all among the
   different) */
static unsigned long port_early_none;
/* the check's copies of the triangles the assembly would leave out */
static struct port_triangle *port_early_kept;
static unsigned port_early_kept_count, port_early_kept_room;

static void port_early_last_report(void);

static __attribute__((noinline)) int port_early_mode_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_CULL");
	int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
	port_early_mode_value = mode;
	if (mode == 2)
		port_raster_at_end(port_early_last_report, &told);
	return mode;
}

static inline __attribute__((always_inline)) int port_early_mode(void)
{
	int mode = port_early_mode_value;
	return mode >= 0 ? mode : port_early_mode_read();
}

static void port_early_report(char const *when)
{
	fprintf(stderr, "graphics: raster cull check: %s%lu triangles the assembly would leave out, %lu of them not "
		"dropped by the cull as they were\n", when, port_early_checked, port_early_different);
}

static void port_early_last_report(void)
{
	if (port_early_mode_value == 2)
		port_early_report("at the end, ");
}

/* the check, at the cull: every triangle the assembly kept a copy of is
   one the cull drops now, the same bits, in the same order */
static __attribute__((noinline)) void port_early_check(struct port_triangle const *triangles, unsigned count, DWORD mode)
{
	unsigned next = 0, i;
	unsigned long different;
	for (i = 0; i < count && next < port_early_kept_count; i++)
	{
		struct port_triangle const *t = &triangles[i];
		if ((mode == D3DCULL_CW || mode == D3DCULL_CCW) &&
			port_cull_drops(t->x[0], t->y[0], t->x[1], t->y[1], t->x[2], t->y[2], mode) &&
			!memcmp(t, &port_early_kept[next], sizeof(*t)))
			next++;
	}
	different = port_early_kept_count - next;
	port_early_checked += port_early_kept_count;
	port_early_different += different;
	port_early_kept_count = 0;
	if (different && port_early_different - different < 20)
		port_early_report("");
}

/* the check's copy of a triangle the assembly would leave out */
static __attribute__((noinline)) void port_early_keep(struct port_triangle const *triangle)
{
	if (port_early_kept_count == port_early_kept_room)
	{
		unsigned room = port_early_kept_room ? 2 * port_early_kept_room : 256;
		struct port_triangle *more = realloc(port_early_kept, (size_t)room * sizeof(*more));
		if (!more)
		{
			/* no room for the copy: told as a triangle not found */
			port_early_checked++;
			port_early_different++;
			return;
		}
		port_early_kept = more;
		port_early_kept_room = room;
	}
	port_early_kept[port_early_kept_count++] = *triangle;
}

unsigned port_cull(struct port_triangle *triangles, unsigned count, DWORD mode)
{
	unsigned kept = 0, i;
	if (port_early_mode_value == 2)
		port_early_check(triangles, count, mode);
	if (mode != D3DCULL_CW && mode != D3DCULL_CCW)
		return count;
	for (i = 0; i < count; i++)
	{
		struct port_triangle const *t = &triangles[i];
		if (port_cull_drops(t->x[0], t->y[0], t->x[1], t->y[1], t->x[2], t->y[2], mode))
		{
			port_pixel_counts.culled++;
			continue;
		}
		if (kept != i)
			triangles[kept] = triangles[i];
		kept++;
	}
	return kept;
}

/* the near plane. The game's vertex programs end in the window: x times
   the scale over w plus the centre, for x, y and z, the scale and centre
   being render_view_set_constants's registers -86 and -85 (the game's programs read
   them as constants 10 and 11 in their last instructions, the window
   transform the built-in g_vertex_shader_builtin_code ends with too). So a corner's place
   before the division is the window place less the centre, times w over
   the scale; a triangle is cut where w reaches the near plane along its
   edges (every output weighed there as well), and the pieces go back to
   the window the same way. */
#define PORT_CLIP_PARTS 29   /* x, y, z, w, colour 4, specular 4, textures 16, fog */

/* the order of an edge's two ends, by their places before the division
   (x, then y, z, w): a cut works a new corner from the end that comes
   first, so the two triangles that share an edge, which go along it in
   opposite directions, get the same corner on it and still meet there */
static int port_clip_before(float const a[PORT_CLIP_PARTS], float const b[PORT_CLIP_PARTS])
{
	int k;
	for (k = 0; k < 4; k++)
		if (a[k] != b[k])
			return a[k] < b[k];
	return 0;
}

static void port_unproject(struct port_triangle const *t, int i, float const scale[3], float const centre[3],
	float out[PORT_CLIP_PARTS])
{
	out[0] = (t->x[i] - centre[0]) * t->w[i] / scale[0];
	out[1] = (t->y[i] - centre[1]) * t->w[i] / scale[1];
	out[2] = (t->z[i] - centre[2]) * t->w[i] / scale[2];
	out[3] = t->w[i];
	memcpy(&out[4], t->color[i], 4 * sizeof(float));
	memcpy(&out[8], t->specular[i], 4 * sizeof(float));
	memcpy(&out[12], t->texture[i], 16 * sizeof(float));
	out[28] = t->fog[i];
}

static void port_project(struct port_triangle *t, int i, float const in[PORT_CLIP_PARTS], float const scale[3],
	float const centre[3])
{
	float over = 1.0f / in[3];
	t->x[i] = in[0] * scale[0] * over + centre[0];
	t->y[i] = in[1] * scale[1] * over + centre[1];
	t->z[i] = in[2] * scale[2] * over + centre[2];
	t->w[i] = in[3];
	memcpy(t->color[i], &in[4], 4 * sizeof(float));
	memcpy(t->specular[i], &in[8], 4 * sizeof(float));
	memcpy(t->texture[i], &in[12], 16 * sizeof(float));
	t->fog[i] = in[28];
}

/* the cut at the plane where w is near, each triangle cut counted in
   cuts: port_clip_near's, and port_clip_eye's for the draws with no depth
   test */
static unsigned port_clip_w(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near,
	unsigned long *cuts)
{
	float const *scale = port_graphics.vertex_constants[10], *centre = port_graphics.vertex_constants[11];
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		float corner[3][PORT_CLIP_PARTS], polygon[4][PORT_CLIP_PARTS];
		int inside[3], i, n = 0;
		for (i = 0; i < 3; i++)
			inside[i] = triangle->w[i] >= near;
		if (inside[0] && inside[1] && inside[2])
		{
			out[made++] = *triangle;
			continue;
		}
		(*cuts)++;
		if ((!inside[0] && !inside[1] && !inside[2]) || scale[0] == 0.0f || scale[1] == 0.0f || scale[2] == 0.0f)
			continue;
		for (i = 0; i < 3; i++)
			port_unproject(triangle, i, scale, centre, corner[i]);
		/* the corners past the plane, in order, and where each edge
		   crosses it */
		for (i = 0; i < 3; i++)
		{
			int j = (i + 1) % 3, k;
			if (inside[i])
				memcpy(polygon[n++], corner[i], sizeof(corner[i]));
			if (inside[i] != inside[j])
			{
				int i_first = port_clip_before(corner[i], corner[j]);
				float const *first = i_first ? corner[i] : corner[j], *second = i_first ? corner[j] : corner[i];
				float along = (near - first[3]) / (second[3] - first[3]);
				for (k = 0; k < PORT_CLIP_PARTS; k++)
					polygon[n][k] = first[k] + (second[k] - first[k]) * along;
				polygon[n][3] = near;
				n++;
			}
		}
		for (i = 1; i + 1 < n; i++)
		{
			struct port_triangle *piece = &out[made++];
			port_project(piece, 0, polygon[0], scale, centre);
			port_project(piece, 1, polygon[i], scale, centre);
			port_project(piece, 2, polygon[i + 1], scale, centre);
		}
	}
	return made;
}

unsigned port_clip_near(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float near)
{
	return port_clip_w(triangles, count, out, near, &port_pixel_counts.near_cut);
}

/* the eye's plane for the draws with no depth test. A corner at or behind
   the eye (w at or below 0) has a window place mirrored through the
   centre: drawn from the corners' window places, a triangle across the
   eye's plane would go through infinity (its corners' places joined the
   wrong way round, over the part of the screen it does not reach), and one
   wholly behind the eye would be drawn mirrored. No device draws either:
   what lies at or behind the eye has no place on the screen. The game does
   give such triangles, millions of them in the second level's draws with
   no depth test, most with corners of no number (NaN) at all.
   So, before the cull and for both paths alike: a triangle with a corner
   whose x, y, z or w is no finite number has no place and is left out;
   the rest are cut where w reaches PORT_EYE_NEAR, a little before the eye
   (no depth test gives a near plane of its own), as the near plane cuts
   them (port_clip_w): those wholly before it are left out, those across it
   cut into one or two whose new corners lie far out (the guard lines cut
   them next). A draw whose corners all lie past it is left as it is. */
int port_eye_cut_needed(struct port_triangle const *triangles, unsigned count)
{
	unsigned t;
	int i;
	for (t = 0; t < count; t++)
		for (i = 0; i < 3; i++)
			if (!(triangles[t].w[i] >= PORT_EYE_NEAR) || !isfinite(triangles[t].w[i]) ||
				!isfinite(triangles[t].x[i]) || !isfinite(triangles[t].y[i]) || !isfinite(triangles[t].z[i]))
				return 1;
	return 0;
}

unsigned port_clip_eye(struct port_triangle const *triangles, unsigned count, struct port_triangle *out)
{
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		int i, placed = 1;
		for (i = 0; i < 3; i++)
			if (!isfinite(triangle->w[i]) || !isfinite(triangle->x[i]) || !isfinite(triangle->y[i]) ||
				!isfinite(triangle->z[i]))
				placed = 0;
		if (!placed)
		{
			port_pixel_counts.eye_placeless++;
			continue;
		}
		made += port_clip_w(triangle, 1, out + made, PORT_EYE_NEAR, &port_pixel_counts.eye_cut);
	}
	return made;
}

/* the counts of the eye's cut, for the tests: triangles cut, and left
   out with a corner of no finite place */
void port_eye_counts(unsigned long counts[2])
{
	counts[0] = port_pixel_counts.eye_cut;
	counts[1] = port_pixel_counts.eye_placeless;
}

/* the depth range on z. With the depth test on the window z (D3DRS_ZENABLE
   1) and D3DRS_DEPTHCLIPCONTROL's bit 0 set, which the light passes that
   draw the casters into the shadow map set (shadow_map_states_begin: 1, or 0x10
   when g_render_view_storage.flags's bit 4 is set), a pixel whose depth lies before 0 or past
   the largest is left out, not held at the end. The cut is made on the
   triangle, before the division, as the near plane's: a corner's window z
   times its w, z w, is a sum of its place before the division (x, y, z, w)
   and so changes evenly along an edge there; the depth range is
   0 <= z w <= largest w. That also leaves out every part of a triangle at
   or behind the eye (w at or below 0: both bounds hold only where w is not
   negative), which the window place of such a corner cannot show: a
   light's casters in the second level reach behind the light, and their
   corners have window z near -2e9 and 3e9. One bound at a time: lo 1 keeps
   z w >= 0, lo 0 keeps z w <= largest w; a corner on neither side of a
   bound (w and z w both 0) has no window place, and the rasteriser drops
   its triangle (port_snap_with). */
/* (a corner's distance from a bound, the cut's and the assembly's: inside
   where it is not below 0) */
static inline __attribute__((always_inline)) float port_depth_bound_distance(float z, float w, int lo, float largest)
{
	float zw = z * w;
	return lo ? zw : largest * w - zw;
}

static unsigned port_clip_depth_bound(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	int lo, float largest)
{
	float const *scale = port_graphics.vertex_constants[10], *centre = port_graphics.vertex_constants[11];
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		float corner[3][PORT_CLIP_PARTS], polygon[4][PORT_CLIP_PARTS], distance[3];
		int inside[3], i, n = 0;
		/* the bound's distance, 0 where the cut puts a corner: z w is the
		   place before the division's z times the scale plus w times the
		   centre, so it changes evenly along an edge as that place does */
		for (i = 0; i < 3; i++)
		{
			distance[i] = port_depth_bound_distance(triangle->z[i], triangle->w[i], lo, largest);
			inside[i] = distance[i] >= 0.0f;
		}
		if (inside[0] && inside[1] && inside[2])
		{
			out[made++] = *triangle;
			continue;
		}
		port_pixel_counts.depth_range_cut++;
		if ((!inside[0] && !inside[1] && !inside[2]) || scale[0] == 0.0f || scale[1] == 0.0f || scale[2] == 0.0f)
			continue;
		for (i = 0; i < 3; i++)
			port_unproject(triangle, i, scale, centre, corner[i]);
		for (i = 0; i < 3; i++)
		{
			int j = (i + 1) % 3, k;
			if (inside[i])
				memcpy(polygon[n++], corner[i], sizeof(corner[i]));
			if (inside[i] != inside[j])
			{
				int i_first = port_clip_before(corner[i], corner[j]);
				float const *first = i_first ? corner[i] : corner[j], *second = i_first ? corner[j] : corner[i];
				float d_first = i_first ? distance[i] : distance[j], d_second = i_first ? distance[j] : distance[i];
				float along = d_first / (d_first - d_second);
				for (k = 0; k < PORT_CLIP_PARTS; k++)
					polygon[n][k] = first[k] + (second[k] - first[k]) * along;
				/* (every corner given lies past the eye's plane; one made next to
				   it may round to a w of 0, which has no window place) */
				if (!(polygon[n][3] >= PORT_EYE_NEAR))
					polygon[n][3] = PORT_EYE_NEAR;
				n++;
			}
		}
		for (i = 1; i + 1 < n; i++)
		{
			struct port_triangle *piece = &out[made++];
			port_project(piece, 0, polygon[0], scale, centre);
			port_project(piece, 1, polygon[i], scale, centre);
			port_project(piece, 2, polygon[i + 1], scale, centre);
		}
	}
	return made;
}

unsigned port_clip_depth_range(struct port_triangle const *triangles, unsigned count, struct port_triangle *out,
	struct port_triangle *between, float largest)
{
	/* the eye's plane first: the two bounds meet where w is 0, so the edge
	   the first leaves along z w = 0 was cut by the second at a corner with
	   no window place, and the piece with it was lost. Up to two pieces a
	   triangle from each cut, eight in all */
	unsigned made = port_clip_eye(triangles, count, out);
	made = port_clip_depth_bound(out, made, between, 1, 0.0f);
	return port_clip_depth_bound(between, made, out, 0, largest);
}

/* the guard lines. A triangle with a corner far outside the window (the
   ground under the eye, cut at the near plane, has corners thousands of
   pixels out) is cut at four lines, PORT_GUARD pixels either side of the
   window's first pixel in x and in y. The drawing backend's viewport
   reaches a pixel further (graphics_vulkan.c), so its host device is never
   given a triangle it would cut itself, with corners of its own making;
   both paths draw the pieces made here, from the same corners. The
   headless device draws them too: the picture does not depend on which
   path draws, and a corner too far out for the rasteriser's steps
   (port_snap_with) no longer drops its triangle.

   The cut is made before the division, as the near plane's is: a corner's
   x, y and z times its w, and w, and its outputs change evenly along an
   edge there. A new corner on an edge is worked from the edge's two ends
   alone and always from the same end first (port_clip_before), so two
   triangles that share the edge get the same corner and their pieces
   still meet along it. A
   triangle with a corner at or behind the eye, or with a place that is no
   number, is left as it is. */
struct port_guard_corner
{
	float part[PORT_CLIP_PARTS];   /* x w, y w, z w, w, then the outputs as port_unproject lays them */
	int source;                    /* the triangle's own corner (0 to 2); -1: one the cut made */
};

/* one line: the side where sign times x (axis 0) or y (axis 1) is at most
   the guard is kept, which before the division is guard * w - sign * part
   at least 0. in has n corners, out room for n + 1; how many are left */
static int port_guard_line(struct port_guard_corner const *in, int n, struct port_guard_corner *out, int axis,
	float sign, float guard)
{
	int made = 0, i, k;
	for (i = 0; i < n; i++)
	{
		struct port_guard_corner const *a = &in[i], *b = &in[(i + 1) % n];
		float da = guard * a->part[3] - sign * a->part[axis], db = guard * b->part[3] - sign * b->part[axis];
		if (da >= 0.0f)
			out[made++] = *a;
		if ((da >= 0.0f) != (db >= 0.0f))
		{
			int a_first = port_clip_before(a->part, b->part);
			struct port_guard_corner const *first = a_first ? a : b, *second = a_first ? b : a;
			float df = a_first ? da : db, ds = a_first ? db : da;
			float along = df / (df - ds);
			for (k = 0; k < PORT_CLIP_PARTS; k++)
				out[made].part[k] = first->part[k] + (second->part[k] - first->part[k]) * along;
			out[made].source = -1;
			made++;
		}
	}
	return made;
}

/* 1 when every corner is on the kept side of a line (port_guard_line's own
   test on each, the same steps on the same numbers) */
static int port_guard_keeps_all(struct port_guard_corner const *in, int n, int axis, float sign, float guard)
{
	int i;
	for (i = 0; i < n; i++)
		if (!(guard * in[i].part[3] - sign * in[i].part[axis] >= 0.0f))
			return 0;
	return 1;
}

static void port_guard_corner_of(struct port_triangle *piece, int i, struct port_guard_corner const *corner,
	struct port_triangle const *from)
{
	if (corner->source >= 0)
	{
		int c = corner->source;
		piece->x[i] = from->x[c];
		piece->y[i] = from->y[c];
		piece->z[i] = from->z[c];
		piece->w[i] = from->w[c];
	}
	else
	{
		piece->x[i] = corner->part[0] / corner->part[3];
		piece->y[i] = corner->part[1] / corner->part[3];
		piece->z[i] = corner->part[2] / corner->part[3];
		piece->w[i] = corner->part[3];
	}
	memcpy(piece->color[i], &corner->part[4], 4 * sizeof(float));
	memcpy(piece->specular[i], &corner->part[8], 4 * sizeof(float));
	memcpy(piece->texture[i], &corner->part[12], 16 * sizeof(float));
	piece->fog[i] = corner->part[28];
}

/* whether a triangle is cut at the guard lines: a corner beyond one, every
   corner before the eye, every place a number. The twelve numbers (x, y, z
   and w of the three corners, one after another in the triangle) are
   tested side by side: finite as its exponent bits not all set (isfinite's
   answer), a finite w above 0 as its bits above 0 as a signed whole number
   (so a tiny w counts as above 0 even with denormals taken as zero), and
   the size of x and y above the guard. The answer is 0 when any corner
   fails a test, else whether any is beyond, which does not depend on the
   order the tests are made in. */
typedef char port_guard_numbers_in_a_row[offsetof(struct port_triangle, w) ==
	offsetof(struct port_triangle, x) + 9 * sizeof(float) ? 1 : -1];

static int port_guard_cuts(struct port_triangle const *t, float guard)
{
	port_raster_ivec const exponent = { 0x7f800000, 0x7f800000, 0x7f800000, 0x7f800000 };
	port_raster_ivec const size = { 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff };
	port_raster_vec a, b, c, g = { guard, guard, guard, guard };
	port_raster_ivec ai, bi, ci, bad, beyond, nothing = { 0, 0, 0, 0 };
	memcpy(&a, &t->x[0], sizeof(a));   /* x0 x1 x2 y0 */
	memcpy(&b, &t->y[1], sizeof(b));   /* y1 y2 z0 z1 */
	memcpy(&c, &t->z[2], sizeof(c));   /* z2 w0 w1 w2 */
	ai = (port_raster_ivec)a;
	bi = (port_raster_ivec)b;
	ci = (port_raster_ivec)c;
	bad = ((ai & exponent) == exponent) | ((bi & exponent) == exponent) | ((ci & exponent) == exponent) |
		(~(ci > nothing) & (port_raster_ivec){ 0, -1, -1, -1 });
	if (_mm_movemask_ps((__m128)bad))
		return 0;
	beyond = ((port_raster_vec)(ai & size) > g) | (((port_raster_vec)(bi & size) > g) & (port_raster_ivec){ -1, -1, 0, 0 });
	return _mm_movemask_ps((__m128)beyond) != 0;
}

unsigned port_guard_count(struct port_triangle const *triangles, unsigned count, float guard)
{
	unsigned cuts = 0, t;
	for (t = 0; t < count; t++)
		cuts += (unsigned)port_guard_cuts(&triangles[t], guard);
	return cuts;
}

unsigned port_clip_guard(struct port_triangle const *triangles, unsigned count, struct port_triangle *out, float guard)
{
	unsigned made = 0, t;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		struct port_guard_corner a[8], b[8], *in = a, *other = b, *swap;
		int n = 3, i, line;
		if (!port_guard_cuts(triangle, guard))
		{
			out[made++] = *triangle;
			continue;
		}
		port_pixel_counts.guard_cut++;
		for (i = 0; i < 3; i++)
		{
			a[i].part[0] = triangle->x[i] * triangle->w[i];
			a[i].part[1] = triangle->y[i] * triangle->w[i];
			a[i].part[2] = triangle->z[i] * triangle->w[i];
			a[i].part[3] = triangle->w[i];
			memcpy(&a[i].part[4], triangle->color[i], 4 * sizeof(float));
			memcpy(&a[i].part[8], triangle->specular[i], 4 * sizeof(float));
			memcpy(&a[i].part[12], triangle->texture[i], 16 * sizeof(float));
			a[i].part[28] = triangle->fog[i];
			a[i].source = i;
		}
		/* a line no corner is beyond is passed over: port_guard_line would
		   keep every corner of it in order and make none, so the corners are
		   already its answer */
		for (line = 0; line < 4; line++)
		{
			int axis = line >> 1;
			float sign = (line & 1) ? -1.0f : 1.0f;
			if (port_guard_keeps_all(in, n, axis, sign, guard))
				continue;
			n = port_guard_line(in, n, other, axis, sign, guard);
			swap = in;
			in = other;
			other = swap;
		}
		for (i = 1; i + 1 < n; i++)
		{
			struct port_triangle *piece = &out[made++];
			port_guard_corner_of(piece, 0, &in[0], triangle);
			port_guard_corner_of(piece, 1, &in[i], triangle);
			port_guard_corner_of(piece, 2, &in[i + 1], triangle);
		}
	}
	return made;
}

/* A line from a to b, as two triangles: a rectangle about the line, its two
   ends square to it and on the line's ends. The rule is read out of public
   pictures of lines of widths from an eighth of a pixel to 8, made on the
   console's hardware: an end's place is cut down to a sixteenth of a pixel;
   the rectangle is not the width across but the width times (long + short /
   2) / length, for the line's extents along its longer and its shorter axis
   and its own length (a quick stand-in for the length: right for a line
   along an axis, up to an eighth more for a slanting one); and a pixel's
   centre right on the right-hand side is drawn, on the left-hand side not,
   the other way round from a triangle's (above and below as a triangle's:
   the top is drawn, the bottom not). Hence the step of the rasteriser to
   the right, which turns its rule for a left and a right side round. With
   these a picture's sixteen lines have their pixels but for one or two in a
   thousand. Each end's two corners carry that end's vertex (its place in
   the depth, colours, coordinates and fog), so a value changes along the
   line alone. Both paths draw the same triangles, so the drawing backend
   and the software path give a line the same pixels. The width is the line
   width state's float (D3DRS_LINEWIDTH: immediate_primitive_begin sets 1.0 for its
   lines and immediate_primitive_end puts the size it kept back; the weather's
   streaks, weather_particles_render, set their tag's width); a width not above 0 or
   not a number (a state never set) draws one pixel wide, a working device's
   start. A line with its ends at one place makes none. */
static unsigned port_line_triangles(struct port_triangle *out, struct port_vertex_out const *a,
	struct port_vertex_out const *b, float width)
{
	struct port_vertex_out corner[4];
	float half = (width > 0.0f && width < 4096.0f ? width : 1.0f) * 0.5f;
	float dx, dy, across, down, reach;
	int i;
	corner[0] = *a;
	corner[1] = *b;
	for (i = 0; i < 2; i++)
	{
		corner[i].x = floorf(corner[i].x * 16.0f) * 0.0625f;
		corner[i].y = floorf(corner[i].y * 16.0f) * 0.0625f;
	}
	dx = corner[1].x - corner[0].x;
	dy = corner[1].y - corner[0].y;
	if (dx == 0.0f && dy == 0.0f)
		return 0;
	across = fabsf(dx);
	down = fabsf(dy);
	reach = half * (across > down ? across + down * 0.5f : down + across * 0.5f) / (dx * dx + dy * dy);
	corner[0].x += 1.0f / (float)PORT_RASTER_STEP;
	corner[1].x += 1.0f / (float)PORT_RASTER_STEP;
	corner[2] = corner[1];
	corner[3] = corner[0];
	for (i = 0; i < 4; i++)
	{
		float side = i < 2 ? reach : -reach;
		corner[i].x += dy * side;
		corner[i].y -= dx * side;
	}
	port_triangle_of(&out[0], &corner[0], &corner[1], &corner[2]);
	port_triangle_of(&out[1], &corner[0], &corner[2], &corner[3]);
	return 2;
}

/* A point as a square of two triangles, its sides the point's size
   (port_vertex_out's point_size: the vertex program's point size output,
   else one pixel) and its centre the point's place, every corner the
   point's vertex; the rasteriser's rules decide its pixels (a point one
   pixel square gets the one pixel whose centre it holds). With point
   sprites on (D3DRS_POINTSPRITEENABLE: the weather's points,
   view_projection_and_weather.cpp, turn them on), stage 3's texture coordinates run
   across the square from 0, 0 at its top left corner to 1, 1 at its
   bottom right (and 0, 1 in the last two parts): the weather's pixel
   program reads its texture on stage 3 alone for points
   (weather_particles_set_shader: stage 3's mode the flat texture's, its texel times the
   colour), so that stage is the sprite's. A size not above 0 or not a
   number draws nothing. A size above the console's largest is drawn at the
   largest, PORT_POINT_LARGEST: the weather's program gives a flake its size
   over its distance, hundreds of pixels for one before the eye, and the
   console draws no point wider than its point size word holds (511 eighths
   of a pixel; public tests on the console's hardware read, for a point at
   a pixel's centre, 63 by 63 pixels for every size a program writes from
   62.5 up, and find the size the program's alone while the point scale
   switch is on, as the game has it for every point it draws, whatever the
   scale's factors: A, B and C, view_projection_and_weather.cpp, are not read here).
   The same tests' pictures have, for a point at a whole pixel's corner,
   one pixel for the size 1, the one before it, but 4 by 4 for 3 and 6 by
   6 for 5: a pixel's centre right on the square's right or bottom edge is
   the point's too when the point is larger than a pixel. Hence the step of
   the rasteriser those two edges lie further out. */
#define PORT_POINT_LARGEST 63.875f
static unsigned port_point_triangles(struct port_triangle *out, struct port_vertex_out const *point, int sprites)
{
	static float const across[4] = { 0.0f, 1.0f, 1.0f, 0.0f }, down[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	struct port_vertex_out corner[4];
	float half = (point->point_size < PORT_POINT_LARGEST ? point->point_size : PORT_POINT_LARGEST) * 0.5f;
	float far_half = half > 0.5f ? half + 1.0f / (float)PORT_RASTER_STEP : half;
	int i;
	if (!(point->point_size > 0.0f))
		return 0;
	for (i = 0; i < 4; i++)
	{
		corner[i] = *point;
		corner[i].x += across[i] ? far_half : -half;
		corner[i].y += down[i] ? far_half : -half;
		if (sprites)
		{
			corner[i].texture[3][0] = across[i];
			corner[i].texture[3][1] = down[i];
			corner[i].texture[3][2] = 0.0f;
			corner[i].texture[3][3] = 1.0f;
		}
	}
	port_triangle_of(&out[0], &corner[0], &corner[1], &corner[2]);
	port_triangle_of(&out[1], &corner[0], &corner[2], &corner[3]);
	return 2;
}

int port_primitive_culled(D3DPRIMITIVETYPE primitive)
{
	return primitive == D3DPT_TRIANGLELIST || primitive == D3DPT_TRIANGLESTRIP || primitive == D3DPT_TRIANGLEFAN ||
		primitive == D3DPT_QUADLIST || (int)primitive == PORT_PRIMITIVE_QUADSTRIP;
}

/* (the near plane and the depth clip as the pixel stage and the device
   read them: graphics_pixel.c's port_pixel_clip_planes) */

/* the near plane the device cuts at with the depth test on w
   (graphics_target.c): the pixel state's when it is above 0, else 1 */
static float port_early_near(void)
{
	float near_plane, far_plane;
	return port_pixel_clip_planes(&near_plane, &far_plane) && near_plane > 0.0f ? near_plane : 1.0f;
}

/* the least w no cut on w touches: PORT_EYE_NEAR, or with the depth test
   on w that near plane */
static float port_early_w_least(void)
{
	float near;
	if (D3D__RenderState[D3DRS_ZENABLE] != 2)
		return PORT_EYE_NEAR;
	near = port_early_near();
	return near > PORT_EYE_NEAR ? near : PORT_EYE_NEAR;
}

/* whether the device cuts this draw on w: port_pixel_begin's depth 2 */
static int port_early_cuts_w(void)
{
	struct port_target depth;
	return D3D__RenderState[D3DRS_ZENABLE] == 2 && port_graphics.depth_target &&
		port_depth_describe((struct D3DPixelContainer const *)port_graphics.depth_target, &depth);
}

/* what the cull at the assembly needs of a draw (the note above
   port_early_cull): the states the device's cuts and its cull will read */
static void port_early_begin(struct port_early_cull *early, D3DPRIMITIVETYPE primitive)
{
	DWORD mode = D3D__RenderState[D3DRS_CULLMODE];
	early->on = early->cuts_w = 0;
	early->left = early->none = early->before = 0;
	if (port_early_mode_value == 2)
		port_early_kept_count = 0;
	if (!port_early_mode() || !port_primitive_culled(primitive))
		return;
	early->on = port_early_mode();
	early->mode = mode;
	early->w_least = port_early_w_least();
	early->z_range = D3D__RenderState[D3DRS_ZENABLE] == 1 && port_depth_culled();
	/* (the check puts every triangle together) */
	if (early->on == 1 && port_early_cuts_w())
	{
		early->cuts_w = 1;
		early->near = port_early_near();
	}
}

/* a vertex's x, y, z and w lie in a row (read four at once below) */
typedef char port_vertex_place_in_a_row[offsetof(struct port_vertex_out, w) ==
	offsetof(struct port_vertex_out, x) + 3 * sizeof(float) ? 1 : -1];

/* 1 when the cull drops the triangle of these vertices, 2 when two of its
   corners are at one place, and no cut before the cull can touch it (nor,
   for the second, the cut at the guard lines after it) */
static inline __attribute__((always_inline)) int port_early_drops(struct port_early_cull const *early,
	struct port_vertex_out const *a, struct port_vertex_out const *b, struct port_vertex_out const *c)
{
	__m128 pa, pb, pc, sum;
	int kind = 1;
	if (!port_cull_drops(a->x, a->y, b->x, b->y, c->x, c->y, early->mode))
	{
		if (__builtin_expect(!port_cull_no_area(a->x, a->y, b->x, b->y, c->x, c->y), 1) ||
			!(fabsf(a->x) <= PORT_GUARD && fabsf(a->y) <= PORT_GUARD && fabsf(b->x) <= PORT_GUARD &&
				fabsf(b->y) <= PORT_GUARD && fabsf(c->x) <= PORT_GUARD && fabsf(c->y) <= PORT_GUARD))
			return 0;
		kind = 2;
	}
	if (!(a->w >= early->w_least && b->w >= early->w_least && c->w >= early->w_least))
		return 0;
	/* every x, y, z and w finite: a number less itself is 0 then, and no
	   number otherwise, which the sums keep */
	pa = _mm_loadu_ps(&a->x);
	pb = _mm_loadu_ps(&b->x);
	pc = _mm_loadu_ps(&c->x);
	sum = _mm_add_ps(_mm_add_ps(_mm_sub_ps(pa, pa), _mm_sub_ps(pb, pb)), _mm_sub_ps(pc, pc));
	if (_mm_movemask_ps(_mm_cmpeq_ps(sum, _mm_setzero_ps())) != 15)
		return 0;
	if (early->z_range)
	{
		float const largest = (float)PORT_DEPTH_MAX;
		if (!(port_depth_bound_distance(a->z, a->w, 1, 0.0f) >= 0.0f &&
			port_depth_bound_distance(b->z, b->w, 1, 0.0f) >= 0.0f &&
			port_depth_bound_distance(c->z, c->w, 1, 0.0f) >= 0.0f &&
			port_depth_bound_distance(a->z, a->w, 0, largest) >= 0.0f &&
			port_depth_bound_distance(b->z, b->w, 0, largest) >= 0.0f &&
			port_depth_bound_distance(c->z, c->w, 0, largest) >= 0.0f))
			return 0;
	}
	return kind;
}

/* the check of a triangle left out for its two corners at one place: the
   corners' steps, as the draw's list takes them, have no area */
static __attribute__((noinline)) void port_early_none_check(struct port_triangle const *triangle)
{
	long x[3], y[3];
	port_early_checked++;
	if (port_raster_snap_corners(triangle->x, triangle->y, x, y) == 63 &&
		(long long)(x[1] - x[0]) * (y[2] - y[0]) - (long long)(x[2] - x[0]) * (y[1] - y[0]) == 0)
		return;
	if (port_early_different++ < 20)
		port_early_report("");
}

/* with D3DRS_TWOSIDEDLIGHTING on, a triangle seen from its back takes the
   back's colours (outputs 7 and 8). The front is the side that turns the
   way D3DRS_FRONTFACE names: 0x900 (the game's) clockwise, 0x901 the other
   way. The turn is the cull's own, before any cut: a corner behind the eye
   (w below 0) turns the window's area round once, so the cut's pieces have
   the side the whole triangle has */
static inline __attribute__((always_inline)) void port_triangle_side(struct port_triangle *out,
	struct port_vertex_out const *a, struct port_vertex_out const *b, struct port_vertex_out const *c)
{
	float const area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
	int const turned = (a->w < 0.0f) ^ (b->w < 0.0f) ^ (c->w < 0.0f);
	int const clockwise = turned ? area < 0.0f : area > 0.0f;
	if (clockwise == (D3D__RenderState[D3DRS_FRONTFACE] != 0x901))
		return;
	_mm_storeu_ps(out->color[0], _mm_loadu_ps(a->back[0]));
	_mm_storeu_ps(out->specular[0], _mm_loadu_ps(a->back[1]));
	_mm_storeu_ps(out->color[1], _mm_loadu_ps(b->back[0]));
	_mm_storeu_ps(out->specular[1], _mm_loadu_ps(b->back[1]));
	_mm_storeu_ps(out->color[2], _mm_loadu_ps(c->back[0]));
	_mm_storeu_ps(out->specular[2], _mm_loadu_ps(c->back[1]));
}

/* a triangle of the list: put together into out (1), or left out (0) */
static inline __attribute__((always_inline)) unsigned port_assemble_one(struct port_early_cull *early,
	struct port_triangle *out, struct port_vertex_out const *a, struct port_vertex_out const *b,
	struct port_vertex_out const *c)
{
	int kind = early->on ? port_early_drops(early, a, b, c) : 0;
	if (kind)
	{
		if (early->on == 1)
		{
			early->none += kind == 2;
			if (!early->left++)
			{
				early->first[0] = a;
				early->first[1] = b;
				early->first[2] = c;
			}
			return 0;
		}
		port_triangle_of(out, a, b, c);
		if (port_two_sided())
			port_triangle_side(out, a, b, c);
		if (kind == 2)
			port_early_none_check(out);
		else
			port_early_keep(out);
		return 1;
	}
	/* (port_clip_w's own test of a corner) */
	if (early->cuts_w && !(a->w >= early->near) && !(b->w >= early->near) && !(c->w >= early->near))
	{
		if (!early->before++)
		{
			early->first_before[0] = a;
			early->first_before[1] = b;
			early->first_before[2] = c;
		}
		return 0;
	}
	port_triangle_of(out, a, b, c);
	if (port_two_sided())
		port_triangle_side(out, a, b, c);
	return 1;
}

unsigned port_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_triangle *out, unsigned room, float stroke_width, int sprites)
{
	unsigned made = 0, i;
	struct port_early_cull early;
	port_early_begin(&early, primitive);
	switch ((int)primitive)
	{
	case D3DPT_POINTLIST:
		for (i = 0; i < count && made + 1 < room; i++)
			made += port_point_triangles(&out[made], &vertices[i], sprites);
		break;
	case D3DPT_LINELIST:
		for (i = 0; i + 1 < count && made + 1 < room; i += 2)
			made += port_line_triangles(&out[made], &vertices[i], &vertices[i + 1], stroke_width);
		break;
	case D3DPT_LINESTRIP:
		for (i = 0; i + 1 < count && made + 1 < room; i++)
			made += port_line_triangles(&out[made], &vertices[i], &vertices[i + 1], stroke_width);
		break;
	case D3DPT_TRIANGLELIST:
		for (i = 0; i + 2 < count && made < room; i += 3)
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
		break;
	case D3DPT_TRIANGLESTRIP:
		/* every other triangle turned round, so all keep one winding */
		for (i = 0; i + 2 < count && made < room; i++)
			if (i & 1)
				made += port_assemble_one(&early, &out[made], &vertices[i + 1], &vertices[i], &vertices[i + 2]);
			else
				made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
		break;
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < count && made < room; i++)
			made += port_assemble_one(&early, &out[made], &vertices[0], &vertices[i], &vertices[i + 1]);
		break;
	case D3DPT_QUADLIST:
		/* a quad's four corners in order: two triangles over its first
		   corner's diagonal (the game's quads, light_transfer_set_section_offsets's, are
		   rectangles given corner after corner) */
		for (i = 0; i + 3 < count && made + 1 < room; i += 4)
		{
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 1], &vertices[i + 2]);
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 2], &vertices[i + 3]);
		}
		break;
	case PORT_PRIMITIVE_QUADSTRIP:
		/* two corners a step, each two after the first making a quad with
		   the two before them (weather_layer_draw's fog layers: the window's
		   left and right corners, the top's, then the bottom's), which is
		   split over its first corner's diagonal as a list's quad is */
		for (i = 0; i + 3 < count && made + 1 < room; i += 2)
		{
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 1], &vertices[i + 3]);
			made += port_assemble_one(&early, &out[made], &vertices[i], &vertices[i + 3], &vertices[i + 2]);
		}
		break;
	default:
		port_graphics_note("graphics: a kind of primitive the device does not know: not drawn");
		break;
	}
	/* the triangles before the near plane are its cut's; where no other is
	   left the first goes back, for the cut to drop */
	if (early.before)
	{
		if (!made)
		{
			port_triangle_of(&out[made++], early.first_before[0], early.first_before[1], early.first_before[2]);
			early.before--;
		}
		port_pixel_counts.near_cut += early.before;
	}
	/* the triangles left out are the cull's (counted as it counts them); a
	   list left empty gets its first one back, for the cull to drop */
	if (early.left)
	{
		if (!made)
		{
			port_triangle_of(&out[made++], early.first[0], early.first[1], early.first[2]);
			early.left--;
			early.none -= !port_cull_drops(out[0].x[0], out[0].y[0], out[0].x[1], out[0].y[1], out[0].x[2], out[0].y[2],
				early.mode);
		}
		port_pixel_counts.culled += early.left - early.none;
		port_early_left += early.left;
		port_early_none += early.none;
	}
	return made;
}

/* the triangles port_assemble would make, as their three vertices' numbers
   in the draw's list (12 bytes) in place of their 348 bytes, after the
   cull, for a draw no cut can touch. The draw's list after the device's
   cuts and its cull is then those triangles in that order: triangle T's
   corner C holds vertex PLACES[T][C]'s numbers (port_triangle_of), and
   none of it needs writing out before the drawing backend's record reads
   it.

   The answer: 1 with the triangles left in MADE (0 when the cull drops
   every one), those dropped counted as the cull counts them; 0, with
   nothing counted, when the draw has to go through port_assemble: a list
   that makes no triangle, a primitive the cull does not take (lines,
   points), or a vertex a cut may touch. A vertex is past every cut when
   its x, y, z and w are finite, its w is not below port_early_w_least, its
   x and y lie within PORT_GUARD of 0 and, where the cut at the depth range
   may come, its z lies in the range. PLACES has room for ROOM triangles (a
   list of n vertices makes at most n) */
int port_assemble_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	unsigned (*places)[3], unsigned room, unsigned *made);
static inline __attribute__((always_inline)) unsigned port_place_one(struct port_vertex_out const *vertices,
	unsigned place[3], unsigned a, unsigned b, unsigned c, int culls, DWORD mode, unsigned none[4])
{
	place[0] = a;
	place[1] = b;
	place[2] = c;
	if (culls && port_cull_drops(vertices[a].x, vertices[a].y, vertices[b].x, vertices[b].y, vertices[c].x,
		vertices[c].y, mode))
		return 0;
	/* nor one with two corners at one place */
	if (__builtin_expect(port_cull_no_area(vertices[a].x, vertices[a].y, vertices[b].x, vertices[b].y, vertices[c].x,
		vertices[c].y), 0))
	{
		if (!none[3]++)
			memcpy(none, place, 3 * sizeof(unsigned));
		return 0;
	}
	return 1;
}

int port_assemble_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	unsigned (*places)[3], unsigned room, unsigned *made)
{
	DWORD mode = D3D__RenderState[D3DRS_CULLMODE];
	int culls = mode == D3DCULL_CW || mode == D3DCULL_CCW;
	int z_range = D3D__RenderState[D3DRS_ZENABLE] == 1 && port_depth_culled();
	unsigned kept = 0, all = 0, i, none[4] = { 0, 0, 0, 0 };   /* the first with no area, and how many */
	/* every bound of a vertex's x, y, z and w in two compares of four: a
	   number that is not one fails both */
	__m128 from = _mm_setr_ps(-PORT_GUARD, -PORT_GUARD, -FLT_MAX, port_early_w_least());
	__m128 to = _mm_setr_ps(PORT_GUARD, PORT_GUARD, FLT_MAX, FLT_MAX), inside = _mm_cmpeq_ps(from, from);
	*made = 0;
	if (!port_primitive_culled(primitive))
		return 0;
	for (i = 0; i < count; i++)
	{
		__m128 v = _mm_loadu_ps(&vertices[i].x);
		inside = _mm_and_ps(inside, _mm_and_ps(_mm_cmpge_ps(v, from), _mm_cmple_ps(v, to)));
	}
	if (_mm_movemask_ps(inside) != 15)
		return 0;
	if (z_range)
		for (i = 0; i < count; i++)
			if (!(port_depth_bound_distance(vertices[i].z, vertices[i].w, 1, 0.0f) >= 0.0f &&
				port_depth_bound_distance(vertices[i].z, vertices[i].w, 0, (float)PORT_DEPTH_MAX) >= 0.0f))
				return 0;
	/* (port_assemble's loops) */
	switch ((int)primitive)
	{
	case D3DPT_TRIANGLELIST:
		for (i = 0; i + 2 < count && kept < room; i += 3, all++)
			kept += port_place_one(vertices, places[kept], i, i + 1, i + 2, culls, mode, none);
		break;
	case D3DPT_TRIANGLESTRIP:
		for (i = 0; i + 2 < count && kept < room; i++, all++)
			kept += port_place_one(vertices, places[kept], i + (i & 1), i + 1 - (i & 1), i + 2, culls, mode, none);
		break;
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < count && kept < room; i++, all++)
			kept += port_place_one(vertices, places[kept], 0, i, i + 1, culls, mode, none);
		break;
	case D3DPT_QUADLIST:
		for (i = 0; i + 3 < count && kept + 1 < room; i += 4, all += 2)
		{
			kept += port_place_one(vertices, places[kept], i, i + 1, i + 2, culls, mode, none);
			kept += port_place_one(vertices, places[kept], i, i + 2, i + 3, culls, mode, none);
		}
		break;
	case PORT_PRIMITIVE_QUADSTRIP:
		for (i = 0; i + 3 < count && kept + 1 < room; i += 2, all += 2)
		{
			kept += port_place_one(vertices, places[kept], i, i + 1, i + 3, culls, mode, none);
			kept += port_place_one(vertices, places[kept], i, i + 3, i + 2, culls, mode, none);
		}
		break;
	default:
		return 0;
	}
	if (!all)
		return 0;
	port_pixel_counts.culled += all - kept - none[3];
	/* (a list left empty gets such a triangle back when it is the list's
	   first, as port_assemble's) */
	if (!kept && none[3] && none[0] == 0 && none[1] == 1 && none[2] == 2)
		memcpy(places[kept++], none, 3 * sizeof(unsigned));
	*made = kept;
	return 1;
}

/* ---- a draw's triangles by their corners' places, the cut ones too ----

   port_assemble_places gives a draw back as soon as one of its vertices
   lies where a cut may touch it, and the device then writes every triangle
   of the draw out, 348 bytes each, copies the list at each cut and looks
   through it for each later step. In a level most of those draws have a
   cut in a few triangles alone (the ground at the player's feet, a wall
   beside the view). port_assemble_named makes such a draw from places
   too: a triangle with a corner a cut may touch goes through the device's
   own cuts by itself, in its place in the order, and the corners of what is
   left of it become new vertices behind the draw's own.

   It takes the draw as its different vertices and the order they are named
   in (ORDER, NULL where each is named once, in its own order), so a vertex
   several triangles share is looked at once. Everything the device does to
   a triangle list before the drawing backend takes it is done here, and the
   answer is that list, triangle for triangle:
   - every vertex, once: whether a cut may touch it (port_assemble_places's
     bounds), its place at the 1/256 step the pixels are covered by, the
     sides of the draw's rectangle it lies past, and whether a texture
     coordinate the draw reads is a number;
   - every triangle, four at a time for lists and strips: the cull, on the
     places before the step, and the triangles with two corners at one
     place (port_cull_drops, port_cull_no_area: the same steps in single
     precision, a lane each);
   - a triangle with a corner a cut may touch: written out alone, cut at the
     near plane, the depth range or the eye's plane as its depth test asks,
     culled, cut at the guard lines (the device's calls for a whole list,
     which treat each triangle by itself), and each piece's corners stepped
     and put behind the vertices. One whose three corners all lie before the
     near plane, which that cut drops whole, is counted as cut and no more.

   VERTICES are the draw's own: their places are moved to the step where the
   answer is 1 and left as they were where it is 0. ROOM is how many the
   array holds; a draw whose pieces need more is not taken. The answer 0,
   with nothing counted, for port_assemble to make the draw: a primitive the
   cull does not take, a list that makes no triangle, a corner of no number
   where the depth is tested (but in a triangle wholly before the near
   plane), one at or behind the eye with the depth on z and no cut at its
   range, or no memory.

   MADE: [0] the triangles left, in *PLACES; [1] those the cull left, before
   the guard lines cut them; [2] of [0] those wholly past one side of the
   rectangle (port_named_inside takes them out); [3] the vertices now; [4]
   1 where a coordinate the draw reads is no number at some vertex.

   HALO2_PORT_RASTER_NAMED: unset or 1, so; 0, this call takes no draw. */
static int port_named_mode_value = -1;
static float (*port_corner_from)[2];           /* each vertex's x and y before the step */
static unsigned char *port_corner_marks;       /* and its sides (bits 0 to 3), whether a cut may touch it (16), and
                                                  whether it lies before the near plane that cuts the draw (32) */
static float *port_corner_x, *port_corner_y;   /* the places in the order the draw names them */
static unsigned char *port_corner_named;       /* the marks in that order */
static unsigned (*port_corner_places)[3];
static unsigned port_corner_vertices_room, port_corner_named_room, port_corner_places_room;
#define PORT_CORNER_CUT 16u
#define PORT_CORNER_BEFORE 32u

int port_named_on(void)
{
	if (port_named_mode_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_NAMED");
		port_named_mode_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_named_mode_value;
}

/* for the tests: the setting changed, the one before returned */
int port_named_choose(int mode)
{
	int const before = port_named_on();
	port_named_mode_value = mode != 0;
	return before;
}

/* what a draw's triangles share */
struct port_corner_draw
{
	struct port_vertex_out *vertices;
	unsigned const *order;
	unsigned used, room, count;
	DWORD mode;                /* D3DRS_CULLMODE */
	int culls, depth, z_range;
	float near;
	__m128 low, high;          /* the rectangle's sides, a pixel out */
	unsigned stages[PORT_TEXTURE_STAGES], stage_count;
	__m128 sum;                /* the coordinates read, each less itself */
	unsigned kept, culled, none, left, past, later;
};

/* the places at their step (graphics_target.c's port_target_step_corners,
   on a place no further out than the guard lines) and the sides past */
static inline __attribute__((always_inline)) __m128 port_corner_stepped(__m128 at)
{
	__m128 const half = _mm_set1_ps(0.5f);
	return _mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtps_epi32(_mm_mul_ps(_mm_sub_ps(at, half), _mm_set1_ps(256.0f)))),
		_mm_set1_ps(1.0f / 256.0f)), half);
}

static inline __attribute__((always_inline)) unsigned port_corner_sides(struct port_corner_draw const *draw, __m128 at)
{
	at = _mm_movelh_ps(at, at);
	return (unsigned)_mm_movemask_ps(_mm_or_ps(_mm_cmplt_ps(at, draw->low), _mm_cmpgt_ps(at, draw->high)));
}

static int port_corner_room_for(unsigned vertices, unsigned count, unsigned places)
{
	if (port_corner_vertices_room < vertices)
	{
		unsigned const room = vertices + vertices / 2 + 64;
		void *from = realloc(port_corner_from, (size_t)room * sizeof(*port_corner_from));
		void *marks;
		if (!from)
			return 0;
		port_corner_from = from;
		if (!(marks = realloc(port_corner_marks, room)))
			return 0;
		port_corner_marks = marks;
		port_corner_vertices_room = room;
	}
	if (port_corner_named_room < count)
	{
		unsigned const room = count + count / 2 + 64;
		void *x = realloc(port_corner_x, (size_t)room * sizeof(float)), *y, *named;
		if (!x)
			return 0;
		port_corner_x = x;
		if (!(y = realloc(port_corner_y, (size_t)room * sizeof(float))))
			return 0;
		port_corner_y = y;
		if (!(named = realloc(port_corner_named, room)))
			return 0;
		port_corner_named = named;
		port_corner_named_room = room;
	}
	if (port_corner_places_room < places)
	{
		unsigned const room = places + places / 2 + 64;
		void *more = realloc(port_corner_places, (size_t)room * sizeof(*port_corner_places));
		if (!more)
			return 0;
		port_corner_places = more;
		port_corner_places_room = room;
	}
	return 1;
}

/* every vertex once; 1 when a cut may touch one */
static unsigned port_corner_look(struct port_corner_draw *draw)
{
	/* the bounds of port_assemble_places */
	__m128 const from = _mm_setr_ps(-PORT_GUARD, -PORT_GUARD, -FLT_MAX, port_early_w_least());
	__m128 const to = _mm_setr_ps(PORT_GUARD, PORT_GUARD, FLT_MAX, FLT_MAX);
	__m128 sum = _mm_setzero_ps();
	unsigned i, s, any = 0;
	for (i = 0; i < draw->used; i++)
	{
		struct port_vertex_out *v = &draw->vertices[i];
		__m128 const at = _mm_loadu_ps(&v->x);
		int in = _mm_movemask_ps(_mm_and_ps(_mm_cmpge_ps(at, from), _mm_cmple_ps(at, to))) == 15;
		_mm_storel_pi((__m64 *)(void *)port_corner_from[i], at);
		if (draw->z_range && in)
			in = port_depth_bound_distance(v->z, v->w, 1, 0.0f) >= 0.0f &&
				port_depth_bound_distance(v->z, v->w, 0, (float)PORT_DEPTH_MAX) >= 0.0f;
		if (__builtin_expect(in, 1))
		{
			__m128 const on = port_corner_stepped(at);
			_mm_storel_pi((__m64 *)(void *)&v->x, on);
			port_corner_marks[i] = (unsigned char)port_corner_sides(draw, on);
		}
		else
		{
			port_corner_marks[i] = draw->depth == 2 && v->w < draw->near ? PORT_CORNER_CUT | PORT_CORNER_BEFORE :
				PORT_CORNER_CUT;
			any = 1;
		}
		for (s = 0; s < draw->stage_count; s++)
		{
			__m128 const part = _mm_loadu_ps(v->texture[draw->stages[s]]);
			sum = _mm_add_ps(sum, _mm_sub_ps(part, part));
		}
	}
	draw->sum = sum;
	return any;
}

/* the triangle of three vertices through the device's cuts, its pieces'
   corners behind the vertices; 0 where the draw cannot be taken */
static __attribute__((noinline)) int port_corner_cut(struct port_corner_draw *draw, unsigned a, unsigned b, unsigned c)
{
	unsigned const place[3] = { a, b, c };
	struct port_triangle one, pieces[8], between[4], ends[8];
	unsigned made = 1, i, k, s, t;
	int finite = 1, eye = 0;
	port_triangle_of(&one, &draw->vertices[a], &draw->vertices[b], &draw->vertices[c]);
	for (k = 0; k < 3; k++)
	{
		one.x[k] = port_corner_from[place[k]][0];
		one.y[k] = port_corner_from[place[k]][1];
		finite &= isfinite(one.x[k]) && isfinite(one.y[k]) && isfinite(one.z[k]) && isfinite(one.w[k]);
		eye |= !(one.w[k] > 0.0f);
	}
	pieces[0] = one;
	if (draw->depth == 2)
	{
		if (!finite)
			return 0;
		made = port_clip_near(&one, 1, pieces, draw->near);
	}
	else if (draw->depth == 1 && port_depth_culled())
		made = port_clip_depth_range(&one, 1, pieces, between, (float)PORT_DEPTH_MAX);
	else if (draw->depth == 0)
		made = port_clip_eye(&one, 1, pieces);
	else if (!finite || eye)
		return 0;
	made = port_cull(pieces, made, draw->mode);
	draw->left += made;
	if (!made && !draw->kept && !draw->later)
	{
		/* (whether port_assemble would have left it out itself, which
		   decides what it does with a list left empty) */
		struct port_early_cull early = { 1, draw->mode, port_early_w_least(), draw->z_range, 0, 0, { NULL, NULL, NULL },
			0, 0.0f, 0, { NULL, NULL, NULL } };
		struct port_vertex_out corner[3];
		for (k = 0; k < 3; k++)
		{
			corner[k].x = one.x[k];
			corner[k].y = one.y[k];
			corner[k].z = one.z[k];
			corner[k].w = one.w[k];
		}
		draw->later = !port_early_drops(&early, &corner[0], &corner[1], &corner[2]);
	}
	else
		draw->later = 1;
	for (i = 0; i < made; i++)
	{
		unsigned const last = port_clip_guard(&pieces[i], 1, ends, PORT_GUARD);
		if (draw->used + 3 * last > draw->room || !port_corner_room_for(draw->used + 3 * last, 0,
			draw->kept + last + draw->count + 4))
			return 0;
		for (t = 0; t < last; t++)
		{
			for (k = 0; k < 3; k++)
			{
				struct port_vertex_out *v = &draw->vertices[draw->used];
				__m128 const at = _mm_setr_ps(ends[t].x[k], ends[t].y[k], 0.0f, 0.0f);
				__m128 on = port_corner_stepped(at);
				/* (a corner the guard lines could not cut keeps its place) */
				__m128 const near = _mm_cmplt_ps(_mm_andnot_ps(_mm_set1_ps(-0.0f), at), _mm_set1_ps(1048576.0f));
				on = _mm_or_ps(_mm_and_ps(near, on), _mm_andnot_ps(near, at));
				_mm_storel_pi((__m64 *)(void *)&v->x, on);
				v->z = ends[t].z[k];
				v->w = ends[t].w[k];
				memcpy(v->color, ends[t].color[k], sizeof(v->color));
				memcpy(v->specular, ends[t].specular[k], sizeof(v->specular));
				memcpy(v->texture, ends[t].texture[k], sizeof(v->texture));
				v->fog = ends[t].fog[k];
				v->point_size = 1.0f;
				for (s = 0; s < draw->stage_count; s++)
				{
					__m128 const part = _mm_loadu_ps(v->texture[draw->stages[s]]);
					draw->sum = _mm_add_ps(draw->sum, _mm_sub_ps(part, part));
				}
				port_corner_marks[draw->used] = (unsigned char)port_corner_sides(draw, on);
				port_corner_places[draw->kept][k] = draw->used++;
			}
			draw->past += (port_corner_marks[draw->used - 1] & port_corner_marks[draw->used - 2] &
				port_corner_marks[draw->used - 3] & 15u) != 0;
			draw->kept++;
		}
	}
	return 1;
}

/* COUNT triangles wholly before the near plane: what port_corner_cut would
   do with each (port_assemble leaves none of them out as a culled one) */
static inline __attribute__((always_inline)) void port_corner_before(struct port_corner_draw *draw, unsigned count)
{
	port_pixel_counts.near_cut += count;
	draw->later = 1;
}

/* one triangle, its corners by their numbers in the draw's order */
static inline __attribute__((always_inline)) int port_corner_one(struct port_corner_draw *draw, unsigned a, unsigned b,
	unsigned c)
{
	unsigned const *order = draw->order;
	unsigned *place = port_corner_places[draw->kept];
	unsigned const marks = port_corner_named[a] | port_corner_named[b] | port_corner_named[c];
	float const *x = port_corner_x, *y = port_corner_y;
	if (__builtin_expect(marks & PORT_CORNER_CUT, 0))
	{
		if (port_corner_named[a] & port_corner_named[b] & port_corner_named[c] & PORT_CORNER_BEFORE)
		{
			port_corner_before(draw, 1);
			return 1;
		}
		return port_corner_cut(draw, order ? order[a] : a, order ? order[b] : b, order ? order[c] : c);
	}
	place[0] = order ? order[a] : a;
	place[1] = order ? order[b] : b;
	place[2] = order ? order[c] : c;
	if (draw->culls && port_cull_drops(x[a], y[a], x[b], y[b], x[c], y[c], draw->mode))
		draw->culled++;
	else if (port_cull_no_area(x[a], y[a], x[b], y[b], x[c], y[c]))
		draw->none++;
	else
	{
		draw->past += (port_corner_named[a] & port_corner_named[b] & port_corner_named[c]) != 0;
		draw->kept++;
		draw->left++;
	}
	return 1;
}

/* a mask of four's bits */
static unsigned char const port_corner_bits[16] = { 0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4 };

static inline unsigned port_corner_word(unsigned char const *at)
{
	unsigned word;
	memcpy(&word, at, 4);
	return word;
}

/* four triangles whose corners no cut may touch: the cull and the ones
   with no area in lanes; the lanes kept, and the counts */
static inline __attribute__((always_inline)) unsigned port_corner_four(struct port_corner_draw *draw, __m128 xa, __m128 ya,
	__m128 xb, __m128 yb, __m128 xc, __m128 yc, DWORD mode)
{
	__m128 const area = _mm_sub_ps(_mm_mul_ps(_mm_sub_ps(xb, xa), _mm_sub_ps(yc, ya)),
		_mm_mul_ps(_mm_sub_ps(xc, xa), _mm_sub_ps(yb, ya)));
	unsigned const clockwise = (unsigned)_mm_movemask_ps(_mm_cmpgt_ps(area, _mm_setzero_ps()));
	unsigned drops = 0, none;
	if (mode == D3DCULL_CCW)
	{
		/* (a triangle with no area does not turn clockwise) */
		draw->culled += 4 - port_corner_bits[clockwise];
		return clockwise;
	}
	if (mode == D3DCULL_CW)
		drops = clockwise;
	none = (unsigned)_mm_movemask_ps(_mm_and_ps(_mm_cmpeq_ps(area, _mm_setzero_ps()), _mm_or_ps(_mm_or_ps(
		_mm_and_ps(_mm_cmpeq_ps(xa, xb), _mm_cmpeq_ps(ya, yb)), _mm_and_ps(_mm_cmpeq_ps(xb, xc), _mm_cmpeq_ps(yb, yc))),
		_mm_and_ps(_mm_cmpeq_ps(xc, xa), _mm_cmpeq_ps(yc, ya)))));
	draw->culled += port_corner_bits[drops];
	draw->none += port_corner_bits[none];
	return 15u & ~(drops | none);
}

/* those of the four kept that lie past a side: sides, the three corners'
   marks in common, a byte a triangle */
static inline __attribute__((always_inline)) void port_corner_kept(struct port_corner_draw *draw, unsigned keep,
	unsigned sides)
{
	draw->left += port_corner_bits[keep];
	if (sides)
		draw->past += port_corner_bits[keep & (unsigned)_mm_movemask_epi8(_mm_cmpgt_epi8(_mm_cvtsi32_si128((int)sides),
			_mm_setzero_si128()))];
}

static inline __attribute__((always_inline)) int port_corner_strip(struct port_corner_draw *draw, DWORD mode)
{
	unsigned const *order = draw->order, count = draw->count;
	unsigned i, k;
	for (i = 0; i + 5 < count; i += 4)
	{
		unsigned const m0 = port_corner_word(port_corner_named + i), m1 = port_corner_word(port_corner_named + i + 1);
		unsigned const m2 = port_corner_word(port_corner_named + i + 2);
		__m128 x0, x2, y0, y2;
		unsigned keep;
		if (__builtin_expect((m0 | m1 | m2) & 0x10101010u, 0))
		{
			if ((m0 & m1 & m2 & 0x20202020u) == 0x20202020u)
			{
				port_corner_before(draw, 4);
				continue;
			}
			for (k = i; k < i + 4; k++)
				if (!port_corner_one(draw, k + (k & 1), k + 1 - (k & 1), k + 2))
					return 0;
			continue;
		}
		x0 = _mm_loadu_ps(port_corner_x + i);
		x2 = _mm_loadu_ps(port_corner_x + i + 2);
		y0 = _mm_loadu_ps(port_corner_y + i);
		y2 = _mm_loadu_ps(port_corner_y + i + 2);
		/* (every other triangle turned round) */
		keep = port_corner_four(draw, _mm_shuffle_ps(x0, x2, _MM_SHUFFLE(2, 0, 2, 0)),
			_mm_shuffle_ps(y0, y2, _MM_SHUFFLE(2, 0, 2, 0)), _mm_shuffle_ps(x0, x0, _MM_SHUFFLE(3, 3, 1, 1)),
			_mm_shuffle_ps(y0, y0, _MM_SHUFFLE(3, 3, 1, 1)), x2, y2, mode);
		if (!keep)
			continue;
		port_corner_kept(draw, keep, m0 & m1 & m2);
		for (k = 0; k < 4; k++, keep >>= 1)
		{
			unsigned *place = port_corner_places[draw->kept];
			unsigned const at = i + k, odd = k & 1;
			place[0] = order ? order[at + odd] : at + odd;
			place[1] = order ? order[at + 1 - odd] : at + 1 - odd;
			place[2] = order ? order[at + 2] : at + 2;
			draw->kept += keep & 1;
		}
	}
	for (; i + 2 < count; i++)
		if (!port_corner_one(draw, i + (i & 1), i + 1 - (i & 1), i + 2))
			return 0;
	return 1;
}

/* every third of twelve numbers, from the first, the second and the third */
#define PORT_CORNER_THIRDS(p, a, b, c) do { \
	__m128 const l = _mm_loadu_ps(p), m = _mm_loadu_ps((p) + 4), h = _mm_loadu_ps((p) + 8); \
	__m128 const mh = _mm_shuffle_ps(m, h, _MM_SHUFFLE(2, 1, 3, 2)), lm = _mm_shuffle_ps(l, m, _MM_SHUFFLE(1, 0, 2, 1)); \
	a = _mm_shuffle_ps(l, mh, _MM_SHUFFLE(2, 0, 3, 0)); \
	b = _mm_shuffle_ps(lm, mh, _MM_SHUFFLE(3, 1, 2, 0)); \
	c = _mm_shuffle_ps(lm, h, _MM_SHUFFLE(3, 0, 3, 1)); } while (0)

static inline __attribute__((always_inline)) int port_corner_list_of(struct port_corner_draw *draw, DWORD mode)
{
	unsigned const *order = draw->order, count = draw->count;
	unsigned i, k;
	for (i = 0; i + 11 < count; i += 12)
	{
		unsigned char const *m = port_corner_named + i;
		__m128 xa, xb, xc, ya, yb, yc;
		unsigned keep, sides;
		if (__builtin_expect((port_corner_word(m) | port_corner_word(m + 4) | port_corner_word(m + 8)) & 0x10101010u, 0))
		{
			if ((port_corner_word(m) & port_corner_word(m + 4) & port_corner_word(m + 8) & 0x20202020u) == 0x20202020u)
			{
				port_corner_before(draw, 4);
				continue;
			}
			for (k = i; k < i + 12; k += 3)
				if (!port_corner_one(draw, k, k + 1, k + 2))
					return 0;
			continue;
		}
		PORT_CORNER_THIRDS(port_corner_x + i, xa, xb, xc);
		PORT_CORNER_THIRDS(port_corner_y + i, ya, yb, yc);
		keep = port_corner_four(draw, xa, ya, xb, yb, xc, yc, mode);
		if (!keep)
			continue;
		sides = (unsigned)(m[0] & m[1] & m[2]) | (unsigned)(m[3] & m[4] & m[5]) << 8 |
			(unsigned)(m[6] & m[7] & m[8]) << 16 | (unsigned)(m[9] & m[10] & m[11]) << 24;
		port_corner_kept(draw, keep, sides);
		for (k = i; k < i + 12; k += 3, keep >>= 1)
		{
			unsigned *place = port_corner_places[draw->kept];
			place[0] = order ? order[k] : k;
			place[1] = order ? order[k + 1] : k + 1;
			place[2] = order ? order[k + 2] : k + 2;
			draw->kept += keep & 1;
		}
	}
	for (; i + 2 < count; i += 3)
		if (!port_corner_one(draw, i, i + 1, i + 2))
			return 0;
	return 1;
}

static int port_corner_triangles(struct port_corner_draw *draw, D3DPRIMITIVETYPE primitive)
{
	unsigned i;
	switch ((int)primitive)
	{
	case D3DPT_TRIANGLESTRIP:
		return draw->mode == D3DCULL_CCW ? port_corner_strip(draw, D3DCULL_CCW) :
			draw->mode == D3DCULL_CW ? port_corner_strip(draw, D3DCULL_CW) : port_corner_strip(draw, 0);
	case D3DPT_TRIANGLELIST:
		return draw->mode == D3DCULL_CCW ? port_corner_list_of(draw, D3DCULL_CCW) :
			draw->mode == D3DCULL_CW ? port_corner_list_of(draw, D3DCULL_CW) : port_corner_list_of(draw, 0);
	case D3DPT_TRIANGLEFAN:
		for (i = 1; i + 1 < draw->count; i++)
			if (!port_corner_one(draw, 0, i, i + 1))
				return 0;
		return 1;
	case D3DPT_QUADLIST:
		for (i = 0; i + 3 < draw->count; i += 4)
			if (!port_corner_one(draw, i, i + 1, i + 2) || !port_corner_one(draw, i, i + 2, i + 3))
				return 0;
		return 1;
	case PORT_PRIMITIVE_QUADSTRIP:
		for (i = 0; i + 3 < draw->count; i += 2)
			if (!port_corner_one(draw, i, i + 1, i + 3) || !port_corner_one(draw, i, i + 3, i + 2))
				return 0;
		return 1;
	default:
		return 0;
	}
}

int port_assemble_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count, struct port_pixel_state const *pixel, int pixel_on, DWORD const rectangle[4],
	unsigned (**places)[3], unsigned made[5])
{
	struct port_corner_draw draw;
	unsigned const own = used;
	int const quads = (int)primitive == D3DPT_QUADLIST || (int)primitive == PORT_PRIMITIVE_QUADSTRIP;
	unsigned long counts[6] = { 0, 0, 0, 0, 0, 0 };
	unsigned i, any;
	if (!port_named_on() || !port_primitive_culled(primitive) || count < (quads ? 4u : 3u) ||
		!used || !port_corner_room_for(used, count + 8, count + 8))
		return 0;
	draw.vertices = vertices;
	draw.order = order;
	draw.used = used;
	draw.room = room;
	draw.count = count;
	draw.mode = D3D__RenderState[D3DRS_CULLMODE];
	draw.culls = draw.mode == D3DCULL_CW || draw.mode == D3DCULL_CCW;
	draw.depth = pixel->depth;
	draw.near = pixel->depth_near > 0.0f ? pixel->depth_near : 1.0f;
	draw.z_range = D3D__RenderState[D3DRS_ZENABLE] == 1 && port_depth_culled();
	draw.low = _mm_setr_ps((float)rectangle[0] - 1.0f, (float)rectangle[1] - 1.0f, -INFINITY, -INFINITY);
	draw.high = _mm_setr_ps(INFINITY, INFINITY, (float)rectangle[2] + 1.0f, (float)rectangle[3] + 1.0f);
	draw.stage_count = 0;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (pixel_on && pixel->samplers[i].on)
			draw.stages[draw.stage_count++] = i;
	draw.kept = draw.culled = draw.none = draw.left = draw.past = draw.later = 0;
	any = port_corner_look(&draw);
	if (order)
		for (i = 0; i < count; i++)
		{
			unsigned const at = order[i];
			port_corner_x[i] = port_corner_from[at][0];
			port_corner_y[i] = port_corner_from[at][1];
			port_corner_named[i] = port_corner_marks[at];
		}
	else
	{
		for (i = 0; i < count; i++)
		{
			port_corner_x[i] = port_corner_from[i][0];
			port_corner_y[i] = port_corner_from[i][1];
		}
		memcpy(port_corner_named, port_corner_marks, count);
	}
	if (any)
	{
		counts[0] = port_pixel_counts.culled;
		counts[1] = port_pixel_counts.near_cut;
		counts[2] = port_pixel_counts.depth_range_cut;
		counts[3] = port_pixel_counts.eye_cut;
		counts[4] = port_pixel_counts.eye_placeless;
		counts[5] = port_pixel_counts.guard_cut;
	}
	if (!port_corner_triangles(&draw, primitive))
	{
		/* as if nothing had been asked */
		port_pixel_counts.culled = counts[0];
		port_pixel_counts.near_cut = counts[1];
		port_pixel_counts.depth_range_cut = counts[2];
		port_pixel_counts.eye_cut = counts[3];
		port_pixel_counts.eye_placeless = counts[4];
		port_pixel_counts.guard_cut = counts[5];
		for (i = 0; i < own; i++)
			memcpy(&vertices[i].x, port_corner_from[i], 2 * sizeof(float));
		return 0;
	}
	port_pixel_counts.culled += draw.culled;
	/* (a list left empty whose first triangle has two corners at one place
	   gets it back, as port_assemble's) */
	if (!draw.kept && draw.none && !draw.later)
	{
		float const *x = port_corner_x, *y = port_corner_y;
		/* (a strip of quads' first triangle ends at its fourth corner) */
		unsigned const last = (int)primitive == PORT_PRIMITIVE_QUADSTRIP ? 3 : 2;
		if (!(draw.culls && port_cull_drops(x[0], y[0], x[1], y[1], x[last], y[last], draw.mode)) &&
			port_cull_no_area(x[0], y[0], x[1], y[1], x[last], y[last]))
		{
			for (i = 0; i < 3; i++)
			{
				unsigned const at = i < 2 ? i : last;
				port_corner_places[0][i] = order ? order[at] : at;
			}
			draw.kept = draw.left = 1;
			draw.past = (port_corner_named[0] & port_corner_named[1] & port_corner_named[last]) != 0;
		}
	}
	*places = port_corner_places;
	made[0] = draw.kept;
	made[1] = draw.left;
	made[2] = draw.past;
	made[3] = draw.used;
	made[4] = _mm_movemask_ps(_mm_cmpunord_ps(draw.sum, draw.sum)) != 0;
	return 1;
}

/* the last draw's list without the triangles wholly past one side of the
   rectangle; how many are left */
unsigned port_named_inside(unsigned made)
{
	unsigned (*places)[3] = port_corner_places;
	unsigned char const *marks = port_corner_marks;
	unsigned t, kept = 0;
	for (t = 0; t < made; t++)
	{
		unsigned const a = places[t][0], b = places[t][1], c = places[t][2];
		places[kept][0] = a;
		places[kept][1] = b;
		places[kept][2] = c;
		kept += (marks[a] & marks[b] & marks[c] & 15u) == 0;
	}
	return kept;
}

/* ---- a triangle's planes four at a time ----

   The steps each triangle goes through once before its pixels, on the
   software path's drawing threads and, for every draw the drawing backend
   takes, on the game's own thread (graphics_vulkan.c reads the triangle's
   texture planes, levels of detail, level-of-detail planes and corner
   steps from here): the corners' steps without the library's conversion,
   and the planes four numbers at once, a coordinate a lane.

   The planes are exact: each lane goes through the one-at-a-time code's
   steps with the same operands. Where both operands of a step are not a
   number the result keeps the first one's, and the compiler may swap a
   step's operands, so a lane could keep the other one; a value that is
   not a number reaches the planes it is part of, so where any number the
   four-lane code gives is not a number the triangle is worked again one
   number at a time. Every other triangle's steps had numbers alone, which
   give the same bits whichever operand comes first.

   HALO2_PORT_RASTER_SETUP: unset or 1, these forms; 0, the plain ones, a
   number at a time; check, each call works both and compares their bits
   (the counts on the error output: "graphics: raster setup check: ..."
   every 2^20 triangles, at a difference and at the end), and keeps the
   plain form's numbers. */
static int port_setup_mode_value = -1;

static void port_setup_last_report(void);

static __attribute__((noinline)) int port_setup_mode_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_SETUP");
	int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
	port_setup_mode_value = mode;
	if (mode == 2)
		port_raster_at_end(port_setup_last_report, &told);
	return mode;
}

static inline __attribute__((always_inline)) int port_setup_mode(void)
{
	int mode = port_setup_mode_value;
	return mode >= 0 ? mode : port_setup_mode_read();
}

/* the check's counts: for each kind (the steps, the texture planes, the
   level-of-detail planes) the calls compared, those different, and those
   the four-lane form handed back (a value that was not a number); several
   drawing threads add to them */
enum { PORT_SETUP_SNAP, PORT_SETUP_TEXTURE, PORT_SETUP_LOD, PORT_SETUP_KINDS };
static unsigned long port_setup_counts[PORT_SETUP_KINDS][3];

static void port_setup_report(char const *when)
{
	fprintf(stderr, "graphics: raster setup check: %s%lu steps (%lu different), %lu texture planes (%lu different, "
		"%lu redone one at a time), %lu level-of-detail planes (%lu different, %lu redone one at a time)\n", when,
		port_setup_counts[PORT_SETUP_SNAP][0], port_setup_counts[PORT_SETUP_SNAP][1],
		port_setup_counts[PORT_SETUP_TEXTURE][0], port_setup_counts[PORT_SETUP_TEXTURE][1],
		port_setup_counts[PORT_SETUP_TEXTURE][2], port_setup_counts[PORT_SETUP_LOD][0],
		port_setup_counts[PORT_SETUP_LOD][1], port_setup_counts[PORT_SETUP_LOD][2]);
}

static void port_setup_checked(int kind, int same, int handed_back)
{
	unsigned long compared = __atomic_add_fetch(&port_setup_counts[kind][0], 1, __ATOMIC_RELAXED);
	unsigned long different = same ? 0 : __atomic_add_fetch(&port_setup_counts[kind][1], 1, __ATOMIC_RELAXED);
	if (handed_back)
		__atomic_add_fetch(&port_setup_counts[kind][2], 1, __ATOMIC_RELAXED);
	if ((different && different <= 20) || (kind == PORT_SETUP_LOD && (compared & 0xfffffu) == 0))
		port_setup_report("");
}

static void port_setup_last_report(void)
{
	if (port_setup_mode_value == 2 && port_setup_counts[PORT_SETUP_SNAP][0])
		port_setup_report("at the end, ");
}

/* 1 when the x87 unit (the 32-bit host library's lrintf converts there)
   and the SSE unit both round to the nearest, ties to even, the start-up's
   rounding, which the game keeps: then the SSE unit's conversion gives
   lrintf's whole number for any number in a long's range, tiny ones
   included (to 0 either way, whether or not the SSE unit takes them as 0) */
static inline int port_raster_both_nearest(void)
{
	unsigned short control;
#if defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("fnstcw %0" : "=m"(control));
#else
	control = port_x87_control_word();   /* port/compat/not_x86 */
#endif
	return !(control & 0x0c00u) && !(_mm_getcsr() & 0x6000u);
}

/* ---- rasterising ---- */

/* the library's conversion of a place in steps, and with the check on the
   SSE unit's beside it, compared (out of line: the path where the units do
   not both round to the nearest, or the four-lane forms are off) */
static __attribute__((noinline)) long port_snap_library(float steps)
{
	long out = lrintf(steps);
	if (port_setup_mode() == 2 && port_raster_both_nearest())
		port_setup_checked(PORT_SETUP_SNAP, out == (long)_mm_cvtss_si32(_mm_set_ss(steps)), 0);
	return out;
}

/* 1 when the SSE unit's conversion may stand for the library's (the
   four-lane forms on, both units rounding to the nearest) */
static inline __attribute__((always_inline)) int port_snap_fast(void)
{
	return port_setup_mode() == 1 && port_raster_both_nearest();
}

/* a place in the window to the fixed-point step: the centre at the whole
   step; 0 when it is too far out (or not a number) to work on. FAST as
   port_snap_fast gives it, taken once a draw's band by the rasteriser: the
   SSE unit's conversion (below 2^28 in size: a long's range), not the
   library's call */
static inline __attribute__((always_inline)) int port_snap_with(float value, long *out, int fast)
{
	float offset, steps;
	if (!(fabsf(value) < 1048576.0f))
		return 0;
	/* in single precision (the build keeps floats in SSE registers, so
	   nothing is held wider), then to the nearest step, ties to even */
	offset = value - 0.5f;
	steps = offset * (float)PORT_RASTER_STEP;
	*out = fast ? (long)_mm_cvtss_si32(_mm_set_ss(steps)) : port_snap_library(steps);
	return 1;
}

int port_raster_snap(float value, long *out)
{
	return port_snap_with(value, out, port_snap_fast());
}

/* a triangle's three corners' places in steps at once, for the drawing
   backend (a triangle weighed through 1/w). Every number is the one
   port_raster_snap gives for it, the units' rounding read once for the
   six; a place too far out leaves its step as the caller set it. The
   answer has a bit for each place that has a step: 1, 2 and 4 the corners'
   x, 8, 16 and 32 their y. */
unsigned port_raster_snap_corners(float const x[3], float const y[3], long step_x[3], long step_y[3])
{
	int fast = port_snap_fast();
	unsigned i, have = 0;
	for (i = 0; i < 3; i++)
	{
		if (port_snap_with(x[i], &step_x[i], fast))
			have |= 1u << i;
		if (port_snap_with(y[i], &step_y[i], fast))
			have |= 8u << i;
	}
	return have;
}

/* the edge from a to b at p: positive on the side the triangle is when its
   corners turn clockwise on the screen (y downwards) */
static long long port_edge(long ax, long ay, long bx, long by, long px, long py)
{
	return (long long)(bx - ax) * (py - ay) - (long long)(by - ay) * (px - ax);
}

/* an edge whose centres on it are drawn: a top edge (level, the
   triangle below it) or a left edge (going up the screen, the triangle to
   its right), for a triangle turned clockwise */
static int port_top_left(long ax, long ay, long bx, long by)
{
	return (ay == by && bx > ax) || by < ay;
}

/* a colour part to its byte: less the nudge, to the nearest */
static DWORD port_byte(float value)
{
	value -= PORT_RASTER_NUDGE;
	if (!(value > 0.0f))
		return 0;
	if (value >= 1.0f)
		return 255;
	return (DWORD)lrintf(value * 255.0f);
}

/* graphics_pixel.c's compiled pixel program (graphics.h declares its calls
   and the spans' width PORT_RASTER_SPAN): made once a draw by port_raster,
   each drawing thread's pixels through it */
/* a span's levels of detail at once (graphics_pixel.c, "a span's levels of
   detail at once"): each pixel's inputs kept as it comes, then the span's
   levels worked out together and its textures read */
int port_pixel_plan_span_waits(struct port_pixel_plan const *plan);
void port_pixel_plan_span_wait(struct port_pixel_plan *plan, unsigned band, unsigned lane, float const diffuse[4],
	float const specular[4], float const texture[4][4], float fog);
void port_pixel_plan_span_lods(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, long const columns[], long row);

/* the parts the pixel stage weighs besides the colour: the second colour,
   then four stages of four texture coordinates, then the fog factor */
#define PORT_PIXEL_PARTS 21
#define PORT_PIXEL_FOG_PART 20

static float const *port_part(struct port_triangle const *triangle, int corner, int part)
{
	if (part < 4)
		return &triangle->specular[corner][part];
	if (part == PORT_PIXEL_FOG_PART)
		return &triangle->fog[corner];
	return &triangle->texture[corner][(part - 4) / 4][(part - 4) % 4];
}

/* the texture coordinates' planes alone, with the arithmetic the
   rasteriser's loop below uses for every part (the same single-precision
   steps in the same order, so the drawing backend's level of detail for a
   triangle is the software path's bit for bit), one number at a time (out
   of line: the four-lane form's rare fallback) */
static __attribute__((noinline)) void port_texture_planes_one(struct port_triangle const *triangle, float dtdx[4][4], float dtdy[4][4])
{
	float fx[3], fy[3];
	int i, c;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		for (c = 4; c < PORT_PIXEL_FOG_PART; c++)
		{
			float da01 = *port_part(triangle, 0, c) - *port_part(triangle, 1, c);
			float da20 = *port_part(triangle, 2, c) - *port_part(triangle, 0, c);
			dtdx[(c - 4) / 4][(c - 4) % 4] = (da01 * dy20 - dy01 * da20) * inverse;
			dtdy[(c - 4) / 4][(c - 4) % 4] = (da20 * dx01 - dx20 * da01) * inverse;
		}
	}
}

/* four floats from memory, one float four times, and whether any lane is
   not a number */
static inline port_raster_vec port_setup_load(float const *p)
{
	port_raster_vec v;
	memcpy(&v, p, sizeof(v));
	return v;
}

static inline port_raster_vec port_setup_splat(float x)
{
	port_raster_vec v = { x, x, x, x };
	return v;
}

static inline port_raster_ivec port_setup_nan(port_raster_vec v)
{
	return (port_raster_ivec)(v != v);
}

static inline int port_setup_any(port_raster_ivec v)
{
	return _mm_movemask_ps((__m128)v) != 0;
}

/* port_texture_planes_one's planes a stage at a time, its four coordinates
   a lane each, through the same steps; 0 (the planes to be worked again
   one at a time) where any is not a number */
static inline __attribute__((always_inline)) int port_texture_planes_four(struct port_triangle const *triangle,
	float dtdx[4][4], float dtdy[4][4])
{
	float fx0 = triangle->x[0] - 0.5f, fx1 = triangle->x[1] - 0.5f, fx2 = triangle->x[2] - 0.5f;
	float fy0 = triangle->y[0] - 0.5f, fy1 = triangle->y[1] - 0.5f, fy2 = triangle->y[2] - 0.5f;
	float dx01 = fx0 - fx1, dy01 = fy0 - fy1, dx20 = fx2 - fx0, dy20 = fy2 - fy0;
	float twice = dx01 * dy20 - dx20 * dy01;
	float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
	port_raster_vec vdx01 = port_setup_splat(dx01), vdy01 = port_setup_splat(dy01);
	port_raster_vec vdx20 = port_setup_splat(dx20), vdy20 = port_setup_splat(dy20);
	port_raster_vec vinverse = port_setup_splat(inverse);
	port_raster_ivec nan = { 0, 0, 0, 0 };
	int stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		port_raster_vec t0 = port_setup_load(triangle->texture[0][stage]);
		port_raster_vec da01 = t0 - port_setup_load(triangle->texture[1][stage]);
		port_raster_vec da20 = port_setup_load(triangle->texture[2][stage]) - t0;
		port_raster_vec across = (da01 * vdy20 - vdy01 * da20) * vinverse;
		port_raster_vec down = (da20 * vdx01 - vdx20 * da01) * vinverse;
		nan |= port_setup_nan(across) | port_setup_nan(down);
		memcpy(dtdx[stage], &across, sizeof(across));
		memcpy(dtdy[stage], &down, sizeof(down));
	}
	return !port_setup_any(nan);
}

/* the plain form, and the check of both (mode 0 or 2), out of the
   default's way */
static __attribute__((noinline)) void port_texture_planes_other(int mode, struct port_triangle const *triangle,
	float dtdx[4][4], float dtdy[4][4])
{
	port_texture_planes_one(triangle, dtdx, dtdy);
	if (mode == 2)
	{
		float x4[4][4], y4[4][4];
		int kept = port_texture_planes_four(triangle, x4, y4);
		port_setup_checked(PORT_SETUP_TEXTURE, !kept || (memcmp(x4, dtdx, sizeof(x4)) == 0 &&
			memcmp(y4, dtdy, sizeof(y4)) == 0), !kept);
	}
}

void port_triangle_texture_planes(struct port_triangle const *triangle, float dtdx[4][4], float dtdy[4][4])
{
	int mode = port_setup_mode();
	if (mode != 1)
	{
		port_texture_planes_other(mode, triangle, dtdx, dtdy);
		return;
	}
	if (!port_texture_planes_four(triangle, dtdx, dtdy))
		port_texture_planes_one(triangle, dtdx, dtdy);
}

/* the depth's plane with the depth on w: one over w through the three
   corners, with the loop's own arithmetic below */
void port_triangle_depth_plane(struct port_triangle const *triangle, float plane[5])
{
	float fx[3], fy[3], d[3];
	int i;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
		d[i] = 1.0f / triangle->w[i];
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		float da01 = d[0] - d[1], da20 = d[2] - d[0];
		plane[0] = d[0];
		plane[1] = (da01 * dy20 - dy01 * da20) * inverse;
		plane[2] = (da20 * dx01 - dx20 * da01) * inverse;
		plane[3] = fx[0];
		plane[4] = fy[0];
	}
}

/* the depth's plane with the depth on z, the same arithmetic with the
   window z at the corners, and with the depth offset on (graphics_pixel.c)
   the offset added once to the first corner's depth: the software
   rasteriser takes its depth from here, and the backend's fragment shader
   works the same sum from the same five numbers */
void port_triangle_z_plane(struct port_triangle const *triangle, struct port_pixel_state const *pixel, float plane[5])
{
	float fx[3], fy[3], d[3];
	int i;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
		d[i] = triangle->z[i];
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		float da01 = d[0] - d[1], da20 = d[2] - d[0];
		plane[0] = d[0];
		plane[1] = (da01 * dy20 - dy01 * da20) * inverse;
		plane[2] = (da20 * dx01 - dx20 * da01) * inverse;
		plane[3] = fx[0];
		plane[4] = fy[0];
		/* the depth offset, once for the whole triangle */
		if (pixel->depth_offset)
			plane[0] += pixel->depth_offset_units + pixel->depth_offset_slope * fmaxf(fabsf(plane[1]), fabsf(plane[2]));
	}
}

/* the planes of each coordinate over w on the four stages, with the plane
   arithmetic above, and the plane of 1/w (port_triangle_depth_plane): for
   a triangle weighed through 1/w with a stage on (the flat stages' level
   at each pixel), and for any triangle with a stage that reads a cube map
   or through a dot product (its level at each pixel always). Where the
   corners' w are not all above 0 (and the depth is not on w, which reads
   the same plane), one over w is taken as 1: the planes are then the
   coordinates' own. One number at a time (out of line: the four-lane
   form's rare fallback). */
static __attribute__((noinline)) int port_lod_planes_one(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes, unsigned spreads)
{
	float fx[3], fy[3], d[3];
	DWORD stage, reads = 0;
	int i, k, through_w;
	planes->stages = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (state->samplers[stage].on)
			reads |= 1u << stage;
	planes->needs = port_pixel_lookup_needs(state->texture_modes, reads);
	if (port_triangle_perspective(triangle))
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((reads & (1u << stage)) && !port_pixel_mode_looks_up(state->texture_modes[stage]))
				planes->stages |= 1u << stage;
	/* (a stage that takes several reads has its level, their count and their
	   step at each pixel, on any triangle) */
	planes->stages |= spreads;
	planes->needs |= spreads;
	if (!planes->stages && !planes->needs)
		return 0;
	through_w = state->depth == 2 || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	if (through_w)
		port_triangle_depth_plane(triangle, planes->q);
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
		d[i] = through_w ? 1.0f / triangle->w[i] : 1.0f;
	}
	if (!through_w)
	{
		planes->q[0] = 1.0f;
		planes->q[1] = planes->q[2] = 0.0f;
		planes->q[3] = fx[0];
		planes->q[4] = fy[0];
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			for (k = 0; k < 4; k++)
			{
				float p0 = triangle->texture[0][stage][k] * d[0], p1 = triangle->texture[1][stage][k] * d[1];
				float p2 = triangle->texture[2][stage][k] * d[2];
				float da01 = p0 - p1, da20 = p2 - p0;
				planes->p[stage][k][0] = p0;
				planes->p[stage][k][1] = (da01 * dy20 - dy01 * da20) * inverse;
				planes->p[stage][k][2] = (da20 * dx01 - dx20 * da01) * inverse;
			}
	}
	return 1;
}

/* the stages' modes that read through a lookup (port_pixel_mode_looks_up)
   and the coordinates such reads need (port_pixel_lookup_needs), the same
   tests in line, so the four-lane form below makes no call and keeps its
   stages in registers (the form one at a time calls them, and the set-up's
   check, HALO2_PORT_RASTER_SETUP=check, compares the two forms) */
static inline __attribute__((always_inline)) int port_raster_mode_looks_up(DWORD mode)
{
	return mode == 3 || mode == 9 || mode == 11 || mode == 12;
}

static inline __attribute__((always_inline)) DWORD port_raster_lookup_needs(DWORD const modes[PORT_TEXTURE_STAGES],
	DWORD reads)
{
	DWORD needs = 0, stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!(reads & (1u << stage)))
			continue;
		switch (modes[stage])
		{
		case 3: needs |= 1u << stage; break;
		case 9: needs |= 6u; break;
		case 11: case 12: needs |= 14u; break;
		default: break;
		}
	}
	return needs;
}

/* port_lod_planes_one's planes a stage at a time, its four coordinates a
   lane each, the three corners' one over w in one division (each lane's
   quotient is the one division's), and the plane of one over w
   (port_triangle_depth_plane's steps) from them; the stages and the reads
   by the same tests. 0 where the triangle has no such planes, -1 (the
   planes to be worked again one at a time) where any number is not a
   number, else 1.

   Only the stages the planes' STAGES or NEEDS name are made; another
   stage's place in the planes is left as it was. No reader takes such a
   stage (graphics_pixel.c's port_pixel_lods_at and the plan's forms test
   the two masks stage by stage; the drawing backend's record copies the
   stages they name alone). The set-up's check compares the stages made. */
static inline __attribute__((always_inline)) int port_lod_planes_four(struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	DWORD stage, reads = 0, stages = 0, needs;
	int through_w;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (state->samplers[stage].on)
			reads |= 1u << stage;
	needs = port_raster_lookup_needs(state->texture_modes, reads);
	if (port_triangle_perspective(triangle))
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if ((reads & (1u << stage)) && !port_raster_mode_looks_up(state->texture_modes[stage]))
				stages |= 1u << stage;
	stages |= spreads;
	needs |= spreads;
	planes->stages = stages;
	planes->needs = needs;
	if (!stages && !needs)
		return 0;
	through_w = state->depth == 2 || (triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f);
	{
		float fx0 = triangle->x[0] - 0.5f, fx1 = triangle->x[1] - 0.5f, fx2 = triangle->x[2] - 0.5f;
		float fy0 = triangle->y[0] - 0.5f, fy1 = triangle->y[1] - 0.5f, fy2 = triangle->y[2] - 0.5f;
		float dx01 = fx0 - fx1, dy01 = fy0 - fy1, dx20 = fx2 - fx0, dy20 = fy2 - fy0;
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		port_raster_vec vdx01 = port_setup_splat(dx01), vdy01 = port_setup_splat(dy01);
		port_raster_vec vdx20 = port_setup_splat(dx20), vdy20 = port_setup_splat(dy20);
		port_raster_vec vinverse = port_setup_splat(inverse), d = port_setup_splat(1.0f);
		port_raster_ivec nan = { 0, 0, 0, 0 };
		if (through_w)
		{
			port_raster_vec w = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f };
			float da01, da20;
			d = d / w;
			da01 = d[0] - d[1];
			da20 = d[2] - d[0];
			planes->q[0] = d[0];
			planes->q[1] = (da01 * dy20 - dy01 * da20) * inverse;
			planes->q[2] = (da20 * dx01 - dx20 * da01) * inverse;
			if (planes->q[1] != planes->q[1] || planes->q[2] != planes->q[2])
				return -1;
		}
		else
		{
			planes->q[0] = 1.0f;
			planes->q[1] = planes->q[2] = 0.0f;
		}
		planes->q[3] = fx0;
		planes->q[4] = fy0;
		{
			port_raster_vec d0 = port_setup_splat(d[0]), d1 = port_setup_splat(d[1]), d2 = port_setup_splat(d[2]);
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			{
				port_raster_vec p0, p1, p2, da01, da20, across, down, low, high, middle, out[3];
				if (!((stages | needs) & (1u << stage)))
					continue;
				p0 = port_setup_load(triangle->texture[0][stage]) * d0;
				p1 = port_setup_load(triangle->texture[1][stage]) * d1;
				p2 = port_setup_load(triangle->texture[2][stage]) * d2;
				da01 = p0 - p1;
				da20 = p2 - p0;
				across = (da01 * vdy20 - vdy01 * da20) * vinverse;
				down = (da20 * vdx01 - vdx20 * da01) * vinverse;
				/* the three planes' numbers coordinate by coordinate: at
				   the first corner, across, down */
				low = __builtin_shufflevector(p0, across, 0, 4, 1, 5);
				high = __builtin_shufflevector(p0, across, 2, 6, 3, 7);
				middle = __builtin_shufflevector(low, down, 3, 5, 3, 5);
				out[0] = __builtin_shufflevector(low, down, 0, 1, 4, 2);
				out[1] = __builtin_shufflevector(middle, high, 0, 1, 4, 5);
				out[2] = __builtin_shufflevector(down, high, 2, 6, 7, 3);
				nan |= port_setup_nan(p0) | port_setup_nan(across) | port_setup_nan(down);
				memcpy(planes->p[stage], out, sizeof(out));
			}
		}
		if (port_setup_any(nan))
			return -1;
	}
	return 1;
}

/* the plain form, and the check of both (mode 0 or 2), out of the
   default's way */
static __attribute__((noinline)) int port_lod_planes_other(int mode, struct port_triangle const *triangle,
	struct port_pixel_state const *state, struct port_lod_planes *planes, unsigned spreads)
{
	int made = port_lod_planes_one(triangle, state, planes, spreads);
	if (mode == 2)
	{
		struct port_lod_planes four;
		int made_four, same;
		DWORD stage;
		/* (the four-lane form's stages left out filled with a pattern first,
		   so a reader of one would show) */
		memset(&four, 0xa5, sizeof(four));
		made_four = port_lod_planes_four(triangle, state, &four, spreads);
		/* the planes are only read where some are made (the stages and the
		   reads always), and only the stages the masks name */
		same = made_four == made && four.stages == planes->stages && four.needs == planes->needs &&
			(!made || memcmp(four.q, planes->q, sizeof(four.q)) == 0);
		for (stage = 0; same && made && stage < PORT_TEXTURE_STAGES; stage++)
			if (((four.stages | four.needs) & (1u << stage)) &&
				memcmp(four.p[stage], planes->p[stage], sizeof(four.p[stage])) != 0)
				same = 0;
		port_setup_checked(PORT_SETUP_LOD, made_four < 0 || same, made_four < 0);
	}
	return made;
}

/* the same, with the stages SPREADS (port_pixel_spreads: those that take
   several reads) among them on any triangle: the software path's */
static int port_triangle_planes(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes, unsigned spreads)
{
	int mode = port_setup_mode(), made;
	if (mode != 1)
		return port_lod_planes_other(mode, triangle, state, planes, spreads);
	made = port_lod_planes_four(triangle, state, planes, spreads);
	return made >= 0 ? made : port_lod_planes_one(triangle, state, planes, spreads);
}

int port_triangle_lod_planes(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes)
{
	return port_triangle_planes(triangle, state, planes, 0);
}

int port_triangle_perspective(struct port_triangle const *triangle)
{
	return triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f &&
		!(triangle->w[0] == triangle->w[1] && triangle->w[1] == triangle->w[2]);
}

/* the stencil test, then the depth test, of a pixel against the depth
   target's word; a test that fails does its stencil operation on the word
   (D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL); 1 when both pass */
static int port_depth_stencil_test(struct port_pixel_state const *pixel, DWORD *word, DWORD depth)
{
	if (pixel->stencil && !port_pixel_stencil_passes(pixel, *word))
	{
		*word = port_pixel_stencil_word(pixel, pixel->stencil_fail, *word);
		pixel->counts->stencil_tested_out++;
		return 0;
	}
	if (pixel->depth && !port_pixel_depth_passes(pixel, depth, *word))
	{
		if (pixel->stencil)
			*word = port_pixel_stencil_word(pixel, pixel->stencil_depth_fail, *word);
		pixel->counts->depth_tested_out++;
		return 0;
	}
	return 1;
}

/* the check's map of close calls (graphics.h): a bit for a pixel. The
   drawing threads work on rows of their own, so no two write one byte. */
unsigned char *port_close_map;

static void port_close_call(long column, long row, unsigned bit)
{
	if ((unsigned long)column < PORT_CLOSE_SIDE && (unsigned long)row < PORT_CLOSE_SIDE)
		port_close_map[(size_t)row * PORT_CLOSE_SIDE + (size_t)column] |= (unsigned char)bit;
}

/* the parts (port_part's numbers) port_pixel_shade reads for the state's
   pixel program, into USED; their count. With no program it reads none.
   The second colour always; a stage's four coordinates when the stage has
   a texture mode (each mode reads its own stage's; the dot-product modes
   11 and 12 read stages 1 to 3's too); the fog factor with fog on. A part
   left out is never read, so the pixel is the same. */
static int port_pixel_parts_used(struct port_pixel_state const *pixel, int used[PORT_PIXEL_PARTS])
{
	int n = 0, c, stages = 0, s;
	if (!pixel->program)
		return 0;
	for (s = 0; s < PORT_TEXTURE_STAGES; s++)
	{
		if (pixel->texture_modes[s])
			stages |= 1 << s;
		if (pixel->texture_modes[s] == 11 || pixel->texture_modes[s] == 12)
			stages |= 0xe;
	}
	for (c = 0; c < 4; c++)
		used[n++] = c;
	for (s = 0; s < PORT_TEXTURE_STAGES; s++)
		if (stages & (1 << s))
			for (c = 0; c < 4; c++)
				used[n++] = 4 + 4 * s + c;
	if (pixel->fog)
		used[n++] = PORT_PIXEL_FOG_PART;
	return n;
}

/* the same parts as groups of four (0 the second colour, 1 to 4 a stage's
   coordinates: port_pixel_parts_used names whole groups), into GROUPS, and
   the fog factor's (its USED list's last part when fog is on); the groups'
   count (port_raster_vec: at the top) */
static int port_pixel_groups_used(int const used[PORT_PIXEL_PARTS], int used_count, int groups[5], int *fog)
{
	int n = 0, k;
	*fog = 0;
	for (k = 0; k < used_count; k++)
	{
		if (used[k] == PORT_PIXEL_FOG_PART)
			*fog = 1;
		else if (used[k] % 4 == 0)
			groups[n++] = used[k] / 4;
	}
	return n;
}

static inline port_raster_vec port_raster_vsplat(float x)
{
	port_raster_vec v = { x, x, x, x };
	return v;
}

static inline port_raster_vec port_raster_vload(float const *p)
{
	port_raster_vec v;
	memcpy(&v, p, sizeof(v));
	return v;
}

/* port_byte's bytes, four parts at once and without the library call
   (lrintf is one on the 32-bit host), where both units round to the
   nearest, ties to even (port_pixel_rounds_nearest), as the colour word
   (alpha, red, green, blue from the top byte). Each part goes through the
   same single-precision steps in its own lane (less the nudge, times 255,
   plus 2^23): between 0 and 1 the sum is 2^23 plus the nearest whole
   number as lrintf gives it, below 2^23 + 256, so the sum's low byte is
   that number. A part not above 0 (or not a number) is 0, a part of 1 or
   more 255, as in port_byte (port_raster_ivec: at the top). */
static inline DWORD port_word_nearest(float const value[4])
{
	port_raster_vec v = port_raster_vload(value) - port_raster_vsplat(PORT_RASTER_NUDGE);
	port_raster_vec sum = v * port_raster_vsplat(255.0f) + port_raster_vsplat(8388608.0f);
	port_raster_ivec low = { 0xff, 0xff, 0xff, 0xff }, bytes;
	memcpy(&bytes, &sum, sizeof(bytes));
	bytes = (bytes | (v >= port_raster_vsplat(1.0f))) & low & (v > port_raster_vsplat(0.0f));
	return ((DWORD)bytes[3] << 24) | ((DWORD)bytes[0] << 16) | ((DWORD)bytes[1] << 8) | (DWORD)bytes[2];
}

/* a pixel's steps after its colour (the shaded colour with the pixel
   stage, else the weighed one): the alpha test and the blend, the late
   tests, the depth's and the stencil's writes, then the colour word's
   bytes the mask covers; 1 when the pixel is written. A pixel of a span
   comes here after the span is shaded. */
static inline __attribute__((always_inline)) int port_raster_pixel_out(struct port_pixel_state *pixel,
	struct port_pixel_plan *plan, unsigned band, long column, long row, DWORD *pixels, DWORD mask, DWORD *depth_word,
	DWORD depth, float value[4], int nearest, int checking)
{
	DWORD word;
	if (pixel)
	{
		if (port_close_map && pixel->alpha_test)
		{
			unsigned close = port_pixel_alpha_close(pixel, value);
			if (close)
				port_close_call(column, row, close);
		}
		/* with neither the alpha test nor the blend on, and the plan's check
		   off, the plan's finish keeps the pixel and changes nothing
		   (port_plan_finish_run), so it is not called */
		if (!(plan ? (!pixel->alpha_test && !pixel->blend && !checking) ||
				port_pixel_plan_finish(plan, band, pixel, value, pixels[column]) :
				port_pixel_finish(pixel, value, pixels[column])))
			return 0;
		if (port_close_map && pixel->blend)
			port_close_call(column, row, PORT_CLOSE_BLEND);
		if (depth_word)
		{
			if (pixel->stencil_late && !port_depth_stencil_test(pixel, depth_word, depth))
				return 0;
			if (pixel->depth && pixel->writes_depth)
				*depth_word = (depth << 8) | (*depth_word & 0xffu);
			if (pixel->stencil)
				*depth_word = port_pixel_stencil_word(pixel, pixel->stencil_pass, *depth_word);
		}
	}
	/* the parts are red, green, blue, alpha; the word is alpha, red,
	   green, blue from the top byte */
	if (nearest)
	{
		word = port_word_nearest(value);
		if (checking)
			port_pixel_plan_bytes(plan, band, word == ((port_byte(value[3]) << 24) |
				(port_byte(value[0]) << 16) | (port_byte(value[1]) << 8) | port_byte(value[2])));
	}
	else
		word = (port_byte(value[3]) << 24) | (port_byte(value[0]) << 16) | (port_byte(value[1]) << 8) |
			port_byte(value[2]);
	pixels[column] = (pixels[column] & ~mask) | (word & mask);
	return 1;
}

/* the span's pixels shaded together, then each finished in its turn; the
   pixels written */
static unsigned long port_raster_span_out(struct port_pixel_state *pixel, struct port_pixel_plan *plan, unsigned band,
	unsigned lanes, long const columns[], long row, DWORD *pixels, DWORD mask, DWORD *const depth_words[],
	DWORD const depths[], int nearest, int checking)
{
	float out[PORT_RASTER_SPAN][4];
	unsigned long written = 0;
	unsigned k;
	port_pixel_plan_span_shade(plan, band, lanes, pixel, out);
	for (k = 0; k < lanes; k++)
		written += (unsigned long)port_raster_pixel_out(pixel, plan, band, columns[k], row, pixels, mask, depth_words[k],
			depths[k], out[k], nearest, checking);
	return written;
}

/* up to 16 threads; every pixel is drawn the same way by whichever thread
   takes its band */
#define PORT_RASTER_THREADS_AT_MOST 16
/* a shared draw's bands: four for each thread, or as many as
   HALO2_PORT_RASTER_BANDS asks (a measurement), up to PORT_RASTER_BANDS
   (the threads take them one at a time, so a thread the host runs late
   leaves less behind for the others to wait on) */
#define PORT_RASTER_BANDS 64
/* the pixels of a triangle's box on a band from which a bound on its
   levels of detail is looked for (port_pixel_plan_near) */
#define PORT_RASTER_NEAR_PIXELS 32
#define PORT_LOD_NEAR_CUBES 8   /* graphics_pixel.c's */
/* the steps from a triangle's box (32 pixels of 256) within which its
   edges' values surely fit 32 bits (port_wideN_rows) */
#define PORT_RASTER_NARROW 8192
/* the rows of a band's block. A triangle's planes, and a draw's state,
   constants and tiles, are set up again in every band they reach, so high
   bands are cheaper; but at 480 rows 16 is one block a band, 30 bands, and
   more than 30 threads would find no band of their own */
#define PORT_RASTER_BAND_ROWS 16
/* a draw whose rectangle has fewer pixels is drawn by one thread */
#define PORT_RASTER_SHARED_PIXELS 16384

/* a draw whose triangles' box has fewer pixels is drawn by the drawing
   thread alone: PORT_RASTER_SHARED_PIXELS, or HALO2_PORT_RASTER_SHARED (a
   measurement: which draws are shared changes which thread draws a pixel,
   never the pixel) */
static unsigned long port_raster_shared_pixels(void)
{
	static long pixels = -1;
	if (pixels < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_SHARED");
		pixels = asked && *asked ? strtol(asked, NULL, 10) : PORT_RASTER_SHARED_PIXELS;
		if (pixels < 0)
			pixels = PORT_RASTER_SHARED_PIXELS;
	}
	return (unsigned long)pixels;
}

/* 1 when any row from TOP to BOTTOM (at or above 0) is one of BAND's: rows
   go round the bands in blocks of PORT_RASTER_BAND_ROWS. Fewer blocks than
   bands are BAND's when BAND comes within their count after the first
   block's band, going round */
static int port_raster_band_rows(long top, long bottom, unsigned band, unsigned bands)
{
	unsigned long first = (unsigned long)top / PORT_RASTER_BAND_ROWS, last = (unsigned long)bottom / PORT_RASTER_BAND_ROWS;
	if (bands < 2 || last - first + 1 >= bands)
		return 1;
	return (band + bands - first % bands) % bands <= last - first;
}

/* the same by a walk over the blocks, for the check
   (port_raster_corners_check) */
static int port_raster_band_rows_walk(long top, long bottom, unsigned band, unsigned bands)
{
	unsigned long first = (unsigned long)top / PORT_RASTER_BAND_ROWS, last = (unsigned long)bottom / PORT_RASTER_BAND_ROWS,
		block;
	if (bands < 2 || last - first + 1 >= bands)
		return 1;
	for (block = first; block <= last; block++)
		if (block % bands == band)
			return 1;
	return 0;
}

/* ---- the stipple pattern ----

   The game fades an object in or out with a pattern of holes, not a blend:
   it turns the stipple on (D3DRS_STIPPLEENABLE) and hands the device a
   pattern of 32 rows of 32 pixels (17 of them made at the start,
   stipple_patterns_build: none of 16 pixels in each four by four up to all of
   them; opacity_mask_for_value picks one by the object's opacity). A pixel whose
   bit is 0 is not drawn: it is out before the depth and stencil tests, so
   it writes nothing and counts for nothing.

   Which bit is whose: a pixel of the target at COLUMN and ROW has the word
   ROW modulo 32 and in it bit 31 - COLUMN modulo 32, whatever triangle or
   draw it is in (port/graphics/README.md says how that is known). The
   words are kept here turned round, so a column's bit is its number.

   A draw's pattern is read when the device draws or queues it, and only
   one with a hole goes further; the thread that draws a band holds it the
   way it holds the fog's colour. The pattern is applied to every triangle
   the stage gets, those made from points and lines too (whether the
   hardware does that is not known). */
struct port_raster_holes
{
	int on;
	DWORD rows[32];
};
static __thread DWORD const *port_raster_holes_held;   /* the rows of the draw this thread draws, or none */

static void port_raster_holes_of(struct port_raster_holes *holes)
{
	DWORD const *pattern = port_graphics.stipple;
	DWORD all = ~(DWORD)0, k;
	holes->on = 0;
	if (!pattern || !D3D__RenderState[D3DRS_STIPPLEENABLE])
		return;
	for (k = 0; k < 32; k++)
		all &= pattern[k];
	if (all == ~(DWORD)0)
		return;
	holes->on = 1;
	for (k = 0; k < 32; k++)
	{
		DWORD word = pattern[k];
		word = (word >> 1 & 0x55555555u) | (word & 0x55555555u) << 1;
		word = (word >> 2 & 0x33333333u) | (word & 0x33333333u) << 2;
		word = (word >> 4 & 0x0f0f0f0fu) | (word & 0x0f0f0f0fu) << 4;
		holes->rows[k] = __builtin_bswap32(word);
	}
}

static inline __attribute__((always_inline)) DWORD const *port_raster_holes_rows(struct port_raster_holes const *holes)
{
	return holes->on ? holes->rows : NULL;
}

/* ---- the band walk's triangles and pixels ----

   1. The triangles' corners once a draw. port_raster_box, which the
   drawing thread runs over the triangles before it shares a draw, works
   out every triangle's corner steps, area and box of whole pixels to find
   the draw's box. It keeps them in the draw's list, and a band other than
   the first leaves a triangle without its rows by the list alone, and
   does not read the triangle (348 bytes apart). The list's numbers are the
   band's: the same steps (the same conversion, the same rounding: every
   thread takes the drawing thread's), the same area and box; the first
   band, whose counts are the draw's, still reads every triangle.

   2. The depth and stencil tests in line: each compare function as
   three bits once a band (port_raster_compare_bits), so no pixel calls
   port_depth_stencil_test and, through it, port_compare's switch.

   3. A row's columns trimmed at both ends to those the three edges keep:
   the range port_raster_band narrows a row to holds every column the
   edges keep, and they keep a run of columns (each edge's value falls or
   rises by its step a column, so each keeps the columns before or after
   one place); the columns its ends leave out are tested one by one
   until one is kept, and then every column between the ends is kept, so
   the columns inside need no test.

   HALO2_PORT_RASTER_BAND: unset or 1, these forms; 0, the plain ones
   (each band works the corners out, the tests through the calls, every
   column tested); check, these, with each shared draw's list compared with
   the band's own steps, area and box and every band's test of a triangle's
   rows with the walk over the blocks, each pixel's tests worked both ways
   (the plain one's word and answer kept), and every column inside a
   trimmed row tested (the counts on the error output: "graphics: raster
   band check: ..." every 2^20 triangles, at a difference and at the
   end). */
enum { PORT_CORNERS_NO_STEP, PORT_CORNERS_NO_AREA, PORT_CORNERS_NO_PIXEL, PORT_CORNERS_COUNTED, PORT_CORNERS_DRAWN };

struct port_raster_corners
{
	long top, bottom;    /* the box's rows, read by every band */
	int kind;            /* PORT_CORNERS_... */
	long x[3], y[3];     /* the corners' steps */
	long long area;      /* port_edge of the three corners */
	long left, right;
};

/* after a list's COUNT triangles, a word each: a bit for each band with
   rows of it (port_raster_list_bands). Side by side, a band passes eight
   triangles of the others' in each line it reads.

   A small triangle's bits are only those of the bands with a pixel its
   edges keep (port_wide8_covered): many small triangles have no pixel in a
   band their box reaches. The band of its first row still has its bit
   where the draw reads a texture, because that band counts the triangle
   (past level 0, a level of detail at each pixel); one without any pixel
   is PORT_CORNERS_COUNTED, and that band works out its counts alone. With
   more than one band the first band goes by the bits too: the triangles
   weighed through 1/w are counted when the list is made. */
static inline __attribute__((always_inline)) unsigned long long *port_raster_list_masks(
	struct port_raster_corners const *list, unsigned count)
{
	return (unsigned long long *)(void *)(list + count);
}
/* the rows of a small triangle's box (eight columns at most), and whether
   its edges' values fit 32 bits there: corners within 8192 steps of each
   other (an edge's value at the box's first centre is below 2 * 8192 *
   8192, and each step across or down below 8192 * PORT_RASTER_STEP) */
#define PORT_RASTER_COVERED_ROWS 16
static inline __attribute__((always_inline)) int port_raster_covered_fits(struct port_raster_corners const *c)
{
	int i, fits = 1;
	for (i = 1; i < 3; i++)
		fits &= (unsigned long)(c->x[i] - c->x[0] + 4096) < 8192 && (unsigned long)(c->y[i] - c->y[0] + 4096) < 8192;
	return fits;
}
#define PORT_RASTER_LIST_BYTES (sizeof(struct port_raster_corners) + sizeof(unsigned long long))

static int port_corners_mode_value = -1;

static void port_corners_last_report(void);

static int port_corners_mode(void)
{
	if (port_corners_mode_value < 0)
	{
		static int told;
		char const *asked = getenv("HALO2_PORT_RASTER_BAND");
		int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
		if (mode == 2)
			port_raster_at_end(port_corners_last_report, &told);
		port_corners_mode_value = mode;
	}
	return port_corners_mode_value;
}

/* the drawing thread's list, grown as a draw needs it; taken by one draw
   at a time (a draw inside a draw works its triangles out in its bands) */
static struct port_raster_corners *port_corners_list;
static unsigned port_corners_room;
static int port_corners_taken;

static struct port_raster_corners *port_corners_take(unsigned count)
{
	if (count == 0 || port_corners_mode() == 0 || __sync_lock_test_and_set(&port_corners_taken, 1))
		return NULL;
	if (count > port_corners_room)
	{
		unsigned room = port_corners_room * 2 > count ? port_corners_room * 2 : count;
		struct port_raster_corners *grown = (struct port_raster_corners *)realloc(port_corners_list,
			(size_t)room * PORT_RASTER_LIST_BYTES);
		if (!grown)
		{
			__sync_lock_release(&port_corners_taken);
			return NULL;
		}
		port_corners_list = grown;
		port_corners_room = room;
	}
	return port_corners_list;
}

static void port_corners_give_back(struct port_raster_corners *list)
{
	if (list)
		__sync_lock_release(&port_corners_taken);
}

/* the check's counts: triangles compared and different, bands' tests of
   a triangle's rows compared and different, pixels' depth and stencil
   tests compared and different, rows trimmed, the columns the trims left
   out, the columns inside trimmed rows tested and those the edges did not
   keep; the bands' bits compared with the pixels the edges keep
   (port_corners_covered_check) */
enum { PORT_BAND_TRIANGLES, PORT_BAND_TRIANGLES_DIFFERENT, PORT_BAND_ROW_TESTS, PORT_BAND_ROW_TESTS_DIFFERENT,
	PORT_BAND_PIXEL_TESTS, PORT_BAND_PIXEL_TESTS_DIFFERENT, PORT_BAND_ROWS_TRIMMED, PORT_BAND_COLUMNS_TRIMMED,
	PORT_BAND_COLUMNS_INSIDE, PORT_BAND_COLUMNS_INSIDE_OUT, PORT_BAND_PLANES, PORT_BAND_PLANES_DIFFERENT,
	PORT_BAND_COVERED, PORT_BAND_COVERED_DIFFERENT, PORT_BAND_COUNTS };
static unsigned long long port_corners_counts[PORT_BAND_COUNTS];

static void port_corners_report(char const *when)
{
	fprintf(stderr, "graphics: raster band check: %s%llu triangles (%llu different), %llu bands' row tests (%llu different), "
		"%llu pixels' depth and stencil tests (%llu different), %llu rows trimmed (%llu columns left out), "
		"%llu columns inside trimmed rows (%llu not kept by the edges), %llu triangles' part planes (%llu different), "
		"%llu bands' bits (%llu different)\n", when,
		port_corners_counts[PORT_BAND_TRIANGLES], port_corners_counts[PORT_BAND_TRIANGLES_DIFFERENT],
		port_corners_counts[PORT_BAND_ROW_TESTS], port_corners_counts[PORT_BAND_ROW_TESTS_DIFFERENT],
		port_corners_counts[PORT_BAND_PIXEL_TESTS], port_corners_counts[PORT_BAND_PIXEL_TESTS_DIFFERENT],
		port_corners_counts[PORT_BAND_ROWS_TRIMMED], port_corners_counts[PORT_BAND_COLUMNS_TRIMMED],
		port_corners_counts[PORT_BAND_COLUMNS_INSIDE], port_corners_counts[PORT_BAND_COLUMNS_INSIDE_OUT],
		port_corners_counts[PORT_BAND_PLANES], port_corners_counts[PORT_BAND_PLANES_DIFFERENT],
		port_corners_counts[PORT_BAND_COVERED], port_corners_counts[PORT_BAND_COVERED_DIFFERENT]);
}

/* a count of the check's, and its report at a difference (the first 20) */
static void port_band_counted(int kind, unsigned long long n, int different_kind)
{
	if (!n)
		return;
	__atomic_add_fetch(&port_corners_counts[kind], n, __ATOMIC_RELAXED);
	if (different_kind && __atomic_load_n(&port_corners_counts[kind], __ATOMIC_RELAXED) <= 20)
		port_corners_report("");
}

static void port_corners_last_report(void)
{
	if (port_corners_mode_value == 2 && (port_corners_counts[PORT_BAND_TRIANGLES] ||
			port_corners_counts[PORT_BAND_PIXEL_TESTS] || port_corners_counts[PORT_BAND_ROWS_TRIMMED]))
		port_corners_report("at the end, ");
}

/* the draw's list against the steps, area and box a band works out for
   itself (the same lines as port_raster_band's), on the drawing thread,
   once a shared draw */
static void port_corners_check(struct port_triangle const *triangles, unsigned count,
	struct port_raster_corners const *list, DWORD x0, DWORD y0, DWORD x1, DWORD y1, unsigned bands)
{
	int snap_fast = port_snap_fast();
	unsigned t, band;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		struct port_raster_corners const *listed = &list[t];
		long x[3], y[3], left, right, top, bottom;
		long long area = 0;
		int ok = 1, i, kind, same;
		unsigned long long tests = 0, wrong = 0, before;
		for (i = 0; i < 3; i++)
			ok &= port_snap_with(triangle->x[i], &x[i], snap_fast) & port_snap_with(triangle->y[i], &y[i], snap_fast);
		left = right = top = bottom = 0;
		if (!ok)
			kind = PORT_CORNERS_NO_STEP;
		else if ((area = port_edge(x[0], y[0], x[1], y[1], x[2], y[2])) == 0)
			kind = PORT_CORNERS_NO_AREA;
		else
		{
			left = x[0] < x[1] ? x[0] : x[1];
			left = left < x[2] ? left : x[2];
			right = x[0] > x[1] ? x[0] : x[1];
			right = right > x[2] ? right : x[2];
			top = y[0] < y[1] ? y[0] : y[1];
			top = top < y[2] ? top : y[2];
			bottom = y[0] > y[1] ? y[0] : y[1];
			bottom = bottom > y[2] ? bottom : y[2];
			left = left <= 0 ? -((-left) / PORT_RASTER_STEP) : (left + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
			top = top <= 0 ? -((-top) / PORT_RASTER_STEP) : (top + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
			right = right >= 0 ? right / PORT_RASTER_STEP : -((-right + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
			bottom = bottom >= 0 ? bottom / PORT_RASTER_STEP : -((-bottom + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
			if (left < (long)x0)
				left = (long)x0;
			if (top < (long)y0)
				top = (long)y0;
			if (right > (long)x1 - 1)
				right = (long)x1 - 1;
			if (bottom > (long)y1 - 1)
				bottom = (long)y1 - 1;
			kind = left > right || top > bottom ? PORT_CORNERS_NO_PIXEL : PORT_CORNERS_DRAWN;
		}
		same = kind == listed->kind;
		if (same && kind != PORT_CORNERS_NO_STEP)
			for (i = 0; i < 3; i++)
				same &= x[i] == listed->x[i] && y[i] == listed->y[i];
		if (same && kind != PORT_CORNERS_NO_STEP)
			same = area == listed->area;
		if (same && kind == PORT_CORNERS_DRAWN)
			same = left == listed->left && right == listed->right && top == listed->top && bottom == listed->bottom;
		/* each band's test as the band makes it now (the list's kind and
		   rows, the test without the walk) against the band's before */
		for (band = 1; band < bands; band++)
		{
			int now = listed->kind == PORT_CORNERS_DRAWN &&
				port_raster_band_rows(listed->top, listed->bottom, band, bands);
			int then = kind == PORT_CORNERS_DRAWN && port_raster_band_rows_walk(top, bottom, band, bands);
			tests++;
			wrong += now != then;
		}
		before = __atomic_fetch_add(&port_corners_counts[PORT_BAND_TRIANGLES], 1, __ATOMIC_RELAXED);
		port_band_counted(PORT_BAND_TRIANGLES_DIFFERENT, !same, 1);
		port_band_counted(PORT_BAND_ROW_TESTS, tests, 0);
		port_band_counted(PORT_BAND_ROW_TESTS_DIFFERENT, wrong, 1);
		if (((before + 1) & 0xfffffu) == 0)
			port_corners_report("");
	}
}

/* 2: a compare function (port_compare's, graphics_pixel.c) as three
   bits: its answer when the value is above, equal to and below the
   reference (bits 0, 1 and 2); any other function always passes, as
   there */
static unsigned port_raster_compare_bits(DWORD function)
{
	switch (function)
	{
	case 0x200: return 0;                       /* never */
	case 0x201: return 4;                       /* less */
	case D3DCMP_EQUAL: return 2;
	case D3DCMP_LESSEQUAL: return 6;
	case D3DCMP_GREATER: return 1;
	case D3DCMP_NOTEQUAL: return 5;
	case D3DCMP_GREATEREQUAL: return 3;
	default: return 7;                          /* always (0x207) */
	}
}

static inline __attribute__((always_inline)) int port_raster_compares(unsigned bits, DWORD value, DWORD reference)
{
	return (int)((bits >> (((unsigned)(value < reference) << 1) | (unsigned)(value == reference))) & 1u);
}

/* port_depth_stencil_test's steps with the functions' bits (BITS: the
   depth function's in bits 0 to 2, the stencil function's in 3 to 5): 0
   when both pass, 1 when the stencil test fails, 2 when the depth test
   does; the word after its stencil operation */
static inline __attribute__((always_inline)) int port_raster_tests_word(struct port_pixel_state const *pixel,
	DWORD *word, DWORD depth, unsigned bits)
{
	if (pixel->stencil && !port_raster_compares(bits >> 3, pixel->stencil_reference & pixel->stencil_mask,
			*word & pixel->stencil_mask))
	{
		*word = port_pixel_stencil_word(pixel, pixel->stencil_fail, *word);
		return 1;
	}
	if (pixel->depth && !port_raster_compares(bits & 7u, depth, *word >> 8))
	{
		if (pixel->stencil)
			*word = port_pixel_stencil_word(pixel, pixel->stencil_depth_fail, *word);
		return 2;
	}
	return 0;
}

/* the check: both ways, the old one's word and answer kept */
static __attribute__((noinline)) int port_raster_tests_other(struct port_pixel_state const *pixel, DWORD *word,
	DWORD depth, unsigned bits, int mode)
{
	DWORD copy = *word;
	int now, then;
	if (mode == 0)
		return port_depth_stencil_test(pixel, word, depth);
	now = port_raster_tests_word(pixel, &copy, depth, bits);
	then = port_depth_stencil_test(pixel, word, depth);
	port_band_counted(PORT_BAND_PIXEL_TESTS, 1, 0);
	port_band_counted(PORT_BAND_PIXEL_TESTS_DIFFERENT, (now == 0) != then || copy != *word, 1);
	return then;
}

/* port_depth_stencil_test, with its counts, in the band's MODE */
static inline __attribute__((always_inline)) int port_raster_tests(struct port_pixel_state const *pixel, DWORD *word,
	DWORD depth, unsigned bits, int mode)
{
	int failed;
	if (mode != 1)
		return port_raster_tests_other(pixel, word, depth, bits, mode);
	failed = port_raster_tests_word(pixel, word, depth, bits);
	if (failed == 1)
		pixel->counts->stencil_tested_out++;
	else if (failed == 2)
		pixel->counts->depth_tested_out++;
	return !failed;
}

/* 3: 1 when the three edges keep the column whose edge values are
   ROW_EDGE less STEPS times EDGE_STEP (port_raster_band's tests) */
static inline int port_raster_edges_keep(long long const row_edge[3], long long const edge_step[3],
	int const edge_top_left[3], long steps)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		long long edge = row_edge[i] - (long long)steps * edge_step[i];
		if (!(edge > 0 || (edge == 0 && edge_top_left[i])))
			return 0;
	}
	return 1;
}

/* 4: the pixel stage's parts' planes (the second colour, the four
   stages' coordinates, then the fog factor: port_part's order), four at a
   time: each lane takes the steps of one part, with the same operands in
   the same order as a part alone. The corners' places are numbers
   (port_snap_with leaves out a triangle with a corner that is not), so no
   step has two operands that are not numbers, and each lane's bits are the
   part's whichever operand of a step comes first. */
static void port_raster_part_planes_one(struct port_triangle const *triangle, float dx01, float dy01, float dx20,
	float dy20, float inverse, float dpdx[PORT_PIXEL_PARTS], float dpdy[PORT_PIXEL_PARTS])
{
	int c;
	for (c = 0; c < PORT_PIXEL_PARTS; c++)
	{
		float da01 = *port_part(triangle, 0, c) - *port_part(triangle, 1, c);
		float da20 = *port_part(triangle, 2, c) - *port_part(triangle, 0, c);
		dpdx[c] = (da01 * dy20 - dy01 * da20) * inverse;
		dpdy[c] = (da20 * dx01 - dx20 * da01) * inverse;
	}
}

static inline __attribute__((always_inline)) void port_raster_part_planes(struct port_triangle const *triangle,
	float dx01, float dy01, float dx20, float dy20, float inverse, float dpdx[PORT_PIXEL_PARTS],
	float dpdy[PORT_PIXEL_PARTS])
{
	port_raster_vec vdx01 = port_raster_vsplat(dx01), vdy01 = port_raster_vsplat(dy01), vdx20 = port_raster_vsplat(dx20),
		vdy20 = port_raster_vsplat(dy20), vinverse = port_raster_vsplat(inverse);
	int g;
	for (g = 0; g < 5; g++)
	{
		port_raster_vec a0 = port_raster_vload(port_part(triangle, 0, 4 * g)),
			a1 = port_raster_vload(port_part(triangle, 1, 4 * g)), a2 = port_raster_vload(port_part(triangle, 2, 4 * g));
		port_raster_vec da01 = a0 - a1, da20 = a2 - a0;
		port_raster_vec across = vdy01 * da20, down = vdx20 * da01;
		port_raster_vec px, py;
		/* the products held as they are: without this the compiler turns
		   a subtracted product into an added product of a negated operand,
		   the same number when the unit rounds to the nearest or towards
		   0 but not when it rounds up or down, as the one-at-a-time code
		   does not */
#if defined(__i386__) || defined(__x86_64__)
		__asm__("" : "+x"(across), "+x"(down));
#else
		__asm__("" : "+m"(across), "+m"(down));   /* (four floats have no register of their own there) */
#endif
		px = (da01 * vdy20 - across) * vinverse;
		py = (da20 * vdx01 - down) * vinverse;
		memcpy(&dpdx[4 * g], &px, sizeof(px));
		memcpy(&dpdy[4 * g], &py, sizeof(py));
	}
	{
		float da01 = triangle->fog[0] - triangle->fog[1];
		float da20 = triangle->fog[2] - triangle->fog[0];
		dpdx[PORT_PIXEL_FOG_PART] = (da01 * dy20 - dy01 * da20) * inverse;
		dpdy[PORT_PIXEL_FOG_PART] = (da20 * dx01 - dx20 * da01) * inverse;
	}
}

/* the forms before (MODE 0), and the check (2): both, compared bit for
   bit, the old one's kept */
static __attribute__((noinline)) void port_raster_part_planes_other(int mode, struct port_triangle const *triangle,
	float dx01, float dy01, float dx20, float dy20, float inverse, float dpdx[PORT_PIXEL_PARTS],
	float dpdy[PORT_PIXEL_PARTS])
{
	float x4[PORT_PIXEL_PARTS], y4[PORT_PIXEL_PARTS];
	port_raster_part_planes_one(triangle, dx01, dy01, dx20, dy20, inverse, dpdx, dpdy);
	if (mode != 2)
		return;
	port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, inverse, x4, y4);
	port_band_counted(PORT_BAND_PLANES, 1, 0);
	port_band_counted(PORT_BAND_PLANES_DIFFERENT, memcmp(x4, dpdx, sizeof(x4)) != 0 || memcmp(y4, dpdy, sizeof(y4)) != 0, 1);
}

/* ---- the band walk four or eight columns at a time ----

   port_raster_band's row loop takes a column at a time: its three edge
   values, its depth and test, its shares, its inputs, and then a span of
   four goes to the pixel stage. For a draw whose pixel stage takes a
   span's pixels side by side (graphics_pixel.c, "a span's pixels side by
   side from end to end": port_pixel_plan_wide), the rows written at this
   file's end do the same steps on eight columns at once where the
   processor has AVX2, else on four, a column a lane:

   - the depths of a group's columns, their clip and their test against
     the words there; a group whose columns are all kept is a span at
     once, the others' columns wait behind each other, over the triangle's
     rows in the band, until they fill one. A triangle draws each pixel
     once, so the order of its pixels changes no byte (a draw that reads
     its own target or depth buffer goes a column at a time:
     port_raster_plan_own). A triangle's last pixels, too few for a span,
     wait for the next triangle's (struct port_raster_carry);
   - the span's shares of the three corners and its inputs, a part a
     vector (only those the draw's program and stages read);
   - after the pixel stage, the alpha test, the blend, the depth's write
     and the colour word's bytes, a part a vector.

   Each lane takes the column's own steps, on the same numbers in the
   same order. An edge's value at a column is a whole number; the loop of
   one column makes it a float from 32 bits where the row's values fit
   (narrow) and from 64 elsewhere, and the rows below from 32 bits and from
   a double, which holds it whole: the same rounding of the same number. A
   small triangle finds a row's columns by its edges' signs in a group's
   lanes (the columns port_raster_edges_keep keeps) rather than by the
   row's first and last. The stencil test and its operations run a word a
   lane too; a draw whose stencil runs after the alpha test, one with the
   check's map of close calls, and every check of the band walk, the plan
   or the combiners, go through the loop of one column.

   HALO2_PORT_PIXEL_WIDE=check (graphics_pixel.c): each band is drawn a
   column at a time, its rows of the target and of the depth target kept
   and put back, then drawn by this one, and the bytes, the pixels written
   and the counts compared (the counts on the error output: "graphics:
   raster wide check: ..."); check4, the same four columns at a time. */
int port_pixel_wide_mode(void);
int port_pixel_wide_halves(void);
int port_pixel_wide_lanes(void);
unsigned port_pixel_plan_wide(struct port_pixel_plan const *plan);
void port_pixel_plan_dark(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD mask);
unsigned port_pixel_spreads(struct port_pixel_state const *state);
DWORD port_pixel_plan_near(struct port_pixel_plan const *plan, struct port_lod_planes const *planes, long left, long right,
	long top, long bottom);
void port_pixel_plan_walk_alone(struct port_pixel_plan *plan);
int port_pixel_plan_rows_apart(struct port_pixel_plan const *plan);
int port_wide4_levels(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void *levels);
int port_wide8_levels(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void *levels);
#if PORT_WIDE_EIGHT
static void port_wide8_even_places(void const *of, long column, long row, void *inputs);
static void port_wideh_even_places(void const *of, long column, long row, void *inputs);
#endif
void port_wide4_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	void const *inputs, void const *levels, void *colours);
void port_wide8_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	void const *inputs, void const *levels, void *colours);
void port_wide4_span(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void const *inputs, void *colours);
void port_wide8_span(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void const *inputs, void *colours);
unsigned port_pixel_plan_alike(struct port_pixel_plan const *plan);
int port_pixel_plan_points(struct port_pixel_plan const *plan);
int port_wide8_even_begin(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float const (*corner)[4], float const (*across)[4], float const (*down)[4],
	float fx, float fy, long left, long right, long *least, long *most,
	void (*places)(void const *of, long column, long row, void *inputs), void const *of);
int port_wide8_even_shade(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state, long column, long row,
	void const *inputs, void *colours);
/* the same by halves */
int port_wideh_levels(struct port_pixel_plan const *plan, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void *levels);
void port_wideh_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	void const *inputs, void const *levels, void *colours);
void port_wideh_span(struct port_pixel_plan *plan, unsigned band, unsigned lanes, struct port_pixel_state *state,
	struct port_lod_planes const *planes, int const *columns, int const *rows, void const *inputs, void *colours);
int port_wideh_even_begin(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes, float const (*corner)[4], float const (*across)[4], float const (*down)[4],
	float fx, float fy, long left, long right, long *least, long *most,
	void (*places)(void const *of, long column, long row, void *inputs), void const *of);
int port_wideh_even_shade(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state, long column, long row,
	void const *inputs, void *colours);

/* a pixel's alpha where its texel's alpha of 0 leaves it out
   (graphics_pixel.c's PORT_PIXEL_LEFT_OUT) */
#define PORT_RASTER_LEFT_OUT 0x7fa05a5au
/* port_pixel_plan_wide's bits: the first colour, the second, each stage's
   third coordinate */
#define PORT_RASTER_WIDE_V0 2u
#define PORT_RASTER_WIDE_V1 4u
#define PORT_RASTER_WIDE_R 16u

/* a triangle's numbers for its rows, as port_raster_band set them up */
struct port_raster_wide
{
	struct port_target const *target;
	struct port_pixel_state *pixel;
	struct port_pixel_plan *plan;
	struct port_triangle const *triangle;
	struct port_lod_planes *planes;   /* its levels worked out at each pixel, or none */
	unsigned band, bands, reads, test_bits;
	DWORD mask;
	long left, right, top, bottom;
	long const *x, *y;
	int const *order;
	int perspective, group_count, fog_used;
	int const *groups;
	float fx, fy, depth0, dddx, dddy;
	/* what only a pixel's inputs, levels and colour need is worked out at
	   the triangle's first pixel past the depth and stencil tests (LATE
	   until then: port_raster_set_up): many triangles a band goes through
	   draw no pixel in it. Weighed through 1/w: one over each corner's w
	   and over the area; else the planes: each part's change across and
	   down */
	int late;
	float edges[4], inverse;    /* the corners' distances: dx01, dy01, dx20, dy20, and one over twice the area */
	long long area;
	float over_w[3], over_area;
	float color_dx[4], color_dy[4], part_dx[PORT_PIXEL_PARTS], part_dy[PORT_PIXEL_PARTS];
	struct port_lod_planes levels;
	unsigned spreads;           /* the stages that may take several reads (a bit each) */
	unsigned alike;             /* the stages whose texture is one colour (a bit each) */
	int points;
	struct port_raster_carry *carry;
	DWORD const *holes;   /* the stipple pattern's rows, or none */
	int half;             /* 1, every second row worked out, and written to two (port_raster_half_of);
	                         2, every second column of those too, each pixel written to four */
	/* the groups of coordinates no pixel needs (a bit each: a stage of one
	   colour), and whether the stages step a texel a pixel, for the groups
	   of eight that start from column EVEN_LEAST to EVEN_MOST
	   (port_wide8_even_begin) */
	unsigned skip;
	int even;
	long even_least, even_most;
	/* every pixel of the triangle has one colour before its blend
	   (port_raster_still_of): 1, not worked out yet; 2, STILL_OUT is it; 3,
	   and the blend is a number and a share of the pixel's own byte
	   (STILL_ADDS and STILL_KEEPS, a part each) */
	int still;
	float still_out[4], still_adds[4], still_keeps[4];
};

/* whether the stages ALIKE (a bit each: their texture is one colour,
   port_plan_alike_of) read that colour at each pixel of the triangle: a
   coordinate that is no number would give none. The corners' coordinates
   are numbers no larger than 2^40, and their q is such at every corner and
   never near 0: weighed through 1/w the shares are 0 or more and add up to
   1 (each w above 0), else q is the same at the three corners */
static __attribute__((noinline)) int port_raster_alike_holds(struct port_triangle const *triangle, int perspective,
	unsigned alike)
{
	float const far = 1099511627776.0f;
	int i, holds = 1;
	unsigned stage;
	if (perspective)
		for (i = 0; i < 3; i++)
			holds &= triangle->w[i] > 1e-20f && triangle->w[i] < 1e20f;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (alike & (1u << stage))
			for (i = 0; i < 3; i++)
			{
				float const *at = triangle->texture[i][stage];
				holds &= at[0] >= -far && at[0] <= far && at[1] >= -far && at[1] <= far && at[3] >= 1.0f / far && at[3] <= far &&
					(perspective || at[3] == triangle->texture[0][stage][3]);
			}
	return holds;
}

/* HALO2_PORT_RASTER_HALF, off by default: a host with few processors draws
   a scene of fewer pixels. 1: a draw with a depth test on a target of
   PORT_RASTER_HALF_LEAST rows or more has its even rows worked out alone,
   and each of their pixels goes to the row below too: the colour, the
   depth and the stencil. So the target keeps its size and the game and the
   textures made of it know nothing of it; what is drawn without a depth
   test (the menus, the text, the display over the scene) and the small
   targets keep every row, and so does a draw that does not go several
   columns at a time. Not where the band walk is being checked, whose other
   form draws every row. 2: every second column of those rows too, each
   pixel in two columns of two rows (rows_of's APART). */
#define PORT_RASTER_HALF_LEAST 400

/* the least box (less one) whose stages are asked whether they step a
   texel a pixel */
#define PORT_RASTER_EVEN_COLUMNS 15
#define PORT_RASTER_EVEN_ROWS 3

static int port_raster_half_value = -1;

static int port_raster_half(void)
{
	if (port_raster_half_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_HALF");
		port_raster_half_value = asked && strcmp(asked, "1") == 0 ? 1 : asked && strcmp(asked, "2") == 0 ? 2 : 0;
	}
	return port_raster_half_value;
}

static inline int port_raster_half_of(struct port_target const *target, struct port_pixel_state const *pixel)
{
	if (!(port_raster_half() && pixel && pixel->depth && target->height >= PORT_RASTER_HALF_LEAST &&
			!(target->height & 1) && pixel->depth_height >= target->height))
		return 0;
	return port_raster_half() == 2 && !(target->width & 1) && pixel->depth_width >= target->width ? 2 : 1;
}

/* the last pixels of the band's triangles, too few for a span of their
   own, that wait for the next triangle's of the same draw: PENDING of
   them, their places, depths, inputs and levels of detail (a vector of
   eight, or four, and as many past it, a number: 25 inputs, four levels
   and three numbers for each stage that takes several reads
   (graphics_pixel.c's PORT_PIXEL_SPREAD), the column, the row and the
   depth), and the box they lie in. Pixels apart from each other give the
   same bytes in any order; a triangle with a pixel at the place of one
   that waits sends those that wait out first. */
#define PORT_RASTER_CARRY_LEVELS 25
#define PORT_RASTER_LEVELS (4 * PORT_TEXTURE_STAGES)
#define PORT_RASTER_CARRY_COLUMN (PORT_RASTER_CARRY_LEVELS + PORT_RASTER_LEVELS)
#define PORT_RASTER_CARRY_ROW (PORT_RASTER_CARRY_COLUMN + 1)
#define PORT_RASTER_CARRY_DEPTH (PORT_RASTER_CARRY_COLUMN + 2)
#define PORT_RASTER_CARRY_ALL (PORT_RASTER_CARRY_COLUMN + 3)
struct port_raster_carry
{
	float __attribute__((aligned(32))) numbers[PORT_RASTER_CARRY_ALL][16];
	unsigned pending, used_count;
	unsigned char used[PORT_RASTER_CARRY_ALL];   /* the numbers the draw's plan reads */
	long left, right, top, bottom;
};

static __attribute__((noinline)) void port_raster_set_up(struct port_raster_wide const *triangles_numbers);
static unsigned long port_wide4_rows(struct port_raster_wide const *w);
static unsigned long port_wide4_carry_out(struct port_raster_wide const *w);
static unsigned port_wide4_covered(struct port_raster_corners const *c, int half);
#if PORT_WIDE_EIGHT
static unsigned long port_wide8_rows(struct port_raster_wide const *w);
static unsigned long port_wide8_carry_out(struct port_raster_wide const *w);
static unsigned port_wide8_covered(struct port_raster_corners const *c, int half);
static unsigned long port_wideh_rows(struct port_raster_wide const *w);
static unsigned long port_wideh_carry_out(struct port_raster_wide const *w);
static unsigned port_wideh_covered(struct port_raster_corners const *c, int half);
#endif

static unsigned long port_raster_carry_out(struct port_raster_wide const *w)
{
	if (!w->carry->pending)
		return 0;
#if PORT_WIDE_EIGHT
	if (port_pixel_wide_lanes() == 8)
		return port_pixel_wide_halves() ? port_wideh_carry_out(w) : port_wide8_carry_out(w);
#endif
	return port_wide4_carry_out(w);
}

/* for each eight-bit mask of a group's columns, the kept ones in their
   order, then the last lane's number */
static unsigned char port_wide_left[256][8];

__attribute__((constructor)) static void port_wide_left_begin(void)
{
	unsigned mask, lane;
	for (mask = 0; mask < 256; mask++)
	{
		unsigned kept = 0;
		for (lane = 0; lane < 8; lane++)
			if (mask & (1u << lane))
				port_wide_left[mask][kept++] = (unsigned char)lane;
		while (kept < 8)
			port_wide_left[mask][kept++] = 7;
	}
}

/* 1 when a draw whose stage reads its own target reads at each pixel that
   pixel's own texel alone: the texture is the target (the same first byte,
   pitch and 32-bit words in rows, as large, one level), and every triangle
   is flat with a texture coordinate that is the window's place itself (its
   planes, worked out as the band works them out, are exactly 1 and 0 a
   pixel, with q 1). Every step is then a whole number or a half, held
   exactly: the coordinate is the pixel's place and its weights are 0
   (PORT_W(none) in graphics_pixel.c), whatever the filter. The game copies
   the whole screen onto itself this way through its pixel program once a
   frame */
#define PORT_OWN_TRIANGLES 8
static int port_raster_own_texel(struct port_target const *target, struct port_pixel_state const *pixel, unsigned stage,
	struct port_triangle const *triangles, unsigned count)
{
	struct port_sampler const *s = &pixel->samplers[stage];
	int u = 4 + 4 * (int)stage, i;
	unsigned t;
	if (count > PORT_OWN_TRIANGLES || pixel->texture_modes[stage] != 1 || s->bits != target->bits ||
		s->pitch != target->pitch || !s->linear || s->cube || s->mip_levels != 1 || s->width < target->width ||
		s->height < target->height || s->bytes != 4 || s->swizzled || target->swizzled || target->width > 4096 ||
		target->height > 4096)
		return 0;
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		float dpdx[PORT_PIXEL_PARTS], dpdy[PORT_PIXEL_PARTS], fx[3], fy[3], dx01, dy01, dx20, dy20, twice;
		if (port_triangle_perspective(triangle))
			return 0;
		for (i = 0; i < 3; i++)
		{
			float x = triangle->x[i], y = triangle->y[i];
			/* whole pixels (so every sum below is exact) */
			if (!(x >= 0.0f && x <= 4096.0f && y >= 0.0f && y <= 4096.0f) || x != (float)(int)x || y != (float)(int)y ||
				triangle->texture[i][stage][0] != x || triangle->texture[i][stage][1] != y ||
				triangle->texture[i][stage][3] != 1.0f)
				return 0;
			fx[i] = x - 0.5f;
			fy[i] = y - 0.5f;
		}
		dx01 = fx[0] - fx[1];
		dy01 = fy[0] - fy[1];
		dx20 = fx[2] - fx[0];
		dy20 = fy[2] - fy[0];
		twice = dx01 * dy20 - dx20 * dy01;
		port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, twice != 0.0f ? 1.0f / twice : 0.0f, dpdx, dpdy);
		if (dpdx[u] != 1.0f || dpdy[u] != 0.0f || dpdx[u + 1] != 0.0f || dpdy[u + 1] != 1.0f || dpdx[u + 3] != 0.0f ||
			dpdy[u + 3] != 0.0f)
			return 0;
	}
	return 1;
}

/* a draw whose stages read bytes of its own target, or of a depth buffer
   it writes: its spans must hold the pixels the loop of one column's do,
   unless each pixel reads its own texel alone. (A draw that only tests its
   depth reads the same bytes in any order: the haze that takes its colour
   from the depth behind each pixel) */
static size_t port_raster_stage_bytes(struct port_sampler const *sampler);
static void port_raster_plan_own(struct port_pixel_plan *plan, struct port_target const *target,
	struct port_pixel_state const *pixel, struct port_triangle const *triangles, unsigned count)
{
	unsigned stage;
	if (!plan || !port_pixel_plan_wide(plan))
		return;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		BYTE const *end;
		if (!s->on || !s->bits)
			continue;
		end = s->bits + port_raster_stage_bytes(s);
		if ((s->bits < target->bits + (size_t)target->height * target->pitch && end > target->bits &&
				!port_raster_own_texel(target, pixel, stage, triangles, count)) ||
			(((pixel->depth && pixel->writes_depth) || pixel->stencil) &&
				s->bits < pixel->depth_bits + (size_t)pixel->depth_height * pixel->depth_pitch && end > pixel->depth_bits))
			port_pixel_plan_walk_alone(plan);
	}
}

/* the check's counts: bands drawn both ways, those whose bytes, pixels
   written or counts differ, and the pixels written */
static unsigned long port_wide_checked, port_wide_different;
static unsigned long long port_wide_checked_pixels;

static void port_wide_report(char const *when)
{
	fprintf(stderr, "graphics: raster wide check: %s%lu bands drawn both ways, %lu different, %llu pixels written\n", when,
		port_wide_checked, port_wide_different, port_wide_checked_pixels);
}

static void port_wide_last_report(void)
{
	if (port_wide_checked)
		port_wide_report("at the end, ");
}

/* the counts of a triangle without a pixel its edges keep, as the band
   walk makes them (past level 0, a level of detail at each pixel), with
   none of its other work */
/* two of the notes' counts are of triangles, not pixels: those that read a
   texture past level 0, and those with a level of detail at each pixel.
   They need planes no pixel of such a triangle uses, and the ones that
   draw nothing are counted too. So they are made only where somebody may
   read them: with a frame file, whose notes hold them, or with
   HALO2_PORT_RASTER_COUNTS=1 (0: never), and under the check of the reads
   side by side, which compares them. Nothing drawn depends on them. */
static int port_raster_counts_value = -1;

static __attribute__((noinline)) int port_raster_counts_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_COUNTS"), *file = getenv("HALO2_PORT_FRAME_FILE");
	int on = asked && strcmp(asked, "0") == 0 ? 0 : (asked && strcmp(asked, "1") == 0) || (file && *file);
	port_raster_counts_value = on || port_pixel_wide_mode() == 2;
	return port_raster_counts_value;
}

static inline __attribute__((always_inline)) int port_raster_counts(void)
{
	return port_raster_counts_value >= 0 ? port_raster_counts_value : port_raster_counts_read();
}

static __attribute__((noinline)) void port_raster_count_triangle(struct port_triangle const *triangle,
	struct port_pixel_state *pixel, unsigned spreads)
{
	float dpdx[PORT_PIXEL_PARTS], dpdy[PORT_PIXEL_PARTS], dtdx[4][4], dtdy[4][4], fx[3], fy[3];
	struct port_lod_planes planes;
	int i;
	if (!pixel)
		return;
	for (i = 0; i < 3; i++)
	{
		fx[i] = triangle->x[i] - 0.5f;
		fy[i] = triangle->y[i] - 0.5f;
	}
	{
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, inverse, dpdx, dpdy);
	}
	memcpy(dtdx, &dpdx[4], sizeof(dtdx));
	memcpy(dtdy, &dpdy[4], sizeof(dtdy));
	if (port_pixel_triangle(pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy))
		pixel->counts->past_level0++;
	if (port_triangle_planes(triangle, pixel, &planes, spreads))
		pixel->counts->lod_per_pixel++;
}

/* the numbers of a triangle's pixels are made at its first pixel in the
   band past the depth and stencil tests: many of the triangles a band goes
   through have none there, hidden or between the pixels' centres.

   Weighed through 1/w, as nearly every mesh is, a pixel takes the corners'
   own numbers and each flat stage has its level at each pixel, so no plane
   but those of the levels is needed; the others serve only the count of
   triangles past level 0 (port_raster_count_triangle makes it, when the
   counts are asked for). */
static int port_raster_late_value = -1;   /* HALO2_PORT_RASTER_LATE: 0, before its rows (for a comparison) */

static int port_raster_late(void)
{
	if (port_raster_late_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_LATE");
		port_raster_late_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_raster_late_value;
}

/* ---- a triangle of one colour ----

   The menus lay panels of one colour over the screen, and the game fades
   it, with a texture of one colour (port_plan_alike_of), or none, and the
   same colour at the three corners. Where every part the pixels read is
   the same at the corners (its changes across and down worked out as 0, so
   each pixel's sum is the first corner's number to the last bit), every
   stage's texture is one colour, and nothing asks for a level or a place
   at the pixel, the colour of the triangle's first whole group is worked
   out as any other and kept for the rest. A blend whose two factors are of
   the source or of the blend colour alone is then one product and one sum
   a part, a run of whole groups at a time (PORT_W(still_run)): an eighth
   of the time of a pass over the screen. Any other blend goes through the
   steps of every pixel from the colour on.
   HALO2_PORT_RASTER_STILL=0: every group works its own colour out. */
static int port_raster_still_value = -1;

static __attribute__((noinline)) int port_raster_still_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_STILL");
	port_raster_still_value = !(asked && !strcmp(asked, "0"));
	return port_raster_still_value;
}

/* (its test counts what goes each of the two ways) */
#ifndef PORT_TEST_STILL
#define PORT_TEST_STILL(count, pixels) ((void)0)
#endif

static int port_raster_still_of(struct port_raster_wide const *w)
{
	struct port_pixel_state const *pixel = w->pixel;
	int k, c, moves = 0;
	if (w->perspective || w->planes || w->points || w->half || pixel->kill ||
		!(port_raster_still_value < 0 ? port_raster_still_read() : port_raster_still_value))
		return 0;
	for (k = 0; k < w->group_count; k++)
		if (w->groups[k] && !(w->skip >> w->groups[k] & 1))
			return 0;
	/* (a change that is not a number is none) */
	for (c = 0; c < 4; c++)
	{
		moves |= (w->reads & PORT_RASTER_WIDE_V0) && !(w->color_dx[c] == 0.0f && w->color_dy[c] == 0.0f);
		moves |= (w->reads & PORT_RASTER_WIDE_V1) && !(w->part_dx[c] == 0.0f && w->part_dy[c] == 0.0f);
	}
	moves |= w->fog_used && !(w->part_dx[PORT_PIXEL_FOG_PART] == 0.0f && w->part_dy[PORT_PIXEL_FOG_PART] == 0.0f);
	return !moves;
}

static __attribute__((noinline)) void port_raster_set_up(struct port_raster_wide const *numbers)
{
	struct port_raster_wide *w = (struct port_raster_wide *)numbers;
	struct port_triangle const *triangle = w->triangle;
	struct port_pixel_state *pixel = w->pixel;
	unsigned band = w->band, bands = w->bands;
	int i, c;
	w->late = 0;
	w->even = 0;
	w->still = 0;
	if (w->perspective)
	{
		for (i = 0; i < 3; i++)
			w->over_w[i] = 1.0f / triangle->w[i];
		w->over_area = 1.0f / (float)(w->area < 0 ? -w->area : w->area);
		pixel->point_set = 0;
		for (i = 0; i < PORT_TEXTURE_STAGES; i++)
			pixel->lods[i] = 0.0f;
	}
	else
	{
		float const dx01 = w->edges[0], dy01 = w->edges[1], dx20 = w->edges[2], dy20 = w->edges[3];
		for (c = 0; c < 4; c++)
		{
			float da01 = triangle->color[0][c] - triangle->color[1][c];
			float da20 = triangle->color[2][c] - triangle->color[0][c];
			w->color_dx[c] = (da01 * dy20 - dy01 * da20) * w->inverse;
			w->color_dy[c] = (da20 * dx01 - dx20 * da01) * w->inverse;
		}
		port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, w->inverse, w->part_dx, w->part_dy);
		port_pixel_triangle(pixel, (float const (*)[4])&w->part_dx[4], (float const (*)[4])&w->part_dy[4]);
	}
	w->planes = NULL;
	if (port_triangle_planes(triangle, pixel, &w->levels, w->spreads))
	{
		/* without the stages of one colour, and the coordinates a cube map's
		   or a dot-product read's level comes from where no such level is
		   asked for */
		w->levels.stages &= ~w->alike;
		if (!w->points)
			w->levels.needs = w->spreads & ~w->alike;
		/* the stages not minified anywhere in the triangle's box on this
		   band's rows take level 0 once (a cube map's too, marked beside
		   NEEDS, whose bits the steps pixel by pixel still read) */
		if ((w->levels.stages | w->levels.needs) && (w->right - w->left + 1) * (w->bottom - w->top + 1) >= PORT_RASTER_NEAR_PIXELS)
		{
			long from = w->top, to = w->bottom;
			if (bands > 1)
			{
				unsigned long first = (unsigned long)from / PORT_RASTER_BAND_ROWS, last = (unsigned long)to / PORT_RASTER_BAND_ROWS;
				unsigned long past = (band + bands - first % bands) % bands, before = (last % bands + bands - band) % bands;
				if (past)
					from = (long)((first + past) * PORT_RASTER_BAND_ROWS);
				if (before)
					to = (long)((last - before) * PORT_RASTER_BAND_ROWS + PORT_RASTER_BAND_ROWS - 1);
			}
			if ((w->right - w->left + 1) * (to - from + 1) >= PORT_RASTER_NEAR_PIXELS)
			{
				DWORD near = port_pixel_plan_near(w->plan, &w->levels, w->left, w->right, from, to), stage;
				for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
					if (near & (1u << stage))
						pixel->lods[stage] = 0.0f;
				w->levels.stages &= ~near;
				/* (and one that takes several reads has one) */
				w->levels.needs |= (near & (((1u << PORT_TEXTURE_STAGES) - 1) << PORT_LOD_NEAR_CUBES)) |
					(near & w->spreads) << PORT_LOD_NEAR_CUBES;
			}
		}
		if (w->levels.stages || (w->levels.needs & ~(w->levels.needs >> PORT_LOD_NEAR_CUBES) & ((1u << PORT_TEXTURE_STAGES) - 1)))
			w->planes = &w->levels;
		/* (for a draw whose stages all go pixel by pixel, which reads them set
		   out for the triangle; the others' spans set them out themselves
		   when one has to) */
		if (w->planes && port_pixel_plan_rows_apart(w->plan))
			port_pixel_plan_lods_triangle(w->plan, band, w->planes);
	}
	w->still = port_raster_still_of(w);
#if PORT_WIDE_EIGHT
	/* stages that step a texel a pixel, or another power of two */
	if (!w->perspective && w->right - w->left >= PORT_RASTER_EVEN_COLUMNS && w->bottom - w->top >= PORT_RASTER_EVEN_ROWS &&
		port_pixel_wide_lanes() == 8)
		w->even = (port_pixel_wide_halves() ? port_wideh_even_begin : port_wide8_even_begin)(w->plan, band, pixel, w->planes, triangle->texture[0],
			(float const (*)[4])&w->part_dx[4], (float const (*)[4])&w->part_dy[4], w->fx, w->fy, w->left, w->right,
			&w->even_least, &w->even_most, port_pixel_wide_halves() ? port_wideh_even_places : port_wide8_even_places, w);
#endif
}

/* ---- the hidden blocks of a triangle ----

   Many of the triangles a band goes to have nothing to show there because
   every pixel of theirs lies behind what is drawn already. Here the depth
   is looked at in blocks of eight columns and eight rows: a block whose
   farthest depth word lies before the nearest point the triangle's plane
   has over it holds no pixel that passes. The box the triangle's rows are
   walked in loses its hidden columns of blocks at the left and at the
   right, then its hidden rows of blocks at the top and at the bottom; when
   nothing is left, the triangle is done.

   The farthest word of a block is read from the depth itself, the first
   time a draw's band asks for it, and kept until that band's walk ends. So
   nothing has to be told of a clear, of a copy into the depth, or of
   another draw. Within the walk only its own triangles write there, and
   the pixels let through by the tests this way serves (less, equal, less
   or equal) never move a word away from the eye: a kept word may lie too
   far, which leaves a block out less often, never too near. A draw whose
   test runs the other way, or whose stencil operation changes a word where
   a test fails, goes the longer way, as does one with the depth on z.

   The bound: 1/w is even over the screen, so its most over a block is at a
   corner; the sum of what the three products can lose by rounding is added
   to it, and two whole steps to the depth word. A block with a word at the
   largest of all is never hidden: a pixel past the largest is held there
   (the sky's), and is equal to it.

   Most hidden triangles are small, so the walk has little to lose on them:
   a draw that finds fewer than one in 16 stops asking after
   PORT_COARSE_TRIES triangles.

   HALO2_PORT_RASTER_COARSE: 0, never; unset, wherever nobody reads the
   counts (HALO2_PORT_RASTER_COUNTS: the pixels left out here are not
   counted as hidden); 1, always; check, always, and every pixel of the box
   left out goes through the test itself (the counts on the error output,
   "graphics: hidden blocks check: ..."). */
#define PORT_COARSE_COLUMNS 128
#define PORT_COARSE_ROWS 96
#define PORT_COARSE_TRIES 64

struct port_raster_coarse
{
	unsigned walk;                                              /* this walk's number */
	struct
	{
		unsigned walk;                                          /* the walk FAR was read in */
		DWORD far;                                              /* the farthest depth word of the block */
	} block[PORT_COARSE_ROWS][PORT_COARSE_COLUMNS];
};
static struct port_raster_coarse __attribute__((aligned(64))) port_raster_coarses[PORT_RASTER_BANDS];

static int port_raster_coarse_value = -1;
static unsigned long port_raster_coarse_counts[3];             /* the check's: triangles, pixels left out, wrong */

static void port_raster_coarse_report(void)
{
	fprintf(stderr, "graphics: hidden blocks check: at the end, %lu triangles made smaller or left out, %lu pixels of theirs "
		"asked for, %lu not hidden\n", port_raster_coarse_counts[0], port_raster_coarse_counts[1], port_raster_coarse_counts[2]);
}

static __attribute__((noinline)) int port_raster_coarse_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_COARSE");
	int mode = !asked || !*asked ? !port_raster_counts() : strcmp(asked, "0") == 0 ? 0 : strcmp(asked, "check") == 0 ? 2 : 1;
	if (mode == 2)
		port_raster_at_end(port_raster_coarse_report, &told);
	port_raster_coarse_value = mode;
	return mode;
}

/* whether a draw's band may go this way (its triangles' own places aside) */
static int port_raster_coarse_serves(struct port_pixel_state const *pixel)
{
	int mode = port_raster_coarse_value >= 0 ? port_raster_coarse_value : port_raster_coarse_read();
	/* (not with the depth offset on: a pixel's word is then not its w,
	   which is what a block's test reads) */
	if (!mode || pixel->depth != 2 || pixel->depth_function < 0x201 || pixel->depth_function > D3DCMP_LESSEQUAL ||
		!(pixel->depth_near_test > 0.0f) || pixel->depth_width > 8 * PORT_COARSE_COLUMNS ||
		pixel->depth_height > 8 * PORT_COARSE_ROWS || pixel->depth_offset)
		return 0;
	return pixel->stencil && (pixel->stencil_fail != D3DSTENCILOP_KEEP || pixel->stencil_depth_fail != D3DSTENCILOP_KEEP) ? 0 : mode;
}

/* the farthest depth word of a block (its part within the depth) */
static __attribute__((noinline)) DWORD port_raster_block_far(struct port_pixel_state const *pixel, long across, long down)
{
	BYTE const *at = pixel->depth_bits + (size_t)down * 8 * pixel->depth_pitch + (size_t)across * 32;
	long rows = (long)pixel->depth_height - down * 8, columns = (long)pixel->depth_width - across * 8, row, column;
	DWORD far = 0;
	rows = rows < 8 ? rows : 8;
	if (columns >= 8)
	{
		/* (the words' sign bits turned: the SSE2 compare is of signed
		   numbers) */
		__m128i turn = _mm_set1_epi32((int)0x80000000u), most = turn, other = turn;
		DWORD __attribute__((aligned(16))) out[4];
		for (row = 0; row < rows; row++, at += pixel->depth_pitch)
		{
			__m128i a = _mm_xor_si128(_mm_loadu_si128((__m128i const *)(void const *)at), turn);
			__m128i b = _mm_xor_si128(_mm_loadu_si128((__m128i const *)(void const *)(at + 16)), turn);
			__m128i over = _mm_cmpgt_epi32(a, most), past = _mm_cmpgt_epi32(b, other);
			most = _mm_or_si128(_mm_and_si128(over, a), _mm_andnot_si128(over, most));
			other = _mm_or_si128(_mm_and_si128(past, b), _mm_andnot_si128(past, other));
		}
		{
			__m128i over = _mm_cmpgt_epi32(most, other);
			most = _mm_or_si128(_mm_and_si128(over, most), _mm_andnot_si128(over, other));
		}
		_mm_store_si128((__m128i *)(void *)out, _mm_xor_si128(most, turn));
		for (column = 0; column < 4; column++)
			far = out[column] > far ? out[column] : far;
		return far >> 8;
	}
	for (row = 0; row < rows; row++, at += pixel->depth_pitch)
		for (column = 0; column < columns; column++)
			far = ((DWORD const *)(void const *)at)[column] > far ? ((DWORD const *)(void const *)at)[column] : far;
	return far >> 8;
}

/* whether no pixel of a block is before what is drawn: MOST, the most 1/w
   of the triangle's plane over it */
static inline __attribute__((always_inline)) int port_raster_block_hidden(struct port_raster_coarse *coarse,
	struct port_pixel_state const *pixel, long across, long down, float most)
{
	if (coarse->block[down][across].walk != coarse->walk)
	{
		coarse->block[down][across].far = port_raster_block_far(pixel, across, down);
		coarse->block[down][across].walk = coarse->walk;
	}
	return coarse->block[down][across].far < 16777215 &&
		most * ((float)(int)coarse->block[down][across].far + 2.0f) < 0.999999f;
}

/* the check: every pixel of the box BEFORE outside the box AFTER, through
   the test itself */
static __attribute__((noinline)) void port_raster_coarse_check(struct port_pixel_state const *pixel, unsigned band,
	unsigned bands, float const plane[5], long const before[4], long const after[4], int left)
{
	unsigned long pixels = 0, wrong = 0;
	long row, column;
	for (row = before[2]; row <= before[3]; row++)
	{
		if (bands > 1 && (unsigned)(row / PORT_RASTER_BAND_ROWS) % bands != band)
			continue;
		for (column = before[0]; column <= before[1]; column++)
		{
			float d = (plane[0] + plane[1] * ((float)column - plane[3])) + plane[2] * ((float)row - plane[4]), w;
			DWORD word = ((DWORD const *)(void const *)(pixel->depth_bits + (size_t)row * pixel->depth_pitch))[column] >> 8;
			if (left && column >= after[0] && column <= after[1] && row >= after[2] && row <= after[3])
				continue;
			pixels++;
			w = d > 0.0f ? 1.0f / d : 0.0f;
			wrong += w >= pixel->depth_near_test && w <= pixel->depth_far &&
				(w < 16777215.0f ? (DWORD)(w + 0.5f) : 16777215) <= word;
		}
	}
	__atomic_add_fetch(&port_raster_coarse_counts[0], 1, __ATOMIC_RELAXED);
	__atomic_add_fetch(&port_raster_coarse_counts[1], pixels, __ATOMIC_RELAXED);
	__atomic_add_fetch(&port_raster_coarse_counts[2], wrong, __ATOMIC_RELAXED);
}

/* the triangle's box on this band's rows without its hidden blocks at the
   sides; 0 when nothing is left. PLANE: 1/w at the first corner, its steps
   across and down, and the corner's place; BOX: left, right, top, bottom */
static __attribute__((noinline)) int port_raster_coarse_box(struct port_raster_coarse *coarse, struct port_pixel_state const *pixel,
	unsigned band, unsigned bands, float const plane[5], long box[4], int mode)
{
	long const before[4] = { box[0], box[1], box[2], box[3] };
	long from = box[2], to = box[3], left = box[0] >> 3, right = box[1] >> 3, rows[2 * PORT_COARSE_ROWS / 2], row, column;
	int count = 0, first = 0, last, k, trimmed = 0;
	float most[PORT_COARSE_ROWS], rounds, ends[2];
	/* the band's block rows in the box, and the most each adds to 1/w */
	ends[0] = plane[1] * ((float)box[0] - plane[3]);
	ends[1] = plane[1] * ((float)box[1] - plane[3]);
	rounds = __builtin_fabsf(plane[0]) + __builtin_fabsf(ends[0]) + __builtin_fabsf(ends[1]);
	ends[0] = plane[2] * ((float)from - plane[4]);
	ends[1] = plane[2] * ((float)to - plane[4]);
	rounds = 1e-6f * (rounds + __builtin_fabsf(ends[0]) + __builtin_fabsf(ends[1])) + plane[0];
	for (row = from >> 3; row <= to >> 3; row++)
	{
		long high = row * 8 > from ? row * 8 : from, low = row * 8 + 7 < to ? row * 8 + 7 : to;
		if (bands > 1 && (unsigned)(row * 8 / PORT_RASTER_BAND_ROWS) % bands != band)
			continue;
		rows[count] = row;
		most[count++] = rounds + plane[2] * ((float)(plane[2] > 0.0f ? low : high) - plane[4]);
	}
	if (!count)
		return 0;
	last = count - 1;
#define PORT_COARSE_COLUMN(at) (plane[1] * ((float)(plane[1] > 0.0f ? ((at) * 8 + 7 < box[1] ? (at) * 8 + 7 : box[1]) : \
	((at) * 8 > box[0] ? (at) * 8 : box[0])) - plane[3]))
	/* from the left, then from the right */
	for (column = left; column <= right; column++)
	{
		float add = PORT_COARSE_COLUMN(column);
		for (k = 0; k < count && port_raster_block_hidden(coarse, pixel, column, rows[k], most[k] + add); k++)
			;
		if (k < count)
			break;
	}
	if (column > right)
	{
		if (mode == 2)
			port_raster_coarse_check(pixel, band, bands, plane, before, box, 0);
		return 0;
	}
	trimmed = column > left;
	left = column;
	for (column = right; column > left; column--)
	{
		float add = PORT_COARSE_COLUMN(column);
		for (k = 0; k < count && port_raster_block_hidden(coarse, pixel, column, rows[k], most[k] + add); k++)
			;
		if (k < count)
			break;
	}
	trimmed |= column < right;
	right = column;
	/* the rows of blocks (one row at least holds a block that is not
	   hidden) */
	for (; first < last; first++)
	{
		for (column = left; column <= right && port_raster_block_hidden(coarse, pixel, column, rows[first],
			most[first] + PORT_COARSE_COLUMN(column)); column++)
			;
		if (column <= right)
			break;
	}
	for (; last > first; last--)
	{
		for (column = left; column <= right && port_raster_block_hidden(coarse, pixel, column, rows[last],
			most[last] + PORT_COARSE_COLUMN(column)); column++)
			;
		if (column <= right)
			break;
	}
#undef PORT_COARSE_COLUMN
	trimmed |= first > 0 || last < count - 1;
	if (!trimmed)
		return 1;
	if (left * 8 > box[0])
		box[0] = left * 8;
	if (right * 8 + 7 < box[1])
		box[1] = right * 8 + 7;
	if (first > 0)
		box[2] = rows[first] * 8;
	if (last < count - 1)
		box[3] = rows[last] * 8 + 7;
	if (mode == 2)
		port_raster_coarse_check(pixel, band, bands, plane, before, box, 1);
	return 2;
}

/* the draw's triangles on the rows of one band (all rows when bands is 1);
   with LIST, the draw's list of their corners (port_raster_box); with WIDE
   (what port_pixel_plan_wide gave the draw), each triangle's rows go eight
   or four columns at a time (port_wide8_rows, port_wide4_rows) */
/* the band's first rows of a box (LEFT its first column), their depth words
   and pixels on their way (another thread may have written them last) */
static inline __attribute__((always_inline)) void port_raster_rows_ahead(struct port_target const *target,
	struct port_pixel_state const *pixel, unsigned band, unsigned bands, long left, long top, long bottom)
{
	unsigned long block = (unsigned long)top / PORT_RASTER_BAND_ROWS;
	unsigned apart = (band + bands - (unsigned)(block % bands)) % bands;
	long from = apart ? (long)((block + apart) * PORT_RASTER_BAND_ROWS) : top;
	long past = (long)((block + apart + 1) * PORT_RASTER_BAND_ROWS);
	for (; from <= bottom && from < past; from++)
	{
		if (pixel->depth || pixel->stencil)
			_mm_prefetch((char const *)pixel->depth_bits + (size_t)from * pixel->depth_pitch + (size_t)left * 4, _MM_HINT_T0);
		_mm_prefetch((char const *)target->bits + (size_t)from * target->pitch + (size_t)left * 4, _MM_HINT_T0);
	}
}

static unsigned long port_raster_band_walk(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	struct port_pixel_plan *plan, unsigned band, unsigned bands, struct port_raster_corners const *list, unsigned wide)
{
	unsigned long written = 0;
	unsigned t;
	struct port_raster_carry carry;
	struct port_raster_wide w;
	unsigned const *masks;
	unsigned band_bit = 1u << (band & 31);
	/* the bytes without the library call where the rounding allows (the
	   thread's rounding is the draw's, set before) */
	int nearest = port_pixel_rounds_nearest(), checking = 0;
	/* the corners' steps through the SSE unit's conversion, the units'
	   rounding read once for the band */
	int snap_fast = port_snap_fast();
	/* the pixels waiting in the span (a draw's pixels go a span at a time
	   when its plan says so) */
	int span = 0;
	unsigned pending = 0;
	long span_column[PORT_RASTER_SPAN];
	DWORD *span_depth_word[PORT_RASTER_SPAN], span_depth[PORT_RASTER_SPAN];
	/* the draw's spans wait for their levels of detail (a triangle whose
	   levels are worked out at each pixel then has its span's worked out at
	   once) */
	int span_waits = 0;
	/* the draw's stages go side by side, so only a triangle that does not
	   needs its planes set out for the loop of one column */
	int beside;
	/* the stipple pattern's rows, or none (a draw with no pixel stage goes
	   through the pattern too) */
	DWORD const *holes = port_raster_holes_held;
	/* the band walk's forms (HALO2_PORT_RASTER_BAND), and the depth and
	   stencil functions as bits, once a band */
	int band_mode = port_corners_mode();
	/* the stages whose texture is one colour */
	unsigned alike = wide && plan ? port_pixel_plan_alike(plan) : 0;
	/* whether triangles are counted for the notes */
	int counts = port_raster_counts(), late = port_raster_late();
	/* the stages that may take several reads */
	unsigned spreads = pixel ? port_pixel_spreads(pixel) : 0;
	int points = wide && plan ? port_pixel_plan_points(plan) : 1;
	/* every second row alone (a setting); 2, every second column too */
	int half = band_mode != 2 && port_pixel_wide_mode() != 2 ? port_raster_half_of(target, pixel) : 0;
	unsigned test_bits = 0x3f;
	/* the parts the draw's pixel stage reads (port_pixel_shade), weighed at
	   each pixel; the others stay 0 */
	int used[PORT_PIXEL_PARTS], used_count = 0;
	/* weighed four at a time (each part through the same steps as one:
	   port_pixel_groups_used), the parts in the order port_part numbers
	   them (the second colour, then the four stages' coordinates), the fog
	   factor beside them; once a band, as they depend on the draw's pixel
	   state alone */
	int groups[5], group_count = 0, fog_used = 0;
	if (pixel)
	{
		test_bits = port_raster_compare_bits(pixel->depth_function) |
			(port_raster_compare_bits(pixel->stencil_function) << 3);
		used_count = port_pixel_parts_used(pixel, used);
		group_count = port_pixel_groups_used(used, used_count, groups, &fog_used);
	}
	if (plan)
	{
		port_pixel_plan_band(plan, band, pixel);
		checking = port_pixel_plan_checking(plan);
		span = port_pixel_plan_spans(plan);
		span_waits = span && port_pixel_plan_span_waits(plan);
	}
	/* (the pixels an alpha kill may leave out: side by side, or one by one
	   without the plan) */
	struct port_pixel_plan *const plan_alone = pixel && pixel->kill ? NULL : plan;
	if (!plan_alone)
		span = span_waits = 0;
	/* the half of each triangle's mask with the band's bit */
	carry.pending = carry.used_count = 0;
	beside = wide && plan && !port_pixel_plan_rows_apart(plan);
	/* the triangle after this one in the band, and whether this one's rows
	   were sent for while the one before it was drawn */
	unsigned after = ~0u, sent = ~0u;
	masks = list && bands > 1 ? (unsigned const *)(void const *)port_raster_list_masks(list, count) + (band >> 5) : NULL;
	/* what the band's triangles share, once a band */
	w.target = target;
	w.pixel = pixel;
	w.plan = plan;
	w.band = band;
	w.bands = bands;
	w.spreads = spreads;
	w.reads = wide;
	w.test_bits = test_bits;
	w.mask = mask;
	w.group_count = group_count;
	w.fog_used = fog_used;
	w.groups = groups;
	w.carry = &carry;
	w.holes = holes;
	w.half = half;
	w.alike = alike;
	w.points = points;
	w.skip = alike << 1;
	/* the blocks of a triangle that are hidden */
	int coarse = wide && plan ? port_raster_coarse_serves(pixel) : 0, coarse_tries = 0, coarse_finds = 0;
	if (coarse && !++port_raster_coarses[band].walk)
	{
		memset(&port_raster_coarses[band], 0, sizeof(port_raster_coarses[band]));
		port_raster_coarses[band].walk = 1;
	}
	for (t = 0; t < count; t++)
	{
		/* a band leaves a triangle without pixels in its rows by the draw's
		   list alone, without reading the triangle (the same triangles as
		   the tests below: a corner without a step, no area, no pixel in
		   the rectangle, none of the band's rows, and a small triangle
		   without a pixel its edges keep in the band's rows) */
		if (masks)
		{
			unsigned next, most;
			while (t < count && !(masks[2 * t] & band_bit))
				t++;
			if (t == count)
				break;
			/* the band's next triangle on its way (its 348 bytes are read from
			   memory another thread wrote) */
			next = t + 1;
			most = t + 64 < count ? t + 64 : count;
			while (next < most && !(masks[2 * next] & band_bit))
				next++;
			after = next < most ? next : ~0u;
			if (next < most)
			{
				char const *from = (char const *)&triangles[next];
				size_t k;
				for (k = 0; k < sizeof(struct port_triangle); k += 64)
					_mm_prefetch(from + k, _MM_HINT_T0);
				_mm_prefetch((char const *)&list[next], _MM_HINT_T0);
			}
		}
		struct port_triangle const *triangle = &triangles[t];
		long x[3], y[3], left, right, top, bottom, row, column;
		int order[3] = { 0, 1, 2 }, i, c;
		unsigned counter;
		long long area;
		float fx[3], fy[3], dadx[4], dady[4], dpdx[PORT_PIXEL_PARTS], dpdy[PORT_PIXEL_PARTS];
		float depth0 = 0.0f, dddx = 0.0f, dddy = 0.0f;
		float over_w[3] = { 1.0f, 1.0f, 1.0f }, over_area = 0.0f;
		int ok = 1, perspective;
		/* weighed through 1/w: the level of detail at each pixel */
		struct port_lod_planes lod_planes;
		int lod_per_pixel = 0, waiting = 0;
		union
		{
			port_raster_vec v[5];
			float f[20];
		} parts;
		float fog_part = 0.0f, fog_corner[3] = { 0.0f, 0.0f, 0.0f }, fog_dx = 0.0f, fog_dy = 0.0f;
		port_raster_vec corner[3][5], group_dx[5], group_dy[5], color_corner[3], color_dx, color_dy;
		struct port_raster_corners const *listed = list ? &list[t] : NULL;
		perspective = port_triangle_perspective(triangle);
		/* with the depth test on w every corner is past the near plane
		   (port_clip_near); a corner at or behind the eye has no place */
		if (pixel && pixel->depth == 2 &&
			!(triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f))
			continue;
		if (listed)
		{
			if (listed->kind == PORT_CORNERS_NO_STEP)
				continue;
			for (i = 0; i < 3; i++)
			{
				x[i] = listed->x[i];
				y[i] = listed->y[i];
			}
			area = listed->area;
		}
		else
		{
			for (i = 0; i < 3; i++)
				ok &= port_snap_with(triangle->x[i], &x[i], snap_fast) & port_snap_with(triangle->y[i], &y[i], snap_fast);
			if (!ok)
				continue;
			area = port_edge(x[0], y[0], x[1], y[1], x[2], y[2]);
		}
		if (area == 0)
			continue;
		/* turned clockwise: the edges' insides are positive */
		if (area < 0)
		{
			order[1] = 2;
			order[2] = 1;
		}
		if (perspective && band == 0 && !masks)
			port_pixel_counts.perspective++;
		if (listed)
		{
			if (listed->kind == PORT_CORNERS_COUNTED)
			{
				port_raster_count_triangle(triangle, pixel, spreads);
				continue;
			}
			if (listed->kind != PORT_CORNERS_DRAWN)
				continue;
			left = listed->left;
			right = listed->right;
			top = listed->top;
			bottom = listed->bottom;
		}
		else
		{
			/* the pixels whose centres the triangle's box holds, within the
			   rectangle */
			left = x[0] < x[1] ? x[0] : x[1];
			left = left < x[2] ? left : x[2];
			right = x[0] > x[1] ? x[0] : x[1];
			right = right > x[2] ? right : x[2];
			top = y[0] < y[1] ? y[0] : y[1];
			top = top < y[2] ? top : y[2];
			bottom = y[0] > y[1] ? y[0] : y[1];
			bottom = bottom > y[2] ? bottom : y[2];
			/* to whole pixels: the first centre at or after, the last at or
			   before */
			left = left <= 0 ? -((-left) / PORT_RASTER_STEP) : (left + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
			top = top <= 0 ? -((-top) / PORT_RASTER_STEP) : (top + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
			right = right >= 0 ? right / PORT_RASTER_STEP : -((-right + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
			bottom = bottom >= 0 ? bottom / PORT_RASTER_STEP : -((-bottom + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
			if (left < (long)x0)
				left = (long)x0;
			if (top < (long)y0)
				top = (long)y0;
			if (right > (long)x1 - 1)
				right = (long)x1 - 1;
			if (bottom > (long)y1 - 1)
				bottom = (long)y1 - 1;
			if (left > right || top > bottom)
				continue;
			/* a triangle with none of this thread's rows draws nothing here, so
			   its planes are not worked out */
			if (band != 0 && !port_raster_band_rows(top, bottom, band, bands))
				continue;
		}
		/* a triangle's counts (read past level 0, weighed at each pixel) are
		   made by the band of its first row, so each triangle with pixels is
		   counted once, in that band's counts, which go to the draw's (added
		   up after a shared draw). Band 0 counts those weighed through 1/w,
		   above, from every triangle */
		counter = bands < 2 ? 0u : (unsigned)(((unsigned long)top / PORT_RASTER_BAND_ROWS) % bands);
		if (band == 0 && !port_raster_band_rows(top, bottom, 0, bands))
			continue;
		/* the first of the band's rows of the box, their depth words and
		   pixels on their way while the planes are worked out */
		if (wide && bands > 1 && sent != t)
			port_raster_rows_ahead(target, pixel, band, bands, left, top, bottom);
		/* the colour's planes: a part at a pixel is the first corner's
		   plus dadx and dady times the pixel's distance from it (the
		   centre at the whole pixel) */
		for (i = 0; i < 3; i++)
		{
			fx[i] = triangle->x[i] - 0.5f;
			fy[i] = triangle->y[i] - 0.5f;
		}
		float dx01 = fx[0] - fx[1], dy01 = fy[0] - fy[1], dx20 = fx[2] - fx[0], dy20 = fy[2] - fy[0];
		float twice = dx01 * dy20 - dx20 * dy01;
		float inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
		/* the depth's plane: the window z (weighed on the screen as
		   the colours), or one over w, which is what the screen
		   weighs evenly for w */
		if (pixel && pixel->depth)
		{
			port_raster_vec d = { triangle->z[0], triangle->z[1], triangle->z[2], 1.0f };
			float da01, da20;
			if (pixel->depth == 2)
			{
				port_raster_vec at = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f };
				d = port_raster_vsplat(1.0f) / at;
			}
			da01 = d[0] - d[1];
			da20 = d[2] - d[0];
			depth0 = d[0];
			dddx = (da01 * dy20 - dy01 * da20) * inverse;
			dddy = (da20 * dx01 - dx20 * da01) * inverse;
			/* the depth on z is port_triangle_z_plane's, the five numbers
			   the backend's shader works from too, with the depth offset
			   (graphics_pixel.c) once for the whole triangle */
			if (pixel->depth == 1)
			{
				float plane[5];
				port_triangle_z_plane(triangle, pixel, plane);
				depth0 = plane[0];
				dddx = plane[1];
				dddy = plane[2];
			}
		}
		/* several columns at a time, where the triangle's pixels all have
		   their depth words (before the numbers of its pixels, which
		   port_raster_set_up works out at the first one drawn; a draw that
		   goes this way takes its levels of detail a span at a time,
		   port_pixel_plan_span_waits) */
		if (wide && (!(pixel->depth || pixel->stencil) ||
				(right < (long)pixel->depth_width && bottom < (long)pixel->depth_height)) &&
			(!alike || port_raster_alike_holds(triangle, perspective, alike)))
		{
			/* (the counts, when they are asked for: every triangle's, by the
			   band of its first row) */
			if (counts && band == counter)
				port_raster_count_triangle(triangle, pixel, spreads);
			/* what its hidden blocks leave of it; a draw that has none among its
			   first triangles stops asking */
			if (coarse)
			{
				float const plane[5] = { depth0, dddx, dddy, fx[0], fy[0] };
				long box[4] = { left, right, top, bottom };
				int kept = port_raster_coarse_box(&port_raster_coarses[band], pixel, band, bands, plane, box, coarse);
				coarse_finds += kept != 1;
				if (++coarse_tries >= PORT_COARSE_TRIES && coarse_finds * 16 < coarse_tries)
					coarse = 0;
				if (!kept)
					continue;
				left = box[0];
				right = box[1];
				top = box[2];
				bottom = box[3];
			}
			w.triangle = triangle;
			w.left = left;
			w.right = right;
			w.top = top;
			w.bottom = bottom;
			w.x = x;
			w.y = y;
			w.order = order;
			w.area = area;
			w.perspective = perspective;
			w.fx = fx[0];
			w.fy = fy[0];
			w.depth0 = depth0;
			w.dddx = dddx;
			w.dddy = dddy;
			w.edges[0] = dx01;
			w.edges[1] = dy01;
			w.edges[2] = dx20;
			w.edges[3] = dy20;
			w.inverse = inverse;
			w.late = 1;
			if (!late)
				port_raster_set_up(&w);
			/* the next triangle's too, while this one is drawn (its place in
			   the list is here by now) */
			if (after != ~0u && list[after].kind == PORT_CORNERS_DRAWN)
			{
				port_raster_rows_ahead(target, pixel, band, bands, list[after].left, list[after].top, list[after].bottom);
				sent = after;
			}
#if PORT_WIDE_EIGHT
			if (port_pixel_wide_lanes() == 8)
			{
				written += port_pixel_wide_halves() ? port_wideh_rows(&w) : port_wide8_rows(&w);
				continue;
			}
#endif
			written += port_wide4_rows(&w);
			continue;
		}
		/* one over each corner's w and over the area only for a triangle
		   with pixels in this thread's rows */
		if (perspective)
		{
			for (i = 0; i < 3; i++)
				over_w[i] = 1.0f / triangle->w[i];
			over_area = 1.0f / (float)(area < 0 ? -area : area);
		}
		{
			for (c = 0; c < 4; c++)
			{
				float da01 = triangle->color[0][c] - triangle->color[1][c];
				float da20 = triangle->color[2][c] - triangle->color[0][c];
				dadx[c] = (da01 * dy20 - dy01 * da20) * inverse;
				dady[c] = (da20 * dx01 - dx20 * da01) * inverse;
			}
			/* the pixel stage's parts, the same way */
			if (pixel)
			{
				float dtdx[4][4], dtdy[4][4];
				/* four parts at a time in the band walk's forms
				   (port_raster_part_planes) */
				if (band_mode == 1)
					port_raster_part_planes(triangle, dx01, dy01, dx20, dy20, inverse, dpdx, dpdy);
				else
					port_raster_part_planes_other(band_mode, triangle, dx01, dy01, dx20, dy20, inverse, dpdx, dpdy);
				memcpy(dtdx, &dpdx[4], sizeof(dtdx));
				memcpy(dtdy, &dpdy[4], sizeof(dtdy));
				memset(&parts, 0, sizeof(parts));
				/* the used parts' corner values and planes, in one place */
				for (i = 0; i < group_count; i++)
				{
					int first = 4 * groups[i];
					corner[0][i] = port_raster_vload(port_part(triangle, 0, first));
					corner[1][i] = port_raster_vload(port_part(triangle, 1, first));
					corner[2][i] = port_raster_vload(port_part(triangle, 2, first));
					group_dx[i] = port_raster_vload(&dpdx[first]);
					group_dy[i] = port_raster_vload(&dpdy[first]);
				}
				if (fog_used)
				{
					fog_corner[0] = triangle->fog[0];
					fog_corner[1] = triangle->fog[1];
					fog_corner[2] = triangle->fog[2];
					fog_dx = dpdx[PORT_PIXEL_FOG_PART];
					fog_dy = dpdy[PORT_PIXEL_FOG_PART];
				}
				lod_per_pixel = port_triangle_planes(triangle, pixel, &lod_planes, spreads);
				/* weighed through 1/w every flat stage has its level at each
				   pixel (lod_planes.stages) and the other stages' is 0, so
				   the triangle's own levels are only counted, by the band of
				   its first row */
				if (lod_per_pixel && perspective && band != counter)
				{
					pixel->point_set = 0;
					for (i = 0; i < PORT_TEXTURE_STAGES; i++)
						pixel->lods[i] = 0.0f;
				}
				else if (port_pixel_triangle(pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy) && band == counter)
					pixel->counts->past_level0++;
				if (lod_per_pixel && band == counter)
					pixel->counts->lod_per_pixel++;
				/* the planes set out once for the plan's level of detail at each
				   pixel (below, when the stages go side by side and the
				   triangle does not) */
				if (lod_per_pixel && plan && !beside)
					port_pixel_plan_lods_triangle(plan, band, &lod_planes);
				waiting = lod_per_pixel && span_waits;
			}
		}
		for (i = 0; i < 3; i++)
			color_corner[i] = port_raster_vload(triangle->color[i]);
		color_dx = port_raster_vload(dadx);
		color_dy = port_raster_vload(dady);
		if (carry.pending)
			written += port_raster_carry_out(&w);
		if (beside && pixel && lod_per_pixel)
			port_pixel_plan_lods_triangle(plan, band, &lod_planes);
		/* each edge's value at a centre is worked out once a row and stepped
		   along it (the same whole numbers as port_edge gives at each
		   centre: one subtraction a step) */
		long long edge_step[3];
		int edge_top_left[3];
		for (i = 0; i < 3; i++)
		{
			int a = order[i], b = order[(i + 1) % 3];
			edge_step[i] = (long long)(y[b] - y[a]) * PORT_RASTER_STEP;
			edge_top_left[i] = port_top_left(x[a], y[a], x[b], y[b]);
		}
		for (row = top; row <= bottom; row++)
		{
			DWORD *pixels;
			long long row_edge[3];
			/* a row of another thread's goes on to this thread's next rows at
			   once (rows start at y0, never below 0) */
			if (bands > 1 && ((unsigned long)row / PORT_RASTER_BAND_ROWS) % bands != band)
			{
				unsigned long block = (unsigned long)row / PORT_RASTER_BAND_ROWS;
				row = (long)((block + (band + bands - block % bands) % bands) * PORT_RASTER_BAND_ROWS) - 1;
				continue;
			}
			pixels = (DWORD *)(target->bits + (size_t)row * target->pitch);
			long py = row * PORT_RASTER_STEP;
			for (i = 0; i < 3; i++)
			{
				int a = order[i], b = order[(i + 1) % 3];
				row_edge[i] = port_edge(x[a], y[a], x[b], y[b], left * PORT_RASTER_STEP, py) + edge_step[i];
			}
			/* the row's columns narrowed to those the three edges can keep. An
			   edge's value falls by its step a column, so it is 0 or more up
			   to (a step above 0) or from (a step below 0) its value at the
			   left over its step columns on; that quotient, in double and
			   widened by a column, gives a range holding every column the
			   tests below keep, and each column in it still goes through
			   them */
			long first = 0, last = right - left;
			for (i = 0; i < 3; i++)
			{
				double q;
				long k;
				if (edge_step[i] == 0)
					continue;
				q = (double)(row_edge[i] - edge_step[i]) / (double)edge_step[i];
				q = q > 1e9 ? 1e9 : q < -1e9 ? -1e9 : q;
				k = (long)q;
				if (edge_step[i] > 0 && k + 1 < last)
					last = k + 1;
				else if (edge_step[i] < 0 && k - 1 > first)
					first = k - 1;
			}
			if (first > last)
				continue;
			for (i = 0; i < 3; i++)
				row_edge[i] -= (long long)first * edge_step[i];
			/* an edge's value goes from its value at the row's first column to
			   its value at the last, one step a column; when every one of them
			   fits a 32-bit whole number, the weights below convert it as one
			   (the same number rounded the same way, without the 64-bit
			   conversion's trip through memory) */
			int narrow = 1;
			for (i = 0; i < 3; i++)
			{
				long long at_first = row_edge[i] - edge_step[i];
				long long at_last = row_edge[i] - (long long)(last - first + 1) * edge_step[i];
				if (at_first < INT_MIN || at_first > INT_MAX || at_last < INT_MIN || at_last > INT_MAX)
					narrow = 0;
			}
			/* (over the narrowed range, before its ends are trimmed) */
			/* in the band walk's forms, the narrowed range's ends trimmed to the
			   first and last columns the edges keep (a column's values are
			   row_edge less its place in the range plus one times the steps);
			   none kept, the row is done */
			long kept_last = last;
			if (band_mode != 0)
			{
				long trimmed = 0;
				while (first <= last && !port_raster_edges_keep(row_edge, edge_step, edge_top_left, 1))
				{
					for (i = 0; i < 3; i++)
						row_edge[i] -= edge_step[i];
					first++;
					trimmed++;
				}
				kept_last = last;
				while (kept_last >= first &&
					!port_raster_edges_keep(row_edge, edge_step, edge_top_left, kept_last - first + 1))
				{
					kept_last--;
					trimmed++;
				}
				if (band_mode == 2)
				{
					port_band_counted(PORT_BAND_ROWS_TRIMMED, 1, 0);
					port_band_counted(PORT_BAND_COLUMNS_TRIMMED, (unsigned long long)trimmed, 0);
				}
				if (kept_last < first)
					continue;
			}
			if (band_mode != 0)
				last = kept_last;
			for (column = left + first; column <= left + last; column++)
			{
				float value[4], share[3] = { 0.0f, 0.0f, 0.0f };
				long long edge[3];
				for (i = 0; i < 3; i++)
					edge[i] = row_edge[i] -= edge_step[i];
				/* a trimmed row's columns are all kept */
				if (band_mode != 1)
				{
					int kept = (edge[0] > 0 || (edge[0] == 0 && edge_top_left[0])) &&
						(edge[1] > 0 || (edge[1] == 0 && edge_top_left[1])) &&
						(edge[2] > 0 || (edge[2] == 0 && edge_top_left[2]));
					if (band_mode == 2)
					{
						port_band_counted(PORT_BAND_COLUMNS_INSIDE, 1, 0);
						port_band_counted(PORT_BAND_COLUMNS_INSIDE_OUT, !kept, 1);
					}
					if (!kept)
						continue;
				}
				/* a hole of the stipple pattern */
				if (holes && !(holes[row & 31] >> (column & 31) & 1))
					continue;
				/* the stencil and depth tests, before the pixel's colour is
				   worked out (a pixel they keep out needs none); the depth's
				   write and the stencil's pass operation after the alpha test */
				DWORD *depth_word = NULL, depth = 0;
				if (pixel && (pixel->depth || pixel->stencil) && (DWORD)column < pixel->depth_width &&
					(DWORD)row < pixel->depth_height)
				{
					if (pixel->depth)
					{
						float d = depth0 + dddx * ((float)column - fx[0]) + dddy * ((float)row - fy[0]);
						if (pixel->depth == 2)
						{
							d = d > 0.0f ? 1.0f / d : 0.0f;
							if (port_close_map && fabsf(d - pixel->depth_near_test) <= 1.0f)
								port_close_call(column, row, PORT_CLOSE_CLIP);
							if (port_close_map && fabsf(d - pixel->depth_far) <= 1.0f)
								port_close_call(column, row, PORT_CLOSE_FAR);
							if (!(d >= pixel->depth_near_test && d <= pixel->depth_far))
							{
								pixel->counts->depth_clipped++;
								continue;
							}
							/* the depth offset on w (graphics_pixel.c: what is
							   laid on a surface): the word tested and written
							   is the pixel's w moved by it */
							if (pixel->depth_offset)
								d += pixel->depth_offset_units;
						}
						/* below 16777215.5 the conversion through a signed whole
						   number cuts the same */
						depth = d <= 0.0f ? 0 : d >= 16777215.0f ? 16777215u : (DWORD)(int)(d + 0.5f);
					}
					depth_word = (DWORD *)(pixel->depth_bits + (size_t)row * pixel->depth_pitch) + column;
					if (port_close_map && pixel->depth && (depth == (*depth_word >> 8) + 1 || depth + 1 == (*depth_word >> 8)))
						port_close_call(column, row, PORT_CLOSE_DEPTH);
					if (!pixel->stencil_late && !port_raster_tests(pixel, depth_word, depth, test_bits, band_mode))
						continue;
				}
				if (perspective)
				{
					/* each corner's share of the pixel on the screen (the edge
					   opposite it over the area) times its 1/w, over the sum */
					float sum;
					for (i = 0; i < 3; i++)
						share[order[(i + 2) % 3]] = (narrow ? (float)(int)edge[i] : (float)edge[i]) * over_area *
							over_w[order[(i + 2) % 3]];
					sum = share[0] + share[1] + share[2];
					sum = sum > 0.0f ? 1.0f / sum : 0.0f;
					for (i = 0; i < 3; i++)
						share[i] *= sum;
					/* the four parts at once: c0 * s0 + c1 * s1 + c2 * s2 */
					{
						port_raster_vec s0 = port_raster_vsplat(share[0]), s1 = port_raster_vsplat(share[1]),
							s2 = port_raster_vsplat(share[2]);
						port_raster_vec weighed = color_corner[0] * s0 + color_corner[1] * s1 + color_corner[2] * s2;
						memcpy(value, &weighed, sizeof(value));
					}
				}
				else
				{
					/* the four parts at once: c0 + dx * (column - x0) +
					   dy * (row - y0) */
					port_raster_vec weighed = color_corner[0] + color_dx * port_raster_vsplat((float)column - fx[0]) +
						color_dy * port_raster_vsplat((float)row - fy[0]);
					memcpy(value, &weighed, sizeof(value));
				}
				if (pixel)
				{
					float shaded[4];
					int k;
					/* each group of four parts at once, each part through a part's
					   own steps */
					if (perspective)
					{
						port_raster_vec s0 = port_raster_vsplat(share[0]), s1 = port_raster_vsplat(share[1]),
							s2 = port_raster_vsplat(share[2]);
						for (k = 0; k < group_count; k++)
							parts.v[groups[k]] = corner[0][k] * s0 + corner[1][k] * s1 + corner[2][k] * s2;
						if (fog_used)
							fog_part = fog_corner[0] * share[0] + fog_corner[1] * share[1] + fog_corner[2] * share[2];
					}
					else
					{
						float across = (float)column - fx[0], down = (float)row - fy[0];
						port_raster_vec va = port_raster_vsplat(across), vd = port_raster_vsplat(down);
						for (k = 0; k < group_count; k++)
							parts.v[groups[k]] = corner[0][k] + group_dx[k] * va + group_dy[k] * vd;
						if (fog_used)
							fog_part = fog_corner[0] + fog_dx * across + fog_dy * down;
					}
					if (lod_per_pixel && !waiting)
					{
						if (plan_alone)
							port_pixel_plan_lods_at(plan_alone, band, pixel, &lod_planes, (float)column, (float)row, pixel->lods);
						else
							port_pixel_lods_at(pixel, &lod_planes, (float)column, (float)row, pixel->lods);
					}
					/* a span's pixel: its textures are read now (at its own level
					   of detail), its combiners run with the span's other pixels,
					   then it is finished in its turn; or, waiting, its inputs are
					   kept, and its level and its textures come with the span's
					   other pixels' */
					if (span)
					{
						if (waiting)
							port_pixel_plan_span_wait(plan_alone, band, pending, value, parts.f,
								(float const (*)[4])&parts.f[4], fog_part);
						else
							port_pixel_plan_span_pixel(plan_alone, band, pending, pixel, value, parts.f,
								(float const (*)[4])&parts.f[4], fog_part);
						span_column[pending] = column;
						span_depth_word[pending] = depth_word;
						span_depth[pending] = depth;
						if (++pending == PORT_RASTER_SPAN)
						{
							if (waiting)
								port_pixel_plan_span_lods(plan_alone, band, pending, pixel, &lod_planes, span_column, row);
							written += port_raster_span_out(pixel, plan_alone, band, pending, span_column, row, pixels, mask,
								span_depth_word, span_depth, nearest, checking);
							pending = 0;
						}
						continue;
					}
					if (plan_alone)
						port_pixel_plan_shade(plan_alone, band, pixel, value, parts.f, (float const (*)[4])&parts.f[4], fog_part,
							shaded);
					else if (!port_pixel_shade(pixel, value, parts.f, (float const (*)[4])&parts.f[4], fog_part, shaded))
						continue;
					written += (unsigned long)port_raster_pixel_out(pixel, plan_alone, band, column, row, pixels, mask, depth_word,
						depth, shaded, nearest, checking);
					continue;
				}
				written += (unsigned long)port_raster_pixel_out(pixel, plan_alone, band, column, row, pixels, mask, depth_word, depth,
					value, nearest, checking);
			}
			/* the row's last span */
			if (pending)
			{
				if (waiting)
					port_pixel_plan_span_lods(plan_alone, band, pending, pixel, &lod_planes, span_column, row);
				written += port_raster_span_out(pixel, plan_alone, band, pending, span_column, row, pixels, mask, span_depth_word,
					span_depth, nearest, checking);
				pending = 0;
			}
		}
	}
	if (carry.pending)
		written += port_raster_carry_out(&w);
	return written;
}

/* the counts a band's walk makes (with one drawing thread a draw's are the
   device's own, port_pixel_counts, whose other counts the thread that
   hands the draws over adds to meanwhile: the check below leaves those
   alone) */
#define PORT_WIDE_COUNTS 15
#define PORT_WIDE_COUNT_WEIGHED 10
static void port_wide_counts(struct port_pixel_counts *counts, unsigned long *get, unsigned long const *put)
{
	unsigned long *each[PORT_WIDE_COUNTS] = { &counts->shaded, &counts->blended, &counts->alpha_tested_out,
		&counts->depth_tested_out, &counts->depth_clipped, &counts->stencil_tested_out, &counts->cube_lookups,
		&counts->dot_lookups, &counts->past_level0, &counts->lod_per_pixel, &counts->mip_weighed,
		&counts->lookups_minified, &counts->lookups_past_level0, &counts->volume_lookups, &counts->shadow_lookups };
	unsigned k;
	for (k = 0; k < PORT_WIDE_COUNTS; k++)
		if (put)
			*each[k] = put[k];
		else
			get[k] = *each[k];
}

/* the draw's triangles on the rows of one band, its spans side by side
   when its plan takes them so; under HALO2_PORT_PIXEL_WIDE=check both
   ways, on the same bytes, compared */
static unsigned long port_raster_band(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	struct port_pixel_plan *plan, unsigned band, unsigned bands, struct port_raster_corners const *list)
{
	unsigned reads = plan && pixel && !port_close_map && !pixel->stencil_late && port_corners_mode() == 1 ?
		port_pixel_plan_wide(plan) : 0;
	unsigned long before[PORT_WIDE_COUNTS], then[PORT_WIDE_COUNTS], now[PORT_WIDE_COUNTS], written, again, perspective;
	size_t color_bytes, depth_bytes = 0, rows = 0, r;
	BYTE *kept;
	DWORD row, depth_rows = 0;
	int differs = 0;
	if (!reads || port_pixel_wide_mode() != 2 || x0 >= x1 || y0 >= y1)
		return port_raster_band_walk(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, band, bands, list, reads);
	/* the band's rows of the target and of the depth target, as they are
	   and as the old loop leaves them */
	color_bytes = (size_t)(x1 - x0) * 4;
	if (pixel->depth || pixel->stencil)
	{
		depth_bytes = (size_t)pixel->depth_width * 4;
		depth_rows = pixel->depth_height;
	}
	for (row = y0; row < y1; row++)
		rows += bands < 2 || (row / PORT_RASTER_BAND_ROWS) % bands == band;
	kept = malloc(2 * rows * (color_bytes + depth_bytes) + 1);
	if (!kept)
		return port_raster_band_walk(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, band, bands, list, 0);
#define PORT_WIDE_ROWS(what) \
	for (row = y0, r = 0; row < y1; row++) \
		if (bands < 2 || (row / PORT_RASTER_BAND_ROWS) % bands == band) \
		{ \
			BYTE *color = target->bits + (size_t)row * target->pitch + (size_t)x0 * 4; \
			BYTE *depth = row < depth_rows ? pixel->depth_bits + (size_t)row * pixel->depth_pitch : NULL; \
			BYTE *own = kept + r * (color_bytes + depth_bytes), *old = own + rows * (color_bytes + depth_bytes); \
			r++; \
			(void)old; \
			what \
		}
	PORT_WIDE_ROWS(memcpy(own, color, color_bytes); if (depth) memcpy(own + color_bytes, depth, depth_bytes);)
	port_wide_counts(pixel->counts, before, NULL);
	written = port_raster_band_walk(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, band, bands, list, 0);
	port_wide_counts(pixel->counts, then, NULL);
	perspective = port_pixel_counts.perspective;
	PORT_WIDE_ROWS(memcpy(old, color, color_bytes); if (depth) memcpy(old + color_bytes, depth, depth_bytes);
		memcpy(color, own, color_bytes); if (depth) memcpy(depth, own + color_bytes, depth_bytes);)
	port_wide_counts(pixel->counts, NULL, before);
	again = port_raster_band_walk(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, band, bands, list, reads);
	if (band == 0 && !(list && bands > 1))
		port_pixel_counts.perspective = perspective;
	PORT_WIDE_ROWS(if (memcmp(old, color, color_bytes) != 0) differs |= 1;
		if (depth && memcmp(old + color_bytes, depth, depth_bytes) != 0) differs |= 2;)
	if (again != written)
		differs |= 4;
	port_wide_counts(pixel->counts, now, NULL);
	/* (a stage of one colour weighs no two levels) */
	if (port_pixel_plan_alike(plan))
		then[PORT_WIDE_COUNT_WEIGHED] = now[PORT_WIDE_COUNT_WEIGHED];
	if (memcmp(then, now, sizeof(then)) != 0)
		differs |= 8;
	/* the old loop's bytes and counts stay */
	PORT_WIDE_ROWS(memcpy(color, old, color_bytes); if (depth) memcpy(depth, old + color_bytes, depth_bytes);)
	port_wide_counts(pixel->counts, NULL, then);
#undef PORT_WIDE_ROWS
	free(kept);
	__atomic_add_fetch(&port_wide_checked_pixels, written, __ATOMIC_RELAXED);
	if (differs && __atomic_add_fetch(&port_wide_different, 1, __ATOMIC_RELAXED) <= 20)
		fprintf(stderr, "graphics: raster wide check: band %u of %u, %u triangles, differs in%s%s%s%s (modes %lu %lu %lu %lu, "
			"kinds %d %d %d %d, depth %d, blend %d %lx %lx, alpha test %d, reads %x, written %lu %lu)\n", band, bands, count,
			differs & 1 ? " colour" : "", differs & 2 ? " depth" : "", differs & 4 ? " pixels" : "",
			differs & 8 ? " counts" : "", pixel->texture_modes[0], pixel->texture_modes[1], pixel->texture_modes[2],
			pixel->texture_modes[3], pixel->samplers[0].kind, pixel->samplers[1].kind, pixel->samplers[2].kind,
			pixel->samplers[3].kind, pixel->depth, pixel->blend, pixel->source_factor, pixel->destination_factor,
			pixel->alpha_test, reads, written, again);
	{
		unsigned long checked = __atomic_add_fetch(&port_wide_checked, 1, __ATOMIC_RELAXED);
		if (checked == 1)
			atexit(port_wide_last_report);
		if ((checked & 0xffffu) == 0)
			port_wide_report("");
	}
	return written;
}

/* ---- the drawing threads ---- */

/* a drawing thread's own state and counts each on cache lines of their own
   (a count bumped at every pixel, side by side with the next thread's,
   would have the threads take the line from each other) */
struct port_raster_state
{
	struct port_pixel_state s;
} __attribute__((aligned(64)));

struct port_raster_counts
{
	struct port_pixel_counts c;
} __attribute__((aligned(64)));

/* one draw shared between the threads; the band number is the thread's */
struct port_raster_job
{
	struct port_target const *target;
	struct port_triangle const *triangles;
	unsigned count, bands;
	DWORD x0, y0, x1, y1, mask;
	int pixel_on;
	struct port_pixel_plan *plan;   /* the draw's compiled pixel program, or none */
	struct port_raster_corners const *list;   /* the draw's list of its triangles' corners, or none */
	/* the draw's pixel state, which each thread copies for itself when it
	   starts on the draw (the drawing thread does not change it while the
	   draw lasts) */
	struct port_pixel_state const *pixel;
	/* the drawing thread's floating-point environment: the x87 one, and
	   the SSE control word (its rounding and flush-to-zero bits, which the
	   32-bit environment type does not hold) */
	fenv_t environment;
	unsigned int sse_control;
	/* the fog colour the drawing thread holds (a queued draw's), which each
	   band holds the same */
	DWORD fog_word;
	int fog_held;
	DWORD const *holes;   /* the stipple pattern the drawing thread holds, which each band holds the same */
	DWORD const (*push)[4];   /* and texture mode 6's numbers */
	struct port_raster_state states[PORT_RASTER_BANDS];
	struct port_raster_counts counts[PORT_RASTER_BANDS];
	unsigned long written[PORT_RASTER_BANDS];
};

static pthread_mutex_t port_raster_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_raster_done = PTHREAD_COND_INITIALIZER;
static pthread_mutex_t port_raster_owner = PTHREAD_MUTEX_INITIALIZER;   /* held by the draw the threads work on */
static struct port_raster_job port_raster_job;
static unsigned port_raster_bands;            /* 0 not started yet; 1 when there are no other threads */
static unsigned port_raster_band_limit;       /* the bands a shared draw may have */
static unsigned long port_raster_generation;  /* one more for each shared draw */
/* each thread is woken alone, and only for a draw with rows of its own:
   the draw it is to work on, and its wake-up */
static unsigned long port_raster_go[PORT_RASTER_THREADS_AT_MOST];
static pthread_cond_t port_raster_wake[PORT_RASTER_THREADS_AT_MOST];
static unsigned long port_raster_shared;      /* draws shared between the threads */

/* the draws' census (at the end of this file) */
static int port_census_on(void);
static unsigned long long port_census_thread_ns(void);
static unsigned long long port_census_clock_ns(int monotonic);
static unsigned long long port_census_helper_ns;
/* with the census, the drawing thread's wall time in the bands it took of
   the shared draws and waiting for the other bands after them, its
   processor time in the draws it drew alone, and the threads woken */
static unsigned long long port_census_band_ns, port_census_wait_ns, port_census_alone_ns;
static unsigned long port_raster_woken;

static void port_raster_work(unsigned band, int helper)
{
	struct port_raster_job *job = &port_raster_job;
	unsigned long long started = helper && port_census_on() ? port_census_thread_ns() : 0;
	DWORD own_fog;
	int own_held = port_pixel_fog_holding(&own_fog);
	DWORD const *own_holes = port_raster_holes_held;
	DWORD const (*own_push)[4] = port_pixel_push_holding();
	fesetenv(&job->environment);
	_mm_setcsr(job->sse_control);
	port_pixel_fog_hold(job->fog_held, job->fog_word);
	port_pixel_push_hold(job->push);
	port_raster_holes_held = job->holes;
	/* the band's own copy of the draw's pixel state and its counts from 0,
	   made by the thread that draws the band */
	memset(&job->counts[band].c, 0, sizeof(job->counts[band].c));
	if (job->pixel_on)
	{
		job->states[band].s = *job->pixel;
		job->states[band].s.counts = &job->counts[band].c;
	}
	job->written[band] = port_raster_band(job->target, job->triangles, job->count, job->x0, job->y0, job->x1, job->y1,
		job->mask, job->pixel_on ? &job->states[band].s : NULL, job->pixel_on ? job->plan : NULL, band, job->bands,
		job->list);
	port_pixel_fog_hold(own_held, own_fog);
	port_pixel_push_hold(own_push);
	port_raster_holes_held = own_holes;
	if (started)
		__sync_fetch_and_add(&port_census_helper_ns, port_census_thread_ns() - started);
}

/* the bands of a shared draw are taken by whichever thread comes first,
   the drawing thread among them, one at a time until none is left; so a
   thread the host has not run yet holds up no band, and the drawing thread
   draws the bands no other thread has taken before it waits. A band is
   drawn whole by one thread, its triangles in the draw's order, with its
   own state and counts, so every pixel is drawn the same whichever thread
   takes the band. The word below holds the draw's number (the top 32
   bits), its bands (the next 16) and the next band to take (the low 16); a
   thread woken for an earlier draw finds another number there and takes
   nothing. The drawing thread changes the job only after every band of the
   draw is done, and a band taken from the word is one the draw still waits
   for, so the job a thread reads is its band's. */
static unsigned long long port_raster_claim __attribute__((aligned(8)));
static unsigned port_raster_finished;         /* bands of the current draw done */

static void port_raster_take_bands(unsigned long generation, int helper)
{
	for (;;)
	{
		unsigned long long word = __atomic_load_n(&port_raster_claim, __ATOMIC_SEQ_CST);
		unsigned band = (unsigned)(word & 0xffffu), bands = (unsigned)((word >> 16) & 0xffffu);
		if ((unsigned long)(word >> 32) != (generation & 0xffffffffu) || band >= bands)
			return;
		if (!__atomic_compare_exchange_n(&port_raster_claim, &word, word + 1, 0, __ATOMIC_SEQ_CST,
				__ATOMIC_SEQ_CST))
			continue;
		port_raster_work(band, helper);
		pthread_mutex_lock(&port_raster_lock);
		if (++port_raster_finished == bands)
			pthread_cond_signal(&port_raster_done);
		pthread_mutex_unlock(&port_raster_lock);
	}
}

/* each thread this file starts (a shared draw's threads, the queue's
   thread, the bands' threads) asks the runtime for its alternate signal
   stack first thing (port/runtime/host_faults.h), so a stack overflow on
   it is reported rather than ending the run with no line. The threads that
   asked and those that got one are counted for the queue's notes
   (HALO2_PORT_FAULT_STACK=0 gives none: 0 got one) */
static unsigned port_raster_stacks_asked, port_raster_stacks_given;

static void port_raster_thread_begins(void)
{
	int given = port_host_fault_stack();
	__atomic_add_fetch(&port_raster_stacks_asked, 1, __ATOMIC_RELAXED);
	if (given)
		__atomic_add_fetch(&port_raster_stacks_given, 1, __ATOMIC_RELAXED);
}

static void *port_raster_thread(void *argument)
{
	unsigned self = (unsigned)(size_t)argument;
	unsigned long seen = 0;
	port_raster_thread_begins();
	for (;;)
	{
		pthread_mutex_lock(&port_raster_lock);
		while (port_raster_go[self] == seen)
			pthread_cond_wait(&port_raster_wake[self], &port_raster_lock);
		seen = port_raster_go[self];
		pthread_mutex_unlock(&port_raster_lock);
		port_raster_take_bands(seen, 1);
	}
	return NULL;
}

/* the processors this process may run on: those the host has, less any it
   was started without (a run held to 8 of 32 has 8) */
long port_raster_processors(void)
{
#ifdef CPU_COUNT
	cpu_set_t allowed;
	if (sched_getaffinity(0, sizeof(allowed), &allowed) == 0 && CPU_COUNT(&allowed) > 0)
		return CPU_COUNT(&allowed);
#endif
	return sysconf(_SC_NPROCESSORS_ONLN);
}

/* the threads, the first time a draw could share: as many as
   HALO2_PORT_RASTER_THREADS asks, or the processors it may run on, at most
   PORT_RASTER_THREADS_AT_MOST (the drawing thread among them) */
static void port_raster_start_threads(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_THREADS");
	long wanted = asked && *asked ? strtol(asked, NULL, 10) : port_raster_processors();
	unsigned made = 1, i;
	if (wanted > PORT_RASTER_THREADS_AT_MOST)
		wanted = PORT_RASTER_THREADS_AT_MOST;
	for (i = 0; i < PORT_RASTER_THREADS_AT_MOST; i++)
		pthread_cond_init(&port_raster_wake[i], NULL);
	while ((long)made < wanted)
	{
		pthread_t thread;
		if (pthread_create(&thread, NULL, port_raster_thread, (void *)(size_t)made) != 0)
			break;
		pthread_detach(thread);
		made++;
	}
	port_raster_bands = made;
	/* the bands a shared draw may have */
	asked = getenv("HALO2_PORT_RASTER_BANDS");
	wanted = asked && *asked ? strtol(asked, NULL, 10) : 4 * (long)made;
	if (wanted < (long)made)
		wanted = (long)made;
	if (wanted > PORT_RASTER_BANDS)
		wanted = PORT_RASTER_BANDS;
	port_raster_band_limit = (unsigned)wanted;
}

/* the rows and columns a draw's triangles can reach within the rectangle:
   the union of the boxes port_raster_band works each triangle's pixels in
   (the same snapping to the step and the same whole pixels; a triangle the
   band leaves out for another reason may be in the union, so every pixel
   the draw can write is in it). 0 when no triangle reaches the rectangle.
   The box only decides how many threads share the draw: each pixel is
   drawn the same way by whichever thread. With LIST, each triangle's
   steps, area and box are kept in it for the bands (the list's kind tells
   which test leaves a triangle out; the area is worked out only for the
   list). */
static unsigned long long port_pipe_rows_bands(long top, long bottom, unsigned bands);

/* port_raster_half_of for a draw whose triangles go several columns at a
   time (port_raster_band's test), 0 for one that draws every pixel */
static int port_raster_list_half(struct port_target const *target, struct port_pixel_state const *pixel,
	struct port_pixel_plan const *plan)
{
	return port_raster_half() && plan && pixel && !port_close_map && !pixel->stencil_late && port_corners_mode() == 1 &&
		port_pixel_wide_mode() != 2 && port_pixel_plan_wide(plan) ? port_raster_half_of(target, pixel) : 0;
}

/* each listed triangle's bands, a bit a band (none for one that draws
   nothing), so a band passes over the triangles of the others without the
   two divisions port_raster_band_rows takes for each; the answer: every
   triangle's */
static unsigned long long port_raster_list_bands(struct port_raster_corners *list, unsigned count, unsigned bands,
	struct port_pixel_state const *pixel, int half)
{
	unsigned long long all = 0, *masks = port_raster_list_masks(list, count);
	unsigned t;
	/* a small triangle's bands are those with a pixel its edges keep (not
	   under the check's map of close calls, which takes the pixels near the
	   edges too), and its box loses the rows above and below them, so the
	   band of its first row, which makes the triangle's counts, has a pixel
	   of it; one without any goes to a band only where the triangles are
	   counted. HALF: the setting that works out every second row (1) and
	   column (2) for a draw that goes that way: a triangle without a pixel
	   there is out too */
	int small = !port_close_map && bands > 1, counted = 0, stage;
#if PORT_WIDE_EIGHT
	unsigned (*covers)(struct port_raster_corners const *, int) = port_pixel_wide_lanes() != 8 ? port_wide4_covered :
		port_pixel_wide_halves() ? port_wideh_covered : port_wide8_covered;
#endif
	if (pixel && port_raster_counts())
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			counted |= pixel->samplers[stage].on != 0;
	for (t = 0; t < count; t++)
	{
		struct port_raster_corners *c = &list[t];
		unsigned long long mask = 0;
		if (c->kind == PORT_CORNERS_DRAWN)
		{
			unsigned rows = ~0u;
			if (small && c->right - c->left < 8 && c->bottom - c->top < PORT_RASTER_COVERED_ROWS)
#if PORT_WIDE_EIGHT
				rows = covers(c, half);
#else
				rows = port_wide4_covered(c, half);
#endif
			if (rows == ~0u)
				mask = port_pipe_rows_bands(c->top, c->bottom, bands);
			else
			{
				unsigned block = (unsigned)((unsigned long)c->top / PORT_RASTER_BAND_ROWS) % bands;
				unsigned long long rest = (unsigned long long)rows << ((unsigned long)c->top % PORT_RASTER_BAND_ROWS);
				if (!rows)
				{
					c->kind = PORT_CORNERS_COUNTED;
					if (counted)
						mask = 1ull << block;
				}
				for (; rest; rest >>= PORT_RASTER_BAND_ROWS)
				{
					if (rest & ((1u << PORT_RASTER_BAND_ROWS) - 1))
						mask |= 1ull << block;
					block = block + 1 == bands ? 0 : block + 1;
				}
				if (rows)
				{
					c->bottom = c->top + 31 - __builtin_clz(rows);
					c->top += __builtin_ctz(rows);
				}
			}
		}
		masks[t] = mask;
		all |= mask;
	}
	return all;
}

/* the check of the bits (HALO2_PORT_RASTER_BAND=check): each band's bit
   against the pixels of its rows the edges keep, one at a time (a triangle
   of more than 64 columns or rows: against the box's rows, as its bits are
   made) */
static void port_corners_covered_check(struct port_raster_corners const *list, unsigned count, unsigned bands,
	struct port_pixel_state const *pixel)
{
	unsigned long long const *masks = port_raster_list_masks(list, count);
	int counted = 0, stage;
	unsigned t;
	if (bands < 2)
		return;
	if (pixel && port_raster_counts())
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			counted |= pixel->samplers[stage].on != 0;
	for (t = 0; t < count; t++)
	{
		struct port_raster_corners const *c = &list[t];
		unsigned long long covered = 0, first;
		int order[3] = { 0, 1, 2 }, i, right;
		long row, column;
		if (c->kind < PORT_CORNERS_COUNTED)
		{
			port_band_counted(PORT_BAND_COVERED, bands, 0);
			port_band_counted(PORT_BAND_COVERED_DIFFERENT, masks[t] != 0, 1);
			continue;
		}
		if (c->area < 0)
		{
			order[1] = 2;
			order[2] = 1;
		}
		first = counted && c->kind == PORT_CORNERS_COUNTED ? 1ull << (((unsigned long)c->top / PORT_RASTER_BAND_ROWS) % bands) : 0;
		if (c->right - c->left >= 64 || c->bottom - c->top >= 64)
			right = c->kind == PORT_CORNERS_DRAWN && masks[t] == port_pipe_rows_bands(c->top, c->bottom, bands);
		else
		{
			for (row = c->top; row <= c->bottom; row++)
				for (column = c->left; column <= c->right; column++)
				{
					int kept = 1;
					for (i = 0; i < 3; i++)
					{
						int a = order[i], b = order[(i + 1) % 3];
						long long edge = port_edge(c->x[a], c->y[a], c->x[b], c->y[b], column * PORT_RASTER_STEP,
							row * PORT_RASTER_STEP);
						kept &= edge > 0 || (edge == 0 && port_top_left(c->x[a], c->y[a], c->x[b], c->y[b]));
					}
					if (kept)
						covered |= 1ull << (((unsigned long)row / PORT_RASTER_BAND_ROWS) % bands);
				}
			/* a small triangle's bits exactly; another's hold them */
			right = !(covered & ~masks[t]) && !(masks[t] & ~port_pipe_rows_bands(c->top, c->bottom, bands)) &&
				(c->kind == PORT_CORNERS_DRAWN || !covered);
			if (!port_close_map && c->right - c->left < 8 && c->bottom - c->top < PORT_RASTER_COVERED_ROWS &&
				port_raster_covered_fits(c))
				right &= masks[t] == (covered | first) && (c->kind == PORT_CORNERS_DRAWN) == (covered != 0);
		}
		port_band_counted(PORT_BAND_COVERED, bands, 0);
		port_band_counted(PORT_BAND_COVERED_DIFFERENT, !right, 1);
	}
}

/* (with LIST, WEIGHED takes one for each triangle weighed through 1/w, as
   the first band counts them: those with steps and area, which the depth
   test on w always keeps) */
static int port_raster_box(struct port_triangle const *triangles, unsigned count, DWORD x0, DWORD y0, DWORD x1,
	DWORD y1, long box[4], struct port_raster_corners *list, unsigned long *weighed)
{
	unsigned t;
	int found = 0, i, fast = port_snap_fast();
	for (t = 0; t < count; t++)
	{
		struct port_triangle const *triangle = &triangles[t];
		struct port_raster_corners *listed = list ? &list[t] : NULL;
		long x[3], y[3], left, right, top, bottom;
		int ok = 1;
		/* the places eight triangles on, on their way (the copy that made the
		   list went past the caches) */
		_mm_prefetch((char const *)triangles + (size_t)(t + 8) * sizeof(*triangle), _MM_HINT_T0);
		for (i = 0; i < 3; i++)
			ok &= port_snap_with(triangle->x[i], &x[i], fast) & port_snap_with(triangle->y[i], &y[i], fast);
		if (listed)
		{
			listed->kind = PORT_CORNERS_NO_STEP;
			if (!ok)
				continue;
			for (i = 0; i < 3; i++)
			{
				listed->x[i] = x[i];
				listed->y[i] = y[i];
			}
			/* a triangle without area is still in the box */
			listed->area = port_edge(x[0], y[0], x[1], y[1], x[2], y[2]);
			listed->kind = listed->area == 0 ? PORT_CORNERS_NO_AREA : PORT_CORNERS_NO_PIXEL;
			if (listed->area != 0 && port_triangle_perspective(triangle))
				++*weighed;
		}
		if (!ok)
			continue;
		left = x[0] < x[1] ? x[0] : x[1];
		left = left < x[2] ? left : x[2];
		right = x[0] > x[1] ? x[0] : x[1];
		right = right > x[2] ? right : x[2];
		top = y[0] < y[1] ? y[0] : y[1];
		top = top < y[2] ? top : y[2];
		bottom = y[0] > y[1] ? y[0] : y[1];
		bottom = bottom > y[2] ? bottom : y[2];
		left = left <= 0 ? -((-left) / PORT_RASTER_STEP) : (left + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
		top = top <= 0 ? -((-top) / PORT_RASTER_STEP) : (top + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP;
		right = right >= 0 ? right / PORT_RASTER_STEP : -((-right + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
		bottom = bottom >= 0 ? bottom / PORT_RASTER_STEP : -((-bottom + PORT_RASTER_STEP - 1) / PORT_RASTER_STEP);
		if (left < (long)x0)
			left = (long)x0;
		if (top < (long)y0)
			top = (long)y0;
		if (right > (long)x1 - 1)
			right = (long)x1 - 1;
		if (bottom > (long)y1 - 1)
			bottom = (long)y1 - 1;
		if (left > right || top > bottom)
			continue;
		if (listed && listed->kind == PORT_CORNERS_NO_PIXEL)
		{
			listed->kind = PORT_CORNERS_DRAWN;
			listed->left = left;
			listed->right = right;
			listed->top = top;
			listed->bottom = bottom;
		}
		if (!found)
		{
			box[0] = left;
			box[1] = top;
			box[2] = right;
			box[3] = bottom;
			found = 1;
			continue;
		}
		if (left < box[0])
			box[0] = left;
		if (top < box[1])
			box[1] = top;
		if (right > box[2])
			box[2] = right;
		if (bottom > box[3])
			box[3] = bottom;
	}
	return found;
}

/* the draws drawn by the drawing thread alone because their triangles' box
   is small, though their rectangle is not */
static unsigned long port_raster_boxed;

static unsigned long port_raster_draw(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_raster_job *job = &port_raster_job;
	unsigned long written = 0, *into, *from;
	unsigned band, i, bands;
	struct port_pixel_plan *plan;
	struct port_raster_corners *list;
	long box[4];
	unsigned long weighed = 0;
	unsigned long long timed;
	if (x1 > target->width)
		x1 = target->width;
	if (y1 > target->height)
		y1 = target->height;
	/* a draw that writes no colour still runs its depth and stencil
	   tests and writes (a depth or stencil pass; water_draw_visibility_quad's stencil
	   replace), and while a visibility test counts its pixels are counted;
	   with none of these it changes nothing */
	if ((!mask && !pixel && !port_visibility_serial()) || x0 >= x1 || y0 >= y1)
		return 0;
	/* the draw's pixel program compiled once (graphics_pixel.c); none when
	   HALO2_PORT_PIXEL_PLAN is 0 or another draw holds the plan (a draw
	   inside a draw is interpreted) */
	plan = pixel ? port_pixel_plan_begin(pixel) : NULL;
	port_pixel_plan_dark(plan, pixel, mask);
	port_raster_plan_own(plan, target, pixel, triangles, count);
	if ((unsigned long)(x1 - x0) * (y1 - y0) < PORT_RASTER_SHARED_PIXELS || y1 - y0 < 2 * PORT_RASTER_BAND_ROWS)
	{
		written = port_raster_band(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, 0, 1, NULL);
		port_pixel_plan_end(plan);
		return written;
	}
	/* the same test on the box the triangles can reach: a draw of a few
	   small triangles (the menus' text and panels, whose rectangle is the
	   whole target) is drawn here alone, with no thread woken for it. The
	   triangles' corners are kept in the draw's list on the way (none when
	   the list is off or taken) */
	list = port_corners_take(count);
	if (!port_raster_box(triangles, count, x0, y0, x1, y1, box, list, &weighed) ||
		(unsigned long)(box[2] - box[0] + 1) * (unsigned long)(box[3] - box[1] + 1) < port_raster_shared_pixels() ||
		box[3] - box[1] + 1 < 2 * PORT_RASTER_BAND_ROWS)
	{
		timed = port_census_on() ? port_census_thread_ns() : 0;
		if (list && port_corners_mode() == 2)
			port_corners_check(triangles, count, list, x0, y0, x1, y1, 1);
		written = port_raster_band(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, 0, 1, list);
		port_corners_give_back(list);
		port_pixel_plan_end(plan);
		port_raster_boxed++;
		if (timed)
			port_census_alone_ns += port_census_thread_ns() - timed;
		return written;
	}
	pthread_mutex_lock(&port_raster_lock);
	if (!port_raster_bands)
		port_raster_start_threads();
	pthread_mutex_unlock(&port_raster_lock);
	/* one thread, or another draw already holds the threads (a draw from
	   inside a draw: the check's copy): this one alone */
	if (port_raster_bands < 2 || pthread_mutex_trylock(&port_raster_owner) != 0)
	{
		if (list && port_corners_mode() == 2)
			port_corners_check(triangles, count, list, x0, y0, x1, y1, 1);
		written = port_raster_band(target, triangles, count, x0, y0, x1, y1, mask, pixel, plan, 0, 1, list);
		port_corners_give_back(list);
		port_pixel_plan_end(plan);
		return written;
	}
	/* as many bands as the box has blocks of rows, up to the bands a shared
	   draw may have (four for each thread; the rows go round the bands the
	   same way whatever their number, and each pixel is drawn the same by
	   any thread) */
	bands = (unsigned)((unsigned long)box[3] / PORT_RASTER_BAND_ROWS - (unsigned long)box[1] / PORT_RASTER_BAND_ROWS + 1);
	if (bands > port_raster_band_limit)
		bands = port_raster_band_limit;
	if (list && port_corners_mode() == 2)
		port_corners_check(triangles, count, list, x0, y0, x1, y1, bands);
	if (list)
	{
		port_raster_list_bands(list, count, bands, pixel, port_raster_list_half(target, pixel, plan));
		if (port_corners_mode() == 2)
			port_corners_covered_check(list, count, bands, pixel);
		if (bands > 1)
			__atomic_add_fetch(&port_pixel_counts.perspective, weighed, __ATOMIC_RELAXED);
	}
	job->plan = plan;
	job->list = list;
	job->target = target;
	job->triangles = triangles;
	job->count = count;
	job->bands = bands;
	job->pixel = pixel;
	job->x0 = x0;
	job->y0 = y0;
	job->x1 = x1;
	job->y1 = y1;
	job->mask = mask;
	job->pixel_on = pixel != NULL;
	fegetenv(&job->environment);
	job->sse_control = _mm_getcsr();
	job->fog_held = port_pixel_fog_holding(&job->fog_word);
	job->push = port_pixel_push_holding();
	job->holes = port_raster_holes_held;
	for (band = 0; band < job->bands; band++)
		job->written[band] = 0;
	pthread_mutex_lock(&port_raster_lock);
	port_raster_finished = 0;
	port_raster_generation++;
	__atomic_store_n(&port_raster_claim, ((unsigned long long)(port_raster_generation & 0xffffffffu) << 32) |
		((unsigned long long)job->bands << 16), __ATOMIC_SEQ_CST);
	for (band = 1; band < job->bands && band < port_raster_bands; band++)
	{
		port_raster_go[band] = port_raster_generation;
		pthread_cond_signal(&port_raster_wake[band]);
		port_raster_woken++;
	}
	pthread_mutex_unlock(&port_raster_lock);
	timed = port_census_on() ? port_census_clock_ns(1) : 0;
	port_raster_take_bands(port_raster_generation, 0);
	if (timed)
	{
		unsigned long long now = port_census_clock_ns(1);
		port_census_band_ns += now - timed;
		timed = now;
	}
	pthread_mutex_lock(&port_raster_lock);
	while (port_raster_finished < job->bands)
		pthread_cond_wait(&port_raster_done, &port_raster_lock);
	pthread_mutex_unlock(&port_raster_lock);
	if (timed)
		port_census_wait_ns += port_census_clock_ns(1) - timed;
	/* the counts and the pixels written, added up */
	into = pixel ? (unsigned long *)pixel->counts : NULL;
	for (band = 0; band < job->bands; band++)
	{
		written += job->written[band];
		from = (unsigned long *)&job->counts[band].c;
		if (into)
			for (i = 0; i < sizeof(struct port_pixel_counts) / sizeof(unsigned long); i++)
				into[i] += from[i];
	}
	port_raster_shared++;
	job->list = NULL;
	pthread_mutex_unlock(&port_raster_owner);
	port_corners_give_back(list);
	port_pixel_plan_end(plan);
	return written;
}

/* the band pipeline's (its section, after the queue's) */
static int port_pipe_started;
static unsigned port_pipe_threads;

void port_raster_thread_counts(unsigned long *shared, unsigned *threads)
{
	*shared = port_raster_shared;
	/* the pipeline's threads, once it has them */
	*threads = __atomic_load_n(&port_pipe_started, __ATOMIC_ACQUIRE) == 1 ? port_pipe_threads : port_raster_bands;
}

/* ---- the draws' census ----

   HALO2_PORT_RASTER_CENSUS names a file: each draw the rasteriser is
   given is counted under its shape (the target's size, the write mask,
   whether it goes through the pixel stage, the pixel program's stage
   count and its stages' texture modes, the textures' kinds, filters and
   layouts, the fog, the blend, the alpha test, the depth and stencil
   tests), with its triangles, the pixels of its rectangle, the pixels it
   shaded and wrote, the pixels the tests kept out, its triangles weighed
   through 1/w and with a level of detail at each pixel, and the
   processor time its threads took. Every two seconds the shapes, the
   costliest first, are written to the file (a run stopped at its time
   limit keeps the last). A measurement only: nothing a draw draws
   depends on it. */

struct port_census_key
{
	DWORD width, height, mask, modes[PORT_TEXTURE_STAGES];
	int pixel, program, stages, fog, blend, alpha_test, depth, writes_depth, stencil, kill;
	int kinds[PORT_TEXTURE_STAGES], filters[PORT_TEXTURE_STAGES], layouts[PORT_TEXTURE_STAGES];
	DWORD source_factor, destination_factor, operation, alpha_function, depth_function;
};

struct port_census_row
{
	struct port_census_key key;
	int used;
	unsigned long long draws, triangles, rectangle, shaded, written, depth_out, stencil_out, alpha_out, perspective,
		lod_pixel, cpu_ns, wall_ns;
};

#define PORT_CENSUS_ROWS 4096
static struct port_census_row *port_census_rows;
static unsigned long long port_census_written_at;
static pthread_mutex_t port_census_lock = PTHREAD_MUTEX_INITIALIZER;

static int port_census_on(void)
{
	static int on = -1;
	if (on < 0)
	{
		char const *path = getenv("HALO2_PORT_RASTER_CENSUS");
		on = path && *path ? 1 : 0;
	}
	return on;
}

/* the census's clocks in ns: the host's steady clock (MONOTONIC 1) or the
   calling thread's processor time (0), where the C library has both (the
   Linux host); elsewhere (the Windows build's headers) 0, and the census
   counts without its times */
#if defined(CLOCK_MONOTONIC) && defined(CLOCK_THREAD_CPUTIME_ID)
static unsigned long long port_census_clock_ns(int monotonic)
{
	struct timespec now;
	if (clock_gettime(monotonic ? CLOCK_MONOTONIC : CLOCK_THREAD_CPUTIME_ID, &now) != 0)
		return 0;
	return (unsigned long long)now.tv_sec * 1000000000ull + (unsigned long long)now.tv_nsec;
}
#else
static unsigned long long port_census_clock_ns(int monotonic)
{
	(void)monotonic;
	return 0;
}
#endif

static unsigned long long port_census_thread_ns(void)
{
	return port_census_clock_ns(0);
}

static void port_census_key_of(struct port_census_key *key, struct port_target const *target, DWORD mask,
	struct port_pixel_state const *pixel)
{
	DWORD stage;
	memset(key, 0, sizeof(*key));
	key->width = target->width;
	key->height = target->height;
	key->mask = mask;
	if (!pixel)
		return;
	key->pixel = 1;
	key->program = pixel->program;
	key->stages = pixel->program ? (int)(pixel->definition.PSCombinerCount & 0xff) : 0;
	key->fog = pixel->fog;
	key->blend = pixel->blend;
	if (pixel->blend)
	{
		key->source_factor = pixel->source_factor;
		key->destination_factor = pixel->destination_factor;
		key->operation = pixel->operation;
	}
	key->alpha_test = pixel->alpha_test;
	if (pixel->alpha_test)
		key->alpha_function = pixel->alpha_function;
	key->depth = pixel->depth;
	if (pixel->depth)
	{
		key->depth_function = pixel->depth_function;
		key->writes_depth = pixel->writes_depth;
	}
	key->stencil = pixel->stencil;
	if (!pixel->program)
		return;
	key->kill = (int)pixel->kill;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		key->modes[stage] = pixel->texture_modes[stage];
		if (!pixel->texture_modes[stage] || !s->on)
			continue;
		key->kinds[stage] = s->kind + 1;
		key->filters[stage] = (int)(s->mag_filter | (s->min_filter << 4) | ((s->mip_reads ? s->mip_filter : 0) << 8));
		key->layouts[stage] = (s->swizzled ? 1 : 0) | (s->linear ? 2 : 0) | (s->cube ? 4 : 0) | (s->volume ? 8 : 0) |
			(s->mip_levels > 1 ? 16 : 0);
	}
}

static struct port_census_row *port_census_row_of(struct port_census_key const *key)
{
	unsigned char const *bytes = (unsigned char const *)key;
	unsigned hash = 2166136261u, i, probe;
	if (!port_census_rows)
	{
		port_census_rows = (struct port_census_row *)calloc(PORT_CENSUS_ROWS, sizeof(*port_census_rows));
		if (!port_census_rows)
			return NULL;
	}
	for (i = 0; i < sizeof(*key); i++)
		hash = (hash ^ bytes[i]) * 16777619u;
	for (probe = 0; probe < PORT_CENSUS_ROWS; probe++)
	{
		struct port_census_row *row = &port_census_rows[(hash + probe) % PORT_CENSUS_ROWS];
		if (!row->used)
		{
			row->key = *key;
			row->used = 1;
			return row;
		}
		if (memcmp(&row->key, key, sizeof(*key)) == 0)
			return row;
	}
	return NULL;
}

static int port_census_order(void const *a, void const *b)
{
	struct port_census_row const *x = *(struct port_census_row const *const *)a;
	struct port_census_row const *y = *(struct port_census_row const *const *)b;
	return x->cpu_ns < y->cpu_ns ? 1 : x->cpu_ns > y->cpu_ns ? -1 : 0;
}

/* the table: one line a shape, tab-separated, the costliest first */
static void port_census_write(void)
{
	int wrong = 0;   /* a write that did not go through */
	char const *path = getenv("HALO2_PORT_RASTER_CENSUS");
	static struct port_census_row const *order[PORT_CENSUS_ROWS];
	unsigned long long total = 0;
	char temporary[4096];
	unsigned n = 0, i;
	FILE *file;
	if (!path || !port_census_rows || strlen(path) + 8 > sizeof(temporary))
		return;
	for (i = 0; i < PORT_CENSUS_ROWS; i++)
		if (port_census_rows[i].used)
		{
			order[n++] = &port_census_rows[i];
			total += port_census_rows[i].cpu_ns;
		}
	qsort(order, n, sizeof(order[0]), port_census_order);
	/* the path, then ".part" with its ending zero (the Windows build's
	   headers have no strcat) */
	memcpy(temporary, path, strlen(path));
	memcpy(temporary + strlen(path), ".part", 6);
	file = fopen(temporary, "w");
	if (!file)
		return;
	wrong |= 0 > fprintf(file, "# draws' census: processor ms, share, draws, triangles, rectangle pixels, shaded, written, "
		"depth out, stencil out, alpha out, triangles through 1/w, triangles with a level of detail a pixel, "
		"processor ns a shaded pixel, wall ms, shape\n");
	/* the drawing threads' work as a whole */
	wrong |= 0 > fprintf(file, "# drawing threads: shared draws %lu, drawn alone for their triangles' box %lu, threads woken %lu, "
		"the drawing thread's wall ms in the bands it took %.1f and waiting for the others %.1f, "
		"its processor ms in the draws drawn alone for their box %.1f\n",
		port_raster_shared, port_raster_boxed, port_raster_woken, port_census_band_ns / 1e6, port_census_wait_ns / 1e6,
		port_census_alone_ns / 1e6);
	for (i = 0; i < n; i++)
	{
		struct port_census_row const *r = order[i];
		struct port_census_key const *k = &r->key;
		DWORD stage;
		wrong |= 0 > fprintf(file, "%.1f\t%.2f%%\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%.0f\t%.1f\t",
			r->cpu_ns / 1e6, total ? 100.0 * r->cpu_ns / total : 0.0, r->draws, r->triangles, r->rectangle, r->shaded,
			r->written, r->depth_out, r->stencil_out, r->alpha_out, r->perspective, r->lod_pixel,
			r->shaded ? (double)r->cpu_ns / r->shaded : 0.0, r->wall_ns / 1e6);
		wrong |= 0 > fprintf(file, "target %lux%lu mask %08lx", (unsigned long)k->width, (unsigned long)k->height,
			(unsigned long)k->mask);
		if (!k->pixel)
		{
			wrong |= 0 > fprintf(file, " no pixel stage\n");
			continue;
		}
		wrong |= 0 > fprintf(file, " program %d stages %d", k->program, k->stages);
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (k->modes[stage])
				wrong |= 0 > fprintf(file, " t%lu mode %lu kind %d filter %03x layout %02x", (unsigned long)stage,
					(unsigned long)k->modes[stage], k->kinds[stage] - 1, k->filters[stage], k->layouts[stage]);
		if (k->fog)
			wrong |= 0 > fprintf(file, " fog");
		if (k->blend)
			wrong |= 0 > fprintf(file, " blend %lx %lx %lx", (unsigned long)k->source_factor, (unsigned long)k->destination_factor,
				(unsigned long)k->operation);
		if (k->alpha_test)
			wrong |= 0 > fprintf(file, " alpha test %lu", (unsigned long)k->alpha_function);
		if (k->kill)
			wrong |= 0 > fprintf(file, " alpha kill %x", (unsigned)k->kill);
		if (k->depth)
			wrong |= 0 > fprintf(file, " depth %d function %lu write %d", k->depth, (unsigned long)k->depth_function, k->writes_depth);
		if (k->stencil)
			wrong |= 0 > fprintf(file, " stencil");
		wrong |= 0 > fprintf(file, "\n");
	}
	/* the table goes under its name only when all of it is on the disc (a
	   full disc shows in a write, or at the close alone) */
	if (fclose(file) != 0 || wrong)
	{
		remove(temporary);
		return;
	}
	rename(temporary, path);
}

/* a draw now, on the calling thread (with the census, counted) */
static unsigned long port_raster_now(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_pixel_counts before, global_before;
	unsigned long long wall, cpu, helpers;
	unsigned long written;
	struct port_census_key key;
	struct port_census_row *row;
	if (!port_census_on())
		return port_raster_draw(target, triangles, count, x0, y0, x1, y1, mask, pixel);
	if (pixel && pixel->counts)
		before = *pixel->counts;
	global_before = port_pixel_counts;
	port_census_key_of(&key, target, mask, pixel);
	wall = port_census_clock_ns(1);
	cpu = port_census_thread_ns();
	helpers = __sync_fetch_and_add(&port_census_helper_ns, 0);
	written = port_raster_draw(target, triangles, count, x0, y0, x1, y1, mask, pixel);
	cpu = port_census_thread_ns() - cpu + (__sync_fetch_and_add(&port_census_helper_ns, 0) - helpers);
	wall = port_census_clock_ns(1) - wall;
	pthread_mutex_lock(&port_census_lock);
	row = port_census_row_of(&key);
	if (row)
	{
		row->draws++;
		row->triangles += count;
		if (x1 > target->width)
			x1 = target->width;
		if (y1 > target->height)
			y1 = target->height;
		if (x1 > x0 && y1 > y0)
			row->rectangle += (unsigned long long)(x1 - x0) * (y1 - y0);
		row->written += written;
		if (pixel && pixel->counts)
		{
			row->shaded += pixel->counts->shaded - before.shaded;
			row->depth_out += pixel->counts->depth_tested_out - before.depth_tested_out;
			row->stencil_out += pixel->counts->stencil_tested_out - before.stencil_tested_out;
			row->alpha_out += pixel->counts->alpha_tested_out - before.alpha_tested_out;
		}
		row->perspective += port_pixel_counts.perspective - global_before.perspective;
		row->lod_pixel += port_pixel_counts.lod_per_pixel - global_before.lod_per_pixel;
		row->cpu_ns += cpu;
		row->wall_ns += wall;
	}
	wall = port_census_clock_ns(1);
	if (wall - port_census_written_at >= 2000000000ull)
	{
		port_census_written_at = wall;
		port_census_write();
	}
	pthread_mutex_unlock(&port_census_lock);
	return written;
}

/* ---- the draws queued behind the device's thread ----

   The device waits through port_raster_wait, which calls
   port_raster_finish below, before anything reads or writes memory a draw
   may still write, or reads what a draw counts: the top of a present and
   the frame file, the locks, the busy tests and waits, a callback, a
   visibility test's count and the drawing backend's reads and writes of
   the memory. So a draw can be queued: port_raster copies the draw (its
   target's description, its triangles, its rectangle and mask, its pixel
   state and the floating-point environment) and returns, and the drawing
   threads draw the queued draws in the order they came while the game goes
   on.

   Every pixel is the same as when the draw is drawn at once: the same
   code works on copies of the same values in the same environment, the
   draws in the same order, and nothing else touches the memory before a
   wait. HALO2_PORT_RASTER_QUEUE: unset or 1, draws are queued; notes, and
   a line of counts on the error output every 4096 waits; check, and each
   stage's bytes compared when the draw is drawn; 0, every draw drawn at
   once. A draw is drawn at once, after every queued draw, also when: no
   wait has come yet (until the device has called port_raster_finish once
   it may be one without waits); a visibility test counts and its count
   cannot come later; the drawing backend's check keeps its map of close
   calls (port_close_map); or the census times the draws.
   A queued draw's pixels go to the device's count of the software path's
   pixels (port_target_counts.pixels, which graphics_target.c's
   port_target_drawn adds port_raster's answer to: 0 for a queued draw) at
   the wait that follows it. */

#define PORT_RASTER_QUEUE_DRAWS 256
#define PORT_RASTER_QUEUE_FREED 32   /* the places that must be free before a device's thread that found none goes on */

struct port_raster_queued
{
	struct port_target target;
	struct port_triangle *triangles;
	unsigned count, room;
	DWORD x0, y0, x1, y1, mask;
	int pixel_on;
	/* (at the start of a cache line, for port_raster_state_keep) */
	struct port_pixel_state pixel __attribute__((aligned(64)));
	fenv_t environment;
	unsigned int sse_control;
	/* the fog colour's word when the draw was queued */
	DWORD fog_word;
	struct port_raster_holes holes;   /* the stipple pattern then */
	DWORD push[PORT_TEXTURE_STAGES][4];   /* texture mode 6's numbers then, where a stage is of that mode */
	/* a clear in the queue's order (port_raster_clear, 1): no triangles and
	   no pixel state, the rectangle x0, y0 to x1, y1 of the target, the
	   mask's bits of each pixel set to the colour's; or a copy in the
	   queue's order (port_raster_copy, 2): the rectangle's rows copied out,
	   row after row with nothing between; or a swizzled target's pixels put
	   into rows (port_raster_swizzled_open, 3) or back in the swizzled
	   order (port_raster_swizzled_close, 4), the rows at copy_out */
	int clear;
	DWORD clear_color;
	BYTE *copy_out;
	/* the visibility test the draw's pixels are counted for
	   (port_visibility_serial when it was queued; 0 none) */
	unsigned long visibility;
	/* with HALO2_PORT_RASTER_QUEUE=check: each stage's texture and palette
	   bytes hashed when the draw was queued */
	unsigned long long hashes[PORT_TEXTURE_STAGES];
	unsigned short x87_control;   /* ENVIRONMENT's control word */
};

/* the draw filled in the queue's next place and not in the queue yet (the
   part headed "small draws joined"), put into it */
static int port_raster_held;
static unsigned long port_raster_joined;   /* the draws that joined another */
static void port_raster_held_out(void);

/* ---- the parts of a pixel state a draw reads ----

   A queued draw's pixel state (2,952 bytes) is copied into the draw's slot
   on the device's thread, and out of it into the band's own copy for every
   band of every draw. Three quarters of it are the four stages' tables of
   16 levels, of which a stage that is on reads its mip_levels first ones
   and a stage that is off none (graphics_pixel.c reads no level at or past
   mip_levels: each of its readers holds the level below it first, and
   tests the stage's ON before anything else). So the cache lines that hold
   only levels no reader reaches are left out of both copies. The copy into
   the slot goes past the caches, as the triangles' does
   (port_raster_list_copy): the device's thread does not read the slot
   again, and the lines were last in the drawing threads' caches.

   HALO2_PORT_RASTER_KEEP: unset or 1, this; 0, the whole state both
   times; check, this, with every line left out filled with 0xa5 bytes, so
   a reader that did reach one would draw something else. */
static int port_raster_keep_mode = -1;

static __attribute__((noinline)) int port_raster_keep_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_KEEP");
	port_raster_keep_mode = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	return port_raster_keep_mode;
}

/* the lines of the state from FROM up to TO (whole lines of 64 bytes from
   the state's start), STREAM: past the caches (OUT at a line's start) */
static inline __attribute__((always_inline)) void port_raster_state_lines(char *out, char const *in, size_t from,
	size_t to, int stream)
{
	for (; from < to; from += 64)
	{
		__m128i a = _mm_loadu_si128((__m128i const *)(in + from)), b = _mm_loadu_si128((__m128i const *)(in + from + 16));
		__m128i c = _mm_loadu_si128((__m128i const *)(in + from + 32)), d = _mm_loadu_si128((__m128i const *)(in + from + 48));
		if (stream)
		{
			_mm_stream_si128((__m128i *)(out + from), a);
			_mm_stream_si128((__m128i *)(out + from + 16), b);
			_mm_stream_si128((__m128i *)(out + from + 32), c);
			_mm_stream_si128((__m128i *)(out + from + 48), d);
		}
		else
		{
			_mm_storeu_si128((__m128i *)(out + from), a);
			_mm_storeu_si128((__m128i *)(out + from + 16), b);
			_mm_storeu_si128((__m128i *)(out + from + 32), c);
			_mm_storeu_si128((__m128i *)(out + from + 48), d);
		}
	}
}

static inline __attribute__((always_inline)) void port_raster_state_parts(struct port_pixel_state *to,
	struct port_pixel_state const *from, int stream)
{
	size_t const lines = sizeof(*from) & ~(size_t)63;
	size_t done = 0, stage;
	int check = port_raster_keep_mode == 2;
	for (stage = 0; stage <= PORT_TEXTURE_STAGES; stage++)
	{
		/* the part up to the stage's last level read, then from the next
		   stage's first word; the last part from after the stages */
		size_t begin = stage ? offsetof(struct port_pixel_state, samplers) + stage * sizeof(struct port_sampler) : 0;
		size_t end = sizeof(*from);
		if (stage < PORT_TEXTURE_STAGES)
		{
			struct port_sampler const *s = &from->samplers[stage];
			DWORD levels = !s->on ? 0 : s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
			end = offsetof(struct port_pixel_state, samplers) + stage * sizeof(struct port_sampler) +
				offsetof(struct port_sampler, mips) + levels * sizeof(struct port_sampler_level);
		}
		begin &= ~(size_t)63;
		end = (end + 63) & ~(size_t)63;
		if (begin < done)
			begin = done;
		if (end > lines)
			end = lines;
		if (check && begin > done)
			memset((char *)to + done, 0xa5, begin - done);
		if (begin < end)
		{
			port_raster_state_lines((char *)to, (char const *)from, begin, end, stream);
			done = end;
		}
	}
	/* the bytes after the last whole line */
	memcpy((char *)to + lines, (char const *)from + lines, sizeof(*from) - lines);
}

/* into a slot (at a line's start), and from it into a band's copy */
static __attribute__((noinline)) void port_raster_state_keep(struct port_pixel_state *to,
	struct port_pixel_state const *from)
{
	if (!(port_raster_keep_mode < 0 ? port_raster_keep_read() : port_raster_keep_mode))
	{
		*to = *from;
		return;
	}
	port_raster_state_parts(to, from, 1);
	/* (seen before the slot is published: port_raster_slot_filled) */
	_mm_sfence();
}

static __attribute__((noinline)) void port_raster_state_take(struct port_pixel_state *to,
	struct port_pixel_state const *from)
{
	if (port_raster_keep_mode > 0)
		port_raster_state_parts(to, from, 0);
	else
		*to = *from;
}

static struct port_raster_queued port_raster_queue[PORT_RASTER_QUEUE_DRAWS];
/* the triangles its lists have room for now, the most they had, and the
   times they were given back at the bound (port_raster_lists_empty) */
static unsigned long port_raster_lists_room, port_raster_lists_longest, port_raster_lists_emptied;
/* (what the lists may hold: said where a draw is queued, port_raster_lists_empty) */
#define PORT_RASTER_LISTS_KEPT ((128u << 20) / sizeof(struct port_triangle))
#define PORT_RASTER_LISTS_MOST ((256u << 20) / sizeof(struct port_triangle))
/* for the notes: stages turned to a copy (port_raster_own_read) */
static unsigned long port_raster_own_copies;
/* the draws queued and drawn so far (a draw's slot is its number modulo
   PORT_RASTER_QUEUE_DRAWS; the queue holds those from drawn to queued) */
static unsigned long port_raster_queued_count, port_raster_drawn_count;
static unsigned long port_raster_queue_written;   /* the drawn queued draws' pixels not yet counted */
static pthread_mutex_t port_raster_queue_lock = PTHREAD_MUTEX_INITIALIZER;
/* (until the drawing threads run, and where there are none) a draw for the
   queue's thread; a draw drawn */
static pthread_cond_t port_raster_queue_more = PTHREAD_COND_INITIALIZER;
static pthread_cond_t port_raster_queue_room = PTHREAD_COND_INITIALIZER;
static unsigned port_raster_room_waits;   /* the threads that sleep until a draw is drawn (the queue's lock held) */
/* 0 not decided yet, 1 off, 2 on once a wait has come, 3 on */
static int port_raster_queue_mode;
/* HALO2_PORT_RASTER_QUEUE=check (on, as 1): the bytes each queued draw's
   stages read (every level of the texture, each face of a cube map, the
   palette) hashed when it is queued and again when the queue's thread
   starts it; a difference is memory written while the draw waited in the
   queue with no wait before it, counted and told on the error output (the
   first 20), with the counts every 4096 waits */
static int port_raster_queue_check;
static unsigned long port_raster_queue_checked, port_raster_queue_changed, port_raster_queue_fed;
static int port_raster_queue_thread_made;
/* 1 while the queue's thread sleeps for a draw (set with the queue's lock
   held, before it looks at the queued count a last time). The device's
   thread reads the drawn count and moves the queued count on without the
   lock, and takes it only to wait for a slot or to wake the queue's thread
   when this is set. Either the device's thread sees this set and wakes the
   queue's thread, or the queue's thread's last look sees the new count
   (both are stored, then the other is read, in one order for all
   threads) */
static int port_raster_queue_asleep;
/* the counts: the device's waits, those with draws in the queue, and the
   draws that waited for a free slot; with HALO2_PORT_RASTER_QUEUE=notes
   (on, as 1) a line on the error output every 4096 waits */
static unsigned long port_raster_queue_finishes, port_raster_queue_waits, port_raster_queue_full;
static int port_raster_queue_notes;
/* with the queue's notes, the wall time (ns) spent in the waits that did
   wait: the device's thread's for every queued draw (port_raster_finish),
   for the draws on some memory alone (port_raster_wait_memory) and for a
   free slot (the queue full); and the steady clock when the queue began, for
   the time they are a share of. The clock is read only around a wait that
   waits, and only with the notes */
enum { PORT_WAIT_ALL, PORT_WAIT_MEMORY, PORT_WAIT_SLOT, PORT_WAIT_KINDS };
static unsigned long long port_raster_wait_ns[PORT_WAIT_KINDS], port_raster_wait_since_ns;
static unsigned long long port_census_clock_ns(int monotonic);
/* the clears queued; the waits for some memory alone
   (port_raster_wait_memory), those of them that found a queued draw on
   that memory and waited, and the queued draws they left undrawn */
static unsigned long port_raster_queue_clears, port_raster_queue_memory_asked, port_raster_queue_waits_memory,
	port_raster_queue_memory_left, port_raster_queue_copies;
static unsigned long port_raster_queue_swizzled;   /* swizzled targets' rows queued */

/* a queued clear's rows, those of band BAND of BANDS (every row with one
   band): each pixel of the rectangle as the device's software clear sets
   it (graphics_target.c: the masked bytes from the colour, the others
   kept), a row's band the one that draws its pixels; a queued copy's rows
   the same way, each copied out as its band finds it */
static void port_raster_clear_rows(struct port_raster_queued const *q, unsigned band, unsigned bands)
{
	DWORD row, column, width = q->x1 - q->x0, mask = q->mask, color = q->clear_color;
	for (row = q->y0; row < q->y1; row++)
	{
		DWORD *pixels;
		if (bands > 1 && ((unsigned long)row / PORT_RASTER_BAND_ROWS) % bands != band)
			continue;
		pixels = (DWORD *)(q->target.bits + (size_t)row * q->target.pitch) + q->x0;
		/* a copy: the row as it is now, out */
		if (q->clear == 2)
		{
			memcpy(q->copy_out + (size_t)(row - q->y0) * width * 4, pixels, (size_t)width * 4);
			continue;
		}
		/* a swizzled target's row out of its memory, or back */
		if (q->clear >= 3)
		{
			DWORD *memory = (DWORD *)q->target.bits, *rows = (DWORD *)(q->copy_out + (size_t)row * q->target.pitch);
			for (column = 0; column < width; column++)
			{
				DWORD *at = memory + port_swizzle(column, row, q->target.width, q->target.height);
				if (q->clear == 3)
					rows[column] = *at;
				else
					*at = rows[column];
			}
			continue;
		}
		if (mask == 0xffffffffu)
			for (column = 0; column < width; column++)
				pixels[column] = color;
		else
			for (column = 0; column < width; column++)
				pixels[column] = (pixels[column] & ~mask) | (color & mask);
	}
}

/* the bytes a stage reads (check): how many from the sampler's bits */
static size_t port_raster_stage_bytes(struct port_sampler const *sampler)
{
	size_t end = sampler->size, i, levels = sampler->mip_levels ? sampler->mip_levels : 1;
	if (levels > PORT_SAMPLER_LEVELS)
		levels = PORT_SAMPLER_LEVELS;
	for (i = 0; i < levels; i++)
	{
		struct port_sampler_level const *l = &sampler->mips[i];
		size_t bytes = l->size > (size_t)l->slice * l->depth ? l->size : (size_t)l->slice * l->depth;
		if (l->offset + bytes > end)
			end = l->offset + bytes;
	}
	if (sampler->cube)
		end += 5 * (size_t)sampler->face_bytes;
	if (sampler->volume && (size_t)sampler->slice * sampler->depth > end)
		end = (size_t)sampler->slice * sampler->depth;
	return end;
}

/* 1 when a stage's bytes meet memory a queued draw writes (its target's
   rows, its depth buffer's): an earlier draw in the queue can then change
   them before the draw is drawn, as it would have drawn into them first
   without the queue, so the check passes over such a stage */
static int port_raster_stage_fed(struct port_sampler const *sampler, size_t bytes)
{
	BYTE const *from = sampler->bits, *to = sampler->bits + bytes;
	unsigned long n;
	for (n = port_raster_drawn_count; n != port_raster_queued_count; n++)
	{
		struct port_raster_queued const *q = &port_raster_queue[n % PORT_RASTER_QUEUE_DRAWS];
		BYTE const *t = q->target.bits, *d = q->pixel_on ? q->pixel.depth_bits : NULL;
		if (t && from < t + (size_t)q->target.pitch * q->target.height && t < to)
			return 1;
		if (d && from < d + (size_t)q->pixel.depth_pitch * q->pixel.depth_height && d < to)
			return 1;
	}
	return 0;
}

/* the bytes a stage reads (check): FNV-1a over them, 0 for a stage off,
   1 for one fed by a queued draw */
static unsigned long long port_raster_stage_hash(struct port_pixel_state const *pixel, unsigned stage, int queuing)
{
	struct port_sampler const *sampler = &pixel->samplers[stage];
	unsigned long long hash = 1469598103934665603ull;
	size_t end, i;
	if (!sampler->on || !sampler->bits)
		return 0;
	end = port_raster_stage_bytes(sampler);
	if (queuing && port_raster_stage_fed(sampler, end))
		return 1;
	for (i = 0; i < end; i++)
		hash = (hash ^ sampler->bits[i]) * 1099511628211ull;
	if (sampler->palette)
		for (i = 0; i < 256; i++)
			hash = (hash ^ sampler->palette[i]) * 1099511628211ull;
	return hash;
}

/* ---- the queued draws drawn band by band ----

   Each draw is handed to the bands it has rows in, in the draws' order, by
   whichever thread is free (one at a time: port_pipe_hand_some). The bands
   are fixed (PORT_PIPE_BANDS_LEAST, or four for each drawing thread when that
   is more, at most PORT_RASTER_BANDS; HALO2_PORT_RASTER_BANDS asks for a
   number), a row's band the same for every draw (its block of
   PORT_RASTER_BAND_ROWS rows, round the bands, as port_raster_band_rows takes
   them). Each band keeps the draws with rows in it, in the order they came,
   and draws them in that order; whichever thread is free takes a band that
   has a draw to draw (one thread a band at a time), so a band can be a few
   draws ahead of another. A pixel is drawn by its row's band alone, so it
   sees the draws in their order, each drawn by the same code as a draw drawn
   at once (port_raster_band, with the band's copy of the draw's state) on
   copies of the same values, in the draw's environment and with its fog
   colour. The draw's first band makes the counts of its triangles.

   What a band can not count on is that every earlier draw is done
   everywhere. So a draw's bands wait for the earlier draws it meets that are
   still being drawn: it reads (a stage's texture or palette) what the other
   writes (its target or depth buffer), writes what the other reads, or
   writes what the other writes laid out another way (another start, pitch,
   size or format, or a target over a depth buffer: a pixel of one is then not
   the pixel of the other at the same place, and may be in another band). A
   draw that writes the same target or depth buffer as another, laid out the
   same, does not wait: the same pixel is at the same place and in the same
   band. How a band waits is told below ("bands that wait, and threads that
   are called"). Each queued draw has a plan of its own while it is drawn
   (graphics_pixel.c's pool, PORT_PIPE_DRAWS at once) and a list of its
   triangles' corners of its own. A draw is done when its last band is, and
   draws are counted done in their order: their pixels, their counts added up,
   their plans ended, as port_raster_draw does after a shared draw. The
   device's thread, when it waits for the queue, is one of the drawing
   threads meanwhile (port_pipe_wait).

   HALO2_PORT_RASTER_PIPE: unset or 1, this; 0, the queue's thread draws
   the draws one at a time, a large one's bands shared with the other
   threads; check, this, with each draw's stages' bytes (every level, the
   palette) hashed when it waits for nothing more and again when it is done:
   a difference is memory another draw changed while the draw was drawn,
   which the waits above are to keep from happening (a stage over the
   draw's own target or depth buffer is passed over), and the waits counted
   by what the draw met (the counts on the error output with the queue's
   notes). With fewer than two drawing threads (HALO2_PORT_RASTER_THREADS=1)
   the queue's thread draws each draw itself. */

#define PORT_PIPE_DRAWS 128   /* the most draws in flight: graphics_pixel.c's PORT_PLAN_POOL plans */
/* the draws in flight at once, a number set at the start (each draw in
   flight has a place and a plan of its own while it is drawn: draw n has
   place and plan n modulo this): 64, or what HALO2_PORT_RASTER_FLIGHT asks
   (8 to PORT_PIPE_DRAWS, a measurement: more showed no gain). The draws,
   their order in each band and what each waits for are the same whatever
   the number, which has to be a power of two for the count of draws to
   come round safely */
#define PORT_PIPE_FLIGHT 64
static unsigned port_pipe_flight = PORT_PIPE_FLIGHT;

/* memory a draw writes (its target, its depth buffer) or reads (a stage's
   texture or palette); for what it writes, how its pixels lie */
struct port_pipe_range
{
	BYTE const *from, *to;
	DWORD pitch, width, height, format;
	/* 1 a target, 2 a depth buffer, 3 a clear's rectangle's memory; 4 a
	   swizzled target's own memory, each band the pixels of its rows
	   (port_raster_swizzled_open, _close) */
	int kind;
	/* a read made band by band in the layout given here, as a write is (0:
	   any part of it, by any band) */
	int banded;
	/* a stage's read whose rows are known for each band (the stage's number
	   plus one, the draw's SOURCES: port_pipe_sources) */
	int sourced;
	/* a depth buffer the draw tests but never stores a word in (depth
	   writes off, the stencil off): read only, though kept with the writes
	   for its layout */
	int tested_only;
	int swizzled;   /* a target written in the swizzled layout */
};

struct port_pipe_draw
{
	/* the draw the place holds (set first thing when a draw is set up in
	   it, so a thread that reads the place's memory for the draw before,
	   already done, sees the number change), and the draw it is set up for,
	   plus one: 0 none yet */
	unsigned long number, prepared;
	int empty;   /* the draw changes nothing (port_raster_draw's first test) */
	struct port_raster_queued *q;
	struct port_pixel_plan *plan;
	struct port_raster_corners *list;     /* the draw's list of its triangles' corners, or none */
	struct port_raster_corners *memory;   /* the place's list memory, kept from draw to draw */
	unsigned room;                        /* its room */
	DWORD x1, y1;    /* the rectangle's end within the target */
	/* a bit for each band with rows the draw may draw (band 0 always), and
	   the bands not done with it yet */
	unsigned long long bands;
	int remaining;
	/* every band done with it (the queue's lock held); the places of the
	   later draws that wait for this one, a bit each, and how many earlier
	   draws this one still waits for: both change with the queue's lock
	   held, and the bands read the second without it (port_pipe_next) */
	int done, blocked;
	unsigned long long followers[PORT_PIPE_DRAWS / 64];
	struct port_pipe_range writes[2], reads[2 * PORT_TEXTURE_STAGES];
	unsigned write_count, read_count;
	/* for port_pipe_apart: the ends of all it reads and of all it writes,
	   and a number that two draws share only when they write the same
	   memory laid out alike, no write of theirs over another (0: none) */
	BYTE const *read_from, *read_to, *write_from, *write_to;
	unsigned long same_writes;
	/* for each stage's read with SOURCED, the bands whose rows each band of
	   the draw may read (a bit each); and what each band waits for
	   (port_pipe_behind): the draws before UNTIL (0: none) done in the bands
	   of NEEDS */
	unsigned long long sources[PORT_TEXTURE_STAGES][PORT_RASTER_BANDS];
	unsigned long long needs[PORT_RASTER_BANDS];
	unsigned long until;
	int waits;       /* UNTIL is set (a number of 0 is one like any other) */
	int through_w;   /* a stage's rows are known for a triangle weighed through 1/w */
	/* the check's hashes of the stages' bytes when the bands got it (0 a
	   stage off, 1 one passed over) */
	unsigned long long hashes[PORT_TEXTURE_STAGES];
	unsigned long written[PORT_RASTER_BANDS];
	struct port_raster_counts counts[PORT_RASTER_BANDS];
};

/* the bands of a few drawing threads. When a draw's bands wait for the whole
   of an earlier one, the frame goes on when that one's last band is done, so
   the bands must be small beside a thread's share: with 16 for four threads
   half of a screen 480 rows high was two threads' last bands. With 32, each
   block of 16 rows of such a screen is a band of its own */
#define PORT_PIPE_BANDS_LEAST 32

/* a band: the numbers of the draws with rows in it, in order, from tail
   (the next to draw) to head (put there at the hand-over), and what becomes
   of it (STATE): no draw left; open, its bit set in port_pipe_open, so that
   a free thread may take it; held by a thread; or left waiting, its next
   draw not to be drawn yet, until whoever ends what it waits for opens it
   ("bands that wait", below). For one that waits for another band's rows:
   the draws before UNTIL are the ones it waits for; FOLLOWERS, in that other
   band, has a bit for it */
enum { PORT_BAND_EMPTY, PORT_BAND_OPEN, PORT_BAND_HELD, PORT_BAND_WAITS };
struct port_pipe_band
{
	unsigned long ring[PORT_PIPE_DRAWS];
	unsigned long head, tail;
	int state;
	unsigned long until;
	unsigned long long followers __attribute__((aligned(8)));
} __attribute__((aligned(64)));

/* the open bands, a bit each */
static unsigned long long port_pipe_open __attribute__((aligned(64)));

static struct port_pipe_draw port_pipe_draws[PORT_PIPE_DRAWS];
static struct port_pipe_band port_pipe_bands[PORT_RASTER_BANDS];
static struct port_raster_state port_pipe_states[PORT_RASTER_BANDS];
static unsigned port_pipe_band_count, port_pipe_threads;
static int port_pipe_mode_value = -1;
static int port_pipe_started;                 /* 0 not yet, 1 on, -1 not (fewer than two threads) */
static unsigned long port_pipe_dispatched;    /* the draws handed to the bands (the next draw's number) */
static pthread_mutex_t port_pipe_lock = PTHREAD_MUTEX_INITIALIZER;
/* the threads awake that look for something to do, and those asleep until
   one is called, the last to fall asleep called first (port_pipe_lock held
   to change the second; "threads that are called", below) */
static unsigned port_pipe_looking __attribute__((aligned(64))), port_pipe_idle;
static int port_pipe_handing;                 /* a thread hands draws over */
/* the counts (notes): draws handed over, those that waited for earlier
   draws (memory met), the bands' draws, the draws that met nothing to draw,
   and the queued draws whose fog colour the
   game changed while they waited (the queue's check) */
static unsigned long port_pipe_handed, port_pipe_waited_meet, port_pipe_band_draws, port_pipe_empty;
/* and of the list: times a band was opened by the end of what it waited
   for, times a thread slept and was called */
static unsigned long port_pipe_opened, port_pipe_slept, port_pipe_called;
/* the check's: stages compared, changed while drawn, passed over; the
   waits for an earlier draw by what was met (its write laid out another
   way, its read of what this one writes, its write of what this one
   reads) */
static unsigned long port_pipe_checked, port_pipe_changed, port_pipe_passed, port_pipe_met[3];
/* hand-overs each of two ways of telling draws apart (port_pipe_meets: a
   depth buffer only tested counted as read; writes in the same rows laid
   out alike) spared a wait, or let wait for an earlier draw */
static unsigned long port_pipe_ways_spared[2], port_pipe_ways_shorter[2];
static unsigned long port_raster_queue_fog_changed;

/* each thread's first band to look at (the drawing threads' spread over
   the bands, so they do not all try band 0 first). A drawing thread's
   stays, so the thread comes back to the rows whose pixels and depth words
   its processor still holds. The device's thread, which draws only while it
   waits, moves on a band each time */
static __thread unsigned port_pipe_first_band;

/* ---- queued draws set up ahead ----

   A draw is set up before the bands get it: its plan (graphics_pixel.c:
   its stages' levels, its combiners' numbers and their machine code), its
   triangles' corners list and box, the bands it has rows in. Any thread with
   nothing to draw sets queued draws up, the device's thread at a wait among
   them. The draws are taken one after the other from one count
   (port_pipe_claimed: the next draw no thread has taken), each by one
   thread, once its place is free (the draw PORT_PIPE_FLIGHT before it done).
   The thread that hands the draws over sets one up itself when no thread has
   taken it, and stops at one that is being set up: the thread that does that
   hands it over when it is ready.

   A draw's set-up reads only what the queue kept of the draw (its
   triangles, rectangle, pixel state, environment and fog colour) and
   writes only the draw's own place, plan and list, so it is the same
   whichever thread does it and whenever. It reads no texture's bytes and
   no target's, which earlier draws may still write.

   HALO2_PORT_RASTER_AHEAD: unset or 1, this; 0, each draw is set up as it
   is handed over. The draws set up ahead are counted for the queue's
   notes. */
static unsigned long port_pipe_claimed;       /* the next draw no thread has taken to set up */
static unsigned long port_pipe_ahead_draws;   /* draws set up before their turn to be handed over */
static int port_pipe_ahead_value = -1;

static int port_pipe_ahead(void)
{
	if (port_pipe_ahead_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_AHEAD");
		port_pipe_ahead_value = !(asked && !strcmp(asked, "0"));
	}
	return port_pipe_ahead_value;
}

static unsigned port_pipe_prepare_some(unsigned limit);
static inline int port_pipe_prepare_waits(void);

/* a thread with nothing to do looks again this many pauses before it sleeps,
   so the next draw of a frame, which the device's thread queues soon after,
   needs no wake-up; HALO2_PORT_RASTER_PIPE_SPIN (a measurement) sets it, 0
   for none */
#define PORT_PIPE_SPIN 1000

static int port_pipe_spin_value = -1;

static unsigned port_pipe_spin(void)
{
	if (port_pipe_spin_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_PIPE_SPIN");
		long spin = asked && *asked ? strtol(asked, NULL, 10) : PORT_PIPE_SPIN;
		port_pipe_spin_value = spin < 0 ? 0 : (int)spin;
	}
	return (unsigned)port_pipe_spin_value;
}

/* the most threads that look at once (HALO2_PORT_RASTER_PIPE_LOOKERS, a
   measurement); the others sleep at once */
#define PORT_PIPE_LOOKERS 1
static int port_pipe_lookers_value = -1;

static unsigned port_pipe_lookers(void)
{
	if (port_pipe_lookers_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_PIPE_LOOKERS");
		long lookers = asked && *asked ? strtol(asked, NULL, 10) : PORT_PIPE_LOOKERS;
		port_pipe_lookers_value = lookers < 0 ? 0 : (int)lookers;
	}
	return (unsigned)port_pipe_lookers_value;
}

/* HALO2_PORT_RASTER_PIPE_TAKE (a measurement): the draws a thread draws
   from a band before it lets the band go and looks at the next; unset or
   0, every draw waiting there */
static unsigned port_pipe_take(void)
{
	static long take = -1;
	if (take < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_PIPE_TAKE");
		take = asked && *asked ? strtol(asked, NULL, 10) : 0;
		if (take < 0)
			take = 0;
	}
	return (unsigned)take;
}

/* ---- the drawing threads at work follow the free processors ----

   A run that has the machine to itself gains from more than sixteen
   drawing threads; a run that shares the machine loses with more: a thread
   the host takes the processor from while it holds a band holds up that
   band's later draws, and draws are counted done in order. So as many
   threads are started as the host has processors (at most
   PORT_PIPE_THREADS_AT_MOST), and how many of them are at work follows
   what the host gives them: the first PORT_PIPE_THREADS_FLOOR always, the
   others parked (asleep, holding no band) until the threads at work get a
   processor nearly whenever they are ready to run.

   The measure, taken every PORT_PIPE_FOLLOW_NS at a hand-over: the time the drawing threads were awake since the last
   look (not asleep waiting for draws, not parked) and their processor
   time (each thread's own clock). The difference is the time they were
   ready to run and had no processor. Under PORT_PIPE_FOLLOW_GROW parts
   in 1000 of the time awake, two more threads are put to work; over
   PORT_PIPE_FOLLOW_SHRINK, as many fewer as waited on average (two at
   least); a look with the threads asleep most of the time changes
   nothing.

   Which threads draw changes no pixel: the bands are the same whatever
   the count at work (four for each thread started, at most
   PORT_RASTER_BANDS: 64 with sixteen threads or more), a band's draws are
   drawn in their order by one thread at a time, and a thread parks only
   between two looks at the bands, holding none.

   HALO2_PORT_RASTER_FOLLOW: unset or 1, this; 0, a fixed number of threads
   (at most PORT_RASTER_THREADS_AT_MOST, all at work); shake (a test), the
   count changed at every hand-over through a fixed cycle from two
   threads to all, so frames can be compared while threads park and come
   back. HALO2_PORT_RASTER_THREADS asks for a count, all of them at work
   (up to PORT_PIPE_THREADS_AT_MOST). A host whose headers have no clock
   for a thread's processor time (the Windows build's) has the fixed
   number. The counts go with the queue's notes. */
#define PORT_PIPE_THREADS_AT_MOST 32
#define PORT_PIPE_THREADS_FLOOR PORT_RASTER_THREADS_AT_MOST
#define PORT_PIPE_FOLLOW_NS 250000000ull
#define PORT_PIPE_FOLLOW_GROW 30
#define PORT_PIPE_FOLLOW_SHRINK 80

struct port_pipe_worker
{
	pthread_t thread;
	/* asleep until it is called (port_pipe_lock held) */
	pthread_cond_t more;
	int called;
	/* when it fell asleep (0 awake) and its time asleep so far, in ns
	   (port_pipe_lock held), and both clocks at the last look */
	unsigned long long asleep_since, asleep_ns, seen_asleep_ns, seen_cpu_ns;
} __attribute__((aligned(64)));

/* (the last place is the device's thread's, which works while it waits) */
#define PORT_PIPE_DEVICE PORT_PIPE_THREADS_AT_MOST
static struct port_pipe_worker port_pipe_workers[PORT_PIPE_THREADS_AT_MOST + 1];
static unsigned char port_pipe_sleeping[PORT_PIPE_THREADS_AT_MOST + 1];   /* the port_pipe_idle threads asleep */
/* the threads at work: those with a number below this (every thread
   started when the count does not follow) */
static unsigned port_pipe_active = PORT_PIPE_THREADS_AT_MOST;
static unsigned port_pipe_floor;
static pthread_cond_t port_pipe_unpark = PTHREAD_COND_INITIALIZER;
static int port_pipe_follow_value = -1;   /* 0 off, 1 following, 2 the test's cycle */
static unsigned long long port_pipe_follow_at;
/* the notes: looks, those that put more threads to work, fewer, none (and
   of these the looks with the threads mostly asleep); the least and the
   most at work; the count at work summed over the looks' time, that
   time, the threads' time awake and their time without a processor (ns) */
static unsigned long port_pipe_follow_looks, port_pipe_follow_grew, port_pipe_follow_shrank, port_pipe_follow_kept,
	port_pipe_follow_asleep;
static unsigned port_pipe_follow_least, port_pipe_follow_most;
static unsigned long long port_pipe_follow_count_ns, port_pipe_follow_span_ns, port_pipe_follow_awake_ns,
	port_pipe_follow_waited_ns;

#if defined(CLOCK_MONOTONIC) && defined(CLOCK_THREAD_CPUTIME_ID)
#define PORT_PIPE_FOLLOW_CLOCKS 1
/* a drawing thread's processor time so far, in ns (0 when the host has no
   such clock for it) */
static unsigned long long port_pipe_worker_cpu_ns(struct port_pipe_worker const *w)
{
	clockid_t clock;
	struct timespec now;
	if (pthread_getcpuclockid(w->thread, &clock) != 0 || clock_gettime(clock, &now) != 0)
		return 0;
	return (unsigned long long)now.tv_sec * 1000000000ull + (unsigned long long)now.tv_nsec;
}
#else
#define PORT_PIPE_FOLLOW_CLOCKS 0
static unsigned long long port_pipe_worker_cpu_ns(struct port_pipe_worker const *w)
{
	(void)w;
	return 0;
}
#endif

static int port_pipe_follow(void)
{
	if (port_pipe_follow_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_FOLLOW");
		port_pipe_follow_value = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "shake") ? 2 :
			PORT_PIPE_FOLLOW_CLOCKS;
	}
	return port_pipe_follow_value;
}

/* a drawing thread falls asleep and wakes (port_pipe_lock held): its time
   asleep kept for the looks */
static void port_pipe_sleeps(unsigned self)
{
	if (port_pipe_follow_value == 1)
		port_pipe_workers[self].asleep_since = port_census_clock_ns(1);
}

static void port_pipe_wakes(unsigned self)
{
	struct port_pipe_worker *w = &port_pipe_workers[self];
	if (w->asleep_since)
	{
		w->asleep_ns += port_census_clock_ns(1) - w->asleep_since;
		w->asleep_since = 0;
	}
}

/* the count at work set (port_pipe_lock held): threads parked are woken
   when it grows; one that parks sees it at its next look at the bands */
static void port_pipe_set_active(unsigned next)
{
	unsigned now = port_pipe_active;
	if (next == now)
		return;
	__atomic_store_n(&port_pipe_active, next, __ATOMIC_RELEASE);
	if (next > now)
		pthread_cond_broadcast(&port_pipe_unpark);
	if (next < port_pipe_follow_least)
		port_pipe_follow_least = next;
	if (next > port_pipe_follow_most)
		port_pipe_follow_most = next;
}

/* at the hand-over of draw NUMBER: a look at what the
   host gave the drawing threads, when the last is PORT_PIPE_FOLLOW_NS
   back, and the count at work set by it */
static void port_pipe_follow_look(unsigned long number)
{
	unsigned long long now, span, awake = 0, waited = 0;
	unsigned i, active, next;
	if (port_pipe_follow_value == 2)
	{
		/* the test's cycle: 2, 3, 5, 9, ... up to all, then all, then again */
		unsigned step = (unsigned)(number % 7), count = 1 + (1u << step);
		pthread_mutex_lock(&port_pipe_lock);
		port_pipe_set_active(step == 6 || count > port_pipe_threads ? port_pipe_threads : count);
		port_pipe_follow_looks++;
		pthread_mutex_unlock(&port_pipe_lock);
		return;
	}
	if (port_pipe_follow_value != 1 || (number & 15) || port_pipe_threads <= port_pipe_floor)
		return;
	if (port_census_clock_ns(1) - port_pipe_follow_at < PORT_PIPE_FOLLOW_NS)
		return;
	pthread_mutex_lock(&port_pipe_lock);
	now = port_census_clock_ns(1);
	span = now - port_pipe_follow_at;
	port_pipe_follow_at = now;
	for (i = 0; i < port_pipe_threads; i++)
	{
		struct port_pipe_worker *w = &port_pipe_workers[i];
		unsigned long long asleep = w->asleep_ns + (w->asleep_since ? now - w->asleep_since : 0);
		unsigned long long used = port_pipe_worker_cpu_ns(w);
		unsigned long long slept = asleep - w->seen_asleep_ns, ran = used - w->seen_cpu_ns;
		w->seen_asleep_ns = asleep;
		w->seen_cpu_ns = used;
		if (slept < span)
		{
			awake += span - slept;
			if (span - slept > ran)
				waited += span - slept - ran;
		}
	}
	active = next = port_pipe_active;
	port_pipe_follow_looks++;
	port_pipe_follow_count_ns += (unsigned long long)active * span;
	port_pipe_follow_span_ns += span;
	port_pipe_follow_awake_ns += awake;
	port_pipe_follow_waited_ns += waited;
	if (awake < span / 8 * active)
		port_pipe_follow_asleep++;
	else if (waited * 1000 < awake * PORT_PIPE_FOLLOW_GROW)
		next = active + 2 < port_pipe_threads ? active + 2 : port_pipe_threads;
	else if (waited * 1000 > awake * PORT_PIPE_FOLLOW_SHRINK)
	{
		unsigned fewer = (unsigned)((waited + span / 2) / span);
		if (fewer < 2)
			fewer = 2;
		next = active > port_pipe_floor + fewer ? active - fewer : port_pipe_floor;
	}
	if (next > active)
		port_pipe_follow_grew++;
	else if (next < active)
		port_pipe_follow_shrank++;
	else
		port_pipe_follow_kept++;
	port_pipe_set_active(next);
	pthread_mutex_unlock(&port_pipe_lock);
}

static int port_pipe_mode(void)
{
	if (port_pipe_mode_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_PIPE");
		port_pipe_mode_value = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	}
	return port_pipe_mode_value;
}

/* the bands a triangle's rows TOP to BOTTOM fall in (at or above 0), a bit
   each: the bands port_raster_band_rows answers 1 for */
static unsigned long long port_pipe_rows_bands(long top, long bottom, unsigned bands)
{
	unsigned long first = (unsigned long)top / PORT_RASTER_BAND_ROWS, last = (unsigned long)bottom / PORT_RASTER_BAND_ROWS;
	unsigned long count = last - first + 1, start;
	unsigned long long all = bands >= 64 ? ~0ull : (1ull << bands) - 1, run;
	if (bands < 2 || count >= bands)
		return all;
	start = first % bands;
	run = (1ull << count) - 1;
	run = (run << start) | (start ? run >> (bands - start) : 0);
	return run & all;
}

static void port_pipe_write_of(struct port_pipe_draw *d, BYTE const *bits, DWORD pitch, DWORD width, DWORD height,
	DWORD format, int kind)
{
	struct port_pipe_range *r = &d->writes[d->write_count++];
	r->from = bits;
	r->to = bits + (size_t)pitch * height;
	r->pitch = pitch;
	r->width = width;
	r->height = height;
	r->format = format;
	r->kind = kind;
	r->banded = 0;
	r->sourced = 0;
	r->tested_only = 0;
	r->swizzled = 0;
}

/* whether the hand-over counts a depth buffer that a draw only tests as
   read (HALO2_PORT_RASTER_TESTED=0: as written); a band stores a depth
   word only with depth writes on or the stencil on (port_raster_pixel_out,
   port_raster_tests_word, port_depth_stencil_test) */
static int port_pipe_tested_value = -1;

static int port_pipe_tested(void)
{
	if (port_pipe_tested_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_TESTED");
		port_pipe_tested_value = !(asked && !strcmp(asked, "0"));
	}
	return port_pipe_tested_value;
}

/* whether two writes of memory in rows (a target not swizzled, a depth
   buffer) from the same start with the same pitch count as laid out alike
   whatever their sizes and formats (HALO2_PORT_RASTER_ROWS=0: only with
   all of them the same). A pixel's row is its memory's row in both, and a
   band draws the rows it is dealt (port_raster_band_rows: by the row
   alone), so the same band writes the same bytes for both, in the draws'
   order */
static int port_pipe_rows_value = -1;

static int port_pipe_rows(void)
{
	if (port_pipe_rows_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_ROWS");
		port_pipe_rows_value = !(asked && !strcmp(asked, "0"));
	}
	return port_pipe_rows_value;
}

/* ---- a full-screen pass that follows the bands of the one before ----

   The game's post-process draws come one after the other, each a quad
   over a whole target that reads the target the draw before it wrote (or
   writes the one that draw read). If each waited for the whole earlier
   draw, the bands would run dry at the end of every such pass until its
   last band was done.

   Such a read's rows are known beforehand: a flat read (mode 1) of a
   texture in rows with one level, by triangles that are flat (the same w
   and the same q at their corners), takes its row from a plane over the
   screen. For each band of the draw port_pipe_sources works out the rows
   its pixels may read (over the triangle's whole width, a pixel more at
   every side, two rows more at both ends, so the filter's second row and
   the rounding are inside), and from them the bands that wrote them. The
   draw then goes to the bands at once, and each of its bands waits only
   until those bands are past the earlier draw (port_pipe_ready); a write
   to memory an earlier pass reads waits for the bands that read its rows
   the same way, the table read the other way round. A thread that meets a
   band that must wait goes on to other bands and comes back.

   Every pixel is read after the last draw before that wrote it, and
   written after the last draw before that reads it; a band waits for
   earlier draws alone, so the earliest draw not done can always go on.
   Everything else (a texture read another way, memory laid out another
   way) waits for the whole earlier draw.

   A swizzled texture with one level, read the same way after the copy of a
   swizzled target's rows back into its memory (port_raster_swizzled_close),
   goes so too. Its coordinate is a fraction of its height, so the rows are
   that times the height; the copy's bands write the texels of their own
   rows (port_pipe_sourced).

   A triangle weighed through 1/w can go the same way, when it is asked
   for. The band walk gives such a pixel each corner's share, none below 0,
   and reads the second coordinate over q, both weighed by the shares: with
   q of one sign at the corners that is a mean of the corners' own numbers,
   weighed by shares none below 0, so it lies between them; and over the
   pixels of a band's rows it lies between its values where the triangle's
   edges cross the band's first and last row and at the corners between
   them (a quotient of two planes over the screen takes its least and its
   most at the corners of a piece cut straight: port_pipe_rows_through_w).
   The table is made from those, with the same margin; up to
   PORT_PIPE_SOURCE_TRIANGLES_W triangles a draw (the scene's meshes that
   read the target have up to a few thousand, and a small triangle costs a
   few steps: its corners' numbers serve). It spares a third of the
   hand-over's waits for an earlier draw, but with processors free the
   frame waits for the device's thread, not for these, and on a machine
   with more work than processors every band found waiting is one more
   thread asking for a processor. So it is off by default.

   HALO2_PORT_RASTER_PASSES: unset, 1 or flat, the flat passes and the
   swizzled copies; w, or a number above 16 (the most triangles a draw may
   have), the triangles weighed through 1/w too; 0, the whole draw waited
   for. The pipe's check (HALO2_PORT_RASTER_PIPE=check) compares a stage's
   bytes over a whole draw, so it turns this off. The draws handed over so
   and the bands found waiting are counted for the queue's notes. */
#define PORT_PIPE_SOURCE_TRIANGLES 16     /* a pass's triangles at most */
#define PORT_PIPE_SOURCE_TRIANGLES_W 4096 /* with triangles weighed through 1/w */
static int port_pipe_passes_value = -1;
static unsigned port_pipe_passes_most;   /* 0: flat triangles alone (unless asked for, above) */
static unsigned long port_pipe_passes_count, port_pipe_passes_waits;
static unsigned long port_pipe_passes_through_w;   /* of the count, draws with a triangle through 1/w */

static int port_pipe_passes(void)
{
	if (port_pipe_passes_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_PASSES");
		if (asked && !strcmp(asked, "w"))
			port_pipe_passes_most = PORT_PIPE_SOURCE_TRIANGLES_W;
		else if (asked && atoi(asked) > PORT_PIPE_SOURCE_TRIANGLES)
			port_pipe_passes_most = (unsigned)atoi(asked);
		port_pipe_passes_value = !(asked && !strcmp(asked, "0")) && port_pipe_mode_value != 2;
	}
	return port_pipe_passes_value;
}

/* the bands holding the rows FIRST to LAST of a texture HEIGHT rows high
   as the stage's address mode brings them inside */
static unsigned long long port_pipe_source_bands(long first, long last, long height, DWORD address)
{
	unsigned bands = port_pipe_band_count;
	if (address == 1 || address == 2)
	{
		/* wrap: in one piece or two; mirror, or more than the height: any */
		if (first >= 0 && last < height)
			return port_pipe_rows_bands(first, last, bands);
		if (address == 2 || last - first + 1 >= height)
			return port_pipe_rows_bands(0, height - 1, bands);
		first = (first % height + height) % height;
		last = (last % height + height) % height;
		if (first <= last)
			return port_pipe_rows_bands(first, last, bands);
		return port_pipe_rows_bands(first, height - 1, bands) | port_pipe_rows_bands(0, last, bands);
	}
	first = first < 0 ? 0 : first >= height ? height - 1 : first;
	last = last < 0 ? 0 : last >= height ? height - 1 : last;
	return port_pipe_rows_bands(first, last, bands);
}

/* a triangle weighed through 1/w, its corners' rows Y (less the half: a
   pixel's centre is at its whole number), its second coordinate over w (N)
   and its q over w (D, above 0) at each: the least and the most of N over
   D where the corners' shares, none below 0, put the pixel in the rows R0
   to R1, a row more at both ends (the corners' places are rounded to a
   256th of a pixel before the shares are taken, so the same shares may lie
   that much off these rows); 0 when no pixel of the triangle can be in
   those rows. The quotient of two planes has no least or most inside a
   piece with straight sides, nor along a side, so its corners are enough:
   the triangle's own in the rows, and where its edges cross the two
   rows. */
static int port_pipe_rows_through_w(double const y[3], double const n[3], double const d[3], double r0, double r1,
	double *from, double *to)
{
	double a = r0 - 1.0, b = r1 + 1.0, low = 0.0, high = 0.0;
	int found = 0, i, k;
	for (i = 0; i < 3; i++)
	{
		int j = (i + 1) % 3;
		if (y[i] >= a && y[i] <= b)
		{
			double value = n[i] / d[i];
			low = !found || value < low ? value : low;
			high = !found || value > high ? value : high;
			found = 1;
		}
		for (k = 0; k < 2; k++)
		{
			double line = k ? b : a;
			if ((y[i] < line && y[j] > line) || (y[i] > line && y[j] < line))
			{
				double along = (line - y[i]) / (y[j] - y[i]);
				double value = (n[i] + along * (n[j] - n[i])) / (d[i] + along * (d[j] - d[i]));
				low = !found || value < low ? value : low;
				high = !found || value > high ? value : high;
				found = 1;
			}
		}
	}
	*from = low;
	*to = high;
	return found;
}

/* the whole number at or below X, for a number within a long's range
   (the C library's floor is a call on this host, too dear for each corner
   of a frame's triangles in the function below) */
static inline long port_pipe_whole_below(double x)
{
	long whole = (long)x;
	return (double)whole > x ? whole - 1 : whole;
}

/* the bands each band may read through a stage for one triangle weighed
   through 1/w, added to SOURCES; 0 when they are not known beforehand: a
   corner far out, q not of one sign, or numbers outside the range where
   the band walk's single precision keeps the read within a tenth of a row
   of the exact number. The walk's shares are each right to a few parts in
   ten million whatever the size of w (the game's is in its depth units, up
   to 16777215), and whatever they are the read stays a mean of the
   corners'; its error is that of the two sums, a few parts in ten million
   of the largest coordinate over the least q, 65536 at most here. The
   corners' q over w may be a million apart at most, which keeps the double
   precision below exact to a thousandth of a row where an edge crosses a
   row next to a corner. A triangle of three blocks of rows at most takes
   its corners' numbers for all of them (a draw of thousands of small
   triangles costs a few steps each); a taller one the numbers of each
   block's piece. */
static int port_pipe_sources_through_w(struct port_pipe_draw const *d, unsigned stage,
	struct port_triangle const *triangle, unsigned long long *sources)
{
	struct port_raster_queued const *q = d->q;
	struct port_sampler const *s = &q->pixel.samplers[stage];
	double y[3], n[3], over[3], up, down, most = 0.0, least = 1e300, over_least = 1e300, over_most = 0.0, sign;
	double low = 0.0, high = 0.0, scale = s->linear ? 1.0 : (double)s->height;
	long block, top, bottom, first, last;
	int i;
	sign = triangle->texture[0][stage][3] < 0.0f ? -1.0 : 1.0;
	for (i = 0; i < 3; i++)
	{
		/* (the coordinate in rows: a texture not read in texels has it as
		   a fraction of its height, port_pipe_sources) */
		double w = triangle->w[i], v = scale * (double)triangle->texture[i][stage][1];
		double qi = sign * (double)triangle->texture[i][stage][3], value;
		if (!(fabs((double)triangle->x[i]) <= 8192.0) || !(fabs((double)triangle->y[i]) <= 8192.0) ||
			!(w >= 1e-18 && w <= 1e18) || !(qi >= 1e-18 && qi <= 1e18) || !(fabs(v) <= 1e24))
			return 0;
		y[i] = (double)triangle->y[i] - 0.5;
		n[i] = sign * v / w;
		over[i] = qi / w;
		value = n[i] / over[i];
		low = !i || value < low ? value : low;
		high = !i || value > high ? value : high;
		if (fabs(v) > most)
			most = fabs(v);
		if (qi < least)
			least = qi;
		if (over[i] < over_least)
			over_least = over[i];
		if (over[i] > over_most)
			over_most = over[i];
	}
	if (!(most <= 65536.0 * least) || !(over_most <= 1e6 * over_least))
		return 0;
	up = fmin(y[0], fmin(y[1], y[2]));
	down = fmax(y[0], fmax(y[1], y[2]));
	top = port_pipe_whole_below(up) - 1;
	bottom = -port_pipe_whole_below(-down) + 1;
	if (top < (long)q->y0)
		top = (long)q->y0;
	if (bottom >= (long)d->y1)
		bottom = (long)d->y1 - 1;
	if (top > bottom)
		return 1;
	first = top / PORT_RASTER_BAND_ROWS;
	last = bottom / PORT_RASTER_BAND_ROWS;
	/* the filter's second row and the half it steps back, and the
	   rounding, inside 2.5 rows */
	if (last - first < 3)
	{
		unsigned long long bands = port_pipe_source_bands(port_pipe_whole_below(low - 2.5),
			port_pipe_whole_below(high + 2.5), (long)s->height, s->address_v);
		for (block = first; block <= last; block++)
			sources[(unsigned long)block % port_pipe_band_count] |= bands;
		return 1;
	}
	for (block = first; block <= last; block++)
	{
		double from, to;
		if (!port_pipe_rows_through_w(y, n, over, (double)(block * PORT_RASTER_BAND_ROWS),
				(double)((block + 1) * PORT_RASTER_BAND_ROWS - 1), &from, &to))
			continue;
		sources[(unsigned long)block % port_pipe_band_count] |= port_pipe_source_bands(port_pipe_whole_below(from - 2.5),
			port_pipe_whole_below(to + 2.5), (long)s->height, s->address_v);
	}
	return 1;
}

/* the bands each band of the draw may read through a stage, into its
   SOURCES; 0 when they are not known beforehand (above); *THROUGH_W,
   whether a triangle weighed through 1/w is among them */
static int port_pipe_sources(struct port_pipe_draw *d, unsigned stage, int *through_w)
{
	struct port_raster_queued const *q = d->q;
	struct port_sampler const *s = &q->pixel.samplers[stage];
	unsigned long long *sources = d->sources[stage];
	/* a swizzled texture's coordinate is a fraction of its height
	   (graphics_pixel.c's reads multiply it out at level 0, the only level
	   here); a texture in rows has it in texels */
	double scale = s->linear ? 1.0 : (double)s->height;
	unsigned t, i;
	if (!port_pipe_passes() || q->clear || !q->count ||
		q->count > (port_pipe_passes_most > PORT_PIPE_SOURCE_TRIANGLES ? port_pipe_passes_most : PORT_PIPE_SOURCE_TRIANGLES) ||
		q->pixel.texture_modes[stage] != 1 || !s->linear == !s->swizzled || s->cube || s->volume || s->mip_levels != 1 ||
		s->format == PORT_SHADOW_FORMAT || !s->height || s->height > 8192 || !d->y1 || q->y0 >= d->y1)
		return 0;
	memset(sources, 0, sizeof(d->sources[stage]));
	for (t = 0; t < q->count; t++)
	{
		struct port_triangle const *triangle = &q->triangles[t];
		double x[3], y[3], v[3], q0 = triangle->texture[0][stage][3], twice, gx, gy, across0, across1, margin;
		double low, high, left, right, up, down, most = 0.0, wide;
		long block, top, bottom;
		/* weighed through 1/w: from its corners and its edges */
		if (port_triangle_perspective(triangle))
		{
			if (!port_pipe_passes_most || !port_pipe_sources_through_w(d, stage, triangle, sources))
				return 0;
			*through_w = 1;
			continue;
		}
		if (q->count > PORT_PIPE_SOURCE_TRIANGLES || !(fabs(q0) < 1e6) || (q0 != 0.0 && fabs(q0) < 1e-3))
			return 0;
		for (i = 0; i < 3; i++)
		{
			if (triangle->texture[i][stage][3] != triangle->texture[0][stage][3])
				return 0;
			x[i] = triangle->x[i];
			y[i] = triangle->y[i];
			v[i] = scale * (double)triangle->texture[i][stage][1] / (q0 != 0.0 ? q0 : 1.0);
			if (!(fabs(x[i]) <= 8192.0) || !(fabs(y[i]) <= 8192.0) || !(fabs(v[i]) <= 65536.0))
				return 0;
			if (fabs(v[i]) > most)
				most = fabs(v[i]);
		}
		low = fmin(v[0], fmin(v[1], v[2]));
		high = fmax(v[0], fmax(v[1], v[2]));
		left = fmin(x[0], fmin(x[1], x[2]));
		right = fmax(x[0], fmax(x[1], x[2]));
		up = fmin(y[0], fmin(y[1], y[2]));
		down = fmax(y[0], fmax(y[1], y[2]));
		twice = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
		/* a sliver's plane, worked out in single precision by the band
		   walk, could be off by more than the margin: not one of these */
		wide = fmax(right - left, down - up) + 1.0;
		if (!(fabs(twice) >= 1.0) || !(1e-6 * most * wide * wide <= 0.25 * fabs(twice)))
			return 0;
		gx = ((v[1] - v[0]) * (y[2] - y[0]) - (v[2] - v[0]) * (y[1] - y[0])) / twice;
		gy = ((x[1] - x[0]) * (v[2] - v[0]) - (x[2] - x[0]) * (v[1] - v[0])) / twice;
		across0 = gx * (left - 1.0 - x[0]);
		across1 = gx * (right + 1.0 - x[0]);
		margin = 2.0 + fabs(gx) + fabs(gy);
		top = (long)floor(up) - 1;
		bottom = (long)ceil(down) + 1;
		if (top < (long)q->y0)
			top = (long)q->y0;
		if (bottom >= (long)d->y1)
			bottom = (long)d->y1 - 1;
		for (block = top / PORT_RASTER_BAND_ROWS; top <= bottom && block <= bottom / PORT_RASTER_BAND_ROWS; block++)
		{
			double a = v[0] + gy * ((double)(block * PORT_RASTER_BAND_ROWS - 1) - y[0]);
			double b = v[0] + gy * ((double)((block + 1) * PORT_RASTER_BAND_ROWS + 1) - y[0]);
			double from = fmin(a, b) + fmin(across0, across1), to = fmax(a, b) + fmax(across0, across1);
			/* (a pixel's place is inside the triangle: no further than its
			   corners' rows) */
			from = fmin(fmax(from, low), high);
			to = fmax(fmin(to, high), low);
			sources[(unsigned long)block % port_pipe_band_count] |= port_pipe_source_bands((long)floor(from - margin),
				(long)floor(to + margin), (long)s->height, s->address_v);
		}
	}
	return 1;
}

/* a read whose rows are known against a write in rows from the same start
   with the same pitch: a row's band is the same in both. And a swizzled
   texture's read whose rows are known against the copy of a swizzled
   target's rows back into that memory (kind 4), of the same size: each
   band of the copy writes the texels of its own rows
   (port_raster_clear_rows), so a texel's band is its row's there too */
static int port_pipe_sourced(struct port_pipe_range const *read, struct port_pipe_range const *write)
{
	if (!read->sourced || read->from != write->from)
		return 0;
	if (read->swizzled)
		return write->kind == 4 && read->width == write->width && read->height == write->height;
	return read->pitch == write->pitch && !write->swizzled && write->kind != 4;
}

static void port_pipe_ranges_of(struct port_pipe_draw *d)
{
	struct port_raster_queued const *q = d->q;
	unsigned stage;
	d->write_count = d->read_count = 0;
	d->through_w = 0;
	/* a swizzled target's pixels into rows or back: one of the two
	   memories written, the other read, each band its rows of both. The
	   rows are laid out as the draws into them have them */
	if (q->clear >= 3)
	{
		DWORD format = q->target.format ^ 0x80000000u;
		struct port_pipe_range *read;
		port_pipe_write_of(d, q->target.bits, q->target.pitch, q->target.width, q->target.height, format, 4);
		port_pipe_write_of(d, q->copy_out, q->target.pitch, q->target.width, q->target.height, format, 1);
		d->writes[0].swizzled = d->writes[1].swizzled = 1;
		read = &d->reads[d->read_count++];
		*read = d->writes[q->clear == 3 ? 0 : 1];
		read->banded = 1;
		if (q->clear == 3)
			d->writes[0] = d->writes[1];
		d->write_count = 1;
		return;
	}
	if (q->target.bits)
	{
		port_pipe_write_of(d, q->target.bits, q->target.pitch, q->target.width, q->target.height,
			q->target.format ^ (q->target.swizzled ? 0x80000000u : 0), q->clear ? 3 : 1);
		d->writes[d->write_count - 1].swizzled = q->target.swizzled != 0;
	}
	if (!q->pixel_on)
		return;
	if (q->pixel.depth_bits)
	{
		port_pipe_write_of(d, q->pixel.depth_bits, q->pixel.depth_pitch, q->pixel.depth_width, q->pixel.depth_height,
			0, 2);
		d->writes[d->write_count - 1].tested_only = !(q->pixel.depth && q->pixel.writes_depth) && !q->pixel.stencil;
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &q->pixel.samplers[stage];
		struct port_pipe_range *r;
		if (!s->on || !s->bits)
			continue;
		r = &d->reads[d->read_count++];
		r->from = s->bits;
		r->to = s->bits + port_raster_stage_bytes(s);
		r->banded = 0;
		r->kind = 0;
		r->pitch = s->pitch;
		/* (the texture's size and layout, for port_pipe_sourced) */
		r->width = s->width;
		r->height = s->height;
		r->swizzled = s->swizzled != 0;
		r->sourced = port_pipe_sources(d, stage, &d->through_w) ? (int)stage + 1 : 0;
		if (s->palette)
		{
			r = &d->reads[d->read_count++];
			r->banded = 0;
			r->sourced = 0;
			r->swizzled = 0;
			r->from = (BYTE const *)s->palette;
			r->to = (BYTE const *)(s->palette + 256);
		}
	}
}

static int port_pipe_meet(struct port_pipe_range const *a, struct port_pipe_range const *b)
{
	return a->from < b->to && b->from < a->to;
}

/* a read made band by band against a write of the same memory laid out the
   same way: a band reads only what it wrote itself, in the draws' order,
   so neither waits for the other (a swizzled target's own memory alone
   with the same size; rows with the same start and pitch, as
   port_pipe_rows says) */
static int port_pipe_banded(struct port_pipe_range const *read, struct port_pipe_range const *write)
{
	if (!read->banded || read->from != write->from || read->pitch != write->pitch)
		return 0;
	if (read->kind == 4 || write->kind == 4)
		return read->kind == write->kind && read->width == write->width && read->height == write->height;
	return 1;
}

/* when draw N must wait for draw M (above): 1 their writes laid out
   differently, 2 M reads what N writes, 3 N reads what M writes; else 0.
   WAYS 1 (port_pipe_tested), a depth buffer only tested is read: two of
   them never meet, nor one and a stage's texture or palette; against
   memory the other draw writes they still do (1 when laid out another
   way). WAYS 2 (port_pipe_rows), two writes in rows from the same start
   with the same pitch are laid out alike.

   (The wait of kind 3 is for the whole memory M writes, not for the
   rectangle M draws against the texels N can reach: nearly all such waits
   are for a whole target just drawn, one full-screen pass after the
   other, so the finer test would spare one in a hundred.) */
/* NEEDS, when given, takes the bands of M that each band of N waits for
   where a stage's rows are known (port_pipe_sources), and *PASSES says
   that it did; such a meeting is no other's reason to wait for the whole
   of M */
static int port_pipe_meets(struct port_pipe_draw const *n, struct port_pipe_draw const *m, int ways,
	unsigned long long *needs, int *passes)
{
	int tested = ways & 1, rows = ways & 2, sourced;
	unsigned i, j, band;
	for (i = 0; i < n->write_count; i++)
	{
		struct port_pipe_range const *w = &n->writes[i];
		for (j = 0; j < m->write_count; j++)
		{
			struct port_pipe_range const *o = &m->writes[j];
			if (tested && w->tested_only && o->tested_only)
				continue;
			/* a clear (kind 3) writes rows of whole words: with the same
			   start and pitch as the other's memory (a target's or a depth
			   buffer's), a pixel of one is in the same row, and so the
			   same band, as the pixel of the other at its place */
			if (port_pipe_meet(w, o) && !((w->kind == 3 || o->kind == 3 || (rows && !w->swizzled && !o->swizzled)) ?
				(w->from == o->from && w->pitch == o->pitch) :
				(w->kind == o->kind && w->from == o->from && w->pitch == o->pitch &&
				w->width == o->width && w->height == o->height && w->format == o->format)))
				return 1;
		}
		if (tested && w->tested_only)
			continue;
		for (j = 0; j < m->read_count; j++)
		{
			struct port_pipe_range const *r = &m->reads[j];
			if (!port_pipe_meet(w, r) || port_pipe_banded(r, w))
				continue;
			/* (its number read once: M's place may be set up for a later
			   draw just now, and the caller then drops the answer) */
			sourced = __atomic_load_n(&r->sourced, __ATOMIC_RELAXED);
			if (!needs || !sourced || !port_pipe_sourced(r, w))
				return 2;
			if (!*passes)
				memset(needs, 0, sizeof(n->needs));
			*passes = 1;
			/* M's band BAND reads the rows of these bands of N */
			for (band = 0; band < port_pipe_band_count; band++)
			{
				unsigned long long read = m->sources[sourced - 1][band];
				for (; read; read &= read - 1)
					needs[__builtin_ctzll(read)] |= 1ull << band;
			}
		}
	}
	for (i = 0; i < n->read_count; i++)
		for (j = 0; j < m->write_count; j++)
		{
			struct port_pipe_range const *r = &n->reads[i], *w = &m->writes[j];
			if ((tested && w->tested_only) || !port_pipe_meet(r, w) || port_pipe_banded(r, w))
				continue;
			if (!needs || !port_pipe_sourced(r, w))
				return 3;
			if (!*passes)
				memset(needs, 0, sizeof(n->needs));
			*passes = 1;
			for (band = 0; band < port_pipe_band_count; band++)
				needs[band] |= n->sources[r->sourced - 1][band];
		}
	return 0;
}

/* the ends of what a draw reads and writes */
static void port_pipe_ends_of(struct port_pipe_draw *d)
{
	unsigned i;
	d->read_from = d->write_from = (BYTE const *)~(size_t)0;
	d->read_to = d->write_to = NULL;
	for (i = 0; i < d->read_count; i++)
	{
		if (d->reads[i].from < d->read_from)
			d->read_from = d->reads[i].from;
		if (d->reads[i].to > d->read_to)
			d->read_to = d->reads[i].to;
	}
	for (i = 0; i < d->write_count; i++)
	{
		if (d->writes[i].from < d->write_from)
			d->write_from = d->writes[i].from;
		if (d->writes[i].to > d->write_to)
			d->write_to = d->writes[i].to;
	}
}

/* a draw's SAME_WRITES, worked out as it is handed over: the one of the draw
   before it when both write alike */
static void port_pipe_same_writes(struct port_pipe_draw *d, struct port_pipe_draw const *before)
{
	static unsigned long last;
	unsigned i;
	d->same_writes = 0;
	if (d->write_count == 2 && port_pipe_meet(&d->writes[0], &d->writes[1]))
		return;
	if (before && before->same_writes && before->write_count == d->write_count)
	{
		for (i = 0; i < d->write_count; i++)
		{
			struct port_pipe_range const *a = &d->writes[i], *b = &before->writes[i];
			if (a->from != b->from || a->to != b->to || a->pitch != b->pitch || a->width != b->width ||
				a->height != b->height || a->format != b->format || a->kind != b->kind || a->swizzled != b->swizzled)
				break;
		}
		if (i == d->write_count)
		{
			d->same_writes = before->same_writes;
			return;
		}
	}
	if (!++last)
		last = 1;
	d->same_writes = last;
}

/* whether two draws are seen at once not to meet (port_pipe_meets would
   answer 0 and give no rows): most draws of a frame write the same target
   and depth buffer, and read textures that lie elsewhere */
static inline int port_pipe_apart(struct port_pipe_draw const *n, struct port_pipe_draw const *m)
{
	return n->same_writes && n->same_writes == m->same_writes &&
		(n->read_to <= m->write_from || m->write_to <= n->read_from) &&
		(m->read_to <= n->write_from || n->write_to <= m->read_from);
}

/* the check: a stage's bytes hashed (0 off, 1 over the draw's own target
   or depth buffer) */
static unsigned long long port_pipe_stage_hash(struct port_pipe_draw const *d, unsigned stage)
{
	struct port_sampler const *s = &d->q->pixel.samplers[stage];
	struct port_pipe_range r;
	unsigned i;
	if (!d->q->pixel_on || !s->on || !s->bits)
		return 0;
	r.from = s->bits;
	r.to = s->bits + port_raster_stage_bytes(s);
	for (i = 0; i < d->write_count; i++)
		if (port_pipe_meet(&r, &d->writes[i]))
			return 1;
	return port_raster_stage_hash(&d->q->pixel, stage, 0);
}

/* ---- a visibility test's pixels counted in the queue's order ----

   While a visibility test counts (graphics_visibility.c: the game's lens
   flares), port_raster's answer is the draw's own count, so without this
   the draw waits for every queued draw and is drawn at once, and the
   device's thread stands still until the queue is empty. A level's frame
   ends several tests, and the game reads each result two frames later.

   port_raster_visibility_later(1) tells this file that the device takes
   such counts later (graphics_visibility.c calls it at each test's clear
   while the software path alone draws, and passes 0 whenever the Vulkan
   one is on; the call does not look at which backend draws). port_raster
   then queues a test's draw like any other, with the test's serial, and
   answers 0; port_raster_visibility_queued, asked right after, answers 1
   once for it, so the device adds no count and waits for nothing. The
   draw's pixels, added up over its bands when it is counted done, are the
   count port_raster would have answered: the same draws before it, the
   same tests on the same words. port_raster_visibility_read gives the
   counts of the draws done, in their order, one a call (1 when it gave
   one); port_raster_visibility_wait waits for the last queued draw of a
   test (0: of any) first. A draw is queued so only with a pixel state (a
   test's draws have the depth test on). Until the device calls the
   first, nothing here runs.

   HALO2_PORT_RASTER_VISIBILITY: unset or 1, this; 0, a test's draw drawn
   at once; check, this, and each such draw that writes nothing (no
   colour, no depth, no stencil: the flares') drawn at once as well, after
   every queued draw, its count compared with the queued one's. The counts
   go with the queue's notes. */
#define PORT_RASTER_VISIBILITY_OUT 512   /* counts kept: more than the queue's draws */
static struct port_raster_visibility
{
	unsigned long serial, number, pixels;
	int done;
} port_raster_visibility_outs[PORT_RASTER_VISIBILITY_OUT];
/* the counts asked for (the device's thread moves it on) and given back
   (the device's thread), and the next to be filled (as draws are counted
   done, in their order, with the queue's lock held) */
static unsigned long port_raster_visibility_asked, port_raster_visibility_given, port_raster_visibility_filled;
static int port_raster_visibility_on, port_raster_visibility_last;
static int port_raster_visibility_mode = -1;
/* the notes: the waits for a test's counts that did wait; the check's:
   counts compared, and different */
static unsigned long port_raster_visibility_waited, port_raster_visibility_checked, port_raster_visibility_different;

void port_raster_visibility_later(int on)
{
	if (port_raster_visibility_mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_VISIBILITY");
		port_raster_visibility_mode = asked && !strcmp(asked, "0") ? 0 : asked && !strcmp(asked, "check") ? 2 : 1;
	}
	port_raster_visibility_on = on && port_raster_visibility_mode;
}

int port_raster_visibility_queued(void)
{
	int last = port_raster_visibility_last;
	port_raster_visibility_last = 0;
	return last;
}

/* a test's draw counted done with these pixels (the queue's lock held) */
static void port_raster_visibility_done(unsigned long pixels)
{
	struct port_raster_visibility *v =
		&port_raster_visibility_outs[port_raster_visibility_filled++ % PORT_RASTER_VISIBILITY_OUT];
	v->pixels = pixels;
	__atomic_store_n(&v->done, 1, __ATOMIC_RELEASE);
}

int port_raster_visibility_read(unsigned long *serial, unsigned long *pixels)
{
	struct port_raster_visibility *v;
	if (port_raster_visibility_given == port_raster_visibility_asked)
		return 0;
	v = &port_raster_visibility_outs[port_raster_visibility_given % PORT_RASTER_VISIBILITY_OUT];
	if (!__atomic_load_n(&v->done, __ATOMIC_ACQUIRE))
		return 0;
	*serial = v->serial;
	*pixels = v->pixels;
	port_raster_visibility_given++;
	return 1;
}

static void port_pipe_device_told(void);

/* the draws done, in their order, from the first not counted yet: their
   pixels and counts added up and their plans ended (the queue's lock
   held) */
static void port_pipe_retire_locked(void)
{
	int any = 0;
	while (port_raster_drawn_count != __atomic_load_n(&port_pipe_dispatched, __ATOMIC_ACQUIRE))
	{
		struct port_pipe_draw *d = &port_pipe_draws[port_raster_drawn_count % port_pipe_flight];
		struct port_raster_queued const *q = d->q;
		unsigned long long bands = d->bands;
		unsigned long written = 0;
		if (!d->done)
			break;
		if (bands)
		{
			unsigned long *into = q->pixel_on ? (unsigned long *)q->pixel.counts : NULL;
			unsigned i;
			if ((bands & (bands - 1)) && !q->clear)
				port_raster_shared++;
			while (bands)
			{
				unsigned band = (unsigned)__builtin_ctzll(bands);
				unsigned long const *from = (unsigned long const *)&d->counts[band].c;
				bands &= bands - 1;
				written += d->written[band];
				/* only the counts the band made: band 0 adds some of its
				   own to the device's counts as it goes */
				if (into)
					for (i = 0; i < sizeof(struct port_pixel_counts) / sizeof(unsigned long); i++)
						if (from[i])
							into[i] += from[i];
			}
			port_raster_queue_written += written;
			port_pixel_plan_end(d->plan);
			d->plan = NULL;
		}
		if (q->visibility)
			port_raster_visibility_done(written);
		/* (read without the lock by a thread that looks for a draw to
		   set up or to hand over: the place is free once this is
		   stored) */
		__atomic_store_n(&port_raster_drawn_count, port_raster_drawn_count + 1, __ATOMIC_SEQ_CST);
		any = 1;
	}
	if (any)
	{
		port_pipe_device_told();
		if (port_raster_room_waits)
			pthread_cond_broadcast(&port_raster_queue_room);
	}
}

/* for tests: HALO2_PORT_RASTER_DELAY=N keeps every band of a queued draw
   back N microseconds before it is drawn, so that whoever reads a frame or
   a result without waiting for its draws reads it before they are done,
   and a test sees it. Unset or 0, no delay. The bytes and the counts are
   the same with any N */
static void port_pipe_delay(void)
{
	static long delay = -1;
	long asked = __atomic_load_n(&delay, __ATOMIC_RELAXED);
	if (asked < 0)
	{
		char const *text = getenv("HALO2_PORT_RASTER_DELAY");
		asked = text ? atoi(text) : 0;
		asked = asked < 0 ? 0 : asked > 1000000 ? 1000000 : asked;
		__atomic_store_n(&delay, asked, __ATOMIC_RELAXED);
	}
	if (__builtin_expect(asked != 0, 0))
	{
		unsigned long long from = port_census_clock_ns(1);
		while (from && port_census_clock_ns(1) - from < (unsigned long long)asked * 1000u)
			_mm_pause();
	}
}

/* the x87 unit as the thread that made a draw had it. The host library
   saves and loads the whole environment, slow steps for each band of each
   draw; what a result can depend on is its control word (the other words
   are the flags of past exceptions and an empty stack), and the thread
   nearly always has the draw's already */
static void port_raster_environment(fenv_t const *environment)
{
#if defined(__GLIBC__) && defined(__i386__)
	unsigned short control;
	__asm__ volatile("fnstcw %0" : "=m"(control));
	if (control == environment->__control_word)
		return;
#endif
	fesetenv(environment);
}

/* band BAND's part of a draw, on this thread */
static void port_pipe_draw_band(struct port_pipe_draw *d, unsigned band)
{
	struct port_raster_queued *q = d->q;
	struct port_pixel_state *pixel = NULL;
	port_pipe_delay();
	/* a clear's rows of this band */
	if (q->clear)
	{
		memset(&d->counts[band].c, 0, sizeof(d->counts[band].c));
		d->written[band] = 0;
		port_raster_clear_rows(q, band, port_pipe_band_count);
		return;
	}
	port_raster_environment(&q->environment);
	_mm_setcsr(q->sse_control);
	port_pixel_fog_hold(1, q->fog_word);
	port_pixel_push_hold((DWORD const (*)[4])q->push);
	port_raster_holes_held = port_raster_holes_rows(&q->holes);
	memset(&d->counts[band].c, 0, sizeof(d->counts[band].c));
	if (q->pixel_on)
	{
		port_raster_state_take(&port_pipe_states[band].s, &q->pixel);
		port_pipe_states[band].s.counts = &d->counts[band].c;
		pixel = &port_pipe_states[band].s;
	}
	d->written[band] = port_raster_band(&q->target, q->triangles, q->count, q->x0, q->y0, d->x1, d->y1, q->mask, pixel,
		d->plan, band, port_pipe_band_count, d->list);
}

/* ---- bands that wait, and threads that are called ----

   A band whose next draw may be drawn, and that no thread holds, is *open*:
   its bit is set in port_pipe_open. A thread with nothing to do takes a bit
   out of it and holds the band until its draws are drawn or the next of them
   has to wait. Nobody looks at a band that waits. It comes back when what
   it waits for ends:

   - a draw that meets an earlier one (port_pipe_hand_over) waits for the
     whole of it. The later draw is counted in its BLOCKED and marked in the
     earlier one's FOLLOWERS; the thread that draws the earlier draw's last
     band counts it down, and at 0 opens the bands that stand at it
     (port_pipe_done);
   - a band of a pass that follows the bands of the draw before it
     (port_pipe_sources) waits for some bands' rows. It is marked in the
     FOLLOWERS of the first of them that is not past the earlier draw, and
     the thread that draws that band opens it (port_pipe_told).

   Meanwhile the later draws are handed over behind it, so the bands that do
   not wait have work. A draw waits for earlier draws alone, so the earliest
   one not done never waits, and the bands always come to an end.

   The two sides write in one order (all of it sequentially consistent):
   whoever leaves a band waiting stores that first and then looks once more
   at what it waits for; whoever ends that stores it first and then looks for
   bands that wait. One of the two sees the other, and only one of them can
   change the band's state.

   A thread that finds nothing to do looks a while (port_pipe_spin), few of
   them at a time, and then sleeps. Whoever makes work, a band opened or a
   draw to set up, calls as many threads as there are pieces and no thread
   that looks already (port_pipe_call). The last to fall asleep is called
   first. A thread that stops looking says so before it looks a last time,
   and one that takes a piece and sees more calls another: no piece is left
   with every thread asleep.

   HALO2_PORT_RASTER_LIST: unset or 1, this; 0, a draw that meets an earlier
   one is not handed over before that one is done, and no later draw either. */
static int port_pipe_list_value = -1;

static int port_pipe_list(void)
{
	if (port_pipe_list_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_LIST");
		port_pipe_list_value = !(asked && !strcmp(asked, "0"));
	}
	return port_pipe_list_value;
}

/* with it off: the draw (its number plus one) that is not handed over
   before the draws before the second are done. The second starts one below
   the first: the numbers come round after days, to a draw whose number plus
   one is 0, and that one then waits for those before it and not for itself */
static unsigned long port_pipe_kept_back, port_pipe_kept_until = (unsigned long)-1;

static int port_pipe_hand_waits(void);
static unsigned port_pipe_hand_some(unsigned limit);

/* something to do that no thread has taken */
static inline int port_pipe_work_waits(void)
{
	return __atomic_load_n(&port_pipe_open, __ATOMIC_SEQ_CST) != 0 || port_pipe_hand_waits() ||
		(port_pipe_ahead() && port_pipe_prepare_waits());
}

/* PIECES more to do: so many threads called, less those that look already */
static void port_pipe_call(unsigned pieces)
{
	unsigned looking = __atomic_load_n(&port_pipe_looking, __ATOMIC_SEQ_CST), called = 0, i;
	unsigned char who[PORT_PIPE_THREADS_AT_MOST + 1];
	if (pieces <= looking || !__atomic_load_n(&port_pipe_idle, __ATOMIC_SEQ_CST))
		return;
	pieces -= looking;
	pthread_mutex_lock(&port_pipe_lock);
	while (pieces-- && port_pipe_idle)
	{
		unsigned self = port_pipe_sleeping[port_pipe_idle - 1];
		__atomic_store_n(&port_pipe_idle, port_pipe_idle - 1, __ATOMIC_SEQ_CST);
		/* (it looks from now on, though the host may take a while to run
		   it: the next piece calls another) */
		__atomic_add_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
		port_pipe_workers[self].called = 1;
		who[called++] = (unsigned char)self;
	}
	port_pipe_called += called;
	pthread_mutex_unlock(&port_pipe_lock);
	for (i = 0; i < called; i++)
		pthread_cond_signal(&port_pipe_workers[who[i]].more);
}

/* one more thread when there is more to do and none looks: asked by a
   thread that has just taken something */
static inline void port_pipe_call_on(void)
{
	if (__atomic_load_n(&port_pipe_idle, __ATOMIC_SEQ_CST) && !__atomic_load_n(&port_pipe_looking, __ATOMIC_SEQ_CST) &&
		port_pipe_work_waits())
		port_pipe_call(1);
}

/* whether a band is past the draws before UNTIL. Its ring holds its draws
   in order from its tail, and the draw that asks was put in the rings after
   them all, so a ring that is empty or whose next draw is not before UNTIL
   has done them */
static int port_pipe_past(struct port_pipe_band const *b, unsigned long until)
{
	for (;;)
	{
		unsigned long tail = __atomic_load_n(&b->tail, __ATOMIC_SEQ_CST), next;
		if (tail == __atomic_load_n(&b->head, __ATOMIC_ACQUIRE))
			return 1;
		next = __atomic_load_n(&b->ring[tail % PORT_PIPE_DRAWS], __ATOMIC_ACQUIRE);
		if (__atomic_load_n(&b->tail, __ATOMIC_SEQ_CST) == tail)
			return (long)(next - until) >= 0;
	}
}

/* the first of the bands that BAND's draw D waits for that is not past the
   draws before D's UNTIL; -1 when they all are */
static int port_pipe_behind(struct port_pipe_draw const *d, unsigned band)
{
	unsigned long long needs = d->waits ? d->needs[band] & ~(1ull << band) : 0;
	for (; needs; needs &= needs - 1)
		if (!port_pipe_past(&port_pipe_bands[__builtin_ctzll(needs)], d->until))
			return __builtin_ctzll(needs);
	return -1;
}

/* a band this thread has given the state OPEN: for any thread now */
static void port_pipe_offer(unsigned band)
{
	__atomic_fetch_or(&port_pipe_open, 1ull << band, __ATOMIC_SEQ_CST);
}

/* a band left waiting opened, when it still is (1) */
static unsigned port_pipe_reopen(unsigned band)
{
	int waits = PORT_BAND_WAITS;
	if (!__atomic_compare_exchange_n(&port_pipe_bands[band].state, &waits, PORT_BAND_OPEN, 0, __ATOMIC_SEQ_CST,
			__ATOMIC_SEQ_CST))
		return 0;
	port_pipe_offer(band);
	__atomic_add_fetch(&port_pipe_opened, 1, __ATOMIC_RELAXED);
	return 1;
}

/* the next draw of a band this thread holds, when it may be drawn now. NULL
   when none may: the band is then empty or left waiting, and no longer this
   thread's. (A draw's place may be another draw's once the band is let go:
   what is read there after that decides only whether the band is taken back
   to be looked at again, and that succeeds only while no other thread has
   it.) */
static struct port_pipe_draw *port_pipe_next(unsigned band)
{
	struct port_pipe_band *b = &port_pipe_bands[band];
	for (;;)
	{
		unsigned long tail = b->tail;
		int left, again;
		if (tail == __atomic_load_n(&b->head, __ATOMIC_ACQUIRE))
		{
			left = PORT_BAND_EMPTY;
			__atomic_store_n(&b->state, left, __ATOMIC_SEQ_CST);
			again = tail != __atomic_load_n(&b->head, __ATOMIC_SEQ_CST);
		}
		else
		{
			unsigned long number = b->ring[tail % PORT_PIPE_DRAWS];
			struct port_pipe_draw *d = &port_pipe_draws[number % port_pipe_flight];
			int behind = -1;
			left = PORT_BAND_WAITS;
			if (__atomic_load_n(&d->blocked, __ATOMIC_SEQ_CST))
			{
				__atomic_store_n(&b->state, left, __ATOMIC_SEQ_CST);
				again = !__atomic_load_n(&d->blocked, __ATOMIC_SEQ_CST);
			}
			else if ((behind = port_pipe_behind(d, band)) >= 0)
			{
				struct port_pipe_band *o = &port_pipe_bands[behind];
				unsigned long until = d->until;
				__atomic_store_n(&b->until, until, __ATOMIC_SEQ_CST);
				__atomic_store_n(&b->state, left, __ATOMIC_SEQ_CST);
				__atomic_fetch_or(&o->followers, 1ull << band, __ATOMIC_SEQ_CST);
				again = port_pipe_past(o, until);
			}
			else
				return d;
			__atomic_add_fetch(&port_pipe_passes_waits, 1, __ATOMIC_RELAXED);
		}
		if (!again || !__atomic_compare_exchange_n(&b->state, &left, PORT_BAND_HELD, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
			return NULL;
	}
}

/* the bands that wait for this one's rows, which this thread has just moved
   on: those that need wait no longer opened (this thread alone moves it, so
   one marked again here is seen after its next draw) */
static void port_pipe_told(struct port_pipe_band *b)
{
	unsigned long long told = __atomic_exchange_n(&b->followers, 0, __ATOMIC_SEQ_CST), still = 0;
	unsigned opened = 0;
	for (; told; told &= told - 1)
	{
		unsigned band = (unsigned)__builtin_ctzll(told);
		if (port_pipe_past(b, __atomic_load_n(&port_pipe_bands[band].until, __ATOMIC_SEQ_CST)))
			opened += port_pipe_reopen(band);
		else
			still |= 1ull << band;
	}
	if (still)
		__atomic_fetch_or(&b->followers, still, __ATOMIC_SEQ_CST);
	if (opened)
		port_pipe_call(opened);
}

/* the check's: the bytes a draw's stages read, once nothing before it
   writes them any more */
static void port_pipe_hashes(struct port_pipe_draw *d)
{
	unsigned t;
	for (t = 0; t < PORT_TEXTURE_STAGES; t++)
		d->hashes[t] = d->bands ? port_pipe_stage_hash(d, t) : 0;
}

/* and hashed again when it is done, before a later draw may write them */
static void port_pipe_hashes_same(struct port_pipe_draw *d)
{
	unsigned i;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		if (d->hashes[i] == 0)
			continue;
		if (d->hashes[i] == 1)
		{
			port_pipe_passed++;
			continue;
		}
		port_pipe_checked++;
		if (port_pipe_stage_hash(d, i) != d->hashes[i] && ++port_pipe_changed <= 20)
			fprintf(stderr, "raster pipe check: draw %lu, stage %u: the bytes it reads changed while it "
				"was drawn\n", d->number, i);
	}
}

/* the draw's last band is done: the later draws that waited for it counted
   down, those that wait for nothing more let go, and the draws done counted
   in their order */
static void port_pipe_done(struct port_pipe_draw *d)
{
	unsigned long numbers[PORT_PIPE_DRAWS];
	unsigned long long bands[PORT_PIPE_DRAWS];
	unsigned count = 0, i, opened = 0;
	pthread_mutex_lock(&port_raster_queue_lock);
	if (port_pipe_mode_value == 2)
		port_pipe_hashes_same(d);
	d->done = 1;
	for (i = 0; i < PORT_PIPE_DRAWS / 64; i++)
	{
		unsigned long long places = d->followers[i];
		d->followers[i] = 0;
		for (; places; places &= places - 1)
		{
			struct port_pipe_draw *later = &port_pipe_draws[64 * i + (unsigned)__builtin_ctzll(places)];
			if (later->blocked == 1)
			{
				if (port_pipe_mode_value == 2)
					port_pipe_hashes(later);
				/* (once this is stored another thread may draw it, and
				   its place may be another's soon) */
				numbers[count] = later->number;
				bands[count++] = later->bands;
			}
			__atomic_store_n(&later->blocked, later->blocked - 1, __ATOMIC_SEQ_CST);
		}
	}
	port_pipe_retire_locked();
	pthread_mutex_unlock(&port_raster_queue_lock);
	/* the bands that stand at them (one that comes to them later finds
	   nothing to wait for) */
	for (i = 0; i < count; i++)
		for (; bands[i]; bands[i] &= bands[i] - 1)
		{
			unsigned band = (unsigned)__builtin_ctzll(bands[i]);
			struct port_pipe_band *b = &port_pipe_bands[band];
			if (__atomic_load_n(&b->state, __ATOMIC_SEQ_CST) == PORT_BAND_WAITS &&
				__atomic_load_n(&b->ring[__atomic_load_n(&b->tail, __ATOMIC_SEQ_CST) % PORT_PIPE_DRAWS],
					__ATOMIC_ACQUIRE) == numbers[i])
				opened += port_pipe_reopen(band);
		}
	if (opened)
		port_pipe_call(opened);
}

/* whether the draws before *FIRST are done (NULL: no such end to a
   thread's work) */
static inline int port_pipe_reached(unsigned long const *first)
{
	return first && (long)(__atomic_load_n(&port_raster_drawn_count, __ATOMIC_SEQ_CST) - *first) >= 0;
}

/* a band this thread holds, its draws drawn in their order until none may
   be drawn, LIMIT are (0: no limit) or the draws before *FIRST are done; the
   draws drawn. Draws that can be handed over meanwhile are, a few at a time:
   every free thread may be waiting for them */
static unsigned port_pipe_draw_held(unsigned band, unsigned limit, unsigned long const *first)
{
	struct port_pipe_band *b = &port_pipe_bands[band];
	struct port_pipe_draw *d;
	unsigned taken = 0;
	while ((d = port_pipe_next(band)) != NULL)
	{
		if ((limit && taken == limit) || port_pipe_reached(first))
		{
			__atomic_store_n(&b->state, PORT_BAND_OPEN, __ATOMIC_SEQ_CST);
			port_pipe_offer(band);
			port_pipe_call(1);
			break;
		}
		port_pipe_draw_band(d, band);
		__atomic_store_n(&b->tail, b->tail + 1, __ATOMIC_SEQ_CST);
		if (__atomic_load_n(&b->followers, __ATOMIC_SEQ_CST))
			port_pipe_told(b);
		taken++;
		if (__atomic_sub_fetch(&d->remaining, 1, __ATOMIC_ACQ_REL) == 0)
			port_pipe_done(d);
		if (port_pipe_hand_waits())
			port_pipe_hand_some(4);
	}
	__atomic_add_fetch(&port_pipe_band_draws, taken, __ATOMIC_RELAXED);
	return taken;
}

/* an open band for this thread, its own first ones first; -1 when there is
   none */
static int port_pipe_take_band(void)
{
	for (;;)
	{
		unsigned long long open = __atomic_load_n(&port_pipe_open, __ATOMIC_SEQ_CST), bit;
		unsigned first = port_pipe_first_band % port_pipe_band_count, band;
		if (!open)
			return -1;
		bit = open >> first << first;
		band = (unsigned)__builtin_ctzll(bit ? bit : open);
		bit = 1ull << band;
		if (!(__atomic_fetch_and(&port_pipe_open, ~bit, __ATOMIC_SEQ_CST) & bit))
			continue;
		__atomic_store_n(&port_pipe_bands[band].state, PORT_BAND_HELD, __ATOMIC_SEQ_CST);
		return (int)band;
	}
}

/* what there is to do, for a thread that holds nothing: draws handed over,
   an open band, or draws set up ahead; 0 when there was nothing */
static unsigned port_pipe_work(unsigned limit, unsigned long const *first)
{
	unsigned did = port_pipe_hand_some(0);
	int band = port_pipe_take_band();
	if (band >= 0)
	{
		port_pipe_call_on();
		return did + port_pipe_draw_held((unsigned)band, limit, first);
	}
	return did ? did : port_pipe_prepare_some(4);
}

/* a thread that found nothing to do: awake a while longer, then asleep until
   it is called (or, the device's thread, until the draws before *FIRST are
   done) */
static void port_pipe_rest(unsigned self, unsigned long const *first)
{
	struct port_pipe_worker *w = &port_pipe_workers[self];
	unsigned spin = port_pipe_spin(), k;
	/* (few look at a time: every one of them takes a processor) */
	if (__atomic_add_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST) > port_pipe_lookers())
		spin = 0;
	for (k = 0; k < spin; k++)
	{
		if (port_pipe_work_waits() || port_pipe_reached(first))
		{
			__atomic_sub_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
			return;
		}
		_mm_pause();
	}
	pthread_mutex_lock(&port_pipe_lock);
	w->called = 0;
	port_pipe_sleeping[port_pipe_idle] = (unsigned char)self;
	__atomic_store_n(&port_pipe_idle, port_pipe_idle + 1, __ATOMIC_SEQ_CST);
	__atomic_sub_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
	if (port_pipe_work_waits() || port_pipe_reached(first))
	{
		/* (still the last of those asleep: the lock is held) */
		__atomic_store_n(&port_pipe_idle, port_pipe_idle - 1, __ATOMIC_SEQ_CST);
		pthread_mutex_unlock(&port_pipe_lock);
		return;
	}
	port_pipe_slept++;
	port_pipe_sleeps(self);   /* its time asleep, for the looks */
	while (!w->called)
		pthread_cond_wait(&w->more, &port_pipe_lock);
	port_pipe_wakes(self);
	pthread_mutex_unlock(&port_pipe_lock);
	/* (counted as looking by who called it) */
	__atomic_sub_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
}

/* what the device's thread waits for: it works meanwhile, and is called
   when the draws before PORT_PIPE_DEVICE_FIRST are done */
static unsigned long port_pipe_device_first;
static int port_pipe_device_waits;

/* a draw was counted done: the device's thread woken when it was the last
   it waits for (the queue's lock held) */
static void port_pipe_device_told(void)
{
	unsigned i, found = 0;
	if (!__atomic_load_n(&port_pipe_device_waits, __ATOMIC_SEQ_CST) || !port_pipe_reached(&port_pipe_device_first))
		return;
	pthread_mutex_lock(&port_pipe_lock);
	for (i = 0; i < port_pipe_idle; i++)
		if (port_pipe_sleeping[i] == PORT_PIPE_DEVICE)
			found = 1;
		else
			port_pipe_sleeping[i - found] = port_pipe_sleeping[i];
	if (found)
	{
		__atomic_store_n(&port_pipe_idle, port_pipe_idle - 1, __ATOMIC_SEQ_CST);
		__atomic_add_fetch(&port_pipe_looking, 1, __ATOMIC_SEQ_CST);
		port_pipe_workers[PORT_PIPE_DEVICE].called = 1;
	}
	pthread_mutex_unlock(&port_pipe_lock);
	if (found)
		pthread_cond_signal(&port_pipe_workers[PORT_PIPE_DEVICE].more);
}

/* the device's thread until the draws before FIRST are done, one of the
   drawing threads meanwhile; its own environment and fog colour put back
   after */
static void port_pipe_wait(unsigned long first)
{
	fenv_t own;
	unsigned int own_sse;
	DWORD own_fog;
	DWORD const (*own_push)[4] = port_pixel_push_holding();
	int own_held;
	if (port_pipe_reached(&first))
		return;
	fegetenv(&own);
	own_sse = _mm_getcsr();
	own_held = port_pixel_fog_holding(&own_fog);
	port_pipe_device_first = first;
	__atomic_store_n(&port_pipe_device_waits, 1, __ATOMIC_SEQ_CST);
	while (!port_pipe_reached(&first))
	{
		if (!port_pipe_work(port_pipe_take(), &first))
			port_pipe_rest(PORT_PIPE_DEVICE, &first);
		port_pipe_first_band++;
	}
	__atomic_store_n(&port_pipe_device_waits, 0, __ATOMIC_SEQ_CST);
	/* (it may have been called for something it leaves) */
	port_pipe_call_on();
	fesetenv(&own);
	_mm_setcsr(own_sse);
	port_pixel_fog_hold(own_held, own_fog);
	port_pixel_push_hold(own_push);
}

static void *port_pipe_thread(void *argument)
{
	unsigned take = port_pipe_take(), self = (unsigned)(size_t)argument;
	if (self)
		port_raster_thread_begins();   /* its fault stack first */
	/* (the first sixteen spread over the bands, the others half a step
	   on) */
	port_pipe_first_band = self % PORT_RASTER_THREADS_AT_MOST * port_pipe_band_count / PORT_RASTER_THREADS_AT_MOST +
		(self >= PORT_RASTER_THREADS_AT_MOST ? port_pipe_band_count / (2 * PORT_RASTER_THREADS_AT_MOST) : 0);
	for (;;)
	{
		/* not among the threads at work: parked until it is. It holds no
		   band here; what it may have been called for is another's */
		if (self >= __atomic_load_n(&port_pipe_active, __ATOMIC_ACQUIRE))
		{
			port_pipe_call_on();
			pthread_mutex_lock(&port_pipe_lock);
			if (self >= port_pipe_active)
			{
				port_pipe_sleeps(self);
				while (self >= port_pipe_active)
					pthread_cond_wait(&port_pipe_unpark, &port_pipe_lock);
				port_pipe_wakes(self);
			}
			pthread_mutex_unlock(&port_pipe_lock);
		}
		if (!port_pipe_work(take, NULL))
			port_pipe_rest(self, NULL);
	}
	return NULL;
}

/* the threads and bands, the first time the queue's thread has a draw:
   as many threads as HALO2_PORT_RASTER_THREADS asks, or the processors
   this process may run on (port_raster_processors()), at most
   PORT_PIPE_THREADS_AT_MOST; those past PORT_PIPE_THREADS_FLOOR at work
   only while the host has processors for them, unless a count was asked;
   with HALO2_PORT_RASTER_FOLLOW=0 or no clocks, at most
   PORT_RASTER_THREADS_AT_MOST; four bands each
   (HALO2_PORT_RASTER_BANDS), at most PORT_RASTER_BANDS; 1 when on */
static int port_pipe_start(void)
{
	if (!port_pipe_started)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_THREADS");
		int count_asked = asked && *asked, follow = port_pipe_follow();
		long wanted = count_asked ? strtol(asked, NULL, 10) : port_raster_processors(), bands;
		long most = count_asked || follow ? PORT_PIPE_THREADS_AT_MOST : PORT_RASTER_THREADS_AT_MOST;
		unsigned made = 0;
		int started = -1;
		if (wanted > most)
			wanted = most;
		/* a count asked for is the count at work (the test's cycle aside) */
		if (count_asked && follow == 1)
			follow = port_pipe_follow_value = 0;
		if (wanted >= 2)
		{
			asked = getenv("HALO2_PORT_RASTER_BANDS");
			bands = asked && *asked ? strtol(asked, NULL, 10) :
				4 * wanted > PORT_PIPE_BANDS_LEAST ? 4 * wanted : PORT_PIPE_BANDS_LEAST;
			if (bands < wanted)
				bands = wanted;
			if (bands > PORT_RASTER_BANDS)
				bands = PORT_RASTER_BANDS;
			port_pipe_band_count = (unsigned)bands;
			/* the draws in flight */
			asked = getenv("HALO2_PORT_RASTER_FLIGHT");
			if (asked && *asked)
			{
				long flight = strtol(asked, NULL, 10);
				port_pipe_flight = flight < 8 ? 8 : flight > PORT_PIPE_DRAWS ? PORT_PIPE_DRAWS : (unsigned)flight;
				/* a power of two, so a place's number stays its own past 2^32 */
				while (port_pipe_flight & (port_pipe_flight - 1))
					port_pipe_flight &= port_pipe_flight - 1;
			}
			/* the count at work before any thread looks at it: the floor
			   when it follows, two in the test's cycle, else every
			   thread */
			port_pipe_floor = follow == 2 ? 2 : PORT_PIPE_THREADS_FLOOR;
			if (follow && wanted > (long)port_pipe_floor)
				__atomic_store_n(&port_pipe_active, port_pipe_floor, __ATOMIC_RELEASE);
			/* the settings the threads read, read once here before any of
			   them runs */
			port_pipe_take();
			port_pipe_spin();
			port_pipe_lookers();
			port_pipe_ahead();
			port_pipe_list();
			port_pipe_passes();
			port_pipe_tested();
			port_pipe_rows();
			for (made = 0; made <= PORT_PIPE_THREADS_AT_MOST; made++)
				pthread_cond_init(&port_pipe_workers[made].more, NULL);
			/* (the queue's thread, which is here, is the first of them:
			   port_raster_slot started it) */
			for (made = 1; (long)made < wanted; made++)
			{
				if (pthread_create(&port_pipe_workers[made].thread, NULL, port_pipe_thread, (void *)(size_t)made) != 0)
					break;
				pthread_detach(port_pipe_workers[made].thread);
			}
			port_pipe_threads = made;
			port_pipe_follow_least = port_pipe_follow_most = port_pipe_active < made ? port_pipe_active : made;
			port_pipe_follow_at = port_census_clock_ns(1);
			started = 1;
		}
		/* (the device's thread may sleep on the queue's own wake-up until
		   now, port_raster_wait_drawn) */
		pthread_mutex_lock(&port_raster_queue_lock);
		__atomic_store_n(&port_pipe_started, started, __ATOMIC_SEQ_CST);
		pthread_cond_broadcast(&port_raster_queue_room);
		pthread_mutex_unlock(&port_raster_queue_lock);
	}
	return port_pipe_started == 1;
}

/* the triangles' corners list of a draw in flight, grown as it needs;
   none when the band walk's list is off (HALO2_PORT_RASTER_BAND=0) or
   memory is short */
static struct port_raster_corners *port_pipe_list_of(struct port_pipe_draw *d, unsigned count)
{
	if (count == 0 || port_corners_mode() == 0)
		return NULL;
	if (count > d->room)
	{
		unsigned room = d->room * 2 > count ? d->room * 2 : count;
		struct port_raster_corners *grown = (struct port_raster_corners *)realloc(d->memory,
			(size_t)room * PORT_RASTER_LIST_BYTES);
		if (!grown)
			return NULL;
		d->memory = grown;
		d->room = room;
	}
	return d->memory;
}

/* the queued draw NUMBER set up in its place (on any thread; the place is
   free, the draw PORT_PIPE_DRAWS before it done, and no other thread has
   the draw): its plan, its list of corners, its bands and the memory it
   reads and writes. The thread is left in the draw's environment, with its
   fog colour held */
static void port_pipe_prepare(unsigned long number)
{
	struct port_pipe_draw *d = &port_pipe_draws[number % port_pipe_flight];
	struct port_raster_queued *q = &port_raster_queue[number % PORT_RASTER_QUEUE_DRAWS];
	struct port_raster_corners *list = NULL;
	unsigned long long bands = 0;
	DWORD x1 = q->x1, y1 = q->y1;
	/* the place is this draw's from here (the test of the draws a draw
	   meets reads the number before and after the place's memory) */
	__atomic_store_n(&d->number, number, __ATOMIC_SEQ_CST);
	d->q = q;
	d->plan = NULL;
	d->empty = 0;
	d->done = 0;
	d->blocked = 0;
	memset(d->followers, 0, sizeof(d->followers));
	/* the draw's environment and fog colour, as port_raster_draw had them
	   on the queue's thread (the plan and the corners read them) */
	fesetenv(&q->environment);
	_mm_setcsr(q->sse_control);
	port_pixel_fog_hold(1, q->fog_word);
	if (x1 > q->target.width)
		x1 = q->target.width;
	if (y1 > q->target.height)
		y1 = q->target.height;
	d->x1 = x1;
	d->y1 = y1;
	/* a clear (port_raster_clear: its rectangle is not empty and lies in
	   the target) goes to the bands its rows are in */
	if (q->clear)
	{
		d->x1 = q->x1;
		d->y1 = q->y1;
		bands = port_pipe_rows_bands((long)q->y0, (long)q->y1 - 1, port_pipe_band_count);
	}
	/* port_raster_draw's first test: a draw that changes nothing */
	else if (!((!q->mask && !q->pixel_on && !q->visibility) || q->x0 >= x1 || q->y0 >= y1))
	{
		long box[4];
		unsigned long weighed = 0;
		int found;
		d->plan = q->pixel_on ? port_pixel_plan_begin_at(&q->pixel, (unsigned)(number % port_pipe_flight)) : NULL;
		port_pixel_plan_dark(d->plan, &q->pixel, q->mask);
		port_raster_plan_own(d->plan, &q->target, &q->pixel, q->triangles, q->count);
		list = port_pipe_list_of(d, q->count);
		found = port_raster_box(q->triangles, q->count, q->x0, q->y0, x1, y1, box, list, &weighed);
		if (list)
		{
			struct port_pixel_state const *pixel = q->pixel_on ? &q->pixel : NULL;
			if (port_corners_mode() == 2)
				port_corners_check(q->triangles, q->count, list, q->x0, q->y0, x1, y1, port_pipe_band_count);
			bands = port_raster_list_bands(list, q->count, port_pipe_band_count, pixel,
				port_raster_list_half(&q->target, pixel, d->plan));
			if (port_corners_mode() == 2)
				port_corners_covered_check(list, q->count, port_pipe_band_count, pixel);
			/* the triangles weighed through 1/w are counted here, so the
			   first band has the draw only with rows of its own (a draw
			   with none in any band: the first, to end it) */
			if (port_pipe_band_count > 1)
				__atomic_add_fetch(&port_pixel_counts.perspective, weighed, __ATOMIC_RELAXED);
			if (!bands)
				bands = 1;
		}
		else
			bands = 1 | (found ? port_pipe_rows_bands(box[1], box[3], port_pipe_band_count) : 0);
	}
	else
		d->empty = 1;
	d->bands = bands;
	d->list = list;
	d->remaining = __builtin_popcountll(bands);
	port_pipe_ranges_of(d);
	port_pipe_ends_of(d);
	/* set up: it may be handed over */
	__atomic_store_n(&d->prepared, number + 1, __ATOMIC_RELEASE);
}

/* the next draw no thread has taken, set up by this thread, when there is
   one in the queue whose place is free; 1 when one was */
static int port_pipe_prepare_next(void)
{
	unsigned long n = __atomic_load_n(&port_pipe_claimed, __ATOMIC_RELAXED);
	for (;;)
	{
		if (n == __atomic_load_n(&port_raster_queued_count, __ATOMIC_ACQUIRE) ||
			(long)(n - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE)) >= (long)port_pipe_flight)
			return 0;
		if (__atomic_compare_exchange_n(&port_pipe_claimed, &n, n + 1, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
			break;
	}
	port_pipe_prepare(n);
	__atomic_add_fetch(&port_pipe_ahead_draws, 1, __ATOMIC_RELAXED);
	return 1;
}

/* 1 when a draw waits to be set up that a thread could take */
static inline int port_pipe_prepare_waits(void)
{
	unsigned long n = __atomic_load_n(&port_pipe_claimed, __ATOMIC_RELAXED);
	return n != __atomic_load_n(&port_raster_queued_count, __ATOMIC_RELAXED) &&
		(long)(n - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_RELAXED)) < (long)port_pipe_flight;
}

/* a thread with nothing to draw sets up to LIMIT draws up (then it looks at
   the bands again); the draws it set up. Off with
   HALO2_PORT_RASTER_AHEAD=0 */
static unsigned port_pipe_prepare_some(unsigned limit)
{
	unsigned did = 0;
	if (!port_pipe_ahead())
		return 0;
	/* (a draw set up is handed over before the next is) */
	while (did < limit && port_pipe_prepare_next())
	{
		did++;
		if (port_pipe_hand_waits())
			break;
	}
	return did;
}

/* the queue's check of a draw as it is handed over: the bytes
   its stages read, and whether the game has set another fog colour since
   the draw was queued (the colour the draw reads is the one it was queued
   with: port_pixel_fog_hold) */
static void port_raster_queue_checks(struct port_raster_queued const *q, unsigned long number)
{
	unsigned stage;
	DWORD now;
	if (!port_raster_queue_check || !q->pixel_on)
		return;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (q->hashes[stage] == 1)
		{
			port_raster_queue_fed++;
			continue;
		}
		port_raster_queue_checked++;
		if (port_raster_stage_hash(&q->pixel, stage, 0) != q->hashes[stage] && ++port_raster_queue_changed <= 20)
			fprintf(stderr, "raster queue check: draw %lu, stage %u: the bytes it reads changed while it "
				"was queued\n", number, stage);
	}
	port_pixel_fog_hold(0, 0);
	now = port_pixel_fog_word();
	if (q->pixel.program && now != q->fog_word)
		port_raster_queue_fog_changed++;
}

/* the queued draw NUMBER, set up, to the bands (with port_pipe_handing: one
   thread at a time, the draws in their order); the bands it opened.

   A draw that meets an earlier one still in flight (it reads memory that
   draw writes, or writes what it reads or writes another way: a few in a
   hundred) is marked in that draw's place and goes to its bands all the
   same, where it waits (port_pipe_next), unless its bands wait for rows
   alone. With HALO2_PORT_RASTER_LIST=0 it is not handed over: -1, and
   port_pipe_hand_waits says when it may be. */
static int port_pipe_hand_over(unsigned long number)
{
	struct port_pipe_draw *d = &port_pipe_draws[number % port_pipe_flight];
	unsigned long long bands = d->bands, left;
	unsigned long m, first = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE);
	unsigned long met[PORT_PIPE_DRAWS];
	unsigned mets = 0, i;
	int opened = 0;
	if (port_pipe_kept_back != number + 1)
	{
		if (d->empty)
			port_pipe_empty++;
		port_pipe_follow_look(number);   /* the count at work */
	}
	/* earlier draws still drawn that this one meets */
	{
		/* (with the notes, the draw it would have waited for without each
		   of the two ways of telling draws apart, LAST_WITHOUT) */
		unsigned long last = number, last_without[2] = { number, number };
		int ways = (port_pipe_tested() ? 1 : 0) | (port_pipe_rows() ? 2 : 0), way, passes;
		unsigned long long needs[PORT_RASTER_BANDS];
		d->waits = 0;
		/* (the draw before this one still has its place: it was handed
		   over last, and its place is another's only PORT_PIPE_FLIGHT
		   draws on) */
		port_pipe_same_writes(d, first != number ? &port_pipe_draws[(number - 1) % port_pipe_flight] : NULL);
		for (m = first; m != number; m++)
		{
			/* a draw done since FIRST was read may have had its place
			   taken by the draw PORT_PIPE_DRAWS after it, set up ahead on
			   another thread: its number is then no longer M's (it is set
			   before the place's memory is written), and a draw that is
			   done is not waited for */
			struct port_pipe_draw const *other = &port_pipe_draws[m % port_pipe_flight];
			int meets, apart;
			if (__atomic_load_n(&other->number, __ATOMIC_SEQ_CST) != m)
				continue;
			/* (an answer from a place just taken by a later draw is no
			   harm: M is then done) */
			apart = port_pipe_apart(d, other);
			if (apart && !port_raster_queue_notes && port_pipe_mode_value != 2)
				continue;
			passes = 0;
			meets = port_pipe_meets(d, other, ways, port_pipe_passes() ? needs : NULL, &passes);
			/* the check: the long way says the same */
			if (apart && (meets || passes) && __atomic_load_n(&other->number, __ATOMIC_SEQ_CST) == m &&
				++port_pipe_changed <= 20)
				fprintf(stderr, "raster pipe check: draw %lu meets draw %lu, seen as apart\n", number, m);
			/* its rows' bands waited for, by the bands */
			if (!meets && passes && __atomic_load_n(&other->number, __ATOMIC_SEQ_CST) == m)
			{
				unsigned band;
				if (!d->waits)
				{
					memset(d->needs, 0, sizeof(d->needs));
					port_pipe_passes_count++;
					if (d->through_w)
						port_pipe_passes_through_w++;
				}
				for (band = 0; band < port_pipe_band_count; band++)
					d->needs[band] |= needs[band];
				d->waits = 1;
				d->until = m + 1;
			}
			if (meets && __atomic_load_n(&other->number, __ATOMIC_SEQ_CST) == m)
			{
				last = m;
				met[mets++] = m;
				port_pipe_met[meets - 1]++;
			}
			if (port_raster_queue_notes)
				for (way = 0; way < 2; way++)
					if ((ways & (1 << way)) && port_pipe_meets(d, other, ways & ~(1 << way), NULL, NULL) &&
						__atomic_load_n(&other->number, __ATOMIC_SEQ_CST) == m)
						last_without[way] = m;
		}
		if (port_raster_queue_notes)
			for (way = 0; way < 2; way++)
				if (last_without[way] != number && last_without[way] != last)
				{
					if (last == number)
						port_pipe_ways_spared[way]++;
					else
						port_pipe_ways_shorter[way]++;
				}
	}
	if (mets && bands)
	{
		if (!port_pipe_list())
		{
			/* (draws are counted done in order, so every draw before the
			   last it meets is done with it) */
			if ((long)(__atomic_load_n(&port_raster_drawn_count, __ATOMIC_SEQ_CST) - (met[mets - 1] + 1)) < 0)
			{
				port_pipe_waited_meet++;
				__atomic_store_n(&port_pipe_kept_until, met[mets - 1] + 1, __ATOMIC_SEQ_CST);
				__atomic_store_n(&port_pipe_kept_back, number + 1, __ATOMIC_SEQ_CST);
				return -1;
			}
		}
		else
		{
			/* marked in the places of those not done yet: with the lock
			   none is counted done meanwhile, so its place is its own */
			pthread_mutex_lock(&port_raster_queue_lock);
			for (i = 0; i < mets; i++)
			{
				struct port_pipe_draw *earlier = &port_pipe_draws[met[i] % port_pipe_flight];
				unsigned place = (unsigned)(number % port_pipe_flight);
				if ((long)(port_raster_drawn_count - met[i]) > 0 || earlier->done)
					continue;
				earlier->followers[place / 64] |= 1ull << (place % 64);
				__atomic_store_n(&d->blocked, d->blocked + 1, __ATOMIC_SEQ_CST);
			}
			if (d->blocked)
				port_pipe_waited_meet++;
			else if (port_pipe_mode_value == 2)
				port_pipe_hashes(d);
			pthread_mutex_unlock(&port_raster_queue_lock);
		}
	}
	if (port_pipe_mode_value == 2 && (!mets || !bands || !port_pipe_list()))
		port_pipe_hashes(d);
	port_pipe_handed++;
	/* a draw with nothing for any band is done */
	if (!bands)
	{
		pthread_mutex_lock(&port_raster_queue_lock);
		d->done = 1;
		__atomic_store_n(&port_pipe_dispatched, number + 1, __ATOMIC_SEQ_CST);
		port_pipe_retire_locked();
		pthread_mutex_unlock(&port_raster_queue_lock);
		return 0;
	}
	/* counted handed over first, so the band that finishes it last finds
	   it there to count done */
	__atomic_store_n(&port_pipe_dispatched, number + 1, __ATOMIC_SEQ_CST);
	for (left = bands; left; left &= left - 1)
	{
		unsigned band = (unsigned)__builtin_ctzll(left);
		struct port_pipe_band *b = &port_pipe_bands[band];
		unsigned long head = __atomic_load_n(&b->head, __ATOMIC_RELAXED);
		int empty = PORT_BAND_EMPTY;
		__atomic_store_n(&b->ring[head % PORT_PIPE_DRAWS], number, __ATOMIC_RELAXED);
		__atomic_store_n(&b->head, head + 1, __ATOMIC_SEQ_CST);
		/* a band that had none: opened, or left waiting for what the draw
		   waits for */
		if (__atomic_compare_exchange_n(&b->state, &empty, PORT_BAND_HELD, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST) &&
			port_pipe_next(band))
		{
			__atomic_store_n(&b->state, PORT_BAND_OPEN, __ATOMIC_SEQ_CST);
			port_pipe_offer(band);
			opened++;
		}
	}
	return opened;
}

/* the next draw can be handed over: its place is free, and it is set up or
   no thread has it. (Whoever queues a draw, sets one up or counts one done
   looks here after; a thread that finds another handing over may go: that
   one looks once more after it has stopped.) */
static int port_pipe_next_ready(void)
{
	unsigned long n = __atomic_load_n(&port_pipe_dispatched, __ATOMIC_SEQ_CST);
	unsigned long drawn = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_SEQ_CST);
	if (n == __atomic_load_n(&port_raster_queued_count, __ATOMIC_SEQ_CST) || (long)(n - drawn) >= (long)port_pipe_flight)
		return 0;
	if (__atomic_load_n(&port_pipe_kept_back, __ATOMIC_SEQ_CST) == n + 1 &&
		(long)(drawn - __atomic_load_n(&port_pipe_kept_until, __ATOMIC_SEQ_CST)) < 0)
		return 0;
	return __atomic_load_n(&port_pipe_draws[n % port_pipe_flight].prepared, __ATOMIC_SEQ_CST) == n + 1 ||
		__atomic_load_n(&port_pipe_claimed, __ATOMIC_SEQ_CST) == n;
}

static int port_pipe_hand_waits(void)
{
	return !__atomic_load_n(&port_pipe_handing, __ATOMIC_SEQ_CST) && port_pipe_next_ready();
}

/* the queued draws that can be handed over, handed over by this thread
   unless another is at it: at most LIMIT of them for a thread that holds a
   band meanwhile, 0 for one that will take one of the bands opened; how
   many */
static unsigned port_pipe_hand_some(unsigned limit)
{
	unsigned did = 0;
	while (port_pipe_hand_waits() && (!limit || did < limit))
	{
		int none = 0;
		if (!__atomic_compare_exchange_n(&port_pipe_handing, &none, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
			break;
		while ((!limit || did < limit) && port_pipe_next_ready())
		{
			unsigned long number = port_pipe_dispatched, claimed = number;
			int opened;
			if (__atomic_load_n(&port_pipe_draws[number % port_pipe_flight].prepared, __ATOMIC_ACQUIRE) != number + 1)
			{
				if (!__atomic_compare_exchange_n(&port_pipe_claimed, &claimed, number + 1, 0, __ATOMIC_SEQ_CST,
						__ATOMIC_SEQ_CST))
					continue;
				port_pipe_prepare(number);
			}
			if (port_pipe_kept_back != number + 1)
				port_raster_queue_checks(&port_raster_queue[number % PORT_RASTER_QUEUE_DRAWS], number);
			opened = port_pipe_hand_over(number);
			if (opened < 0)
				continue;
			did++;
			opened -= !limit && did == 1;
			if (opened > 0)
				port_pipe_call((unsigned)opened);
		}
		__atomic_store_n(&port_pipe_handing, 0, __ATOMIC_SEQ_CST);
	}
	return did;
}

static void *port_raster_queue_thread(void *argument)
{
	(void)argument;
	port_raster_thread_begins();   /* its fault stack first */
	/* the bands take the draws (unless HALO2_PORT_RASTER_PIPE is 0, or
	   there are fewer than two drawing threads), and this thread is one of
	   those that draw them */
	if (port_pipe_mode() && port_pipe_start())
		return port_pipe_thread(NULL);
	for (;;)
	{
		struct port_raster_queued *q;
		unsigned long written, number;
		/* (this thread alone moves both counts on; the lock only to sleep:
		   port_raster_queue_asleep) */
		number = port_raster_drawn_count;
		if (number == __atomic_load_n(&port_raster_queued_count, __ATOMIC_ACQUIRE))
		{
			pthread_mutex_lock(&port_raster_queue_lock);
			__atomic_store_n(&port_raster_queue_asleep, 1, __ATOMIC_SEQ_CST);
			while (number == __atomic_load_n(&port_raster_queued_count, __ATOMIC_SEQ_CST))
				pthread_cond_wait(&port_raster_queue_more, &port_raster_queue_lock);
			__atomic_store_n(&port_raster_queue_asleep, 0, __ATOMIC_SEQ_CST);
			pthread_mutex_unlock(&port_raster_queue_lock);
		}
		q = &port_raster_queue[number % PORT_RASTER_QUEUE_DRAWS];
		port_raster_queue_checks(q, number);
		/* the environment the device's thread drew in when it queued the
		   draw (port_raster_draw takes it from here for the bands), and
		   the fog colour it had */
		fesetenv(&q->environment);
		_mm_setcsr(q->sse_control);
		port_pixel_fog_hold(1, q->fog_word);
		port_pixel_push_hold((DWORD const (*)[4])q->push);
		port_raster_holes_held = q->clear ? NULL : port_raster_holes_rows(&q->holes);
		/* (a queued clear is every row's on this thread) */
		if (q->clear)
		{
			port_raster_clear_rows(q, 0, 1);
			written = 0;
		}
		else
			written = port_raster_now(&q->target, q->triangles, q->count, q->x0, q->y0, q->x1, q->y1, q->mask,
				q->pixel_on ? &q->pixel : NULL);
		pthread_mutex_lock(&port_raster_queue_lock);
		port_raster_queue_written += written;
		if (q->visibility)
			port_raster_visibility_done(written);
		__atomic_store_n(&port_raster_drawn_count, port_raster_drawn_count + 1, __ATOMIC_RELEASE);
		pthread_cond_broadcast(&port_raster_queue_room);
		pthread_mutex_unlock(&port_raster_queue_lock);
	}
	return NULL;
}

/* the device's thread, waiting: the bands of the shared draw the queue's
   thread is drawing that no thread has taken yet, as any drawing thread
   takes them (port_raster_take_bands: each band whole, in the draw's
   environment, with its own state), the thread's own environment put back
   after */
static void port_raster_help(void)
{
	unsigned long generation;
	unsigned long long word;
	fenv_t own;
	unsigned int own_sse;
	pthread_mutex_lock(&port_raster_lock);
	generation = port_raster_generation;
	pthread_mutex_unlock(&port_raster_lock);
	word = __atomic_load_n(&port_raster_claim, __ATOMIC_SEQ_CST);
	if ((unsigned long)(word >> 32) != (generation & 0xffffffffu) || (word & 0xffffu) >= ((word >> 16) & 0xffffu))
		return;
	fegetenv(&own);
	own_sse = _mm_getcsr();
	port_raster_take_bands(generation, 1);
	fesetenv(&own);
	_mm_setcsr(own_sse);
}

/* the device's thread until the draws before FIRST are drawn: it draws with
   the other threads meanwhile. There is one place for a thread that does; a
   second one that waits at the same time (a resource another of the game's
   threads gives back) sleeps until then */
static void port_raster_wait_drawn(unsigned long first)
{
	static int taken;
	while ((long)(__atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE) - first) < 0)
	{
		int none = 0, started = __atomic_load_n(&port_pipe_started, __ATOMIC_ACQUIRE) == 1;
		if (started && __atomic_compare_exchange_n(&taken, &none, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		{
			port_pipe_wait(first);
			__atomic_store_n(&taken, 0, __ATOMIC_RELEASE);
			continue;
		}
		if (!started)
			port_raster_help();
		pthread_mutex_lock(&port_raster_queue_lock);
		port_raster_room_waits++;
		if ((long)(port_raster_drawn_count - first) < 0 && (started || port_pipe_started != 1))
			pthread_cond_wait(&port_raster_queue_room, &port_raster_queue_lock);
		port_raster_room_waits--;
		pthread_mutex_unlock(&port_raster_queue_lock);
	}
}

/* every queued draw drawn, and their pixels counted (the device's thread,
   which takes bands of the draws while it waits) */
static void port_raster_drain_until(unsigned long first, int all)
{
	unsigned long written;
	unsigned long long began = 0;
	if (!port_raster_queue_thread_made)
		return;
	/* (a draw held, unless the wait is for earlier ones) */
	if (all || (long)(first - __atomic_load_n(&port_raster_queued_count, __ATOMIC_ACQUIRE)) > 0)
		port_raster_held_out();
	pthread_mutex_lock(&port_raster_queue_lock);
	/* (the device's thread alone queues, and it alone waits for all, so
	   the queued count stands still here) */
	if (all)
		first = port_raster_queued_count;
	if ((long)(port_raster_drawn_count - first) < 0)
	{
		if (all)
			port_raster_queue_waits++;
		else
			port_raster_queue_waits_memory++;
		if (port_raster_queue_notes)
			began = port_census_clock_ns(1);
	}
	pthread_mutex_unlock(&port_raster_queue_lock);
	port_raster_wait_drawn(first);
	pthread_mutex_lock(&port_raster_queue_lock);
	/* the drawn draws' pixels counted when every draw is drawn */
	written = all ? port_raster_queue_written : 0;
	if (all)
		port_raster_queue_written = 0;
	if (began)
		port_raster_wait_ns[all ? PORT_WAIT_ALL : PORT_WAIT_MEMORY] += port_census_clock_ns(1) - began;
	pthread_mutex_unlock(&port_raster_queue_lock);
	/* (the device's thread's count: another that waits leaves it alone) */
	if (written)
		port_target_counts.pixels += written;
}

/* what graphics_pixel.c's kept levels are told (its part headed "levels
   kept worked out"): the memory may have changed anywhere; some memory may
   change; a draw writes some; how far the queue is */
void port_pixel_kept_moved(void);
void port_pixel_kept_beat(void);
void port_pixel_kept_changes(void const *bits, size_t bytes);
void port_pixel_kept_written(void const *bits, size_t bytes);
void port_pixel_kept_tidy(unsigned long queued, unsigned long drawn);
void port_pixel_kept_report(FILE *out);

/* the memory's epoch (graphics.h) as this file's own draws, clears and
   copies leave it: each moves it on by one after its call here. Anything
   else that moved it since: the memory may have changed */
static unsigned long port_raster_epoch;
static int port_raster_moved;   /* it had been, at the last own draw */

static void port_raster_epoch_own(void)
{
	port_raster_moved = port_memory_epoch != port_raster_epoch;
	port_pixel_kept_beat();
	if (port_raster_moved)
	{
		port_raster_epoch = port_memory_epoch;
		port_pixel_kept_moved();
	}
	port_raster_epoch++;
}

/* the pixels of the queued draws already drawn that
   port_target_counts.pixels does not have yet (it takes them when every
   draw is waited for, and a frame is presented without that wait), without
   waiting for any draw. The two together are every pixel written so far
   but those of the draws still in the queue. The device's thread calls it
   (it alone moves the count over) */
unsigned long port_raster_queued_pixels(void);
unsigned long port_raster_queued_pixels(void)
{
	unsigned long written;
	if (!port_raster_queue_thread_made)
		return 0;
	pthread_mutex_lock(&port_raster_queue_lock);
	written = port_raster_queue_written;
	pthread_mutex_unlock(&port_raster_queue_lock);
	return written;
}

static void port_raster_drain(void)
{
	port_raster_drain_until(0, 1);
}

static int port_raster_queue_on(void)
{
	if (!port_raster_queue_mode)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_QUEUE");
		port_raster_queue_check = asked && !strcmp(asked, "check");
		port_raster_queue_notes = asked && (!strcmp(asked, "notes") || port_raster_queue_check);
		/* on unless 0 is asked */
		port_raster_queue_mode = asked && !strcmp(asked, "0") ? 1 : 2;
	}
	return port_raster_queue_mode == 3;
}

/* the queue's notes, a line each kind of count: every 4096 waits, or every
   32768 draws queued since the last ones (the waits for every draw are few,
   so a run could end without a line) */
static unsigned long port_raster_notes_at;

static void port_raster_notes(void)
{
	port_raster_notes_at = port_raster_queued_count;
	port_pixel_kept_report(stderr);
	fprintf(stderr, "raster queue: %lu draws queued, %lu waits, %lu of them for queued draws, %lu draws waited "
		"for a slot; check: %lu stages compared, %lu changed, %lu passed over (fed by a queued draw)\n",
		port_raster_queued_count, port_raster_queue_finishes, port_raster_queue_waits, port_raster_queue_full,
		port_raster_queue_checked, port_raster_queue_changed, port_raster_queue_fed);
	if (port_pipe_started == 1)
		fprintf(stderr, "raster pipe: %lu draws handed to %u bands (%u threads), %lu of them with nothing to draw; "
			"%lu waited for earlier draws whose memory they met; %lu bands' draws drawn; "
			"check: %lu queued draws whose fog colour the game changed while they waited\n", port_pipe_handed,
			port_pipe_band_count, port_pipe_threads, port_pipe_empty, port_pipe_waited_meet,
			port_pipe_band_draws, port_raster_queue_fog_changed);
	if (port_pipe_started == 1 && port_pipe_mode_value == 2)
		fprintf(stderr, "raster pipe check: %lu stages compared, %lu changed while drawn, %lu passed over (over the "
			"draw's own target); waits by what was met: %lu writes laid out another way, %lu reads of what the draw "
			"writes, %lu writes of what the draw reads\n", port_pipe_checked, port_pipe_changed, port_pipe_passed,
			port_pipe_met[0], port_pipe_met[1], port_pipe_met[2]);
	else if (port_raster_queue_check)
		fprintf(stderr, "raster queue fog: check: %lu queued draws whose fog colour the game changed while they "
			"waited\n", port_raster_queue_fog_changed);
	/* the draws set up ahead by another thread than the queue's; the
	   threads this file started, and those with the runtime's fault
	   stack */
	if (port_pipe_started == 1)
		fprintf(stderr, "raster pipe ahead: %lu of %lu draws set up by another thread than the queue's\n",
			__atomic_load_n(&port_pipe_ahead_draws, __ATOMIC_RELAXED), port_pipe_handed);
	/* the small draws joined */
	fprintf(stderr, "raster joins: %lu small draws put behind the one before them\n", port_raster_joined);
	fprintf(stderr, "raster queue calls: %lu clears queued, %lu copies; %lu waits for some memory alone, %lu of "
		"them for queued draws on it, %lu queued draws left undrawn by them\n", port_raster_queue_clears,
		port_raster_queue_copies, port_raster_queue_memory_asked, port_raster_queue_waits_memory,
		port_raster_queue_memory_left);
	/* the drawing threads at work (the count that follows the free
	   processors) */
	if (port_pipe_started == 1)
	{
		unsigned at_work;
		pthread_mutex_lock(&port_pipe_lock);
		at_work = port_pipe_active < port_pipe_threads ? port_pipe_active : port_pipe_threads;
		fprintf(stderr, "raster pipe follow: mode %d, %u of %u drawing threads at work (%u at least, %u at most, %lu "
			"hundredths on average); %lu looks: %lu put more to work, %lu fewer, %lu none, %lu found the threads "
			"asleep; the threads were awake %lu ms and %lu ms of that without a processor\n", port_pipe_follow_value,
			at_work, port_pipe_threads, port_pipe_follow_least, port_pipe_follow_most,
			port_pipe_follow_span_ns ? (unsigned long)(port_pipe_follow_count_ns * 100 / port_pipe_follow_span_ns) :
			100ul * at_work, port_pipe_follow_looks, port_pipe_follow_grew, port_pipe_follow_shrank,
			port_pipe_follow_kept, port_pipe_follow_asleep, (unsigned long)(port_pipe_follow_awake_ns / 1000000),
			(unsigned long)(port_pipe_follow_waited_ns / 1000000));
		pthread_mutex_unlock(&port_pipe_lock);
		fprintf(stderr, "raster pipe flight: %u draws in flight at most, %u in the queue at most\n", port_pipe_flight,
			(unsigned)PORT_RASTER_QUEUE_DRAWS);
		fprintf(stderr, "raster list: mode %d, %lu times a band was left waiting, %lu opened by the end of what it waited "
			"for; %lu times a drawing thread slept, %lu were called\n", port_pipe_list(), __atomic_load_n(&port_pipe_passes_waits, __ATOMIC_RELAXED),
			__atomic_load_n(&port_pipe_opened, __ATOMIC_RELAXED), port_pipe_slept, port_pipe_called);
		/* the lists' memory */
		fprintf(stderr, "raster lists: %u million bytes of triangles in the queue's places, %u million at most, "
			"given back at the bound %lu times\n",
			(unsigned)(port_raster_lists_room * sizeof(struct port_triangle) / 1000000u),
			(unsigned)(port_raster_lists_longest * sizeof(struct port_triangle) / 1000000u), port_raster_lists_emptied);
		fprintf(stderr, "raster draws: %lu stages read from a copy, as the draw writes their memory\n",
			port_raster_own_copies);
	}
	/* the cull at the assembly */
	fprintf(stderr, "raster cull: mode %d, %lu triangles left out at the assembly; check: %lu compared at the "
		"cull, %lu of them not dropped as they were\n", port_early_mode_value, port_early_left, port_early_checked,
		port_early_different);
	fprintf(stderr, "raster threads: %u started, %u of them with a fault stack of the runtime's\n",
		__atomic_load_n(&port_raster_stacks_asked, __ATOMIC_RELAXED),
		__atomic_load_n(&port_raster_stacks_given, __ATOMIC_RELAXED));
	/* the visibility tests' draws queued */
	fprintf(stderr, "raster visibility: %lu tests' draws queued with their counts to come, %lu waits for their "
		"counts; check: %lu counts compared, %lu different; %lu swizzled targets' rows queued\n",
		port_raster_visibility_asked, port_raster_visibility_waited, port_raster_visibility_checked,
		port_raster_visibility_different, port_raster_queue_swizzled);
	/* the draws that follow the bands of the ones before */
	fprintf(stderr, "raster passes: %lu draws whose bands wait for rows alone, %lu times a band was found waiting; "
		"%lu of the draws with a triangle weighed through 1/w\n",
		port_pipe_passes_count, __atomic_load_n(&port_pipe_passes_waits, __ATOMIC_RELAXED), port_pipe_passes_through_w);
	/* the waits' wall time (above port_raster_wait_ns) */
	if (port_raster_wait_since_ns)
		fprintf(stderr, "raster waits: %llu ms since the queue began; the device's thread waited %llu ms for every "
			"queued draw, %llu ms for some memory's draws, %llu ms for a free slot; a depth buffer only tested, read: "
			"%lu waits spared, %lu shortened; writes in the same rows, alike: %lu waits spared, %lu shortened\n",
			(port_census_clock_ns(1) - port_raster_wait_since_ns) / 1000000ull,
			port_raster_wait_ns[PORT_WAIT_ALL] / 1000000ull, port_raster_wait_ns[PORT_WAIT_MEMORY] / 1000000ull,
			port_raster_wait_ns[PORT_WAIT_SLOT] / 1000000ull,
			port_pipe_ways_spared[0], port_pipe_ways_shorter[0], port_pipe_ways_spared[1], port_pipe_ways_shorter[1]);
}

/* the device's wait (graphics.h): from the first one on, draws may be queued */
void port_raster_finish(void)
{
	if (!port_raster_queue_mode)
		port_raster_queue_on();
	if (port_raster_queue_mode == 2)
		port_raster_queue_mode = 3;
	port_raster_drain();
	port_pixel_kept_moved();
	port_pixel_kept_tidy(port_raster_queued_count, port_raster_queued_count);
	if (port_raster_queue_notes && !(++port_raster_queue_finishes & 4095))
		port_raster_notes();
}

/* the draw into the queue; 0 when it cannot be (no thread, no memory for
   its triangles): then it is drawn at once */
/* (the queue's next free slot, waited for, as a call of its own for a draw
   and for a clear; NULL when the queue has no thread) */
static struct port_raster_queued *port_raster_slot(void)
{
	struct port_raster_queued *q;
	port_raster_held_out();
	if (!port_raster_queue_thread_made)
	{
		/* (it is the first of the drawing threads once they start) */
		if (pthread_create(&port_pipe_workers[0].thread, NULL, port_raster_queue_thread, NULL) != 0)
		{
			port_raster_queue_mode = 1;
			return NULL;
		}
		pthread_detach(port_pipe_workers[0].thread);
		port_raster_queue_thread_made = 1;
		if (port_raster_queue_notes)
			port_raster_wait_since_ns = port_census_clock_ns(1);
	}
	unsigned long long began = 0;
	/* a free slot found without the lock (this thread alone queues; the
	   drawn count is stored once the draw's slot is done with) */
	if (port_raster_queued_count - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE) < PORT_RASTER_QUEUE_DRAWS)
		return &port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS];
	pthread_mutex_lock(&port_raster_queue_lock);
	if (port_raster_queued_count - port_raster_drawn_count >= PORT_RASTER_QUEUE_DRAWS)
	{
		port_raster_queue_full++;
		if (port_raster_queue_notes)
			began = port_census_clock_ns(1);
	}
	pthread_mutex_unlock(&port_raster_queue_lock);
	/* the queue full: this thread draws too until a few slots are free, not
	   one, or it would stop again for the next draw */
	port_raster_wait_drawn(port_raster_queued_count - (PORT_RASTER_QUEUE_DRAWS - PORT_RASTER_QUEUE_FREED));
	pthread_mutex_lock(&port_raster_queue_lock);
	/* the slot is free: the queue's thread is done with it */
	q = &port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS];
	if (began)
		port_raster_wait_ns[PORT_WAIT_SLOT] += port_census_clock_ns(1) - began;
	pthread_mutex_unlock(&port_raster_queue_lock);
	return q;
}

/* the slot filled: the draw (or clear) is in the queue */
static void port_raster_slot_filled(void)
{
	/* (read without the lock by a thread that looks for a draw to set up:
	   the draw's slot is whole once this is stored; the lock only to wake
	   the queue's thread, port_raster_queue_asleep) */
	__atomic_store_n(&port_raster_queued_count, port_raster_queued_count + 1, __ATOMIC_SEQ_CST);
	if (__atomic_load_n(&port_pipe_started, __ATOMIC_SEQ_CST) == 1)
		port_pipe_call_on();
	else if (__atomic_load_n(&port_raster_queue_asleep, __ATOMIC_SEQ_CST))
	{
		pthread_mutex_lock(&port_raster_queue_lock);
		pthread_cond_signal(&port_raster_queue_more);
		pthread_mutex_unlock(&port_raster_queue_lock);
	}
	if (port_raster_queue_notes && port_raster_queued_count - port_raster_notes_at >= 32768)
		port_raster_notes();
}

/* ---- small draws joined ----

   The menus draw a line of text a letter a draw: two triangles, about a
   hundred pixels, and everything about the draw as for the letter before
   it; two in three of the draws of a heavy menu's frame are such letters
   and marks. A draw in the queue costs the drawing threads as much whether
   it has two triangles or two hundred (its place in the queue, its plan,
   its list of corners, a wake-up and a look by every band it touches),
   about fifty times what a letter's own pixels take.

   So a small draw is filled in its place in the queue and held there: the
   next draw, when it is small too and the same in all but its triangles,
   puts them behind those of the draw held, and nothing else is done for
   it. Any other draw, clear, copy or wait puts the draw held into the queue
   first; so does a wait for some memory, when the draw held reads or
   writes it. (A wait for earlier draws leaves it held, so how many join
   does not go by the threads' timing.)

   One draw of both lists gives every pixel what the two draws gave it: a
   band takes a draw's triangles in their order, each one's tests, blend
   and writes after those of the triangles before it at the same pixel (the
   pixels that wait for a later triangle go out before a pixel at their
   place is looked at). The same in all but its triangles: the target, the
   rectangle, the mask, the pixel state with every level its stages read,
   the processor's rounding, the fog's colour, the stipple pattern and the
   numbers of texture mode 6. And nothing but this file's draws may have
   touched the memory since (port_memory_epoch). Never joined: a draw that
   reads its own target or depth buffer as a texture, a visibility test's
   draw, and any draw under the queue's check.

   A joined draw has at most PORT_RASTER_JOIN_COUNT triangles: larger draws
   differ in their constants, so a higher bound joins no more. And nothing
   is joined while the queue's lists hold more than they keep: they are
   given back as the queue's places go round, which joined draws hold up.

   HALO2_PORT_RASTER_JOIN=0: never. */
#define PORT_RASTER_JOIN_COUNT 32       /* the most triangles of a draw that joins, or is held */
#define PORT_RASTER_JOIN_MOST 512       /* and of the draw they make */

static int port_raster_join_value = -1;
static int port_raster_reads_own;          /* the draw at hand reads its own target or depth buffer (port_raster_own_read) */

static __attribute__((noinline)) int port_raster_join_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_JOIN");
	port_raster_join_value = !(asked && !strcmp(asked, "0"));
	return port_raster_join_value;
}

static void port_raster_held_out(void)
{
	if (port_raster_held)
	{
		port_raster_held = 0;
		port_raster_slot_filled();
	}
}

static unsigned short port_raster_x87_control(void)
{
	unsigned short word;
#if defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("fnstcw %0" : "=m"(word));
#else
	word = port_x87_control_word();
#endif
	return word;
}

/* whether a draw's state is the queued one's (whose levels past those a
   stage reads are not kept: port_raster_state_copy) */
static int port_raster_state_same(struct port_pixel_state const *a, struct port_pixel_state const *b)
{
	unsigned stage;
	size_t past = offsetof(struct port_pixel_state, samplers) + sizeof(a->samplers);
	if (memcmp(a, b, offsetof(struct port_pixel_state, samplers)) != 0 ||
		memcmp((char const *)a + past, (char const *)b + past, sizeof(*a) - past) != 0)
		return 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &a->samplers[stage];
		DWORD levels = !s->on ? 0 : s->mip_levels < PORT_SAMPLER_LEVELS ? s->mip_levels : PORT_SAMPLER_LEVELS;
		if (memcmp(s, &b->samplers[stage], offsetof(struct port_sampler, mips)) != 0 ||
			memcmp(s->mips, b->samplers[stage].mips, levels * sizeof(s->mips[0])) != 0)
			return 0;
	}
	return 1;
}

/* a small draw behind the one held: 1 when it is */
static int port_raster_join(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel)
{
	struct port_raster_queued *q = &port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS];
	struct port_raster_holes holes;
	DWORD push[PORT_TEXTURE_STAGES][4];
	/* (past KEPT the queue's places give long lists back as small draws go
	   round them, so each goes by itself) */
	if (port_raster_lists_room > PORT_RASTER_LISTS_KEPT || q->count + count > PORT_RASTER_JOIN_MOST || q->x0 != x0 || q->y0 != y0 || q->x1 != x1 ||
		q->y1 != y1 || q->mask != mask || memcmp(&q->target, target, sizeof(*target)) != 0 ||
		q->sse_control != (_mm_getcsr() & ~0x3fu) || q->x87_control != port_raster_x87_control() ||
		q->fog_word != port_pixel_fog_word() || !port_raster_state_same(&q->pixel, pixel))
		return 0;
	port_raster_holes_of(&holes);
	if (holes.on != q->holes.on || (holes.on && memcmp(holes.rows, q->holes.rows, sizeof(holes.rows)) != 0))
		return 0;
	if (pixel->texture_modes[1] == 6 || pixel->texture_modes[2] == 6 || pixel->texture_modes[3] == 6)
	{
		port_pixel_push_words(push);
		if (memcmp(push, q->push, sizeof(push)) != 0)
			return 0;
	}
	if (q->count + count > q->room)
	{
		/* (twice the room: a draw's list has 64 triangles' at first) */
		unsigned room = q->room * 2;
		struct port_triangle *list;
		if (port_raster_lists_room + q->room > PORT_RASTER_LISTS_MOST)
			return 0;
		list = realloc(q->triangles, (size_t)room * sizeof(*list));
		if (!list)
			return 0;
		port_raster_lists_room += room - q->room;
		if (port_raster_lists_longest < port_raster_lists_room)
			port_raster_lists_longest = port_raster_lists_room;
		q->triangles = list;
		q->room = room;
	}
	memcpy(q->triangles + q->count, triangles, count * sizeof(*triangles));
	q->count += count;
	port_raster_joined++;
	return 1;
}

/* the draw into the queue; 0 when it cannot be (no thread, no memory for
   its triangles): then it is drawn at once */
/* the draw's triangles copied into its slot, as a call of this file's own,
   so a sampled run shows the copy under its name and not as one of the C
   library's. The copy's cost is the slot's lines coming to this thread:
   words moved by the processor's own string move, or stored past the
   caches (port_raster_stream_read) */
static int port_raster_stream_value = -1;

/* the copy with streaming stores (HALO2_PORT_RASTER_STREAM, on unless 0,
   which is the string move alone). The slot's list is read by the drawing
   threads and never by this thread again, so its lines need not come into
   this thread's cache before they are written: a third less time than the
   string move takes, and the drawing threads read the list as fast */
static __attribute__((noinline)) int port_raster_stream_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_STREAM");
	port_raster_stream_value = !(asked && !strcmp(asked, "0"));
	return port_raster_stream_value;
}

static __attribute__((noinline)) void port_raster_list_copy(struct port_triangle *to, struct port_triangle const *from,
	unsigned count)
{
	typedef char port_triangle_in_words[sizeof(struct port_triangle) % 4 == 0 ? 1 : -1];
	size_t words = (size_t)count * (sizeof(*from) / 4);
	(void)sizeof(port_triangle_in_words);
	if (port_raster_stream_value < 0 ? port_raster_stream_read() : port_raster_stream_value)
	{
		/* the words up to the first 16-byte boundary of the slot's list
		   one at a time, then 16 bytes a store past the caches, then the
		   rest: the same bits (moves of whole words, no arithmetic); the
		   fence makes the streamed stores seen before the slot is
		   published (port_raster_slot_filled) */
		unsigned *t = (unsigned *)to;
		unsigned const *f = (unsigned const *)from;
		while (words && ((size_t)t & 15))
		{
			*t++ = *f++;
			words--;
		}
		while (words >= 4)
		{
			_mm_stream_si128((__m128i *)t, _mm_loadu_si128((__m128i const *)f));
			t += 4;
			f += 4;
			words -= 4;
		}
		while (words)
		{
			*t++ = *f++;
			words--;
		}
		_mm_sfence();
		return;
	}
#if defined(__i386__) || defined(__x86_64__)
	__asm__ __volatile__("rep movsl" : "+D"(to), "+S"(from), "+c"(words) : : "memory");
#else
	memcpy(to, from, words * 4);
#endif
}

/* The queue's slot does not take the caller's list in place of a copy of
   it. The trade would spare the copy, but port_assemble would then write
   into a list the drawing threads read last instead of one this thread's
   cache holds, which costs it as much as the copy did, and the lists would
   go round and each grow to the longest draw it meets. What would take the
   cost away is a draw that does not write its triangles at all (the queue
   keeping the vertices and their order). */
/* the lists' memory, in triangles over every slot. A slot keeps its list
   from draw to draw, so without a bound each would grow to the longest it
   ever held, hundreds of millions of bytes together, in a program with
   32-bit addresses. Past KEPT a slot whose list is over four times what its
   next draw needs gives the rest back. Past MOST, which only draws of
   thousands of triangles one after the other reach, the queue is drawn to
   its end and every other slot's list is given back before a list grows */

static __attribute__((noinline)) void port_raster_lists_empty(struct port_raster_queued const *but)
{
	unsigned i;
	port_raster_drain();
	port_raster_lists_emptied++;
	for (i = 0; i < PORT_RASTER_QUEUE_DRAWS; i++)
		if (&port_raster_queue[i] != but && port_raster_queue[i].triangles)
		{
			free(port_raster_queue[i].triangles);
			port_raster_queue[i].triangles = NULL;
			port_raster_lists_room -= port_raster_queue[i].room;
			port_raster_queue[i].room = 0;
		}
}

static int port_raster_enqueue(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state const *pixel)
{
	struct port_raster_queued *q;
	/* a small draw joins the one before it, or waits for the next */
	int joins = count <= PORT_RASTER_JOIN_COUNT && pixel && !port_raster_reads_own && !port_raster_queue_check &&
		!port_visibility_serial() && (port_raster_join_value < 0 ? port_raster_join_read() : port_raster_join_value);
	if (port_raster_held && joins && !port_raster_moved &&
		port_raster_join(target, triangles, count, x0, y0, x1, y1, mask, pixel))
		return 1;
	q = port_raster_slot();
	if (!q)
		return 0;
	/* (the slot is this thread's until it is filled) */
	if (q->room < count || (q->room / 4 > count && q->room > 64 && port_raster_lists_room > PORT_RASTER_LISTS_KEPT))
	{
		unsigned room = 64;
		while (room < count)
			room *= 2;
		if (room > q->room && port_raster_lists_room - q->room + room > PORT_RASTER_LISTS_MOST)
			port_raster_lists_empty(q);
		/* (the old list's triangles are drawn: nothing of it is kept) */
		free(q->triangles);
		port_raster_lists_room -= q->room;
		q->room = 0;
		q->triangles = malloc((size_t)room * sizeof(*q->triangles));
		if (!q->triangles)
			return 0;
		q->room = room;
		port_raster_lists_room += room;
		if (port_raster_lists_longest < port_raster_lists_room)
			port_raster_lists_longest = port_raster_lists_room;
	}
	port_raster_list_copy(q->triangles, triangles, count);
	q->target = *target;
	q->count = count;
	q->x0 = x0;
	q->y0 = y0;
	q->x1 = x1;
	q->y1 = y1;
	q->mask = mask;
	q->clear = 0;
	q->visibility = 0;
	q->pixel_on = pixel != NULL;
	if (pixel)
	{
		port_raster_state_keep(&q->pixel, pixel);
		if (port_raster_queue_check)
		{
			unsigned stage;
			for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
				q->hashes[stage] = port_raster_stage_hash(pixel, stage, 1);
		}
	}
	fegetenv(&q->environment);
	q->x87_control = port_raster_x87_control();
	/* (without the marks of what the device's thread has rounded) */
	q->sse_control = _mm_getcsr() & ~0x3fu;
	q->fog_word = port_pixel_fog_word();
	if (pixel && (pixel->texture_modes[1] == 6 || pixel->texture_modes[2] == 6 || pixel->texture_modes[3] == 6))
		port_pixel_push_words(q->push);
	port_raster_holes_of(&q->holes);
	/* a visibility test's draw, its count to come */
	if (port_raster_visibility_on && pixel)
	{
		unsigned long serial = port_visibility_serial();
		if (serial)
		{
			struct port_raster_visibility *v =
				&port_raster_visibility_outs[port_raster_visibility_asked % PORT_RASTER_VISIBILITY_OUT];
			v->serial = serial;
			v->number = port_raster_queued_count;
			v->pixels = 0;
			__atomic_store_n(&v->done, 0, __ATOMIC_RELEASE);
			q->visibility = serial;
			port_raster_visibility_asked++;
			port_raster_visibility_last = 1;
		}
	}
	if (joins)
		port_raster_held = 1;
	else
		port_raster_slot_filled();
	return 1;
}

/* the last queued draw of the test with this serial (0: of any test)
   drawn, so port_raster_visibility_read has its counts */
void port_raster_visibility_wait(unsigned long serial)
{
	unsigned long n = port_raster_visibility_asked;
	while (n != port_raster_visibility_given)
	{
		struct port_raster_visibility const *v = &port_raster_visibility_outs[--n % PORT_RASTER_VISIBILITY_OUT];
		if (serial && v->serial != serial)
			continue;
		if (!__atomic_load_n(&v->done, __ATOMIC_ACQUIRE))
		{
			port_raster_visibility_waited++;
			port_raster_drain_until(v->number + 1, 0);
		}
		return;
	}
}

/* ---- a clear in the queue's order, and a wait for some memory alone ----

   A clear done by the device itself has to wait for every queued draw
   first, and the queue runs empty behind it. port_raster_clear puts the
   clear in the queue instead, between the draws queued before it and after
   it: each band sets its own rows of the rectangle, in its order with the
   draws (a row's pixels are drawn and cleared by the row's band alone, so
   every pixel sees the draws and clears in their order, and gets the words
   the device's own clear gives: the masked bytes from the colour, the
   others kept). It waits, as a draw does, for earlier draws that read the
   memory it writes or write it laid out another way (another start or
   pitch); a later draw that reads the memory waits for it. It answers 1
   when the clear is queued (the device has then nothing to wait for and
   nothing to set), 0 when it is not (the queue off or not begun, the
   census or a visibility test on, an empty rectangle, or
   HALO2_PORT_RASTER_CLEAR=0): the device then waits and clears itself.

   port_raster_wait_memory is the wait for the queued draws and clears
   that read or write some memory alone (a resource's, at a busy test of
   that resource): it returns when the last of them is drawn, and at once
   when there is none, where port_raster_finish waits for every queued
   draw. The game asks whether a resource is busy before it frees or
   writes that resource's memory, a few hundred times a frame in a level;
   what the answer lets it do touches no other queued draw's memory.

   Both are for the device to call; until it does, nothing here runs. */

static int port_raster_clear_mode(void)
{
	static int mode = -1;
	if (mode < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_CLEAR");
		mode = !(asked && !strcmp(asked, "0"));
	}
	return mode;
}

int port_raster_clear(struct port_target const *target, DWORD x, DWORD y, DWORD width, DWORD height, DWORD mask,
	D3DCOLOR color)
{
	struct port_raster_queued *q;
	if (!target || !target->bits || !width || !height || x + width > target->width || y + height > target->height ||
		!port_raster_clear_mode() || !port_raster_queue_on() || port_census_on() || port_close_map ||
		port_visibility_serial())
		return 0;
	q = port_raster_slot();
	if (!q)
		return 0;
	q->target = *target;
	q->count = 0;
	q->x0 = x;
	q->y0 = y;
	q->x1 = x + width;
	q->y1 = y + height;
	q->mask = mask;
	q->pixel_on = 0;
	q->visibility = 0;
	q->clear = 1;
	port_raster_epoch_own();
	port_pixel_kept_written(target->bits, (size_t)target->pitch * target->height);
	q->clear_color = color;
	fegetenv(&q->environment);
	q->sse_control = _mm_getcsr();
	q->fog_word = 0;
	port_raster_queue_clears++;
	port_raster_slot_filled();
	return 1;
}

/* The present in the queue's order: port_raster_copy queues a copy of a
   target's pixels (the back buffer's, for the window or a frame file)
   between the draws queued before and after it. Each band copies its own
   rows when its turn comes, so the copy holds every pixel as the draws
   and clears queued before the call left it and none of those queued
   after, which is the frame a full wait at the present would have read
   from the memory; and the device's thread goes on to the next frame
   meanwhile. OUT takes the target's height rows of width times four
   bytes; the caller leaves it alone until the copy is whole
   (port_raster_copy_wait with the ticket the call gave, which returns
   when the copy's last band is done: by then the frame before is whole
   too). 1 when the copy is queued, 0 when it is not (as port_raster_clear;
   the caller then waits and reads the memory itself). */
int port_raster_copy(struct port_target const *target, void *out, unsigned long *ticket)
{
	struct port_raster_queued *q;
	if (!target || !target->bits || !out || !ticket || !target->width || !target->height || !port_raster_clear_mode() ||
		!port_raster_queue_on() || port_census_on() || port_close_map || port_visibility_serial())
		return 0;
	q = port_raster_slot();
	if (!q)
		return 0;
	q->target = *target;
	q->count = 0;
	q->x0 = 0;
	q->y0 = 0;
	q->x1 = target->width;
	q->y1 = target->height;
	q->mask = 0;
	q->pixel_on = 0;
	q->visibility = 0;
	q->clear = 2;
	q->clear_color = 0;
	q->copy_out = (BYTE *)out;
	fegetenv(&q->environment);
	q->sse_control = _mm_getcsr();
	q->fog_word = 0;
	/* the copy's number in the queue, plus one: drawn that far, it is whole */
	*ticket = port_raster_queued_count + 1;
	port_raster_queue_copies++;
	/* a frame's end, waited for or not */
	port_pixel_kept_moved();
	port_pixel_kept_tidy(port_raster_queued_count, __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE));
	port_raster_slot_filled();
	return 1;
}

void port_raster_copy_wait(unsigned long ticket)
{
	port_raster_drain_until(ticket, 0);
}

/* ---- a swizzled target's rows in the queue's order ----

   The software path draws and clears a swizzled target in a copy of its
   pixels in rows, made before the draw and put back after it
   (graphics_target.c's port_swizzled_open and port_swizzled_close). Done
   by the device itself, each of the two waits for every queued draw, and a
   level's frame has several.

   port_raster_swizzled_open queues the copy into rows and gives the
   target to draw on (ROWS: the swizzled one with its bits the copy's);
   port_raster_swizzled_close queues the copy back. Each band copies its
   own rows' pixels when its turn comes, between the draws queued before
   and after, so every pixel is read after the draws that wrote it and
   written before those that come after, as with the two waits; and a band
   that copies out what it put back itself waits for no other
   (port_pipe_banded). A later draw that reads the target as a texture
   waits for the copy back, as for any draw it meets. Both answer 1 when
   the copy is queued, 0 when it is not (as port_raster_clear: the device
   then waits and copies itself, from ROWS' bits after an open that was
   queued). The rows stay this file's: one memory for each size met, used
   again for the next draw of that size without a wait, since each band
   uses it in the queue's order. HALO2_PORT_RASTER_CLEAR=0 turns both off
   with the clears. */
#define PORT_RASTER_SWIZZLED_SIZES 8
static struct port_raster_swizzled
{
	DWORD width, height;
	BYTE *rows;
} port_raster_swizzled_sizes[PORT_RASTER_SWIZZLED_SIZES];

static int port_raster_swizzled_queue(struct port_target const *swizzled, BYTE *rows, int back)
{
	struct port_raster_queued *q;
	if (!port_raster_clear_mode() || !port_raster_queue_on() || port_census_on() || port_close_map ||
		port_visibility_serial())
		return 0;
	q = port_raster_slot();
	if (!q)
		return 0;
	q->target = *swizzled;
	q->count = 0;
	q->x0 = 0;
	q->y0 = 0;
	q->x1 = swizzled->width;
	q->y1 = swizzled->height;
	q->mask = 0;
	q->pixel_on = 0;
	q->visibility = 0;
	q->clear = back ? 4 : 3;
	if (back)
	{
		port_raster_epoch_own();
		port_pixel_kept_written(swizzled->bits, (size_t)swizzled->pitch * swizzled->height);
	}
	q->clear_color = 0;
	q->copy_out = rows;
	fegetenv(&q->environment);
	q->sse_control = _mm_getcsr();
	q->fog_word = 0;
	port_raster_slot_filled();
	return 1;
}

int port_raster_swizzled_open(struct port_target const *swizzled, struct port_target *rows)
{
	struct port_raster_swizzled *size = port_raster_swizzled_sizes;
	unsigned i;
	if (!swizzled || !swizzled->bits || !swizzled->swizzled || !swizzled->width || !swizzled->height ||
		swizzled->pitch != swizzled->width * 4)
		return 0;
	for (i = 0; i < PORT_RASTER_SWIZZLED_SIZES && size->rows && (size->width != swizzled->width ||
		size->height != swizzled->height); i++)
		size++;
	if (i == PORT_RASTER_SWIZZLED_SIZES)
		return 0;   /* (more sizes than the game has: the device's own way) */
	if (!size->rows)
	{
		size->rows = malloc((size_t)swizzled->pitch * swizzled->height);
		if (!size->rows)
			return 0;
		size->width = swizzled->width;
		size->height = swizzled->height;
	}
	if (!port_raster_swizzled_queue(swizzled, size->rows, 0))
		return 0;
	port_raster_queue_swizzled++;
	*rows = *swizzled;
	rows->bits = size->rows;
	return 1;
}

int port_raster_swizzled_close(struct port_target const *swizzled, struct port_target const *rows)
{
	unsigned i;
	for (i = 0; i < PORT_RASTER_SWIZZLED_SIZES; i++)
		if (port_raster_swizzled_sizes[i].rows && port_raster_swizzled_sizes[i].rows == rows->bits)
			return port_raster_swizzled_queue(swizzled, rows->bits, 1);
	return 0;
}

/* 1 when a queued draw (or clear) reads or writes memory from FROM up to
   TO: its target's rows, its depth buffer's, a stage's texture or palette */
static int port_raster_queued_touches(struct port_raster_queued const *q, BYTE const *from, BYTE const *to)
{
	BYTE const *t = q->target.bits;
	unsigned stage;
	if (t && from < t + (size_t)q->target.pitch * q->target.height && t < to)
		return 1;
	if (!q->pixel_on)
		return 0;
	t = q->pixel.depth_bits;
	if (t && from < t + (size_t)q->pixel.depth_pitch * q->pixel.depth_height && t < to)
		return 1;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *sampler = &q->pixel.samplers[stage];
		if (!sampler->on || !sampler->bits)
			continue;
		if (from < sampler->bits + port_raster_stage_bytes(sampler) && sampler->bits < to)
			return 1;
		if (sampler->palette && from < (BYTE const *)(sampler->palette + 256) && (BYTE const *)sampler->palette < to)
			return 1;
	}
	return 0;
}

void port_raster_wait_memory(void const *bits, size_t bytes)
{
	BYTE const *from = (BYTE const *)bits, *to = from + bytes;
	unsigned long n, last = 0, queued;
	int found = 0;
	/* a wait as any other: from the first one on, draws may be queued */
	if (!port_raster_queue_mode)
		port_raster_queue_on();
	if (port_raster_queue_mode == 2)
		port_raster_queue_mode = 3;
	if (!bits || !bytes)
	{
		port_raster_drain();
		port_pixel_kept_moved();
		port_pixel_kept_tidy(port_raster_queued_count, port_raster_queued_count);
		return;
	}
	if (!port_raster_queue_thread_made)
	{
		port_pixel_kept_changes(bits, bytes);
		return;
	}
	port_raster_queue_memory_asked++;
	/* (the draw held, when it touches the memory; it is held on
	   otherwise) */
	if (port_raster_held && port_raster_queued_touches(&port_raster_queue[port_raster_queued_count % PORT_RASTER_QUEUE_DRAWS],
		from, to))
		port_raster_held_out();
	/* the queued draws not drawn yet, each slot as the device's thread
	   (this one) left it */
	n = __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE);   /* (without the lock) */
	queued = port_raster_queued_count;
	for (; n != queued; n++)
		if (port_raster_queued_touches(&port_raster_queue[n % PORT_RASTER_QUEUE_DRAWS], from, to))
		{
			last = n;
			found = 1;
		}
	if (!found)
		port_raster_queue_memory_left += queued - __atomic_load_n(&port_raster_drawn_count, __ATOMIC_RELAXED);
	else
	{
		port_raster_queue_memory_left += queued - (last + 1);
		port_raster_drain_until(last + 1, 0);
	}
	/* after the wait: a draw still reading the memory could find a kept
	   level right once more, and the game writes it next */
	port_pixel_kept_changes(bits, bytes);
}

/* the check of a test's draw just queued: every queued draw drawn, then
   the draw again at once, which writes nothing, for its count */
static void port_raster_visibility_compare(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, struct port_pixel_state *pixel)
{
	struct port_raster_visibility const *v =
		&port_raster_visibility_outs[(port_raster_visibility_asked - 1) % PORT_RASTER_VISIBILITY_OUT];
	unsigned long now;
	struct port_raster_holes holes;
	port_raster_drain();
	port_raster_holes_of(&holes);
	port_raster_holes_held = port_raster_holes_rows(&holes);
	now = port_raster_now(target, triangles, count, x0, y0, x1, y1, 0, pixel);
	port_raster_holes_held = NULL;
	port_raster_visibility_checked++;
	if (!v->done || v->pixels != now)
	{
		if (++port_raster_visibility_different <= 20)
			fprintf(stderr, "raster visibility check: test %lu: %lu pixels counted in the queue, %lu at once\n",
				v->serial, v->pixels, now);
	}
}

/* a draw that reads the memory it writes. The bands of one draw go on at
   the same time, so a pixel that read its own target at other rows would
   find old or new pixels as the threads happened to run, and even one
   thread would find those it had just drawn. So such a stage reads a copy
   of its memory taken before the draw, as the drawing backend does
   (graphics_vulkan.c). A stage each of whose pixels reads its own texel
   alone (port_raster_own_texel: the game's copy of the whole screen onto
   itself, once a frame) needs none. The copies are this thread's: a copy is
   written once every draw before is drawn, so none still reads it. Answers
   the state to draw with: PIXEL itself, or OWN, its copy with the stages
   turned to the copies. Without memory for a copy the draw reads its
   target as it stands */
static BYTE *port_raster_own_copy[PORT_TEXTURE_STAGES];
static size_t port_raster_own_room[PORT_TEXTURE_STAGES];

static int port_raster_stage_meets(struct port_sampler const *s, size_t bytes, BYTE const *from, size_t length)
{
	return from && s->bits < from + length && s->bits + bytes > from;
}

static struct port_pixel_state *port_raster_own_read(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD mask, struct port_pixel_state *pixel, struct port_pixel_state *own)
{
	struct port_pixel_state *with = pixel;
	unsigned stage;
	port_raster_reads_own = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		size_t bytes, off;
		if (!s->on || !s->bits)
			continue;
		bytes = port_raster_stage_bytes(s);
		/* (such a draw is not joined to another) */
		port_raster_reads_own |= port_raster_stage_meets(s, bytes, target->bits, (size_t)target->height * target->pitch) ||
			port_raster_stage_meets(s, bytes, pixel->depth_bits, (size_t)pixel->depth_height * pixel->depth_pitch);
		if (!(mask && port_raster_stage_meets(s, bytes, target->bits, (size_t)target->height * target->pitch) &&
				!port_raster_own_texel(target, pixel, stage, triangles, count)) &&
			!(((pixel->depth && pixel->writes_depth) || pixel->stencil) &&
				port_raster_stage_meets(s, bytes, pixel->depth_bits, (size_t)pixel->depth_height * pixel->depth_pitch)))
			continue;
		if (with == pixel)
			port_raster_drain();
		/* (at the same place within a page, so no address differs in the
		   bits a read's speed or an alignment test looks at) */
		off = (size_t)s->bits & 4095;
		if (port_raster_own_room[stage] < bytes + 8192)
		{
			free(port_raster_own_copy[stage]);
			port_raster_own_copy[stage] = malloc(bytes + 8192);
			port_raster_own_room[stage] = port_raster_own_copy[stage] ? bytes + 8192 : 0;
			if (!port_raster_own_copy[stage])
				continue;
		}
		if (with == pixel)
		{
			*own = *pixel;
			with = own;
		}
		{
			BYTE *to = (BYTE *)(((size_t)port_raster_own_copy[stage] + 4095) & ~(size_t)4095) + off;
			/* no level of the copy is kept worked out: the next draw's copy
			   lies at the same place */
			port_pixel_kept_written(to, bytes);
			memcpy(to, s->bits, bytes);
			own->samplers[stage].bits = to;
		}
		port_raster_own_copies++;
	}
	return with;
}

unsigned long port_raster(struct port_target const *target, struct port_triangle const *triangles, unsigned count,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	static unsigned since;   /* the draws since the kept levels were last tidied here */
	struct port_pixel_state own;
	port_raster_epoch_own();
	/* (a run that shows its frames nowhere copies none, and may never wait
	   for every draw) */
	if ((++since & 1023) == 0 && !port_raster_held)
		port_pixel_kept_tidy(port_raster_queued_count, __atomic_load_n(&port_raster_drawn_count, __ATOMIC_ACQUIRE));
	/* a draw that changes nothing (port_raster_draw's first test) is not
	   queued and waits for nothing */
	if ((!mask && !pixel && !port_visibility_serial()) || x0 >= x1 || y0 >= y1)
		return 0;
	if (pixel)
		pixel = port_raster_own_read(target, triangles, count, mask, pixel, &own);
	port_pixel_kept_written(target->bits, (size_t)target->pitch * target->height);
	if (pixel)
		port_pixel_kept_written(pixel->depth_bits, (size_t)pixel->depth_pitch * pixel->depth_height);
	/* (a visibility test's draw too, where the device takes its count
	   later and the counts not given back leave room) */
	if (port_raster_queue_on() && !port_census_on() && !port_close_map && (!port_visibility_serial() ||
		(port_raster_visibility_on && pixel &&
		port_raster_visibility_asked - port_raster_visibility_given < PORT_RASTER_VISIBILITY_OUT)) &&
		port_raster_enqueue(target, triangles, count, x0, y0, x1, y1, mask, pixel))
	{
		if (port_raster_visibility_last && port_raster_visibility_mode == 2 && !mask && !pixel->writes_depth &&
			!pixel->stencil)
			port_raster_visibility_compare(target, triangles, count, x0, y0, x1, y1, pixel);
		return 0;
	}
	port_raster_drain();
	{
		/* the draw's stipple pattern (a draw from inside a draw puts back
		   the outer one's) */
		DWORD const *outer = port_raster_holes_held;
		struct port_raster_holes holes;
		unsigned long written;
		port_raster_holes_of(&holes);
		port_raster_holes_held = port_raster_holes_rows(&holes);
		written = port_raster_now(target, triangles, count, x0, y0, x1, y1, mask, pixel);
		port_raster_holes_held = outer;
		return written;
	}
}

/* for the test (faults_test.cpp): the draws' numbers start at NUMBER
   (before the first draw alone: the queue's thread keeps the next one
   while it sleeps); and the bytes of triangles the queue's places have
   room for, now and at most */
void port_raster_number_from(unsigned long number)
{
	if (port_raster_queue_thread_made)
		return;
	port_raster_queued_count = port_raster_drawn_count = number;
	port_pipe_dispatched = port_pipe_claimed = number;
	port_raster_notes_at = number;
}

void port_raster_lists_bytes(unsigned long bytes[2])
{
	bytes[0] = port_raster_lists_room * sizeof(struct port_triangle);
	bytes[1] = port_raster_lists_longest * sizeof(struct port_triangle);
}

/* the band walk's rows in each form */
#define PORT_WIDE_LANES 4
#include "graphics_raster.c"
#undef PORT_WIDE_LANES
#if PORT_WIDE_EIGHT
#pragma clang attribute push(__attribute__((target("avx2,popcnt"))), apply_to = function)
#define PORT_WIDE_LANES 8
#include "graphics_raster.c"
#undef PORT_WIDE_LANES
#pragma clang attribute pop
#define PORT_WIDE_STEPS
#include "graphics_pixel.c"
#pragma clang attribute push(__attribute__((target("sse4.1"))), apply_to = function)
#define PORT_WIDE_LANES 8
#define PORT_WIDE_HALVES
#include "graphics_raster.c"
#undef PORT_WIDE_HALVES
#undef PORT_WIDE_LANES
#pragma clang attribute pop
#endif

#else

/* ---- the part written once for every form ----

   This file includes itself at its end, with PORT_WIDE_LANES 4 (any x86
   processor), 8 (one with AVX2, compiled for it) and 8 with
   PORT_WIDE_HALVES (one with SSE4.1: graphics_pixel.c, "eight lanes by
   halves"): the band walk's rows that many columns at a time (the part
   headed "the band walk four or eight columns at a time" above says what
   each lane does). */

#ifdef PORT_WIDE_HALVES
#define PORT_W(name) port_wideh_##name
#define PORT_M(name) port_halves_##name
#elif PORT_WIDE_LANES == 8
#define PORT_W(name) port_wide8_##name
#define PORT_M(name) _mm256_##name
#endif
#if PORT_WIDE_LANES == 8
#define PORT_W_ALL 255
#define port_w_splat(x) ((PORT_W(vec))PORT_M(set1_ps)(x))
#define port_w_splati(x) ((PORT_W(ivec))PORT_M(set1_epi32)((int)(x)))
#define port_w_whole(v) ((PORT_W(ivec))PORT_M(cvttps_epi32)((__m256)(v)))
#define port_w_nearest(v) ((PORT_W(ivec))PORT_M(cvtps_epi32)((__m256)(v)))
#define port_w_float(v) ((PORT_W(vec))PORT_M(cvtepi32_ps)((__m256i)(v)))
#define port_w_bits(v) PORT_M(movemask_ps)((__m256)(v))
#define port_w_least(a, b) ((PORT_W(vec))PORT_M(min_ps)((__m256)(a), (__m256)(b)))
#define port_w_most(a, b) ((PORT_W(vec))PORT_M(max_ps)((__m256)(a), (__m256)(b)))
#define port_w_down(v, n) ((PORT_W(ivec))PORT_M(srli_epi32)((__m256i)(v), (n)))
#define port_w_up(v, n) ((PORT_W(ivec))PORT_M(slli_epi32)((__m256i)(v), (n)))
#define port_w_load(p) ((PORT_W(ivec))PORT_M(loadu_si256)((__m256i const *)(void const *)(p)))
#define port_w_store(p, v) PORT_M(storeu_si256)((__m256i *)(void *)(p), (__m256i)(v))
#define port_w_select(take, a, b) ((PORT_W(vec))PORT_M(blendv_ps)((__m256)(b), (__m256)(a), (__m256)(take)))
#else
#define PORT_W(name) port_wide4_##name
#define PORT_W_ALL 15
#define port_w_splat(x) ((PORT_W(vec))_mm_set1_ps(x))
#define port_w_splati(x) ((PORT_W(ivec))_mm_set1_epi32((int)(x)))
#define port_w_whole(v) ((PORT_W(ivec))_mm_cvttps_epi32((__m128)(v)))
#define port_w_nearest(v) ((PORT_W(ivec))_mm_cvtps_epi32((__m128)(v)))
#define port_w_float(v) ((PORT_W(vec))_mm_cvtepi32_ps((__m128i)(v)))
#define port_w_bits(v) _mm_movemask_ps((__m128)(v))
#define port_w_least(a, b) ((PORT_W(vec))_mm_min_ps((__m128)(a), (__m128)(b)))
#define port_w_most(a, b) ((PORT_W(vec))_mm_max_ps((__m128)(a), (__m128)(b)))
#define port_w_down(v, n) ((PORT_W(ivec))_mm_srli_epi32((__m128i)(v), (n)))
#define port_w_up(v, n) ((PORT_W(ivec))_mm_slli_epi32((__m128i)(v), (n)))
#define port_w_load(p) ((PORT_W(ivec))_mm_loadu_si128((__m128i const *)(void const *)(p)))
#define port_w_store(p, v) _mm_storeu_si128((__m128i *)(void *)(p), (__m128i)(v))
#define port_w_select(take, a, b) ((PORT_W(vec))(((take) & (PORT_W(ivec))(a)) | (~(take) & (PORT_W(ivec))(b))))
#endif
#define PORT_W_INLINE static inline __attribute__((always_inline))

typedef float PORT_W(vec) __attribute__((vector_size(4 * PORT_WIDE_LANES)));
typedef int PORT_W(ivec) __attribute__((vector_size(4 * PORT_WIDE_LANES)));
typedef unsigned PORT_W(uvec) __attribute__((vector_size(4 * PORT_WIDE_LANES)));
#define wide_vec PORT_W(vec)
#define wide_ivec PORT_W(ivec)

/* pixels waiting to be finished: up to a span, and room for one more
   group's lanes behind it */
/* the lanes' numbers */
PORT_W_INLINE wide_ivec PORT_W(count)(void)
{
#if PORT_WIDE_LANES == 8
	return (wide_ivec){ 0, 1, 2, 3, 4, 5, 6, 7 };
#else
	return (wide_ivec){ 0, 1, 2, 3 };
#endif
}

struct __attribute__((aligned(32))) PORT_W(waiting)
{
	int column[2 * PORT_WIDE_LANES], row[2 * PORT_WIDE_LANES], depth[2 * PORT_WIDE_LANES];
	float edge[3][2 * PORT_WIDE_LANES];
};

/* below 0 gives 0, else above 1 gives 1, else the value (not a number: as
   it is), as port_clamp */
PORT_W_INLINE wide_vec PORT_W(clamp)(wide_vec v)
{
	return port_w_most(port_w_splat(0.0f), port_w_least(port_w_splat(1.0f), v));
}

/* the lanes of whole numbers A a compare function keeps against B: its
   answers above, equal and below as port_raster_compare_bits gives them */
PORT_W_INLINE wide_ivec PORT_W(compares)(unsigned bits, wide_ivec a, wide_ivec b)
{
	wide_ivec kept = { 0 };
	if (bits & 1)
		kept |= a > b;
	if (bits & 2)
		kept |= a == b;
	if (bits & 4)
		kept |= a < b;
	return kept;
}

/* the depth words WORDS after a stencil operation, a word a lane
   (port_pixel_stencil_word's steps) */
PORT_W_INLINE wide_ivec PORT_W(stencil)(struct port_pixel_state const *pixel, DWORD operation, wide_ivec words)
{
	wide_ivec old = words & 0xff, value, one = port_w_splati(1), mask = port_w_splati(pixel->stencil_write_mask);
	switch (operation)
	{
	case D3DSTENCILOP_REPLACE: value = port_w_splati(pixel->stencil_reference); break;
	case 0: value = old ^ old; break;
	case 0x1e02: value = old + (one & (old < 255)); break;
	case 0x1e03: value = old - (one & (old > 0)); break;
	case 0x150a: value = ~old; break;
	case 0x8507: value = old + one; break;
	case 0x8508: value = old - one; break;
	default: return words;
	}
	return (words & ~mask) | (value & mask);
}

/* a blend factor's PART, a pixel a lane (graphics_pixel.c's
   port_plan_factor, a part a vector) */
PORT_W_INLINE wide_vec PORT_W(factor)(DWORD factor, wide_vec const s[4], wide_vec const d[4], float const k[4], int part)
{
	wide_vec one = port_w_splat(1.0f);
	switch (factor)
	{
	case 0: return port_w_splat(0.0f);
	case 0x300: return s[part];
	case 0x301: return one - s[part];
	case 0x302: return s[3];
	case 0x303: return one - s[3];
	case 0x304: return d[3];
	case 0x305: return one - d[3];
	case 0x306: return d[part];
	case 0x307: return one - d[part];
	case 0x308:
		if (part == 3)
			return one;
		else
		{
			wide_vec rest = one - d[3];
			return port_w_select(s[3] < rest, s[3], rest);
		}
	case 0x8001: return port_w_splat(k[part]);
	case 0x8002: return port_w_splat(1.0f - k[part]);
	case 0x8003: return port_w_splat(k[3]);
	case 0x8004: return port_w_splat(1.0f - k[3]);
	default: return one;
	}
}

/* a target word's byte (0 to 255, a lane each) over 255, as the pixel
   stage's table gives it (port_wide_part there, checked at the start for
   every byte before port_pixel_plan_wide allows a draw) */
PORT_W_INLINE wide_vec PORT_W(byte)(wide_ivec bytes)
{
	wide_vec n = port_w_float(bytes);
	return n * port_w_splat(1.0f / 256.0f + 1.0f / 65536.0f) +
		n * port_w_splat((float)(1.0 / 255.0 - (1.0 / 256.0 + 1.0 / 65536.0)));
}

/* a span's pixels to their colours, then finished (port_raster_pixel_out's
   steps, a part a vector); the pixels written. ADJACENT: a whole span,
   its columns side by side in one row */
PORT_W_INLINE void PORT_W(inputs_of)(struct port_raster_wide const *w, struct PORT_W(waiting) const *p, wide_vec in[25],
	unsigned skip)
{
	int i, k, c;
	if (w->perspective)
	{
		/* each corner's share: port_raster_band's steps */
		wide_vec share[3], sum;
		for (i = 0; i < 3; i++)
		{
			int corner = w->order[(i + 2) % 3];
			share[corner] = *(wide_vec const *)p->edge[i] * port_w_splat(w->over_area) * port_w_splat(w->over_w[corner]);
		}
		sum = share[0] + share[1] + share[2];
		sum = (wide_vec)((wide_ivec)(port_w_splat(1.0f) / sum) & (sum > port_w_splat(0.0f)));
		for (i = 0; i < 3; i++)
			share[i] *= sum;
#define PORT_W_SHARED(a, b, c) (port_w_splat(a) * share[0] + port_w_splat(b) * share[1] + port_w_splat(c) * share[2])
		if (w->reads & PORT_RASTER_WIDE_V0)
			for (c = 0; c < 4; c++)
				in[c] = PORT_W_SHARED(w->triangle->color[0][c], w->triangle->color[1][c], w->triangle->color[2][c]);
		for (k = 0; k < w->group_count; k++)
		{
			int group = w->groups[k];
			float const *corner[3];
			if ((!group && !(w->reads & PORT_RASTER_WIDE_V1)) || (skip >> group & 1))
				continue;
			for (i = 0; i < 3; i++)
				corner[i] = port_part(w->triangle, i, 4 * group);
			for (c = 0; c < 4; c++)
			{
				if (c == 2 && group && !(w->reads & (PORT_RASTER_WIDE_R << (group - 1))))
					continue;
				in[4 + 4 * group + c] = PORT_W_SHARED(corner[0][c], corner[1][c], corner[2][c]);
			}
		}
		if (w->fog_used)
			in[24] = PORT_W_SHARED(w->triangle->fog[0], w->triangle->fog[1], w->triangle->fog[2]);
#undef PORT_W_SHARED
	}
	else
	{
		wide_vec at = port_w_float(*(wide_ivec const *)p->column) - port_w_splat(w->fx);
		wide_vec down = port_w_float(*(wide_ivec const *)p->row) - port_w_splat(w->fy);
		if (w->reads & PORT_RASTER_WIDE_V0)
			for (c = 0; c < 4; c++)
				in[c] = port_w_splat(w->triangle->color[0][c]) + port_w_splat(w->color_dx[c]) * at +
					port_w_splat(w->color_dy[c]) * down;
		for (k = 0; k < w->group_count; k++)
		{
			int group = w->groups[k];
			float const *corner = port_part(w->triangle, 0, 4 * group);
			if ((!group && !(w->reads & PORT_RASTER_WIDE_V1)) || (skip >> group & 1))
				continue;
			for (c = 0; c < 4; c++)
				in[4 + 4 * group + c] = port_w_splat(corner[c]) + port_w_splat(w->part_dx[4 * group + c]) * at +
					port_w_splat(w->part_dy[4 * group + c]) * down;
		}
		if (w->fog_used)
			in[24] = port_w_splat(w->triangle->fog[0]) + port_w_splat(w->part_dx[PORT_PIXEL_FOG_PART]) * at +
				port_w_splat(w->part_dy[PORT_PIXEL_FOG_PART]) * down;
	}
}

PORT_W_INLINE void PORT_W(inputs)(struct port_raster_wide const *w, struct PORT_W(waiting) const *p, wide_vec in[25])
{
	PORT_W(inputs_of)(w, p, in, w->skip);
}

/* a span's written words again in the row below (a draw whose even rows
   alone are worked out; the target and the depth have an even number of
   rows, so there is one) */
static __attribute__((noinline)) void PORT_W(twice)(struct port_raster_wide const *w, DWORD *const *pixels,
	DWORD *const *depths, int bits, unsigned lanes, int adjacent)
{
	struct port_pixel_state const *pixel = w->pixel;
	size_t down = w->target->pitch, deep = pixel->depth_pitch;
	unsigned lane;
	if (adjacent && bits == PORT_W_ALL)
	{
		if (w->mask)
			port_w_store((DWORD *)((BYTE *)pixels[0] + down), port_w_load(pixels[0]));
		if (pixel->writes_depth || pixel->stencil)
			port_w_store((DWORD *)((BYTE *)depths[0] + deep), port_w_load(depths[0]));
		return;
	}
	for (lane = 0; lane < lanes; lane++)
		if (bits & (1 << lane))
		{
			DWORD *at = adjacent ? pixels[0] + lane : pixels[lane], *word = adjacent ? depths[0] + lane : depths[lane];
			if (w->mask)
				*(DWORD *)((BYTE *)at + down) = *at;
			if (pixel->writes_depth || pixel->stencil)
				*(DWORD *)((BYTE *)word + deep) = *word;
			/* (the column after it, in both rows) */
			if (w->half == 2)
			{
				if (w->mask)
					at[1] = ((DWORD *)((BYTE *)at + down))[1] = *at;
				if (pixel->writes_depth || pixel->stencil)
					word[1] = ((DWORD *)((BYTE *)word + deep))[1] = *word;
			}
		}
}

/* every second word from AT on, and a vector's words each in two columns of
   two rows, DOWN bytes apart (a draw whose even columns and rows alone are
   worked out) */
#if PORT_WIDE_LANES == 8
#define PORT_W_EVENS(a, b) __builtin_shufflevector(a, b, 0, 2, 4, 6, 8, 10, 12, 14)
#define PORT_W_FIRST_PAIRS(v) __builtin_shufflevector(v, v, 0, 0, 1, 1, 2, 2, 3, 3)
#define PORT_W_LAST_PAIRS(v) __builtin_shufflevector(v, v, 4, 4, 5, 5, 6, 6, 7, 7)
#else
#define PORT_W_EVENS(a, b) __builtin_shufflevector(a, b, 0, 2, 4, 6)
#define PORT_W_FIRST_PAIRS(v) __builtin_shufflevector(v, v, 0, 0, 1, 1)
#define PORT_W_LAST_PAIRS(v) __builtin_shufflevector(v, v, 2, 2, 3, 3)
#endif
PORT_W_INLINE wide_ivec PORT_W(evens)(DWORD const *at)
{
	return PORT_W_EVENS(port_w_load(at), port_w_load(at + PORT_WIDE_LANES));
}

PORT_W_INLINE void PORT_W(fours)(DWORD *at, size_t down, wide_ivec v)
{
	wide_ivec first = PORT_W_FIRST_PAIRS(v), last = PORT_W_LAST_PAIRS(v);
	port_w_store(at, first);
	port_w_store(at + PORT_WIDE_LANES, last);
	port_w_store((DWORD *)((BYTE *)at + down), first);
	port_w_store((DWORD *)((BYTE *)at + down) + PORT_WIDE_LANES, last);
}
#undef PORT_W_EVENS
#undef PORT_W_FIRST_PAIRS
#undef PORT_W_LAST_PAIRS

/* a span's pixels from their colours: the alpha test, the blend, the
   depth, the stencil and the bytes; the pixels written. ADJACENT 2: a whole
   span whose columns are two apart */
PORT_W_INLINE unsigned long PORT_W(finish)(struct port_raster_wide const *w, int const *column, int const *row,
	int const *depth, unsigned lanes, int adjacent, wide_vec out[4])
{
	struct port_pixel_state *pixel = w->pixel;
	DWORD *pixels[PORT_WIDE_LANES], *depths[PORT_WIDE_LANES];
	int c, bits = (1 << lanes) - 1, apart = adjacent == 2;
	unsigned lane;
	/* the pixels a texel's alpha of 0 leaves out (graphics_pixel.c's mark) */
	if (__builtin_expect(pixel->kill != 0, 0))
	{
		bits &= ~port_w_bits((wide_ivec)out[3] == port_w_splati(PORT_RASTER_LEFT_OUT));
		if (!bits)
			return 0;
		if (apart && bits != PORT_W_ALL)
			adjacent = apart = 0;
	}
	/* the alpha test (the alpha to the nearest whole 255th: a value that is
	   not a number converts to 0x80000000, above every reference) */
	if (pixel->alpha_test)
	{
		wide_ivec alpha = port_w_nearest(PORT_W(clamp)(out[3]) * port_w_splat(255.0f)), turn = port_w_splati(0x80000000u);
		int kept = port_w_bits(PORT_W(compares)(port_raster_compare_bits(pixel->alpha_function), alpha ^ turn,
			port_w_splati(pixel->alpha_reference) ^ turn));
		pixel->counts->alpha_tested_out += (unsigned long)__builtin_popcount((unsigned)(bits & ~kept));
		bits &= kept;
		if (!bits)
			return 0;
		/* (a pixel of a span two columns apart is missing: each by
		   itself, below) */
		if (apart && bits != PORT_W_ALL)
			adjacent = apart = 0;
	}
	/* where the pixels are */
	if (adjacent)
	{
		pixels[0] = (DWORD *)(w->target->bits + (size_t)row[0] * w->target->pitch) + column[0];
		depths[0] = pixel->depth || pixel->stencil ?
			(DWORD *)(pixel->depth_bits + (size_t)row[0] * pixel->depth_pitch) + column[0] : NULL;
	}
	else
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
		{
			unsigned from = lane < lanes ? lane : 0;
			pixels[lane] = (DWORD *)(w->target->bits + (size_t)row[from] * w->target->pitch) + column[from];
			depths[lane] = pixel->depth || pixel->stencil ?
				(DWORD *)(pixel->depth_bits + (size_t)row[from] * pixel->depth_pitch) + column[from] : NULL;
		}
	if (pixel->blend)
	{
		wide_ivec words;
		wide_vec d[4];
		float constant[4];
		if (apart)
			words = PORT_W(evens)(pixels[0]);
		else if (adjacent)
			words = port_w_load(pixels[0]);
		else
#if PORT_WIDE_LANES == 8
			words = (wide_ivec){ (int)*pixels[0], (int)*pixels[1], (int)*pixels[2], (int)*pixels[3], (int)*pixels[4],
				(int)*pixels[5], (int)*pixels[6], (int)*pixels[7] };
#else
			words = (wide_ivec){ (int)*pixels[0], (int)*pixels[1], (int)*pixels[2], (int)*pixels[3] };
#endif
		d[0] = PORT_W(byte)(port_w_down(words, 16) & 0xff);
		d[1] = PORT_W(byte)(port_w_down(words, 8) & 0xff);
		d[2] = PORT_W(byte)(words & 0xff);
		d[3] = PORT_W(byte)(port_w_down(words, 24));
		if (pixel->operation == 0x8007 || pixel->operation == 0x8008)
			for (c = 0; c < 4; c++)
				out[c] = PORT_W(clamp)(pixel->operation == 0x8007 ? port_w_select(out[c] < d[c], out[c], d[c]) :
					port_w_select(out[c] > d[c], out[c], d[c]));
		else
		{
			wide_vec made[4];
			for (c = 0; c < 4; c++)
				constant[c] = (float)((pixel->blend_color >> (c == 3 ? 24 : 16 - 8 * c)) & 0xff) / 255.0f;
			for (c = 0; c < 4; c++)
			{
				wide_vec s, t;
				/* a part the target does not take is not worked out */
				if (!(w->mask & (c == 3 ? 0xff000000u : 0xff0000u >> (8 * c))))
				{
					made[c] = out[c];
					continue;
				}
				s = out[c] * PORT_W(factor)(pixel->source_factor, out, d, constant, c);
				t = d[c] * PORT_W(factor)(pixel->destination_factor, out, d, constant, c);
				made[c] = PORT_W(clamp)(pixel->operation == 0x800a ? s - t : pixel->operation == 0x800b ? t - s : s + t);
			}
			for (c = 0; c < 4; c++)
				out[c] = made[c];
		}
		pixel->counts->blended += (unsigned long)__builtin_popcount((unsigned)bits);
	}
	if (pixel->depth && pixel->writes_depth)
	{
		if (apart)
			PORT_W(fours)(depths[0], pixel->depth_pitch, (PORT_W(evens)(depths[0]) & 0xff) | port_w_up(*(wide_ivec const *)depth, 8));
		else if (adjacent && bits == PORT_W_ALL)
			port_w_store(depths[0], (port_w_load(depths[0]) & 0xff) | port_w_up(*(wide_ivec const *)depth, 8));
		else
			for (lane = 0; lane < lanes; lane++)
				if (bits & (1 << lane))
				{
					DWORD *word = adjacent ? depths[0] + lane : depths[lane];
					*word = ((DWORD)depth[lane] << 8) | (*word & 0xffu);
				}
	}
	if (pixel->stencil && apart)
		PORT_W(fours)(depths[0], pixel->depth_pitch, PORT_W(stencil)(pixel, pixel->stencil_pass, PORT_W(evens)(depths[0])));
	else if (pixel->stencil && adjacent && bits == PORT_W_ALL)
		port_w_store(depths[0], PORT_W(stencil)(pixel, pixel->stencil_pass, port_w_load(depths[0])));
	else if (pixel->stencil)
		for (lane = 0; lane < lanes; lane++)
			if (bits & (1 << lane))
			{
				DWORD *word = adjacent ? depths[0] + lane : depths[lane];
				*word = port_pixel_stencil_word(pixel, pixel->stencil_pass, *word);
			}
	/* port_word_nearest's bytes, a part a vector */
	if (w->mask)
	{
		wide_ivec word = { 0 };
		DWORD __attribute__((aligned(32))) words[PORT_WIDE_LANES];
		for (c = 0; c < 4; c++)
		{
			wide_vec v = out[c] - port_w_splat(PORT_RASTER_NUDGE);
			wide_vec sum = v * port_w_splat(255.0f) + port_w_splat(8388608.0f);
			wide_ivec byte = ((wide_ivec)sum | (v >= port_w_splat(1.0f))) & 0xff & (v > port_w_splat(0.0f));
			word |= port_w_up(byte, c == 3 ? 24 : 16 - 8 * c);
		}
		if (apart)
		{
			if (w->mask != 0xffffffffu)
				word = (word & port_w_splati(w->mask)) | (PORT_W(evens)(pixels[0]) & port_w_splati(~w->mask));
			PORT_W(fours)(pixels[0], w->target->pitch, word);
		}
		else if (adjacent && bits == PORT_W_ALL)
		{
			if (w->mask != 0xffffffffu)
				word = (word & port_w_splati(w->mask)) | (port_w_load(pixels[0]) & port_w_splati(~w->mask));
			port_w_store(pixels[0], word);
		}
		else
		{
			port_w_store(words, word);
			for (lane = 0; lane < lanes; lane++)
				if (bits & (1 << lane))
				{
					DWORD *at = adjacent ? pixels[0] + lane : pixels[lane];
					*at = (*at & ~w->mask) | (words[lane] & w->mask);
				}
		}
	}
	if (apart)
		return 4ul * PORT_WIDE_LANES;
	if (w->half)
	{
		/* (two pixels each, or four: a visibility test's count is the
		   game's) */
		PORT_W(twice)(w, pixels, depths, bits, lanes, adjacent);
		return (w->half == 2 ? 4ul : 2ul) * (unsigned long)__builtin_popcount((unsigned)bits);
	}
	return (unsigned long)__builtin_popcount((unsigned)bits);
}

/* a span of one triangle's pixels, from their edges to the target */
static __attribute__((noinline)) unsigned long PORT_W(out)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p, unsigned lanes, int adjacent)
{
	wide_vec in[25], out[4];
	PORT_W(inputs)(w, p, in);
	PORT_W(span)(w->plan, w->band, lanes, w->pixel, w->planes, p->column, p->row, in, out);
	return PORT_W(finish)(w, p->column, p->row, p->depth, lanes, adjacent != 0, out);
}

/* a whole span whose columns are two apart */
static __attribute__((noinline)) unsigned long PORT_W(out_apart)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p)
{
	wide_vec in[25], out[4];
	PORT_W(inputs)(w, p, in);
	PORT_W(span)(w->plan, w->band, PORT_WIDE_LANES, w->pixel, w->planes, p->column, p->row, in, out);
	return PORT_W(finish)(w, p->column, p->row, p->depth, PORT_WIDE_LANES, 2, out);
}

#if PORT_WIDE_LANES == 8
/* the inputs of the eight pixels from COLUMN of ROW on (OF: the triangle's
   numbers) as every way that weighs them has them, for the places of a pass's
   columns and rows (graphics_pixel.c's port_even_places) */
static void PORT_W(even_places)(void const *of, long column, long row, void *inputs)
{
	struct port_raster_wide const *w = (struct port_raster_wide const *)of;
	struct PORT_W(waiting) at;
	*(wide_ivec *)at.row = port_w_splati(row);
	*(wide_ivec *)at.column = port_w_splati(column) + PORT_W(count)();
	PORT_W(inputs)(w, &at, (wide_vec *)inputs);
}

/* a whole group of a triangle whose stages step a texel a pixel: the two
   colours and the fog alone are weighed */
static __attribute__((noinline)) unsigned long PORT_W(out_even)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p)
{
	wide_vec in[25], out[4];
	/* (and the coordinates of the stages a moved read needs) */
	PORT_W(inputs_of)(w, p, in, 0x1e & ~w->even);
	if (!PORT_W(even_shade)(w->plan, w->band, w->pixel, p->column[0], p->row[0], in, out))
		return PORT_W(out)(w, p, PORT_WIDE_LANES, 1);
	return PORT_W(finish)(w, p->column, p->row, p->depth, PORT_WIDE_LANES, 1, out);
}

/* COUNT such groups of one row from COLUMN on, of a draw without a depth or
   stencil test, in place of the walk's own steps at each group (its edges,
   its places set out and read again). A row's groups together let the four
   parts of each read be taken with nothing asked at each
   (graphics_pixel.c's port_wide_even.plain), which is where the time goes;
   the walk alone is not what such a pass waits for. The colours of the
   columns at hand are written before the run goes on to the next, as a draw
   that weighs a colour needs its own at every group (even_test.c). */
static __attribute__((noinline)) unsigned long PORT_W(even_run)(struct port_raster_wide const *w, long column, long row,
	unsigned count)
{
	struct PORT_W(waiting) at;
	wide_vec in[25], out[4];
	unsigned long written = 0;
	int weighs = w->fog_used || (w->reads & (PORT_RASTER_WIDE_V0 | PORT_RASTER_WIDE_V1)) || (w->even & 0x1e);
	*(wide_ivec *)at.row = port_w_splati(row);
	for (; count; count--, column += PORT_WIDE_LANES)
	{
		*(wide_ivec *)at.column = port_w_splati(column) + PORT_W(count)();
		if (weighs)
			PORT_W(inputs_of)(w, &at, in, 0x1e & ~w->even);
		if (PORT_W(even_shade)(w->plan, w->band, w->pixel, column, row, in, out))
			written += PORT_W(finish)(w, at.column, at.row, at.depth, PORT_WIDE_LANES, 1, out);
		else
			written += PORT_W(out)(w, &at, PORT_WIDE_LANES, 1);
	}
	return written;
}
#endif

/* how many of the GROUPS from the one whose edges' values are AT are whole,
   at least the one: a row's kept columns lie side by side, so where the
   last of some groups is whole, so are those before (a triangle whose
   edges' values do not fit goes through its rows' kept columns alone: each
   group full of them is whole) */
PORT_W_INLINE int PORT_W(whole_groups)(wide_ivec const at[3], wide_ivec const ahead[3], wide_ivec const least[3], long groups)
{
	int by = (int)groups - 1, tries;
	for (tries = 0; tries < 2 && by > 0; tries++, by--)
		if (port_w_bits((at[0] - ahead[0] * by > least[0]) & (at[1] - ahead[1] * by > least[1]) &
				(at[2] - ahead[2] * by > least[2])) == PORT_W_ALL)
			return by + 1;
	return 1;
}

/* the colour of a triangle of one colour, from its first whole group P, and
   how its pixels are blended (port_raster_still_of) */
static __attribute__((noinline)) void PORT_W(still_begin)(struct port_raster_wide const *numbers, struct PORT_W(waiting) const *p)
{
	struct port_raster_wide *w = (struct port_raster_wide *)numbers;
	struct port_pixel_state const *pixel = w->pixel;
	wide_vec in[25], out[4], none[4] = { { 0 } };
	float constant[4];
	int c;
	unsigned long shaded = pixel->counts->shaded;
	PORT_W(inputs)(w, p, in);
	PORT_W(span)(w->plan, w->band, PORT_WIDE_LANES, w->pixel, w->planes, p->column, p->row, in, out);
	/* (each group is counted where it is drawn) */
	pixel->counts->shaded = shaded;
	for (c = 0; c < 4; c++)
	{
		w->still_out[c] = out[c][0];
		constant[c] = (float)((pixel->blend_color >> (c == 3 ? 24 : 16 - 8 * c)) & 0xff) / 255.0f;
	}
	w->still = 2;
	if (pixel->alpha_test || pixel->depth || pixel->stencil || w->mask != 0xffffffffu)
		return;
#define PORT_W_OF_SOURCE(factor) ((factor) <= 1 || ((factor) >= 0x300 && (factor) <= 0x303) || ((factor) >= 0x8001 && (factor) <= 0x8004))
	if (pixel->blend && (pixel->operation != 0x8006 || !PORT_W_OF_SOURCE(pixel->source_factor) ||
			!PORT_W_OF_SOURCE(pixel->destination_factor)))
		return;
#undef PORT_W_OF_SOURCE
	for (c = 0; c < 4; c++)
	{
		wide_vec adds = pixel->blend ? out[c] * PORT_W(factor)(pixel->source_factor, out, none, constant, c) : out[c];
		wide_vec keeps = pixel->blend ? PORT_W(factor)(pixel->destination_factor, out, none, constant, c) : none[c];
		w->still_adds[c] = adds[0];
		w->still_keeps[c] = keeps[0];
	}
	w->still = 3;
}

/* COUNT whole groups of a triangle of one colour from COLUMN of ROW on,
   their blend and bytes (PORT_W(finish)'s sums); the pixels written */
static __attribute__((noinline)) unsigned long PORT_W(still_run)(struct port_raster_wide const *w, long column, long row,
	unsigned long count)
{
	struct port_pixel_state *pixel = w->pixel;
	DWORD *at = (DWORD *)(w->target->bits + (size_t)row * w->target->pitch) + column, *end = at + count * PORT_WIDE_LANES;
	wide_vec const nudge = port_w_splat(PORT_RASTER_NUDGE), large = port_w_splat(8388608.0f), most = port_w_splat(255.0f);
	wide_vec adds[4], keeps[4];
	int c, blend = pixel->blend;
	for (c = 0; c < 4; c++)
	{
		adds[c] = port_w_splat(w->still_adds[c]);
		keeps[c] = port_w_splat(w->still_keeps[c]);
	}
	pixel->counts->shaded += count * PORT_WIDE_LANES;
	pixel->counts->blended += blend ? count * PORT_WIDE_LANES : 0;
	PORT_TEST_STILL(&test_runs, count * PORT_WIDE_LANES);
#define PORT_W_BYTE_OF(value, word, shift) do { \
		wide_vec v = (value) - nudge; \
		wide_vec sum = v * most + large; \
		word |= port_w_up(((wide_ivec)sum | (v >= port_w_splat(1.0f))) & 0xff & (v > port_w_splat(0.0f)), shift); \
	} while (0)
	if (!blend)
	{
		wide_ivec word = { 0 };
		for (c = 0; c < 4; c++)
			PORT_W_BYTE_OF(adds[c], word, c == 3 ? 24 : 16 - 8 * c);
		for (; at < end; at += PORT_WIDE_LANES)
			port_w_store(at, word);
		return count * PORT_WIDE_LANES;
	}
	for (; at < end; at += PORT_WIDE_LANES)
	{
		wide_ivec words = port_w_load(at), word = { 0 };
		PORT_W_BYTE_OF(PORT_W(clamp)(adds[0] + PORT_W(byte)(port_w_down(words, 16) & 0xff) * keeps[0]), word, 16);
		PORT_W_BYTE_OF(PORT_W(clamp)(adds[1] + PORT_W(byte)(port_w_down(words, 8) & 0xff) * keeps[1]), word, 8);
		PORT_W_BYTE_OF(PORT_W(clamp)(adds[2] + PORT_W(byte)(words & 0xff) * keeps[2]), word, 0);
		PORT_W_BYTE_OF(PORT_W(clamp)(adds[3] + PORT_W(byte)(port_w_down(words, 24)) * keeps[3]), word, 24);
		port_w_store(at, word);
	}
#undef PORT_W_BYTE_OF
	return count * PORT_WIDE_LANES;
}

/* a whole group of a triangle of one colour whose blend is another */
static __attribute__((noinline)) unsigned long PORT_W(out_still)(struct port_raster_wide const *w,
	struct PORT_W(waiting) const *p)
{
	wide_vec out[4];
	int c;
	for (c = 0; c < 4; c++)
		out[c] = port_w_splat(w->still_out[c]);
	w->pixel->counts->shaded += PORT_WIDE_LANES;
	PORT_TEST_STILL(&test_groups, 1);
	return PORT_W(finish)(w, p->column, p->row, p->depth, PORT_WIDE_LANES, 1, out);
}

/* the pixels that wait for the draw's next triangle, sent out (the first
   vector of them; those past it move up): the lanes past them hold the
   first one's numbers */
static __attribute__((noinline)) unsigned long PORT_W(carry_out)(struct port_raster_wide const *w)
{
	struct port_raster_carry *carry = w->carry;
	unsigned lanes = carry->pending < PORT_WIDE_LANES ? carry->pending : PORT_WIDE_LANES, k;
	wide_ivec past = PORT_W(count)() > port_w_splati((int)lanes - 1);
	wide_vec block[PORT_RASTER_CARRY_ALL], out[4];
	carry->pending -= lanes;
	for (k = 0; k < carry->used_count; k++)
	{
		float *numbers = carry->numbers[carry->used[k]];
		wide_vec v = *(wide_vec *)numbers;
		if (lanes < PORT_WIDE_LANES)
			v = port_w_select(past, port_w_splat(numbers[0]), v);
		else
			*(wide_vec *)numbers = *(wide_vec *)(numbers + PORT_WIDE_LANES);
		block[carry->used[k]] = v;
	}
	PORT_W(shade)(w->plan, w->band, lanes, w->pixel, block, &block[PORT_RASTER_CARRY_LEVELS], out);
	return PORT_W(finish)(w, (int const *)(void const *)&block[PORT_RASTER_CARRY_COLUMN],
		(int const *)(void const *)&block[PORT_RASTER_CARRY_ROW], (int const *)(void const *)&block[PORT_RASTER_CARRY_DEPTH],
		lanes, 0, out);
}

/* the numbers a waiting pixel of the draw keeps */
static __attribute__((noinline)) void PORT_W(carry_begin)(struct port_raster_wide const *w)
{
	struct port_raster_carry *carry = w->carry;
	int k, c, count = 0;
	if (w->reads & PORT_RASTER_WIDE_V0)
		for (c = 0; c < 4; c++)
			carry->used[count++] = (unsigned char)c;
	for (k = 0; k < w->group_count; k++)
	{
		int group = w->groups[k];
		if ((!group && !(w->reads & PORT_RASTER_WIDE_V1)) || (w->skip >> group & 1))
			continue;
		for (c = 0; c < 4; c++)
			if (!(c == 2 && group && !(w->reads & (PORT_RASTER_WIDE_R << (group - 1)))))
				carry->used[count++] = (unsigned char)(4 + 4 * group + c);
	}
	if (w->fog_used)
		carry->used[count++] = 24;
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		carry->used[count++] = (unsigned char)(PORT_RASTER_CARRY_LEVELS + k);
	for (k = 0; k < PORT_TEXTURE_STAGES; k++)
		for (c = 0; c < 3 && (w->spreads >> k & 1); c++)
			carry->used[count++] = (unsigned char)(PORT_RASTER_CARRY_LEVELS + PORT_TEXTURE_STAGES + 3 * k + c);
	for (k = PORT_RASTER_CARRY_COLUMN; k <= PORT_RASTER_CARRY_DEPTH; k++)
		carry->used[count++] = (unsigned char)k;
	carry->used_count = (unsigned)count;
}

/* a triangle's last pixels, too few for a span (the lanes past them take
   the first one's numbers): behind the draw's that wait, or, where a level
   of detail is not a number or the stages go pixel by pixel, a span of
   their own */
static __attribute__((noinline)) unsigned long PORT_W(rest)(struct port_raster_wide const *w, struct PORT_W(waiting) *p,
	unsigned lanes)
{
	struct port_raster_carry *carry = w->carry;
	wide_ivec past = PORT_W(count)() > port_w_splati((int)lanes - 1), column, row;
	wide_vec in[25], lods[PORT_RASTER_LEVELS];
	unsigned k, from = carry->pending;
	int i;
	column = (wide_ivec)port_w_select(past, (wide_vec)port_w_splati(p->column[0]), *(wide_vec *)p->column);
	row = (wide_ivec)port_w_select(past, (wide_vec)port_w_splati(p->row[0]), *(wide_vec *)p->row);
	*(wide_ivec *)p->column = column;
	*(wide_ivec *)p->row = row;
	*(wide_vec *)p->depth = port_w_select(past, (wide_vec)port_w_splati(p->depth[0]), *(wide_vec *)p->depth);
	if (w->perspective)
		for (i = 0; i < 3; i++)
			*(wide_vec *)p->edge[i] = port_w_select(past, port_w_splat(p->edge[i][0]), *(wide_vec *)p->edge[i]);
	for (i = 0; i < PORT_RASTER_LEVELS; i++)
		lods[i] = port_w_splat(0.0f);
	if (!PORT_W(levels)(w->plan, w->pixel, w->planes, p->column, p->row, lods))
		return PORT_W(out)(w, p, lanes, 0);
	PORT_W(inputs)(w, p, in);
	if (!carry->used_count)
		PORT_W(carry_begin)(w);
	for (k = 0; k < carry->used_count; k++)
	{
		unsigned which = carry->used[k];
		wide_vec v = which < PORT_RASTER_CARRY_LEVELS ? in[which] : which < PORT_RASTER_CARRY_COLUMN ?
			lods[which - PORT_RASTER_CARRY_LEVELS] : which == PORT_RASTER_CARRY_COLUMN ? (wide_vec)column :
			which == PORT_RASTER_CARRY_ROW ? (wide_vec)row : *(wide_vec *)p->depth;
		port_w_store(carry->numbers[which] + from, v);
	}
	if (!from)
	{
		carry->left = w->left;
		carry->right = w->right;
		carry->top = w->top;
		carry->bottom = w->bottom;
	}
	else
	{
		carry->left = w->left < carry->left ? w->left : carry->left;
		carry->right = w->right > carry->right ? w->right : carry->right;
		carry->top = w->top < carry->top ? w->top : carry->top;
		carry->bottom = w->bottom > carry->bottom ? w->bottom : carry->bottom;
	}
	carry->pending = from + lanes;
	return carry->pending >= PORT_WIDE_LANES ? PORT_W(carry_out)(w) : 0;
}

/* a group's lanes BITS put behind the PENDING pixels waiting; the pixels
   that wait now */
PORT_W_INLINE unsigned PORT_W(wait)(struct PORT_W(waiting) *p, unsigned pending, int bits, wide_ivec column, wide_ivec row,
	wide_ivec depth, wide_vec const edge[3], int perspective)
{
	int i;
#if PORT_WIDE_LANES == 8
	__m256i left = PORT_M(cvtepu8_epi32)(_mm_loadl_epi64((__m128i const *)(void const *)port_wide_left[bits]));
	PORT_M(storeu_si256)((__m256i *)(void *)(p->column + pending), PORT_M(permutevar8x32_epi32)((__m256i)column, left));
	PORT_M(storeu_si256)((__m256i *)(void *)(p->row + pending), (__m256i)row);
	PORT_M(storeu_si256)((__m256i *)(void *)(p->depth + pending), PORT_M(permutevar8x32_epi32)((__m256i)depth, left));
	if (perspective)
		for (i = 0; i < 3; i++)
			PORT_M(storeu_ps)(p->edge[i] + pending, PORT_M(permutevar8x32_ps)((__m256)edge[i], left));
	return pending + (unsigned)__builtin_popcount((unsigned)bits);
#else
	int __attribute__((aligned(16))) own[2][4];
	float __attribute__((aligned(16))) own_edge[3][4];
	*(wide_ivec *)own[0] = column;
	*(wide_ivec *)own[1] = depth;
	if (perspective)
		for (i = 0; i < 3; i++)
			*(wide_vec *)own_edge[i] = edge[i];
	port_w_store(p->row + pending, row);
	do
	{
		int lane = __builtin_ctz((unsigned)bits);
		bits &= bits - 1;
		p->column[pending] = own[0][lane];
		p->depth[pending] = own[1][lane];
		if (perspective)
			for (i = 0; i < 3; i++)
				p->edge[i][pending] = own_edge[i][lane];
		pending++;
	} while (bits);
	return pending;
#endif
}

/* the rows of a small triangle's box (at most eight columns and
   PORT_RASTER_COVERED_ROWS rows) with a pixel its edges keep, a bit a row
   from the box's first; every bit where its numbers may not fit. HALF: 1,
   the even rows alone; 2, those with a pixel kept in an even column */
static __attribute__((noinline)) unsigned PORT_W(covered)(struct port_raster_corners const *c, int half)
{
	wide_ivec at[3], down[3], least[3], ahead[3], inside = PORT_W(count)() < port_w_splati((int)(c->right - c->left) + 1);
	unsigned rows = 0, bit = 1, all = 2u << (c->bottom - c->top);
	int turned = c->area < 0, i, two = c->right - c->left >= PORT_WIDE_LANES;
	int order[3] = { 0, turned ? 2 : 1, turned ? 1 : 2 };
	wide_ivec rest = PORT_W(count)() < port_w_splati((int)(c->right - c->left) + 1 - PORT_WIDE_LANES);
	if (!port_raster_covered_fits(c))
		return ~0u;
	if (half == 2)
	{
		wide_ivec even = ((PORT_W(count)() + (int)(c->left & 1)) & 1) == 0;
		inside &= even;
		rest &= even;
	}
	for (i = 0; i < 3; i++)
	{
		int a = order[i], b = order[(i + 1) % 3];
		int across = (int)(c->y[b] - c->y[a]) * PORT_RASTER_STEP;
		at[i] = port_w_splati((c->x[b] - c->x[a]) * (c->top * PORT_RASTER_STEP - c->y[a]) -
			(c->y[b] - c->y[a]) * (c->left * PORT_RASTER_STEP - c->x[a])) - PORT_W(count)() * port_w_splati(across);
		down[i] = port_w_splati((c->x[b] - c->x[a]) * PORT_RASTER_STEP);
		ahead[i] = port_w_splati(across * PORT_WIDE_LANES);
		least[i] = port_w_splati(port_top_left(c->x[a], c->y[a], c->x[b], c->y[b]) ? -1 : 0);
	}
	for (; bit != all; bit += bit)
	{
		if (port_w_bits((at[0] > least[0]) & (at[1] > least[1]) & (at[2] > least[2]) & inside) ||
			(two && port_w_bits((at[0] - ahead[0] > least[0]) & (at[1] - ahead[1] > least[1]) &
				(at[2] - ahead[2] > least[2]) & rest)))
			rows |= bit;
		for (i = 0; i < 3; i++)
			at[i] += down[i];
	}
	return half ? rows & (c->top & 1 ? 0xaaaaaaaau : 0x55555555u) : rows;
}

/* a triangle's rows in this band: port_raster_band's row loop, a group of
   columns at a time; the pixels written. APART: the columns from one lane
   to the next, 1, or 2 where the even ones alone are worked out */
PORT_W_INLINE unsigned long PORT_W(rows_of)(struct port_raster_wide const *w, DWORD depth_kind, int stencil, int holes,
	int apart)
{
	int const span = PORT_WIDE_LANES * apart;   /* a group's columns */
	struct PORT_W(waiting) waits, whole;
	struct port_pixel_state *pixel = w->pixel;
	unsigned long written = 0, clipped = 0, tested_out = 0, stencil_out = 0;
	long long edge_step[3], edge_down[3], edge_start[3];
	int edge_top_left[3], i, tested = depth_kind || stencil, perspective = w->perspective, small, fits = 1, narrow_all;
	int narrow_down[3], narrow_start[3], narrow_step[3];
	unsigned band = w->band, bands = w->bands, pending = 0;
	long row = w->top, left = w->left, right = w->right, skipped = 0;
	double over_step[3];
	wide_vec group = port_w_splat((float)span);
#if PORT_WIDE_LANES == 8
	wide_ivec count = { 0, 1, 2, 3, 4, 5, 6, 7 }, lane_bit = { 1, 2, 4, 8, 16, 32, 64, 128 };
#else
	wide_ivec count = { 0, 1, 2, 3 }, lane_bit = { 1, 2, 4, 8 };
#endif
	wide_vec depth0 = port_w_splat(w->depth0), dddx = port_w_splat(w->dddx), fx = port_w_splat(w->fx);
	wide_ivec steps[3], least[3], ahead[3], columns = count * apart;
	int each_row = port_pixel_plan_rows_apart(w->plan), meets;
	struct port_raster_carry *carry = w->carry;
	/* the first of the band's rows, and the rows between two of its blocks */
	if (bands > 1)
	{
		unsigned long block = (unsigned long)row / PORT_RASTER_BAND_ROWS;
		unsigned apart = (band + bands - (unsigned)(block % bands)) % bands;
		if (apart)
			row = (long)((block + apart) * PORT_RASTER_BAND_ROWS);
		skipped = (long)(bands - 1) * PORT_RASTER_BAND_ROWS;
	}
	if (row > w->bottom)
		return 0;
	/* whether a pixel of an earlier triangle that waits may be one of this
	   one's */
	meets = carry->pending && w->left <= carry->right && w->right >= carry->left && w->top <= carry->bottom &&
		w->bottom >= carry->top;
	/* a triangle within PORT_RASTER_NARROW steps of its box's corner whose
	   box is no larger: every value below is a sum of two products of at
	   most 2^27 and two steps' under 2^28 (32 columns and two groups
	   across, 32 rows down), so it fits, and is worked out in 32 bits (64
	   are two or more instructions each here) */
	narrow_all = right - left <= PORT_RASTER_NARROW / PORT_RASTER_STEP && w->bottom - w->top <= PORT_RASTER_NARROW / PORT_RASTER_STEP;
	for (i = 0; i < 3; i++)
	{
		unsigned long over = PORT_RASTER_NARROW, twice = 2ul * PORT_RASTER_NARROW;
		narrow_all &= (unsigned long)(w->x[i] - left * PORT_RASTER_STEP) + over <= twice &&
			(unsigned long)(w->y[i] - w->top * PORT_RASTER_STEP) + over <= twice;
	}
	for (i = 0; i < 3; i++)
	{
		int a = w->order[i], b = w->order[(i + 1) % 3];
		edge_top_left[i] = port_top_left(w->x[a], w->y[a], w->x[b], w->y[b]);
		if (narrow_all)
		{
			int dx = (int)(w->x[b] - w->x[a]), dy = (int)(w->y[b] - w->y[a]);
			narrow_step[i] = dy * PORT_RASTER_STEP;
			narrow_down[i] = dx * PORT_RASTER_STEP;
			narrow_start[i] = dx * (int)(w->top * PORT_RASTER_STEP - w->y[a]) - dy * (int)(left * PORT_RASTER_STEP - w->x[a]);
			continue;
		}
		edge_step[i] = (long long)(w->y[b] - w->y[a]) * PORT_RASTER_STEP;
		edge_down[i] = (long long)(w->x[b] - w->x[a]) * PORT_RASTER_STEP;
		edge_start[i] = port_edge(w->x[a], w->y[a], w->x[b], w->y[b], left * PORT_RASTER_STEP, w->top * PORT_RASTER_STEP);
	}
	/* a triangle whose edges' values fit 32 bits everywhere in its box (and
	   two groups to its right): a row's columns by a mask of their values,
	   a group at a time. A small one (two groups across at most) takes
	   every group of its box, another the groups from a little before the
	   row's first column to a little after its last */
	small = right - left < 2 * span;
	for (i = 0; i < 3 && fits && !narrow_all; i++)
	{
		long long across = edge_step[i] * (right - left + 2 * span), down = edge_down[i] * (w->bottom - w->top);
		long long a = edge_start[i], b = a - across, c = a + down, d = c - across, low = a, high = a;
		low = b < low ? b : low;
		low = c < low ? c : low;
		low = d < low ? d : low;
		high = b > high ? b : high;
		high = c > high ? c : high;
		high = d > high ? d : high;
		if (low < INT_MIN || high > INT_MAX || across < INT_MIN || across > INT_MAX || down < INT_MIN || down > INT_MAX)
			fits = 0;
	}
	if (fits)
		for (i = 0; i < 3; i++)
		{
			if (!narrow_all)
			{
				narrow_start[i] = (int)edge_start[i];
				narrow_down[i] = (int)edge_down[i];
				narrow_step[i] = (int)edge_step[i];
			}
			steps[i] = columns * port_w_splati(narrow_step[i]);
			least[i] = port_w_splati(edge_top_left[i] ? -1 : 0);
			ahead[i] = port_w_splati(span * narrow_step[i]);
			over_step[i] = small || !narrow_step[i] ? 0.0 : 1.0 / (double)narrow_step[i];
		}
	for (; row <= w->bottom; row += (row + 1) % PORT_RASTER_BAND_ROWS ? 1 : 1 + skipped)
	{
		DWORD *depths;
		long first, last, column, end;
		int narrow = 1;
		if (w->half && (row & 1))
			continue;
		wide_vec places, down;
		wide_ivec at[3], rows_at;
#if PORT_WIDE_LANES == 8
		__m256d low[3], high[3], over[3];
#else
		__m128d low[3], high[3], over[3];
#endif
		first = 0;
		last = right - left;
		if (fits)
		{
			int from[3];
			for (i = 0; i < 3; i++)
				from[i] = narrow_start[i] + narrow_down[i] * (int)(row - w->top);
			if (!small)
			{
				/* (an edge's crossing is worked out within a thousandth of
				   a column: two more on its side hold every column kept) */
				for (i = 0; i < 3; i++)
				{
					double q = (double)from[i] * over_step[i];
					long k;
					if (narrow_step[i] == 0)
						continue;
					q = q > 1e9 ? 1e9 : q < -1e9 ? -1e9 : q;
					k = (long)q;
					if (narrow_step[i] > 0 && k + 2 < last)
						last = k + 2;
					else if (narrow_step[i] < 0 && k - 2 > first)
						first = k - 2;
				}
				if (first > last)
					continue;
			}
			/* (from an even column) */
			if (apart == 2)
				first += (left + first) & 1;
			for (i = 0; i < 3; i++)
				at[i] = port_w_splati(from[i] - (int)first * narrow_step[i]) - steps[i];
		}
		else
		{
			/* the row's columns, narrowed and trimmed as port_raster_band
			   does (row_edge here is the value at the first column itself) */
			long long row_edge[3];
			for (i = 0; i < 3; i++)
				row_edge[i] = edge_start[i] + edge_down[i] * (row - w->top);
			for (i = 0; i < 3; i++)
			{
				double q;
				long k;
				if (edge_step[i] == 0)
					continue;
				q = (double)row_edge[i] / (double)edge_step[i];
				q = q > 1e9 ? 1e9 : q < -1e9 ? -1e9 : q;
				k = (long)q;
				if (edge_step[i] > 0 && k + 1 < last)
					last = k + 1;
				else if (edge_step[i] < 0 && k - 1 > first)
					first = k - 1;
			}
			if (first > last)
				continue;
			for (i = 0; i < 3; i++)
				row_edge[i] -= (long long)first * edge_step[i];
			while (first <= last && !port_raster_edges_keep(row_edge, edge_step, edge_top_left, 0))
			{
				for (i = 0; i < 3; i++)
					row_edge[i] -= edge_step[i];
				first++;
			}
			while (last >= first && !port_raster_edges_keep(row_edge, edge_step, edge_top_left, last - first))
				last--;
			if (apart == 2 && ((left + first) & 1))
			{
				for (i = 0; i < 3; i++)
					row_edge[i] -= edge_step[i];
				first++;
			}
			if (first > last)
				continue;
			/* the edges' values as floats: from 32 bits where the row's
			   all fit, else from doubles */
			if (perspective)
			{
				for (i = 0; i < 3; i++)
				{
					long long at_last = row_edge[i] - (long long)(last - first) * edge_step[i];
					if (row_edge[i] < INT_MIN || row_edge[i] > INT_MAX || at_last < INT_MIN || at_last > INT_MAX)
						narrow = 0;
				}
				for (i = 0; i < 3; i++)
					if (narrow)
					{
						/* (a lane past the row's last column may wrap: it is
						   never used) */
						at[i] = (wide_ivec)((PORT_W(uvec))port_w_splati(row_edge[i]) -
							(PORT_W(uvec))columns * (PORT_W(uvec))port_w_splati(edge_step[i]));
						ahead[i] = port_w_splati((long long)span * edge_step[i]);
					}
					else
					{
						double from = (double)row_edge[i], by = (double)edge_step[i] * apart;
#if PORT_WIDE_LANES == 8
						low[i] = PORT_M(setr_pd)(from, from - by, from - 2.0 * by, from - 3.0 * by);
						high[i] = PORT_M(setr_pd)(from - 4.0 * by, from - 5.0 * by, from - 6.0 * by, from - 7.0 * by);
						over[i] = PORT_M(set1_pd)(8.0 * by);
#else
						low[i] = _mm_setr_pd(from, from - by);
						high[i] = _mm_setr_pd(from - 2.0 * by, from - 3.0 * by);
						over[i] = _mm_set1_pd(4.0 * by);
#endif
					}
			}
		}
		depths = tested ? (DWORD *)(pixel->depth_bits + (size_t)row * pixel->depth_pitch) : NULL;
		places = port_w_float(port_w_splati(left + first) + columns);
		down = port_w_splat(w->dddy * ((float)row - w->fy));
		rows_at = port_w_splati(row);
		end = left + last;
		for (column = left + first; column <= end; column += span)
		{
			int bits = end - column >= span - apart ? PORT_W_ALL : (1 << ((end - column) / apart + 1)) - 1, lane;
			wide_ivec depth = { 0 };
			if (fits)
				bits &= port_w_bits((at[0] > least[0]) & (at[1] > least[1]) & (at[2] > least[2]));
			/* the stipple pattern's row, turned to the group's first
			   column (columns start at 0) */
			if (holes)
			{
				DWORD turned = w->holes[row & 31];
				turned = turned >> (column & 31) | turned << (-column & 31);
				if (apart == 2)
				{
					/* (the even columns' bits side by side) */
					turned &= 0x5555;
					turned = (turned | turned >> 1) & 0x3333;
					turned = (turned | turned >> 2) & 0x0f0f;
					turned |= turned >> 4;
				}
				bits &= (int)turned;
			}
			if (meets && bits)
			{
				/* the waiting pixels of this row among the group's columns:
				   their columns' bits (a lane past them counts for nothing) */
				wide_ivec from = *(wide_ivec const *)(void const *)carry->numbers[PORT_RASTER_CARRY_COLUMN] -
					port_w_splati(column);
				wide_ivec here = (*(wide_ivec const *)(void const *)carry->numbers[PORT_RASTER_CARRY_ROW] == rows_at) &
					(from > -1) & (from < span) & (count < (int)carry->pending);
				int waiting = port_w_bits(here), hit = 0;
				for (; waiting; waiting &= waiting - 1)
					hit |= 1 << from[__builtin_ctz((unsigned)waiting)] / apart;
				if (hit & bits)
				{
					written += PORT_W(carry_out)(w);
					meets = 0;
				}
			}
			if (tested && bits)
			{
				wide_vec d = (depth0 + dddx * (places - fx)) + down;
				if (depth_kind)
				{
					wide_ivec inside;
					if (depth_kind == 2)
					{
						int kept;
						d = (wide_vec)((wide_ivec)(port_w_splat(1.0f) / d) & (d > port_w_splat(0.0f)));
						kept = port_w_bits((d >= port_w_splat(pixel->depth_near_test)) & (d <= port_w_splat(pixel->depth_far)));
						if (bits & ~kept)
							clipped += (unsigned long)__builtin_popcount((unsigned)(bits & ~kept));
						bits &= kept;
						/* the depth offset on w, as the loop above adds it */
						if (pixel->depth_offset)
							d += port_w_splat(pixel->depth_offset_units);
					}
					/* held at 0 and the largest, else to the nearest */
					inside = d > port_w_splat(0.0f);
					depth = port_w_whole(d + port_w_splat(0.5f)) & (inside | (d != d));
					inside = d >= port_w_splat(16777215.0f);
					depth = (depth & ~inside) | (inside & 16777215);
				}
				if (bits)
				{
					wide_ivec words, turn = port_w_splati(0x80000000u);
					int whole_group = column + span <= (long)pixel->depth_width, kept;
					if (whole_group)
						words = apart == 2 ? PORT_W(evens)(depths + column) : port_w_load(depths + column);
					else
					{
						DWORD __attribute__((aligned(32))) own[PORT_WIDE_LANES] = { 0 };
						for (lane = 0; column + lane * apart < (long)pixel->depth_width; lane++)
							own[lane] = depths[column + lane * apart];
						words = *(wide_ivec const *)own;
					}
					if (!stencil)
					{
						kept = port_w_bits(PORT_W(compares)(w->test_bits & 7u, depth ^ turn, port_w_down(words, 8) ^ turn));
						if (bits & ~kept)
							tested_out += (unsigned long)__builtin_popcount((unsigned)(bits & ~kept));
						bits &= kept;
					}
					else
					{
						/* the stencil test, then the depth test: a lane that
						   fails either does its operation on its word */
						wide_ivec after = words, lost;
						int failed;
						kept = port_w_bits(PORT_W(compares)(w->test_bits >> 3,
							port_w_splati(pixel->stencil_reference & pixel->stencil_mask),
							words & port_w_splati(pixel->stencil_mask)));
						failed = bits & ~kept;
						if (failed)
						{
							stencil_out += (unsigned long)__builtin_popcount((unsigned)failed);
							lost = (port_w_splati(failed) & lane_bit) != 0;
							after = (PORT_W(stencil)(pixel, pixel->stencil_fail, words) & lost) | (after & ~lost);
							bits &= kept;
						}
						if (depth_kind && bits)
						{
							kept = port_w_bits(PORT_W(compares)(w->test_bits & 7u, depth ^ turn,
								port_w_down(words, 8) ^ turn));
							failed = bits & ~kept;
							if (failed)
							{
								tested_out += (unsigned long)__builtin_popcount((unsigned)failed);
								lost = (port_w_splati(failed) & lane_bit) != 0;
								after = (PORT_W(stencil)(pixel, pixel->stencil_depth_fail, words) & lost) | (after & ~lost);
								bits &= kept;
							}
						}
						if (port_w_bits(after != words))
						{
							if (apart == 2)
							{
								/* (a word that changed, in two columns of
								   two rows) */
								for (lane = 0; lane < PORT_WIDE_LANES; lane++)
									if (after[lane] != words[lane])
									{
										DWORD *word = depths + column + 2 * lane;
										word[0] = word[1] = (DWORD)after[lane];
										word = (DWORD *)((BYTE *)word + pixel->depth_pitch);
										word[0] = word[1] = (DWORD)after[lane];
									}
							}
							else if (whole_group)
								port_w_store(depths + column, after);
							else
								for (lane = 0; column + lane < (long)pixel->depth_width; lane++)
									depths[column + lane] = (DWORD)after[lane];
							if (w->half == 1)
								for (lane = 0; lane < PORT_WIDE_LANES && column + lane < (long)pixel->depth_width; lane++)
									*(DWORD *)((BYTE *)(depths + column + lane) + pixel->depth_pitch) = (DWORD)after[lane];
						}
					}
				}
			}
			if (bits)
			{
				wide_vec edge[3];
				/* the triangle's first pixel here */
				if (w->late)
					port_raster_set_up(w);
				if (perspective)
					for (i = 0; i < 3; i++)
#if PORT_WIDE_LANES == 8
						edge[i] = narrow ? port_w_float(at[i]) : (wide_vec)PORT_M(insertf128_ps)(
							PORT_M(castps128_ps256)(PORT_M(cvtpd_ps)(low[i])), PORT_M(cvtpd_ps)(high[i]), 1);
#else
						edge[i] = narrow ? port_w_float(at[i]) :
							(wide_vec)_mm_movelh_ps(_mm_cvtpd_ps(low[i]), _mm_cvtpd_ps(high[i]));
#endif
				if (bits == PORT_W_ALL)
				{
					/* a whole group: its own span at once (the pixels are
					   apart from those that wait, so either order gives the
					   same bytes) */
					*(wide_ivec *)whole.column = port_w_splati(column) + columns;
					*(wide_ivec *)whole.row = rows_at;
					*(wide_ivec *)whole.depth = depth;
					if (perspective)
						for (i = 0; i < 3; i++)
							*(wide_vec *)whole.edge[i] = edge[i];
					if (apart == 2)
						written += PORT_W(out_apart)(w, &whole);
					else if (w->still)
					{
						/* one colour */
						if (w->still == 1)
							PORT_W(still_begin)(w, &whole);
						if (w->still == 3)
						{
							int run = holes || meets || tested ? 1 : !fits ? (int)((end - column + 1) / span) :
								PORT_W(whole_groups)(at, ahead, least, (end - column + 1) / span);
							written += PORT_W(still_run)(w, column, row, (unsigned long)run);
							column += --run * span;
							places += group * (float)run;
							for (i = 0; i < 3 && run && fits; i++)
								at[i] -= ahead[i] * run;
						}
						else
							written += PORT_W(out_still)(w, &whole);
					}
					else
#if PORT_WIDE_LANES == 8
					if (w->even && column >= w->even_least && column <= w->even_most)
					{
						/* its row's whole groups at once, where nothing is asked
						   of each */
						if (!holes && !meets && !tested)
						{
							int run = (int)(((end < w->even_most + span - 1 ? end : w->even_most + span - 1) - column + 1) / span);
							if (fits)
								run = PORT_W(whole_groups)(at, ahead, least, run);
							written += PORT_W(even_run)(w, column, row, (unsigned)run);
							column += --run * span;
							places += group * (float)run;
							for (i = 0; i < 3 && run && fits; i++)
								at[i] -= ahead[i] * run;
						}
						else
							written += PORT_W(out_even)(w, &whole);
					}
					else
#endif
					written += PORT_W(out)(w, &whole, PORT_WIDE_LANES, 1);
				}
				else
				{
					pending = PORT_W(wait)(&waits, pending, bits, port_w_splati(column) + columns, rows_at, depth, edge,
						perspective);
					if (pending >= PORT_WIDE_LANES)
					{
						written += PORT_W(out)(w, &waits, PORT_WIDE_LANES, 0);
						pending -= PORT_WIDE_LANES;
						if (pending)
						{
							*(wide_ivec *)waits.column = *(wide_ivec *)(waits.column + PORT_WIDE_LANES);
							*(wide_ivec *)waits.row = *(wide_ivec *)(waits.row + PORT_WIDE_LANES);
							*(wide_ivec *)waits.depth = *(wide_ivec *)(waits.depth + PORT_WIDE_LANES);
							for (i = 0; i < 3; i++)
								*(wide_vec *)waits.edge[i] = *(wide_vec *)(waits.edge[i] + PORT_WIDE_LANES);
						}
					}
				}
			}
			places += group;
			if (perspective || fits)
			{
				if (narrow)
					for (i = 0; i < 3; i++)
						at[i] = (wide_ivec)((PORT_W(uvec))at[i] - (PORT_W(uvec))ahead[i]);
				else
					for (i = 0; i < 3; i++)
					{
						low[i] -= over[i];
						high[i] -= over[i];
					}
			}
		}
		if (pending && each_row)
		{
			written += PORT_W(rest)(w, &waits, pending);
			pending = 0;
		}
	}
	if (pending)
		written += PORT_W(rest)(w, &waits, pending);
	if (tested)
	{
		pixel->counts->depth_clipped += clipped;
		pixel->counts->depth_tested_out += tested_out;
		pixel->counts->stencil_tested_out += stencil_out;
	}
	return written;
}

/* most draws test a depth on w and no stencil: their rows with nothing else
   to ask at each group */
static __attribute__((noinline)) unsigned long PORT_W(rows_w)(struct port_raster_wide const *w)
{
	return PORT_W(rows_of)(w, 2, 0, 0, 1);
}

/* a draw with a pattern of holes */
static __attribute__((noinline)) unsigned long PORT_W(rows_holes)(struct port_raster_wide const *w)
{
	return PORT_W(rows_of)(w, w->pixel->depth, w->pixel->stencil != 0, 1, 1);
}

/* the even columns alone, and most draws' own form of it */
static __attribute__((noinline)) unsigned long PORT_W(rows_apart_w)(struct port_raster_wide const *w)
{
	return PORT_W(rows_of)(w, 2, 0, 0, 2);
}

static __attribute__((noinline)) unsigned long PORT_W(rows_apart)(struct port_raster_wide const *w)
{
	if (w->pixel->depth == 2 && !w->pixel->stencil && !w->holes)
		return PORT_W(rows_apart_w)(w);
	return PORT_W(rows_of)(w, w->pixel->depth, w->pixel->stencil != 0, w->holes != NULL, 2);
}

static __attribute__((noinline)) unsigned long PORT_W(rows)(struct port_raster_wide const *w)
{
	struct port_pixel_state const *pixel = w->pixel;
	if (w->half == 2)
		return PORT_W(rows_apart)(w);
	if (w->holes)
		return PORT_W(rows_holes)(w);
	if (pixel->depth == 2 && !pixel->stencil)
		return PORT_W(rows_w)(w);
	return PORT_W(rows_of)(w, pixel->depth, pixel->stencil != 0, 0, 1);
}

#undef PORT_W
#undef PORT_M
#undef PORT_W_ALL
#undef port_w_splat
#undef port_w_splati
#undef port_w_whole
#undef port_w_nearest
#undef port_w_float
#undef port_w_bits
#undef port_w_least
#undef port_w_most
#undef port_w_down
#undef port_w_up
#undef port_w_load
#undef port_w_store
#undef port_w_select
#undef PORT_W_INLINE
#undef wide_vec
#undef wide_ivec

#endif
