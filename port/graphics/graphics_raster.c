/* port/graphics/graphics_raster.c: the software rasteriser. It draws the
   triangles of a draw, as graphics_triangles.c puts them together, into a
   target's memory: the headless device's drawing, and the reference the
   drawing backend's pipeline is checked against (graphics_vulkan.c draws
   the same triangles, and with HALO2_PORT_GRAPHICS_CHECK every frame is
   compared byte for byte).

   The rules both follow, the common ones of the public graphics
   interfaces (the backend's device follows them itself):
   - A pixel is drawn when its centre is inside the triangle. The game's
     programs put a pixel's centre at its corner plus a half: render_view_set_constants
     adds 0.5 to the window offset it gives the program (register -85).
   - A corner's position is rounded to steps of 1/256 of a pixel.
     The normal rounding mode takes the nearest step with ties to even,
     as the backend's software device does. The software rasterizer
     follows the current rounding mode.
   - A centre exactly on an edge is drawn for the triangle whose top or
     left edge it is, so two triangles that share an edge draw each pixel
     along it once.
   - The colour is the corners' colours, weighed by where the centre lies
     (plane equations through the three corners, taken from the first
     corner, in single precision), as a byte: the value times 255 to the
     nearest whole number, a value exactly half-way going to the lower
     (PORT_RASTER_NUDGE, graphics_raster.h). The backend's device weighs in its
     own way; where the two land either side of a rounding point the byte
     differs by one (the test's frame of 300 random triangles and 21
     blended polygons: one pixel in 307,200), which the check counts apart
     from real differences.
   - A triangle whose corners have different positive w (a 3D draw: the game's
     programs leave w in the position output) has its colours and texture
     coordinates weighed through 1/w: each corner's share of the pixel on
     the screen times its 1/w, over the sum of the three, so a texture
     lies still on a surface that goes into the depth. The shares come
     from the same edge values that decide the pixel, so a pixel never
     gets a value from outside the triangle. With one w at all three
     corners (the text, the screen rectangles) the planes above are used.
   - A triangle with a corner far outside the window is cut at the guard
     lines first, for both paths (port_clip_guard, graphics_triangles_cut.c), so
     the backend's device is never given one it would cut itself.
   Without the pixel stage each pixel gets the colour; with it (a pixel
   program, a blend, the alpha test, the depth or the stencil test set:
   graphics_pixel.c) the stencil and depth tests come first (after the
   pixel program and alpha test when a failing test would change the stencil
   and the alpha test or pixel kill is on), the color goes through the textures and the
   program, then the alpha test and the blend with the pixel already
   there; a pixel that passes writes its depth and its stencil operation.
   Then the colour word's bytes the game's write mask covers alone
   (D3DRS_COLORWRITEENABLE: one bit per byte of the word, 0x1010101 the
   four, 0x10101 the three colours without the alpha at the top).

   The target's rows are divided into blocks of PORT_RASTER_BAND_ROWS rows.
   The bands take blocks in turn. With three bands, for example, band 0
   takes blocks 0, 3, 6 and so on. port_raster_band draws the triangles
   assigned to one band in order, with its own pixel state and counts.
   Each pixel gets the same result as if one thread drew everything.
   The queue decides which thread draws each band and when
   (graphics_queue.h names its files).

   This file takes a band through a draw's triangles, and through their rows
   several columns at a time. Start at port_raster_band near the end, which
   chooses the walk. port_raster_band_walk takes the triangles in turn, and
   port_raster_set_up prepares one for the pixels of the wide walk. The loops
   over the rows are in graphics_raster_lanes.h. The check that draws a band
   both ways is here too (port_wide_check_band).
   graphics_raster_internal.h names the other files. */

#define _GNU_SOURCE

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_raster_internal.h"

/* ---- what a draw's pixels read ---- */

/* List the groups of four inputs the pixel program reads and return their count.
   Group 0 holds the second colour. Each stage with a texture mode needs its
   coordinates, and dot-product modes 11 and 12 also need stages 1 through 3.
   The stages of one color (ALIKE, a bit each) come last, as pixels side by side
   need no place for them: *WEIGHED counts the groups before.
   The fog factor is a single input outside these groups. */
static inline __attribute__((always_inline)) int port_pixel_groups_used(struct port_pixel_state const *pixel,
	unsigned alike, int groups[1 + PORT_TEXTURE_STAGES], int *weighed, int *fog)
{
	int n = 0, stages = 0, s;
	unsigned last;
	*weighed = 0;
	*fog = pixel->program && pixel->fog;
	if (!pixel->program)
		return 0;
	groups[n++] = 0;
	for (s = 0; s < PORT_TEXTURE_STAGES; s++)
	{
		if (pixel->texture_modes[s])
			stages |= 1 << s;
		if (pixel->texture_modes[s] == 11 || pixel->texture_modes[s] == 12)
			stages |= 0xe;
	}
	for (last = 0; last < 2; last++)
	{
		for (s = 0; s < PORT_TEXTURE_STAGES; s++)
			if ((stages >> s & 1) && (alike >> s & 1) == last)
				groups[n++] = 1 + s;
		if (!last)
			*weighed = n;
	}
	return n;
}

/* the pixels of a triangle's box on a band from which a bound on its
   levels of detail is looked for (port_pixel_plan_near) */
#define PORT_RASTER_NEAR_PIXELS 32
/* the steps from a triangle's box (32 pixels of 256) within which its
   edges' values surely fit 32 bits (port_wideN_rows) */
#define PORT_RASTER_NARROW 8192

/* ---- the stipple pattern ----

   The game fades an object in or out with a pattern of holes, not a blend:
   it turns the stipple on (D3DRS_STIPPLEENABLE) and hands the device a
   pattern of 32 rows of 32 pixels (17 of them made at the start,
   stipple_patterns_build: none of 16 pixels in each four by four up to all of
   them; stipple_pattern_for_opacity picks one by the object's opacity). A pixel whose
   bit is 0 is not drawn: it is out before the depth and stencil tests, so
   it writes nothing and counts for nothing.

   Which bit is whose: a pixel of the target at COLUMN and ROW has the word
   ROW modulo 32 and in it bit 31 - COLUMN modulo 32, whatever triangle or
   draw it is in (docs/picture_rules.md says how that is known). The
   words are kept here turned round, so a column's bit is its number.

   A draw's pattern is read when the device draws or queues it, and only
   one with a hole goes further; the thread that draws a band holds it the
   way it holds the fog's colour. The pattern is applied to every triangle
   the stage gets, those made from points and lines too (whether the
   hardware does that is not known). */
static __thread DWORD const *port_raster_holes_held;   /* the rows of the draw this thread draws, or none */

void port_raster_holes_hold(struct port_raster_holes const *holes)
{
	port_raster_holes_held = holes && holes->on ? holes->rows : NULL;
}

void port_raster_holes_of(struct port_raster_holes *holes)
{
	holes->on = port_stipple_rows(holes->rows);
}

/* two of port_raster_compare_bits' answers */
#define PORT_KEEPS_LESS_EQUAL 6u
#define PORT_KEEPS_ALL 7u

/* a compare function (port_compare's, graphics_plan.h) as three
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
	case D3DCMP_LESSEQUAL: return PORT_KEEPS_LESS_EQUAL;
	case D3DCMP_GREATER: return 1;
	case D3DCMP_NOTEQUAL: return 5;
	case D3DCMP_GREATEREQUAL: return 3;
	default: return PORT_KEEPS_ALL;             /* always (0x207) */
	}
}

/* ---- the band walk four or eight columns at a time ----

   The plain walk processes one column at a time. It computes the three
   edge values, tests the depth and works out the corner weights and
   pixel inputs. It sends pixels to the pixel stage individually or in
   groups of up to four, called spans.

   When port_pixel_plan_wide in graphics_wide.c allows it, the row loops
   in graphics_raster_lanes.h do the same work on four or eight columns
   at once. Each column occupies one lane. Eight lanes run together or
   in two groups of four. The loops handle these steps:

   - the depths of a group's columns, their clip and their test against
     the words there; a group whose columns are all kept is a span at
     once, the others' columns wait behind each other, over the triangle's
     rows in the band, until they fill one. A triangle draws each pixel
     once, so the order of its pixels changes no byte (a draw whose own
     reads depend on that order goes a column at a time:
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

   HALO2_PORT_PIXEL_WIDE=check: each band is drawn a
   column at a time, its rows of the target and of the depth target kept
   and put back, then drawn by this one, and the bytes, the pixels written
   and the counts compared (the counts on the error output: "graphics:
   raster wide check: ..."); check4, the same four columns at a time. */

/* Returns 1 if the stages in ALIKE (a bit each: their texture is one color,
   port_plan_alike_of) read that color at each pixel of the triangle. A
   coordinate that is NaN would give none.
   For a 1, the first two coordinates of each corner must be numbers no larger
   than 2^40, and q must lie between 2^-40 and 2^40. Weighed through 1/w, each
   w must also lie between 1e-20 and 1e20, so that the shares are 0 or more and
   add up to 1. Otherwise q must be the same at the three corners. */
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

/* HALO2_PORT_RASTER_HALF lets a host with few processors draw fewer
   pixels without changing the target size seen by the game or its
   textures. It is off by default.

   Setting 1 draws even rows and copies each pixel's color, depth and
   stencil to the row below. The target must have an even height of at
   least PORT_RASTER_HALF_LEAST rows. The depth buffer must be at least
   as tall as the target.

   Setting 2 also draws only even columns and writes each pixel to two
   columns of two rows (rows_of's APART). If the target width is odd or
   the depth buffer is narrower than the target, it uses setting 1.

   Both settings require a depth test and a walk that draws several
   columns at a time. Small targets and draws without a depth test
   (menus, text and the display over the scene) keep every row.
   The band and wide walk checks also keep every row because the
   other walk in the comparison draws every row. */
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

int port_raster_half_of(struct port_target const *target, struct port_pixel_state const *pixel)
{
	if (!(port_raster_half() && pixel && pixel->depth && target->height >= PORT_RASTER_HALF_LEAST &&
			!(target->height & 1) && pixel->depth_height >= target->height))
		return 0;
	return port_raster_half() == 2 && !(target->width & 1) && pixel->depth_width >= target->width ? 2 : 1;
}

static __attribute__((noinline)) void port_raster_set_up(struct port_raster_wide const *triangles_numbers);
/* graphics_raster_lanes.h's, in each form */
#define PORT_RASTER_FORM(form) \
	static unsigned long port_wide##form##_rows(struct port_raster_wide const *w); \
	static unsigned long port_wide##form##_carry_out(struct port_raster_wide const *w); \
	static unsigned port_wide##form##_covered(struct port_raster_corners const *c, int half);
#define PORT_RASTER_FORM_OF_EIGHT(form) \
	static void port_wide##form##_even_places(void const *of, long column, long row, void *inputs);
PORT_EACH_FORM(PORT_RASTER_FORM)
PORT_EACH_FORM_OF_EIGHT(PORT_RASTER_FORM_OF_EIGHT)
#undef PORT_RASTER_FORM
#undef PORT_RASTER_FORM_OF_EIGHT

static unsigned long port_raster_carry_out(struct port_raster_wide const *w)
{
	return w->carry->pending ? PORT_FORM(carry_out)(w) : 0;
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

struct port_raster_sides
{
	float x, y, dx01, dy01, dx20, dy20, inverse;
};

/* Returns the numbers that every plane of the triangle is made with: the
   first corner's place less half a pixel, the corners' distances (corner 0
   less corner 1, corner 2 less corner 0) and one over twice the signed area,
   or 0 for a triangle without area.
   Each corner loses its half pixel before the subtraction. The order of these
   single-precision operations matches graphics_planes.c. */
static inline __attribute__((always_inline)) struct port_raster_sides port_raster_sides_of(struct port_triangle const *t)
{
	struct port_raster_sides s;
	float twice;
	s.x = t->x[0] - 0.5f;
	s.y = t->y[0] - 0.5f;
	s.dx01 = s.x - (t->x[1] - 0.5f);
	s.dy01 = s.y - (t->y[1] - 0.5f);
	s.dx20 = (t->x[2] - 0.5f) - s.x;
	s.dy20 = (t->y[2] - 0.5f) - s.y;
	twice = s.dx01 * s.dy20 - s.dx20 * s.dy01;
	s.inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
	return s;
}

/* Computes how much each input of the pixel stage changes across one pixel
   (DPDX) and down one (DPDY), from the triangle alone. It serves callers that
   do not have the walk's numbers (struct port_raster_wide). */
static inline __attribute__((always_inline)) void port_raster_input_slopes(struct port_triangle const *triangle,
	float dpdx[PORT_PIXEL_PARTS], float dpdy[PORT_PIXEL_PARTS])
{
	struct port_raster_sides const s = port_raster_sides_of(triangle);
	port_raster_part_planes(triangle, s.dx01, s.dy01, s.dx20, s.dy20, s.inverse, dpdx, dpdy);
}

/* Returns 1 if this test proves that only each pixel's own target texel
   contributes to the sample at this stage. Returns 0 if it cannot prove that.
   The texture must start at the same byte as the target and have the same
   pitch. It must have one level, hold 32-bit words in rows and be at least
   as large as the target.
   Each triangle must use flat interpolation. Its texture coordinates must
   match its window coordinates, with q equal to 1. The band must compute
   changes of exactly 1 along each coordinate's axis and 0 across it.
   Every step is then a whole number or a half, both held exactly.
   The texture coordinates select the pixel's own texel with zero filter
   weights (PORT_W(none) in graphics_pixel_lanes.h), whatever the filter.
   The game copies the whole screen onto itself this way through its
   pixel program once per frame. */
int port_raster_own_texel(struct port_target const *target, struct port_pixel_state const *pixel, unsigned stage,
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
		float dpdx[PORT_PIXEL_PARTS], dpdy[PORT_PIXEL_PARTS];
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
		}
		port_raster_input_slopes(triangle, dpdx, dpdy);
		if (dpdx[u] != 1.0f || dpdy[u] != 0.0f || dpdx[u + 1] != 0.0f || dpdy[u + 1] != 1.0f || dpdx[u + 3] != 0.0f ||
			dpdy[u + 3] != 0.0f)
			return 0;
	}
	return 1;
}

size_t port_raster_stage_bytes(struct port_sampler const *sampler)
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

/* Disables the wide walk when changing pixel order could change what
   a texture reads. This happens when a stage reads the draw's own
   color target or a depth or stencil buffer the draw can change.
   The plain walk keeps the same pixels together in each span.
   The wide walk is safe if each pixel reads only its own color texel.
   A depth test alone also leaves the sampled bytes unchanged, as when
   the haze takes its color from the depth behind each pixel. */
void port_raster_plan_own(struct port_pixel_plan *plan, struct port_target const *target,
	struct port_pixel_state const *pixel, struct port_band_triangles const *triangles)
{
	struct port_triangle written[PORT_OWN_TRIANGLES];
	unsigned const count = triangles->count;
	unsigned stage, t;
	if (!plan || !port_pixel_plan_wide(plan))
		return;
	if (count <= PORT_OWN_TRIANGLES) /* (port_raster_own_texel refuses more) */
		for (t = 0; t < count; t++)
			port_band_triangle(&written[t], triangles, t);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		BYTE const *end;
		if (!s->on || !s->bits)
			continue;
		end = s->bits + port_raster_stage_bytes(s);
		if ((s->bits < target->bits + (size_t)target->height * target->pitch && end > target->bits &&
				!port_raster_own_texel(target, pixel, stage, written, count)) ||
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

/* two of the notes' counts are of triangles, not pixels: those that read a
   texture past level 0, and those with a level of detail at each pixel.
   They need planes no pixel of such a triangle uses, and the ones that
   draw nothing are counted too. The wide walk makes them with a frame
   file, whose notes hold them, or with HALO2_PORT_RASTER_COUNTS=1
   (0: skip them even with a frame file). The check of the reads side by
   side always asks for them. While the counts are on, no stretch of a row
   is left out for its empty texels, so that every read is counted, except
   in that check (port_raster_walk_begin). The picture is the same. */
static int port_raster_counts_value = -1;

static __attribute__((noinline)) int port_raster_counts_read(void)
{
	char const *asked = getenv("HALO2_PORT_RASTER_COUNTS"), *file = getenv("HALO2_PORT_FRAME_FILE");
	int on = asked && strcmp(asked, "0") == 0 ? 0 : (asked && strcmp(asked, "1") == 0) || (file && *file);
	port_raster_counts_value = on || port_pixel_wide_mode() == 2;
	return port_raster_counts_value;
}

int port_raster_counts(void)
{
	return port_raster_counts_value >= 0 ? port_raster_counts_value : port_raster_counts_read();
}

/* the counts of a triangle, even one without a pixel its edges keep
   (past level 0, a level of detail at each pixel), with none of the
   band walk's other work */
static __attribute__((noinline)) void port_raster_count_triangle(struct port_triangle const *triangle,
	struct port_pixel_state *pixel, unsigned spreads)
{
	float dpdx[PORT_PIXEL_PARTS], dpdy[PORT_PIXEL_PARTS], dtdx[4][4], dtdy[4][4];
	struct port_lod_planes planes;
	if (!pixel)
		return;
	port_raster_input_slopes(triangle, dpdx, dpdy);
	memcpy(dtdx, &dpdx[4], sizeof(dtdx));
	memcpy(dtdy, &dpdy[4], sizeof(dtdy));
	if (port_pixel_triangle(pixel, (float const (*)[4])dtdx, (float const (*)[4])dtdy))
		pixel->counts->past_level0++;
	if (port_triangle_planes(triangle, pixel, &planes, spreads))
		pixel->counts->lod_per_pixel++;
}

/* the wide walk makes a triangle's pixel numbers at its first pixel in the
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

static enum port_raster_still port_raster_still_of(struct port_raster_wide const *w)
{
	struct port_pixel_state const *pixel = w->pixel;
	int k, c, moves = 0;
	if (w->perspective || w->planes || w->points || w->half || pixel->kill ||
		!(port_raster_still_value < 0 ? port_raster_still_read() : port_raster_still_value))
		return PORT_STILL_NO;
	for (k = 0; k < w->weighed_count; k++)
		if (w->groups[k])
			return PORT_STILL_NO;
	/* (a change that is NaN counts as a change) */
	for (c = 0; c < 4; c++)
	{
		moves |= (w->reads & PORT_WIDE_READS_V0) && !(w->color_dx[c] == 0.0f && w->color_dy[c] == 0.0f);
		moves |= (w->reads & PORT_WIDE_READS_V1) && !(w->part_dx[c] == 0.0f && w->part_dy[c] == 0.0f);
	}
	moves |= w->fog_used && !(w->part_dx[PORT_PIXEL_FOG_PART] == 0.0f && w->part_dy[PORT_PIXEL_FOG_PART] == 0.0f);
	return moves ? PORT_STILL_NO : PORT_STILL_WANTED;
}

#if PORT_WIDE_EIGHT
/* Tells whether the triangle, one of a pass that writes nothing but color, leaves groups of pixels as
   they are: PORT_DARK_ALL for every group, PORT_DARK_SOME where a group's texels decide, else
   PORT_DARK_NONE. Every number the program takes from the corners must be finite, because zero times an
   infinite value would be NaN. The coordinates of a pass are finite already (port_wide8_even_begin). */
static enum port_raster_dark port_raster_even_dark(struct port_raster_wide const *w)
{
	unsigned const by = w->color_alone ? port_pixel_plan_dark_by(w->plan) : 0;
	float const *first = w->triangle->color[0], *second = port_part(w->triangle, 0, 0);
	float size = 0.0f;
	unsigned lit = 0, parts;
	int c;
	if (!by)
		return PORT_DARK_NONE;
	for (c = 0; c < 4; c++)
	{
		if (w->reads & PORT_WIDE_READS_V0)
			size += fabsf(first[c]) + fabsf(w->color_dx[c]) + fabsf(w->color_dy[c]);
		if (w->reads & PORT_WIDE_READS_V1)
			size += fabsf(second[c]) + fabsf(w->part_dx[c]) + fabsf(w->part_dy[c]);
		lit |= (first[c] != 0.0f || w->color_dx[c] != 0.0f || w->color_dy[c] != 0.0f ? 1u : 0) << c;
		lit |= (second[c] != 0.0f || w->part_dx[c] != 0.0f || w->part_dy[c] != 0.0f ? 1u : 0) << (PORT_DARK_SECOND + c);
	}
	if (w->fog_used)
		size += fabsf(w->triangle->fog[0]) + fabsf(w->part_dx[PORT_PIXEL_FOG_PART]) + fabsf(w->part_dy[PORT_PIXEL_FOG_PART]);
	if (!(size < 1e30f))
		return PORT_DARK_NONE;
	for (parts = by & 0xff; parts; parts >>= PORT_DARK_SECOND, lit >>= PORT_DARK_SECOND)
		if ((parts & 15) && !(parts & lit & 15))
			return PORT_DARK_ALL;
	return by & PORT_DARK_TEXELS ? PORT_DARK_SOME : PORT_DARK_NONE;
}
#endif

/* How far out the triangle's texture coordinates lie, for PORT_W(dark_way), or -1 where a corner's q is not 1: then a
   coordinate need not go one way along a row. (A corner with a number that is NaN or infinite is no matter here. Every
   pixel of the triangle has it from there, so none is left as it is by its texels.) */
static __attribute__((noinline)) float port_raster_dark_reach(struct port_raster_wide const *w)
{
	float reach = 0.0f;
	int i, k;
	for (i = 0; i < 3; i++)
		for (k = 0; k < w->weighed_count; k++)
		{
			float const *at;
			if (!w->groups[k])
				continue; /* the second color */
			at = w->triangle->texture[i][w->groups[k] - 1];
			if (at[3] != 1.0f)
				return -1.0f;
			reach = fmaxf(reach, fmaxf(fabsf(at[0]), fabsf(at[1])));
		}
	return reach;
}

/* the first of the band's rows from TOP on, and optionally in SKIPPED the rows between
   two of its blocks */
static inline __attribute__((always_inline)) long port_raster_first_row(long top, unsigned band, unsigned bands,
	long *skipped)
{
	unsigned long block = (unsigned long)top / PORT_RASTER_BAND_ROWS;
	unsigned apart;
	if (skipped)
		*skipped = bands > 1 ? (long)(bands - 1) * PORT_RASTER_BAND_ROWS : 0;
	if (bands < 2)
		return top;
	apart = (band + bands - (unsigned)(block % bands)) % bands;
	return apart ? (long)((block + apart) * PORT_RASTER_BAND_ROWS) : top;
}

/* Prepares the numbers by which the triangle's colors and texture coordinates go from its corners to a pixel: the reciprocals
   for perspective, or the changes from one pixel to the next. */
static inline __attribute__((always_inline)) void port_raster_interpolation_begin(struct port_raster_wide *w)
{
	struct port_triangle const *triangle = w->triangle;
	struct port_pixel_state *pixel = w->pixel;
	float const dx01 = w->edges[0], dy01 = w->edges[1], dx20 = w->edges[2], dy20 = w->edges[3];
	int i, c;
	if (w->perspective)
	{
		for (i = 0; i < 3; i++)
			w->over_w[i] = 1.0f / triangle->w[i];
		w->over_area = 1.0f / (float)(w->area < 0 ? -w->area : w->area);
		pixel->point_set = 0;
		for (i = 0; i < PORT_TEXTURE_STAGES; i++)
			pixel->lods[i] = 0.0f;
		return;
	}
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

/* Gives level 0 once to the stages that are not minified anywhere in the triangle's box on this band's rows. A cube map's is
   marked beside NEEDS, whose bits the steps pixel by pixel still read. A small box is left to the pixels. */
static inline __attribute__((always_inline)) void port_raster_near_levels(struct port_raster_wide *w)
{
	unsigned const band = w->band, bands = w->bands;
	long from, to = w->bottom;
	DWORD near, stage;
	if (!(w->levels.stages | w->levels.needs) || (w->right - w->left + 1) * (w->bottom - w->top + 1) < PORT_RASTER_NEAR_PIXELS)
		return;
	from = port_raster_first_row(w->top, band, bands, NULL);
	if (bands > 1)
	{
		unsigned long last = (unsigned long)to / PORT_RASTER_BAND_ROWS;
		unsigned long before = (last % bands + bands - band) % bands;
		if (before)
			to = (long)((last - before) * PORT_RASTER_BAND_ROWS + PORT_RASTER_BAND_ROWS - 1);
	}
	if ((w->right - w->left + 1) * (to - from + 1) < PORT_RASTER_NEAR_PIXELS)
		return;
	near = port_pixel_plan_near(w->plan, &w->levels, w->left, w->right, from, to);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (near & (1u << stage))
			w->pixel->lods[stage] = 0.0f;
	w->levels.stages &= ~near;
	/* (and one that takes several reads has one) */
	w->levels.needs |= (near & (((1u << PORT_TEXTURE_STAGES) - 1) << PORT_LOD_NEAR_CUBES)) |
		(near & w->spreads) << PORT_LOD_NEAR_CUBES;
}

/* Finds the stages whose level of detail has to be worked out at the pixels, and leaves the planes for that in w->planes, or
   NULL if there is none. */
static inline __attribute__((always_inline)) void port_raster_levels_begin(struct port_raster_wide *w)
{
	w->planes = NULL;
	if (!port_triangle_planes(w->triangle, w->pixel, &w->levels, w->spreads))
		return;
	/* without the stages of one colour, and the coordinates a cube map's
	   or a dot-product read's level comes from where no such level is
	   asked for */
	w->levels.stages &= ~w->alike;
	if (!w->points)
		w->levels.needs = w->spreads & ~w->alike;
	port_raster_near_levels(w);
	if (w->levels.stages || (w->levels.needs & ~(w->levels.needs >> PORT_LOD_NEAR_CUBES) & ((1u << PORT_TEXTURE_STAGES) - 1)))
		w->planes = &w->levels;
}

/* Prepares the triangle's colors, texture coordinates and levels of detail
   for drawing several pixels at a time. Normally this runs when the first
   pixel passes the depth and stencil tests. It also checks whether pixels
   can share a color or reuse texture reads. Only the wide path comes here.
   The function writes to NUMBERS despite the const qualifier. */
static __attribute__((noinline)) void port_raster_set_up(struct port_raster_wide const *numbers)
{
	struct port_raster_wide *w = (struct port_raster_wide *)numbers;
	port_raster_corner_inputs(w);
	w->late = 0;
	w->even = 0;
	w->dark_reach = PORT_DARK_UNASKED;
	w->still = PORT_STILL_NO;
	port_raster_interpolation_begin(w);
	port_raster_levels_begin(w);
	port_wide_triangle_begin(w->plan, w->band, w->pixel, w->planes);
	w->still = port_raster_still_of(w);
#if PORT_WIDE_EIGHT
	/* stages that step a texel a pixel, or another power of two */
	if (!w->perspective && w->right - w->left >= PORT_RASTER_EVEN_COLUMNS && w->bottom - w->top >= PORT_RASTER_EVEN_ROWS &&
		port_form() != PORT_FORM_FOUR)
		w->even = PORT_FORM_OF_EIGHT(even_begin)(w->plan, w->band, w->pixel, w->planes, w->triangle->texture[0],
			(float const (*)[4])&w->part_dx[4], (float const (*)[4])&w->part_dy[4], w->fx, w->fy, w->left, w->right,
			&w->even_least, &w->even_most, PORT_FORM_OF_EIGHT(even_places), w);
	if (w->even)
		w->even_dark = port_raster_even_dark(w);
#endif
}

/* Prefetches the depth word and the pixel at column LEFT, the box's first, for
   each of the box's rows in the band's first block. Another thread may have
   written them last. TOP and BOTTOM are the box's first and last row. */
static inline __attribute__((always_inline)) void port_raster_rows_ahead(struct port_target const *target,
	struct port_pixel_state const *pixel, unsigned band, unsigned bands, long left, long top, long bottom)
{
	long from = port_raster_first_row(top, band, bands, NULL);
	long past = from - from % PORT_RASTER_BAND_ROWS + PORT_RASTER_BAND_ROWS;
	for (; from <= bottom && from < past; from++)
	{
		if (pixel->depth || pixel->stencil)
			_mm_prefetch((char const *)pixel->depth_bits + (size_t)from * pixel->depth_pitch + (size_t)left * 4, _MM_HINT_T0);
		_mm_prefetch((char const *)target->bits + (size_t)from * target->pitch + (size_t)left * 4, _MM_HINT_T0);
	}
}

/* ---- a band's triangles, one after another ----

   port_raster_band_walk takes a band through a draw's triangles. For each it
   finds the corners' steps and the box (port_raster_walk_corners), then the
   distances and the depth's plane (port_raster_walk_distances), and hands the
   rows on: to graphics_raster_lanes.h where the draw's pixels go side by side,
   else to the plain way, a column after another (graphics_raster_plain.c). */

static void port_raster_walk_begin(struct port_raster_walk *k, struct port_target const *target, DWORD mask,
	struct port_pixel_state *pixel, struct port_pixel_plan *plan, unsigned band, unsigned bands, unsigned wide)
{
	struct port_raster_wide *w = &k->w;
	int c;
	w->target = target;
	w->pixel = pixel;
	w->plan = plan;
	w->mask = mask;
	w->band = band;
	w->bands = bands;
	w->reads = wide;
	w->test_bits = 0x3f;
	w->stencil_tests = 0;
	w->group_count = w->weighed_count = w->fog_used = 0;
	w->alike = wide && plan ? port_pixel_plan_alike(plan) : 0;
	w->groups = k->groups;
	w->x = k->x;
	w->y = k->y;
	w->order = k->order;
	w->carry = &k->carry;
	k->carry.pending = k->carry.used_count = 0;
	k->after = k->sent = ~0u;
	k->snap_fast = port_snap_fast();
	k->mode = port_corners_mode();
	k->counts = port_raster_counts();
	k->late = port_raster_late();
	if (pixel)
	{
		w->test_bits = port_raster_compare_bits(pixel->depth_function) |
			(port_raster_compare_bits(pixel->stencil_function) << 3);
		w->stencil_tests = pixel->stencil && (w->test_bits >> 3 != PORT_KEEPS_ALL ||
			(pixel->depth && pixel->stencil_depth_fail != D3DSTENCILOP_KEEP));
		w->group_count = port_pixel_groups_used(pixel, w->alike, k->groups, &w->weighed_count, &w->fog_used);
		for (c = 0; c < 4; c++)
			w->blend_constant[c] = (float)((pixel->blend_color >> (c == 3 ? 24 : 16 - 8 * c)) & 0xff) / 255.0f;
	}
	w->spreads = pixel ? port_pixel_spreads(pixel) : 0;
	/* the stipple pattern's rows, or none (a draw with no pixel stage goes
	   through the pattern too) */
	w->holes = port_raster_holes_held;
	w->half = k->mode != 2 && port_pixel_wide_mode() != 2 ? port_raster_half_of(target, pixel) : 0;
	w->color_alone = pixel && !w->half && !(pixel->depth && pixel->writes_depth) &&
		(!pixel->stencil || pixel->stencil_pass == D3DSTENCILOP_KEEP);
	/* With the counts asked for, every row is read in full, as a read that is left out is not counted. The check
	   leaves stretches out all the same: port_wide_compare allows for the reads that it misses. */
	w->dark_texels = wide && plan && !w->half && (!k->counts || port_pixel_wide_mode() == 2) &&
		port_pixel_plan_dark_texels(plan);
	w->dark_wait = w->dark_pause = 0;
	w->points = wide && plan ? port_pixel_plan_points(plan) : 1;
	k->coarse = wide && plan ? port_raster_coarse_serves(pixel) : 0;
	k->coarse_tries = k->coarse_finds = 0;
	if (k->coarse)
		port_raster_coarse_begin(band);
	/* the thread's rounding is the draw's, set before */
	k->nearest = port_pixel_rounds_nearest();
	k->checking = k->span = 0;
	k->pending = 0;
	k->plan = pixel && pixel->kill ? NULL : plan;
	if (plan)
	{
		port_pixel_plan_band(plan, band, pixel);
		k->checking = port_pixel_plan_checking(plan);
		k->span = k->plan && port_pixel_plan_spans(plan);
	}
}

/* Returns the index of the first triangle for this band at or after T,
   or the triangle count if none remains. Without band masks it returns T.
   With masks it skips triangles without reading them. It also looks ahead
   up to 63 more entries for the next triangle in this band. If it finds
   one, it prefetches its corner record and its three vertices because
   other threads wrote them. */
static inline unsigned port_raster_walk_next(struct port_raster_walk *k, unsigned t)
{
	struct port_band_triangles const *triangles = k->w.triangles;
	unsigned const count = triangles->count;
	unsigned next, most;
	if (!k->masks)
		return t;
	while (t < count && !(k->masks[2 * t] & k->bit))
		t++;
	if (t == count)
		return t;
	next = t + 1;
	most = t + 64 < count ? t + 64 : count;
	while (next < most && !(k->masks[2 * next] & k->bit))
		next++;
	k->after = next < most ? next : ~0u;
	if (next < most)
	{
		int i;
		for (i = 0; i < 3; i++)
		{
			char const *from = (char const *)&triangles->vertices[triangles->corners[next][i]];
			_mm_prefetch(from, _MM_HINT_T0);
			_mm_prefetch(from + 64, _MM_HINT_T0);
		}
		_mm_prefetch((char const *)&k->list[next], _MM_HINT_T0);
	}
	return t;
}

/* the corners' steps of triangle T, its area and its box, from the draw's list
   or worked out here; 0 when the band has nothing of it to draw */
static inline int port_raster_walk_corners(struct port_raster_walk *k, unsigned t)
{
	struct port_raster_wide *w = &k->w;
	struct port_triangle const *triangle = w->triangle;
	struct port_raster_corners const *listed = k->list ? &k->list[t] : NULL;
	int i, ok = 1;
	w->at = t;
	w->inputs_loaded = 0;
	port_band_triangle_places(w->triangle, w->triangles, t);
	w->perspective = port_triangle_perspective(triangle);
	/* with the depth test on w every corner is past the near plane
	   (port_clip_near); a corner at or behind the eye has no place */
	if (w->pixel && w->pixel->depth == 2 &&
		!(triangle->w[0] > 0.0f && triangle->w[1] > 0.0f && triangle->w[2] > 0.0f))
		return 0;
	if (listed && listed->kind == PORT_CORNERS_NO_STEP)
		return 0;
	for (i = 0; i < 3; i++)
	{
		if (listed)
		{
			k->x[i] = listed->x[i];
			k->y[i] = listed->y[i];
		}
		else
			ok &= port_snap_with(triangle->x[i], &k->x[i], k->snap_fast) &
				port_snap_with(triangle->y[i], &k->y[i], k->snap_fast);
	}
	if (!ok)
		return 0;
	w->area = listed ? listed->area : port_edge(k->x[0], k->y[0], k->x[1], k->y[1], k->x[2], k->y[2]);
	if (w->area == 0)
		return 0;
	/* turned clockwise: the edges' insides are positive */
	k->order[0] = 0;
	k->order[1] = w->area < 0 ? 2 : 1;
	k->order[2] = w->area < 0 ? 1 : 2;
	if (listed)
	{
		if (listed->kind == PORT_CORNERS_COUNTED)
		{
			port_raster_corner_inputs(w);
			port_raster_count_triangle(triangle, w->pixel, w->spreads);
		}
		if (listed->kind != PORT_CORNERS_DRAWN)
			return 0;
		w->left = listed->left;
		w->right = listed->right;
		w->top = listed->top;
		w->bottom = listed->bottom;
		return w->band != 0 || port_raster_band_rows(w->top, w->bottom, 0, w->bands);
	}
	return port_raster_box_of(k->x, k->y, k->x0, k->y0, k->x1, k->y1, &w->left, &w->top, &w->right, &w->bottom) &&
		port_raster_band_rows(w->top, w->bottom, w->band, w->bands);
}

/* the corners' distances, which every plane is made with, and the depth's
   plane: the window z, weighed on the screen as the colours, or one over w,
   which is what the screen weighs evenly for w */
static inline void port_raster_walk_distances(struct port_raster_wide *w)
{
	struct port_triangle const *triangle = w->triangle;
	struct port_pixel_state const *pixel = w->pixel;
	struct port_raster_sides const s = port_raster_sides_of(triangle);
	w->fx = s.x;
	w->fy = s.y;
	w->edges[0] = s.dx01;
	w->edges[1] = s.dy01;
	w->edges[2] = s.dx20;
	w->edges[3] = s.dy20;
	w->inverse = s.inverse;
	w->depth0 = w->dddx = w->dddy = 0.0f;
	if (!pixel || !pixel->depth)
		return;
	if (pixel->depth == 1)
	{
		/* the five numbers the backend's shader works from too, with the depth
		   offset (graphics_pixel.c) once for the whole triangle */
		float plane[5];
		port_triangle_z_plane(triangle, pixel, plane);
		w->depth0 = plane[0];
		w->dddx = plane[1];
		w->dddy = plane[2];
	}
	else
	{
		port_vec const at = { triangle->w[0], triangle->w[1], triangle->w[2], 1.0f }, d = port_vsplat(1.0f) / at;
		float const da01 = d[0] - d[1], da20 = d[2] - d[0];
		w->depth0 = d[0];
		w->dddx = (da01 * s.dy20 - s.dy01 * da20) * w->inverse;
		w->dddy = (da20 * s.dx01 - s.dx20 * da01) * w->inverse;
	}
}

/* Trims hidden blocks from the triangle's box on this band.
   Returns 0 if nothing remains, 1 if the box is unchanged, or 2 if smaller.
   After PORT_COARSE_TRIES attempts, the band stops testing for this draw
   if fewer than one box in 16 shrinks or disappears. */
static inline int port_raster_walk_hidden(struct port_raster_walk *k)
{
	struct port_raster_wide *w = &k->w;
	float const plane[5] = { w->depth0, w->dddx, w->dddy, w->fx, w->fy };
	long box[4] = { w->left, w->right, w->top, w->bottom };
	int const kept = port_raster_coarse_box(w->pixel, w->band, w->bands, plane, box, k->coarse);
	k->coarse_finds += kept != 1;
	if (++k->coarse_tries >= PORT_COARSE_TRIES && k->coarse_finds * 16 < k->coarse_tries)
		k->coarse = 0;
	w->left = box[0];
	w->right = box[1];
	w->top = box[2];
	w->bottom = box[3];
	return kept;
}

/* The plain and wide walks of a band take the same draw and rectangle. */
struct port_band_draw
{
	struct port_target const *target;
	struct port_band_triangles const *triangles;
	DWORD x0, y0, x1, y1, mask;
	struct port_pixel_state *pixel;
	struct port_pixel_plan *plan;
	unsigned band, bands;
	struct port_raster_corners const *list;
};

/* Draw the band's triangles once and return the number of pixels written.
   WIDE is 0 for the plain walk, else the inputs that the plan's spans read
   (port_pixel_plan_wide). */
static unsigned long port_raster_band_walk(struct port_band_draw const *draw, unsigned wide)
{
	struct port_target const *target = draw->target;
	struct port_pixel_state *pixel = draw->pixel;
	struct port_raster_corners const *list = draw->list;
	unsigned const band = draw->band, bands = draw->bands, count = draw->triangles->count;
	struct port_raster_walk walk;
	struct port_raster_wide *w = &walk.w;
	unsigned long written = 0;
	unsigned t;
	port_raster_walk_begin(&walk, target, draw->mask, pixel, draw->plan, band, bands, wide);
	w->triangles = draw->triangles;
	w->triangle = &walk.whole;
	walk.list = list;
	walk.masks = list && bands > 1 ? (unsigned const *)(void const *)port_raster_list_masks(list, count) + (band >> 5) : NULL;
	walk.bit = 1u << (band & 31);
	walk.x0 = draw->x0;
	walk.y0 = draw->y0;
	walk.x1 = draw->x1;
	walk.y1 = draw->y1;
	for (t = port_raster_walk_next(&walk, 0); t < count; t = port_raster_walk_next(&walk, t + 1))
	{
		int first;
		if (!port_raster_walk_corners(&walk, t))
			continue;
		/* a triangle's counts are made by the band of its first row, so each
		   one with pixels is counted once */
		first = band == (bands < 2 ? 0u : (unsigned)(((unsigned long)w->top / PORT_RASTER_BAND_ROWS) % bands));
		/* the first of the band's rows of the box, their depth words and
		   pixels on their way while the planes are worked out */
		if (wide && bands > 1 && walk.sent != t)
			port_raster_rows_ahead(target, pixel, band, bands, w->left, w->top, w->bottom);
		port_raster_walk_distances(w);
		if (w->alike || walk.counts)
			port_raster_corner_inputs(w);
		/* several columns at a time, where the triangle's pixels all have
		   their depth words; else a column after another */
		if (!wide || ((pixel->depth || pixel->stencil) &&
				(w->right >= (long)pixel->depth_width || w->bottom >= (long)pixel->depth_height)) ||
			(w->alike && !port_raster_alike_holds(w->triangle, w->perspective, w->alike)))
		{
			if (walk.carry.pending)
				written += port_raster_carry_out(w);
			w->top = port_raster_first_row(w->top, band, bands, NULL);
			port_raster_corner_inputs(w);
			written += port_raster_triangle_plain(&walk, first);
			continue;
		}
		if (walk.counts && first)
			port_raster_count_triangle(w->triangle, pixel, w->spreads);
		if (walk.coarse && !port_raster_walk_hidden(&walk))
			continue;
		w->late = 1;
		if (!walk.late)
			port_raster_set_up(w);
		/* the next triangle's rows too, while this one is drawn (its place in
		   the list is here by now) */
		if (walk.after != ~0u && list[walk.after].kind == PORT_CORNERS_DRAWN)
		{
			struct port_raster_corners const *next = &list[walk.after];
			port_raster_rows_ahead(target, pixel, band, bands, next->left, next->top, next->bottom);
			walk.sent = walk.after;
		}
		written += PORT_FORM(rows)(w);
	}
	if (walk.carry.pending)
		written += port_raster_carry_out(w);
	return written;
}

/* Copies the counts that a band's walk makes from COUNTS into GET, or, if PUT
   is not NULL, from PUT back into COUNTS. PORT_WIDE_COUNT_WEIGHED is the index
   of mip_weighed among them. */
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

/* The check keeps two copies of just this band's rows. Each saved row
   holds the rectangle's colour bytes followed by a full depth row, if any. */
struct port_band_rows
{
	BYTE *original, *plain;
	size_t color_bytes, depth_bytes;
	DWORD depth_rows;
};

/* Return 1 for the rows this band must save and compare. */
static inline __attribute__((always_inline)) int port_wide_owns_row(struct port_band_draw const *draw, DWORD row)
{
	return draw->bands < 2 || (row / PORT_RASTER_BAND_ROWS) % draw->bands == draw->band;
}

/* Allocate both copies. On failure the caller draws the band only once. */
static inline __attribute__((always_inline)) int port_wide_allocate_rows(struct port_band_draw const *draw,
	struct port_band_rows *rows)
{
	struct port_pixel_state const *pixel = draw->pixel;
	size_t count = 0, bytes;
	DWORD row;
	rows->color_bytes = (size_t)(draw->x1 - draw->x0) * 4;
	rows->depth_bytes = pixel->depth || pixel->stencil ? (size_t)pixel->depth_width * 4 : 0;
	rows->depth_rows = pixel->depth || pixel->stencil ? pixel->depth_height : 0;
	for (row = draw->y0; row < draw->y1; row++)
		count += port_wide_owns_row(draw, row);
	bytes = count * (rows->color_bytes + rows->depth_bytes);
	rows->original = malloc(2 * bytes + 1);
	if (!rows->original)
		return 0;
	rows->plain = rows->original + bytes;
	return 1;
}

struct port_band_row
{
	DWORD next;
	size_t offset;
	BYTE *color, *depth, *original, *plain;
};

/* Locate the next row owned by this band in both live and saved buffers. */
static inline __attribute__((always_inline)) int port_wide_next_row(struct port_band_draw const *draw,
	struct port_band_rows const *rows, struct port_band_row *row)
{
	while (row->next < draw->y1)
	{
		DWORD y = row->next++;
		if (!port_wide_owns_row(draw, y))
			continue;
		row->color = draw->target->bits + (size_t)y * draw->target->pitch + (size_t)draw->x0 * 4;
		row->depth = y < rows->depth_rows ? draw->pixel->depth_bits + (size_t)y * draw->pixel->depth_pitch : NULL;
		row->original = rows->original + row->offset;
		row->plain = rows->plain + row->offset;
		row->offset += rows->color_bytes + rows->depth_bytes;
		return 1;
	}
	return 0;
}

/* Save the colour and any depth bytes of a live row. */
static inline __attribute__((always_inline)) void port_wide_save_row(struct port_band_rows const *rows,
	struct port_band_row const *row, BYTE *to)
{
	memcpy(to, row->color, rows->color_bytes);
	if (row->depth)
		memcpy(to + rows->color_bytes, row->depth, rows->depth_bytes);
}

/* Put one saved row back into the draw's targets. */
static inline __attribute__((always_inline)) void port_wide_restore_row(struct port_band_rows const *rows,
	struct port_band_row const *row, BYTE const *from)
{
	memcpy(row->color, from, rows->color_bytes);
	if (row->depth)
		memcpy(row->depth, from + rows->color_bytes, rows->depth_bytes);
}

enum
{
	PORT_DIFFERENT_COLOUR = 1, PORT_DIFFERENT_DEPTH = 2, PORT_DIFFERENT_PIXELS = 4, PORT_DIFFERENT_COUNTS = 8
};

/* Compare the wide walk with the plain walk and return a mask of
   differences in color, depth and counters. Zero means they agree.
   The caller compares the number of pixels written separately.
   Restore the plain walk's pixels and counters. If a stage has a
   single color or texels that can leave a pixel as it is, keep the wide
   walk's mip_weighed count, as it need not combine two texture levels. */
static inline __attribute__((always_inline)) int port_wide_compare(struct port_band_draw const *draw,
	struct port_band_rows const *rows, unsigned long plain_counts[PORT_WIDE_COUNTS])
{
	struct port_band_row row = { .next = draw->y0 };
	unsigned long wide_counts[PORT_WIDE_COUNTS];
	int differs = 0;
	while (port_wide_next_row(draw, rows, &row))
	{
		if (memcmp(row.plain, row.color, rows->color_bytes) != 0)
			differs |= PORT_DIFFERENT_COLOUR;
		if (row.depth && memcmp(row.plain + rows->color_bytes, row.depth, rows->depth_bytes) != 0)
			differs |= PORT_DIFFERENT_DEPTH;
	}
	port_wide_counts(draw->pixel->counts, wide_counts, NULL);
	/* A stage of one colour weighs no two levels, and pixels that stay as they are need not read any. Keep the wide count
	   for them. */
	if (port_pixel_plan_alike(draw->plan) || port_pixel_plan_dark_texels(draw->plan))
		plain_counts[PORT_WIDE_COUNT_WEIGHED] = wide_counts[PORT_WIDE_COUNT_WEIGHED];
	if (memcmp(plain_counts, wide_counts, sizeof(wide_counts)) != 0)
		differs |= PORT_DIFFERENT_COUNTS;
	row = (struct port_band_row){ .next = draw->y0 };
	while (port_wide_next_row(draw, rows, &row))
		port_wide_restore_row(rows, &row, row.plain);
	port_wide_counts(draw->pixel->counts, NULL, plain_counts);
	return differs;
}

/* Count the check and report the first twenty differences and periodic totals. */
static inline __attribute__((always_inline)) void port_wide_report_band(struct port_band_draw const *draw,
	unsigned reads, unsigned long plain, unsigned long wide, int differs)
{
	struct port_pixel_state const *pixel = draw->pixel;
	__atomic_add_fetch(&port_wide_checked_pixels, plain, __ATOMIC_RELAXED);
	if (differs && __atomic_add_fetch(&port_wide_different, 1, __ATOMIC_RELAXED) <= 20)
		fprintf(stderr, "graphics: raster wide check: band %u of %u, %u triangles, differs in%s%s%s%s (modes %lu %lu %lu %lu, "
			"kinds %d %d %d %d, depth %d, blend %d %lx %lx, alpha test %d, reads %x, written %lu %lu)\n",
			draw->band, draw->bands, draw->triangles->count,
			differs & PORT_DIFFERENT_COLOUR ? " colour" : "", differs & PORT_DIFFERENT_DEPTH ? " depth" : "",
			differs & PORT_DIFFERENT_PIXELS ? " pixels" : "", differs & PORT_DIFFERENT_COUNTS ? " counts" : "",
			(unsigned long)pixel->texture_modes[0], (unsigned long)pixel->texture_modes[1],
			(unsigned long)pixel->texture_modes[2], (unsigned long)pixel->texture_modes[3],
			pixel->samplers[0].kind, pixel->samplers[1].kind, pixel->samplers[2].kind, pixel->samplers[3].kind,
			pixel->depth, pixel->blend, (unsigned long)pixel->source_factor, (unsigned long)pixel->destination_factor,
			pixel->alpha_test, reads, plain, wide);
	{
		unsigned long checked = __atomic_add_fetch(&port_wide_checked, 1, __ATOMIC_RELAXED);
		if (checked == 1)
			atexit(port_wide_last_report);
		if ((checked & 0xffffu) == 0)
			port_wide_report("");
	}
}

/* Compares the two walks from the same initial bytes and counters.
   Leaves the plain walk's pixels in place and returns its pixel count.
   If the saved rows cannot be allocated, only the plain walk runs. */
static inline __attribute__((always_inline)) unsigned long port_wide_check_band(struct port_band_draw const *draw,
	unsigned reads)
{
	struct port_band_rows rows;
	struct port_band_row row = { .next = draw->y0 };
	unsigned long before[PORT_WIDE_COUNTS], plain_counts[PORT_WIDE_COUNTS], plain, wide;
	int differs;
	if (!port_wide_allocate_rows(draw, &rows))
		return port_raster_band_walk(draw, 0);
	while (port_wide_next_row(draw, &rows, &row))
		port_wide_save_row(&rows, &row, row.original);
	port_wide_counts(draw->pixel->counts, before, NULL);
	plain = port_raster_band_walk(draw, 0);
	port_wide_counts(draw->pixel->counts, plain_counts, NULL);
	row = (struct port_band_row){ .next = draw->y0 };
	while (port_wide_next_row(draw, &rows, &row))
	{
		port_wide_save_row(&rows, &row, row.plain);
		port_wide_restore_row(&rows, &row, row.original);
	}
	port_wide_counts(draw->pixel->counts, NULL, before);
	wide = port_raster_band_walk(draw, reads);
	differs = port_wide_compare(draw, &rows, plain_counts);
	if (wide != plain)
		differs |= PORT_DIFFERENT_PIXELS;
	free(rows.original);
	port_wide_report_band(draw, reads, plain, wide, differs);
	return plain;
}

/* Draws the triangles on one band's rows and returns the number of
   pixels written. It processes several columns at once when the plan
   and draw state allow it. HALO2_PORT_PIXEL_WIDE=check compares both
   walks from the same initial bytes when the wide walk is available.
   The check leaves the plain walk's pixels in place and returns its
   pixel count. */
unsigned long port_raster_band(struct port_target const *target, struct port_band_triangles const *triangles,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	struct port_pixel_plan *plan, unsigned band, unsigned bands, struct port_raster_corners const *list)
{
	unsigned reads = plan && pixel && !port_close_map && !pixel->stencil_late && port_corners_mode() == 1 ?
		port_pixel_plan_wide(plan) : 0;
	struct port_band_draw const draw = { target, triangles, x0, y0, x1, y1, mask, pixel, plan, band, bands, list };
	if (reads && port_pixel_wide_mode() == 2 && x0 < x1 && y0 < y1)
		return port_wide_check_band(&draw, reads);
	return port_raster_band_walk(&draw, reads);
}

/* Device operations used by every vector form below. */
enum
{
	PORT_STENCIL_INCREMENT_SATURATE = 0x1e02,
	PORT_STENCIL_DECREMENT_SATURATE = 0x1e03,
	PORT_STENCIL_INVERT = 0x150a,
	PORT_STENCIL_INCREMENT_WRAP = 0x8507,
	PORT_STENCIL_DECREMENT_WRAP = 0x8508
};

/* the band walk's rows in each form */
#define PORT_WIDE_LANES 4
#include "graphics_raster_lanes.h"
#undef PORT_WIDE_LANES
#define PORT_WIDE_LANES 8
#if PORT_WIDE_AVX2
PORT_BUILT_FOR("avx2,popcnt")
#include "graphics_raster_lanes.h"
PORT_BUILT_END
#endif
#if PORT_WIDE_EIGHT
#define PORT_WIDE_HALVES
PORT_BUILT_FOR("sse4.1")
#include "graphics_raster_lanes.h"
PORT_BUILT_END
#undef PORT_WIDE_HALVES
#endif
#undef PORT_WIDE_LANES

port_raster_covers port_raster_covers_of_form(void)
{
	return PORT_FORM(covered);
}
