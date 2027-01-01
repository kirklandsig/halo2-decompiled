/* port/graphics/graphics_stages.h: what the files of the software drawing
   share with each other. The shaders also include this through graphics_plan.h.
   graphics_raster.h and graphics_pixel.h have what the rest of the device calls.

     graphics_triangles.c   a draw's vertices become triangles;
                            graphics_triangles_internal.h names its other files
     graphics_planes.c      a triangle's numbers before any of its pixels
     graphics_queue.c       draws wait here for the threads that draw them;
                            graphics_queue.h names the queue's other files
     graphics_raster.c      which pixels of a band the triangles cover;
                            graphics_raster_internal.h names its other files
     graphics_pixel.c       a pixel's textures, color program, tests, blend;
                            graphics_plan.h names the pixel stage's other files

   The last two stages work on several pixels side by side. Those parts are
   written once, in graphics_raster_lanes.h and graphics_pixel_lanes.h, and
   built in the forms that graphics_lanes.h lists.

   Start with port_raster_band, which draws one band of a draw. What stands
   above it is what a band reads. Below it come the stipple pattern, the
   test for a draw that reads its own target, and what the raster stage
   asks of the pixel stage. */

#ifndef PORT_GRAPHICS_STAGES_H
#define PORT_GRAPHICS_STAGES_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <emmintrin.h>
#include "graphics_target.h"

/* the forms of eight pixels that this processor may have: with AVX2, and by
   halves */
#if defined(__i386__) || defined(__x86_64__)
#include <immintrin.h>
#include <tmmintrin.h>   /* (on Windows clang's immintrin.h leaves these out) */
#include <smmintrin.h>
#include <avxintrin.h>
#include <avx2intrin.h>
#include <fmaintrin.h>
#define PORT_WIDE_AVX2 1
#define PORT_WIDE_EIGHT 1
/* what is built for a form that not every PC has: from here to PORT_BUILT_END */
#define PORT_BUILT_FOR(steps) _Pragma(PORT_TEXT(clang attribute push(__attribute__((target(steps))), apply_to = function)))
#define PORT_BUILT_END _Pragma("clang attribute pop")
#define PORT_TEXT(...) #__VA_ARGS__
#elif defined(__aarch64__)
#include "graphics_neon.h"
#define PORT_WIDE_AVX2 0
#define PORT_WIDE_EIGHT 1
#define PORT_BUILT_FOR(steps)
#define PORT_BUILT_END
#else
#define PORT_WIDE_AVX2 0
#define PORT_WIDE_EIGHT 0
#endif
#if PORT_WIDE_EIGHT
#include "graphics_halves.h"
#endif

/* four floats, four whole numbers */
typedef float port_vec __attribute__((vector_size(16)));
typedef int port_ivec __attribute__((vector_size(16)));

static inline __attribute__((always_inline)) port_vec port_vsplat(float x)
{
	port_vec v = { x, x, x, x };
	return v;
}

static inline __attribute__((always_inline)) port_vec port_vload(float const *p)
{
	port_vec v;
	memcpy(&v, p, sizeof(v));
	return v;
}

/* Round to a whole number in the current rounding mode. For NaN, x86 gives
   the lowest signed 32-bit value and ARM gives zero. Use the x86 result
   so alpha tests and combiner multiplexers agree with the lane code. */
static inline __attribute__((always_inline)) long port_whole_of(float value)
{
	return value == value ? lrintf(value) : -2147483647L - 1;
}

/* Register REPORT once so it prints the check's final counts at exit.
   port_link_end exits before the game's static destructors run (port/link/start.cpp).
   Functions registered with atexit after startup still run, so each
   check registers its report when it first reads its setting.
   Each report has its own TOLD flag so two threads cannot register
   the same report twice. */
static inline void port_at_end(void (*report)(void), int *told)
{
	if (!__atomic_exchange_n(told, 1, __ATOMIC_RELAXED))
		atexit(report);
}

/* ---- the forms the pixels are worked in (graphics_lanes.h) ---- */

enum port_form { PORT_FORM_FOUR, PORT_FORM_HALVES, PORT_FORM_EIGHT };
enum port_form port_form(void);

/* PORT_EACH_FORM expands WHAT once for each form we build.
   The suffix is 4 for four pixels, h for eight in two groups of four,
   and 8 for eight with AVX2. PORT_FORM selects the function named NAME
   for the current form.
   The OF_EIGHT macros cover only the two eight-pixel forms. Check that
   port_form() is not PORT_FORM_FOUR before calling PORT_FORM_OF_EIGHT. */
#if PORT_WIDE_AVX2
#define PORT_EACH_FORM_OF_EIGHT(what) what(h) what(8)
#define PORT_FORM_OF_EIGHT(name) (port_form() == PORT_FORM_HALVES ? port_wideh_##name : port_wide8_##name)
#elif PORT_WIDE_EIGHT
#define PORT_EACH_FORM_OF_EIGHT(what) what(h)
#define PORT_FORM_OF_EIGHT(name) port_wideh_##name
#else
#define PORT_EACH_FORM_OF_EIGHT(what)
#endif
#define PORT_EACH_FORM(what) what(4) PORT_EACH_FORM_OF_EIGHT(what)
#if PORT_WIDE_EIGHT
#define PORT_FORM(name) (port_form() == PORT_FORM_FOUR ? port_wide4_##name : PORT_FORM_OF_EIGHT(name))
#else
#define PORT_FORM(name) port_wide4_##name
#endif

/* ---- a triangle's numbers (graphics_planes.c) ---- */

/* port_snap_fast returns 1 when fast conversion is enabled and both
   the processor and SSE round to nearest.
   port_snap_library returns lrintf(steps). In check mode it also compares
   that result with the SSE conversion when both round to nearest. */
int port_snap_fast(void);
long port_snap_library(float steps);

/* Exclusive bound in pixels before conversion to fixed-point raster steps. */
#define PORT_RASTER_COORDINATE_LIMIT 1048576.0f

/* Convert the window coordinate VALUE to fixed-point steps, PORT_RASTER_STEP to a
   pixel, and write them to *OUT. A pixel's center falls on a whole number of pixels.
   Return 1, or 0 with *OUT unchanged when VALUE is NaN or too far out to work on.
   FAST is port_snap_fast's answer, which the rasterizer takes once for each band of
   a draw. It selects the SSE unit's conversion (within a long's range) instead of
   the library's call. */
static inline __attribute__((always_inline)) int port_snap_with(float value, long *out, int fast)
{
	float offset, steps;
	if (!(fabsf(value) < PORT_RASTER_COORDINATE_LIMIT))
		return 0;
	/* in single precision, then to a whole step with the rounding
	   in force (normally to the nearest, ties to even) */
	offset = value - 0.5f;
	steps = offset * (float)PORT_RASTER_STEP;
	*out = fast ? (long)_mm_cvtss_si32(_mm_set_ss(steps)) : port_snap_library(steps);
	return 1;
}

/* the edge from a to b at p: positive on the side the triangle is when its
   corners turn clockwise on the screen (y downwards) */
static inline long long port_edge(long ax, long ay, long bx, long by, long px, long py)
{
	return (long long)(bx - ax) * (py - ay) - (long long)(by - ay) * (px - ax);
}

/* an edge whose centers on it are drawn: a top edge (level, the
   triangle below it) or a left edge (going up the screen, the triangle to
   its right), for a triangle turned clockwise */
static inline int port_top_left(long ax, long ay, long bx, long by)
{
	return (ay == by && bx > ax) || by < ay;
}

/* the parts the pixel stage weighs besides the color: the second color,
   then four stages of four texture coordinates, then the fog factor */
#define PORT_PIXEL_PARTS 21
#define PORT_PIXEL_FOG_PART 20

static inline float const *port_part(struct port_triangle const *triangle, int corner, int part)
{
	if (part < 4)
		return &triangle->specular[corner][part];
	if (part == PORT_PIXEL_FOG_PART)
		return &triangle->fog[corner];
	return &triangle->texture[corner][(part - 4) / 4][(part - 4) % 4];
}

/* Build the planes used to find the texture level of detail at each pixel.
   Return 1 if any planes are needed, 0 otherwise. In addition to the stages
   covered by port_triangle_lod_planes, include the stages marked in SPREADS
   on every triangle. port_pixel_spreads marks stages that may take several
   texture samples. */
int port_triangle_planes(struct port_triangle const *triangle, struct port_pixel_state const *state,
	struct port_lod_planes *planes, unsigned spreads);

struct port_plane_sides
{
	float x0, y0, dx01, dy01, dx20, dy20, inverse;
};

/* Returns the numbers that every plane of the triangle is made with: the
   first corner's place less half a pixel, the corners' distances (corner 0
   less corner 1, corner 2 less corner 0) and the reciprocal of the plane
   denominator, or 0 if the denominator is zero. The denominator has the
   opposite sign from port_edge's result for corners 0, 1 and 2.
   Each corner loses its half pixel before the subtraction. */
static inline __attribute__((always_inline)) struct port_plane_sides port_plane_sides_of(struct port_triangle const *t)
{
	struct port_plane_sides s;
	float twice;
	s.x0 = t->x[0] - 0.5f;
	s.y0 = t->y[0] - 0.5f;
	s.dx01 = s.x0 - (t->x[1] - 0.5f);
	s.dy01 = s.y0 - (t->y[1] - 0.5f);
	s.dx20 = (t->x[2] - 0.5f) - s.x0;
	s.dy20 = (t->y[2] - 0.5f) - s.y0;
	twice = s.dx01 * s.dy20 - s.dx20 * s.dy01;
	s.inverse = twice != 0.0f ? 1.0f / twice : 0.0f;
	return s;
}

/* ---- a draw's part of one band (graphics_raster.c) ---- */

/* A band is a share of a target's rows that one thread at a time draws. Blocks of
   PORT_RASTER_BAND_ROWS rows go to the bands in turn. This is the most bands there
   can be: a mask of bands has a bit for each. */
#define PORT_RASTER_BANDS 64
/* The rows of one block. Tall blocks are cheaper, because a triangle's planes and a
   draw's state, constants and tiles are set up again in every band they reach. But a
   target of 480 rows has only 30 blocks of 16, so more than 30 threads would find no
   band of their own. */
#define PORT_RASTER_BAND_ROWS 16

static inline int port_raster_owns_row(unsigned long row, unsigned band, unsigned bands)
{
	return bands < 2 || (row / PORT_RASTER_BAND_ROWS) % bands == band;
}

/* the bands that the rows TOP to BOTTOM (at or above 0) fall in, a bit each */
static inline unsigned long long port_raster_rows_bands(long top, long bottom, unsigned bands)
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

/* a draw's vertex as the bands read it, 128 bytes (its first numbers as port_vertex_out has them) */
struct port_band_vertex
{
	float x, y, z, w;
	float color[4], specular[4];
	float texture[PORT_TEXTURE_STAGES][4];
	float fog;
	float unused[3];
};

/* a draw's triangles as the bands read them: each by its three corners' numbers among the vertices, which it shares
   with others (graphics_queue_triangles.c) */
struct port_band_triangles
{
	struct port_band_vertex const *vertices;
	unsigned const (*corners)[3];
	unsigned count;
};

/* whether corners with these w are weighed through 1/w: all in front of the eye, and not all as far */
static inline __attribute__((always_inline)) int port_weighs_perspective(float w0, float w1, float w2)
{
	return w0 > 0.0f && w1 > 0.0f && w2 > 0.0f && !(w0 == w1 && w1 == w2);
}

/* Write the places of triangle T's corners into OUT. */
static inline __attribute__((always_inline)) void port_band_triangle_places(struct port_triangle *out,
	struct port_band_triangles const *triangles, unsigned t)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		struct port_band_vertex const *v = &triangles->vertices[triangles->corners[t][i]];
		out->x[i] = v->x;
		out->y[i] = v->y;
		out->z[i] = v->z;
		out->w[i] = v->w;
	}
}

/* Write what the pixels weigh between triangle T's corners into OUT: colors, texture coordinates and fog. */
static inline __attribute__((always_inline)) void port_band_triangle_inputs(struct port_triangle *out,
	struct port_band_triangles const *triangles, unsigned t)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		struct port_band_vertex const *v = &triangles->vertices[triangles->corners[t][i]];
		memcpy(out->color[i], v->color, sizeof(out->color[i]));
		memcpy(out->specular[i], v->specular, sizeof(out->specular[i]));
		memcpy(out->texture[i], v->texture, sizeof(out->texture[i]));
		out->fog[i] = v->fog;
	}
}

/* Write triangle T into OUT in full. */
static inline __attribute__((always_inline)) void port_band_triangle(struct port_triangle *out,
	struct port_band_triangles const *triangles, unsigned t)
{
	port_band_triangle_places(out, triangles, t);
	port_band_triangle_inputs(out, triangles, t);
}

/* port_raster_bands_of returns a mask of the bands the draw may reach,
   one bit per band. The target's rows are divided among BANDS bands.
   *WEIGHED counts triangles that use 1/w and have valid coordinates
   and nonzero area, even outside the rectangle.
   The rectangle is the part of the target the draw may write: columns X0
   to X1 and rows Y0 to Y1, without column X1 and row Y1 themselves.
   With LIST, the function saves work for the bands by recording the
   corners and combining the individual triangle masks. Without LIST,
   it includes every band in the draw's enclosing box.
   Supply port_raster_list_bytes(count) bytes for LIST or pass NULL.
   If the size is zero, pass NULL. */
struct port_raster_corners;
size_t port_raster_list_bytes(unsigned count);
unsigned long long port_raster_bands_of(struct port_target const *target, struct port_band_triangles const *triangles,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, struct port_pixel_state const *pixel, struct port_pixel_plan const *plan,
	unsigned bands, struct port_raster_corners *list, unsigned long *weighed);
/* Draw the triangles on the rows of band BAND and return the visibility count,
   including passing pixels whose colors stay unchanged. The rectangle is as for
   port_raster_bands_of. MASK selects the color bytes to write. PIXEL and its
   counts are the caller's own for the band. The calling thread must hold
   the draw's rounding, fog and stipple pattern. */
unsigned long port_raster_band(struct port_target const *target, struct port_band_triangles const *triangles,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel, struct port_pixel_plan *plan,
	unsigned band, unsigned bands, struct port_raster_corners const *list);

/* port_raster_holes_of copies the stipple pattern into HOLES in raster order
   if it is enabled and has holes. Otherwise it clears ON.
   port_raster_holes_hold selects the pattern for the calling thread.
   It keeps a pointer to the rows, so keep them valid while the thread
   uses them. NULL or a pattern with ON clear means no holes. */
struct port_raster_holes
{
	int on;
	DWORD rows[32];
};
void port_raster_holes_of(struct port_raster_holes *holes);
void port_raster_holes_hold(struct port_raster_holes const *holes);

/* port_raster_stage_bytes returns the extent in bytes that the stage
   may read, measured from the start of its texture.
   port_raster_own_texel returns 1 if it can prove that each pixel reads
   only its own texel from the target. Only a draw of at most
   PORT_OWN_TRIANGLES triangles can.
   port_raster_plan_own disables the wide walk if a texture overlaps the
   color target unless each pixel reads only its own texel. Overlap with
   the depth buffer disables it for depth writes or any stencil test. */
#define PORT_OWN_TRIANGLES 8
size_t port_raster_stage_bytes(struct port_sampler const *sampler);
int port_raster_own_texel(struct port_target const *target, struct port_pixel_state const *pixel, unsigned stage,
	struct port_triangle const *triangles, unsigned count);
void port_raster_plan_own(struct port_pixel_plan *plan, struct port_target const *target,
	struct port_pixel_state const *pixel, struct port_band_triangles const *triangles);

/* ---- what the raster stage asks of the pixel stage (graphics_plan.c, graphics_wide.c) ---- */

/* port_pixel_plan_wide returns 0 if the plan does not use the wide walk.
   Otherwise it sets bit 0 and marks the inputs the span reads. V0 and V1
   mark the first and second colors. Shift PORT_WIDE_READS_R left by the
   stage number to test for that stage's third texture coordinate. */
#define PORT_WIDE_READS_V0 2u
#define PORT_WIDE_READS_V1 4u
#define PORT_WIDE_READS_R 16u
/* a pixel's alpha when the alpha test on a texel leaves the pixel out.
   The texel's alpha is at least -PORT_ALPHA_KILLED and less than PORT_ALPHA_KILLED.
   The marker is a NaN of a kind no sum, product or bound ever makes. */
#define PORT_PIXEL_LEFT_OUT 0x7fa05a5au
/* port_pixel_plan_near marks stages that can use texture level 0 throughout
   the box, including its edges. A flat texture uses bit stage. A cube map
   uses bit stage + PORT_LOD_NEAR_CUBES. For a clear bit, decide per pixel. */
#define PORT_LOD_NEAR_CUBES 8
/* a span's levels of detail are a vector a stage, and after the four stages'
   three more a stage for those that take several reads: each lane's count (a
   whole number), and its step along u and along v */
#define PORT_PIXEL_LEVELS (4 * PORT_TEXTURE_STAGES)

/* Split 1/255 so the first product is exact for every byte. The AVX2
   texture reader fuses it with the addition. The rasterizer uses two products. */
#define PORT_WIDE_MOST (257.0f / 65536.0f)
#define PORT_WIDE_REST ((float)(1.0 / 255.0 - PORT_WIDE_MOST))

/* What port_pixel_code_mode and port_pixel_wide_mode return when their
   settings ask for a check. The code check runs the four-pixel code
   against C. The wide check draws a nonempty band both ways when the
   wide walk is available and it can save the rows (graphics_raster.c).
   It also compares cached eight-pixel programs and their descriptions
   with a fresh build. */
enum { PORT_PIXEL_CODE_CHECK = 2, PORT_PIXEL_WIDE_CHECK = 2 };

/* port_pixel_wide_mode returns 0 if the wide walk is off, 1 if it is on
   and 2 if comparison is on (HALO2_PORT_PIXEL_WIDE). The check draws eligible
   bands both ways and compares them when it can save their rows.
   port_pixel_plan_dark finds, once a draw, which texels and vertex colors make the
   blend leave a pixel as it is. MASK selects the target channels the draw writes.
   port_pixel_spreads returns a bit for each stage that may take several reads a pixel.
   port_pixel_plan_walk_alone disables the wide walk. The plain walk can still shade spans of four.
   port_pixel_plan_alike returns a bit for each stage the plan recognizes as having a one-color texture.
   port_pixel_plan_points returns nonzero if a triangle's planes have to be kept for
   cube maps and dot-product reads. */
int port_pixel_wide_mode(void);
unsigned port_pixel_plan_wide(struct port_pixel_plan const *plan);
void port_pixel_plan_dark(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD mask);
unsigned port_pixel_spreads(struct port_pixel_state const *state);
DWORD port_pixel_plan_near(struct port_pixel_plan const *plan, struct port_lod_planes const *planes, long left, long right,
	long top, long bottom);
void port_pixel_plan_walk_alone(struct port_pixel_plan *plan);
unsigned port_pixel_plan_alike(struct port_pixel_plan const *plan);
int port_pixel_plan_points(struct port_pixel_plan const *plan);
/* a span's levels of detail at once: each pixel's inputs kept as it comes,
   then the span's levels worked out together and its textures read */
void port_pixel_plan_span_wait(unsigned band, unsigned lane, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog);
void port_pixel_plan_span_lods(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, long const columns[], long row);

/* port_pixel_plan_dark_by returns a mask of inputs that can prove a pass
   leaves the pixel's color unchanged. Bits 0 through 3 select components
   of the first color. Bits 4 through 7 select components of the second.
   For either color, all selected components must be zero. A color with
   no bits set cannot prove this. PORT_DARK_TEXELS means the texels of
   a single stage can prove it. Return 0 if none of these tests apply. */
#define PORT_DARK_SECOND 4
#define PORT_DARK_TEXELS 256u
unsigned port_pixel_plan_dark_by(struct port_pixel_plan const *plan);
/* port_pixel_plan_dark_texels returns 1 if the plan has a zero test
   and no stage that must always be read. The zero test can use a vertex
   color alone.
   port_wide_dark_stages returns a mask for one stage or a pair whose
   texels proved that every lane kept its color in the last group
   tested by PORT_W(textures_dark) on this band.
   It returns 0 if the band keeps no such test for reuse. */
int port_pixel_plan_dark_texels(struct port_pixel_plan const *plan);
unsigned port_wide_dark_stages(unsigned band);

/* how a pass's shading of eight pixels ended: not at all, so they go the longer way; with their colors; or
   with every one to stay as it is, and no colors */
enum port_even_end { PORT_EVEN_REFUSED, PORT_EVEN_SHADED, PORT_EVEN_UNCHANGED };

/* Prepare a triangle's texture levels of detail for one band.
   Call this before the first group of the triangle in that band.
   PLANES supplies the levels that vary by pixel. Pass NULL if none vary.
   The band keeps the pointer for use by _levels and _span.

   _levels returns the band's PORT_PIXEL_LEVELS vectors for a group.
   Copy any values you need to keep before the next group or triangle
   reuses the band's storage. _levels returns NULL if a stage reads an
   earlier stage's texel. It also does if the distance that a level is
   chosen by, a direction in a cube map or its change is a NaN. Use _span
   for that group. */
void port_wide_triangle_begin(struct port_pixel_plan const *plan, unsigned band, struct port_pixel_state const *state,
	struct port_lod_planes const *planes);
/* _shade and _span return 1 when port_pixel_plan_dark shows that every
   pixel keeps its color. Depth and stencil writes may still be needed.
   On this return, all output colors are zero so the caller can still
   blend and copy pixels for a draw that repeats rows (port_raster_half_of). */
#define PORT_PIXEL_FORM(form) \
	void const *port_wide##form##_levels(struct port_pixel_plan const *plan, unsigned band, int const *columns, \
		int const *rows); \
	int port_wide##form##_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes, \
		struct port_pixel_state *state, void const *inputs, void const *levels, void *colors); \
	int port_wide##form##_span(struct port_pixel_plan *plan, unsigned band, unsigned lanes, \
		struct port_pixel_state *state, int const *columns, int const *rows, void const *inputs, void *colors);
/* The _even functions shade a screen pass eight adjacent pixels at a time and reuse its
   texture reads (graphics_pixel_lanes_passes.h).

   _even_begin prepares a triangle. CORNER holds each stage's texture coordinates at
   (FX, FY). ACROSS and DOWN hold their changes per pixel. LEFT and RIGHT are the
   triangle's columns. PLACES, called with OF, gives the raster stage's own inputs for
   eight pixels. Keep OF valid until the triangle's last _even_shade.
   It returns 0 if the pass has to go the longer way. Otherwise bit 0 is set
   and a group may start at the columns from *LEAST to *MOST. For PORT_WIDE_FED,
   bits 2 and 3 ask for the coordinates of stages 1 and 2 in INPUTS.

   _even_unchanged counts consecutive groups of eight pixels whose texels
   alone prove that their colors stay unchanged. Start at COLUMN on ROW.
   Stop at the first group that fails the test or after COUNT groups.
   The colors and fog must be finite.

   _dark_way returns the fraction of the distance in texels from LEFT
   to RIGHT on ROW over which the pixels keep their colors. It returns
   1 for the whole distance and 0 if it cannot prove any of it.
   Perspective can make this fraction differ from the fraction of pixels.
   FIRST and LAST hold the groups' inputs at the two ends. The texels at
   LEFT must already prove that the first group keeps its colors.
   Both ends must lie in the triangle. For each stage whose coordinates
   the rasterizer interpolates, q must equal 1 at every corner.
   The absolute values of u and v at those corners must not exceed REACH.

   _even_shade shades the group at COLUMN. TEXELS_TELL lets the texels say that the
   group stays as it is, for a draw that writes nothing but color. */
#define PORT_PIXEL_FORM_OF_EIGHT(form) \
	int port_wide##form##_even_begin(struct port_pixel_plan const *plan, unsigned band, \
		struct port_pixel_state const *state, struct port_lod_planes const *planes, float const (*corner)[4], \
		float const (*across)[4], float const (*down)[4], float fx, float fy, long left, long right, long *least, \
		long *most, void (*places)(void const *of, long column, long row, void *inputs), void const *of); \
	unsigned port_wide##form##_even_unchanged(unsigned band, long column, long row, unsigned count); \
	float port_wide##form##_dark_way(struct port_pixel_plan const *plan, unsigned band, long left, long right, \
		long row, void const *first, void const *last, float reach); \
	enum port_even_end port_wide##form##_even_shade(struct port_pixel_plan *plan, unsigned band, \
		struct port_pixel_state *state, long column, long row, int texels_tell, void const *inputs, void *colors);
PORT_EACH_FORM(PORT_PIXEL_FORM)
PORT_EACH_FORM_OF_EIGHT(PORT_PIXEL_FORM_OF_EIGHT)
#undef PORT_PIXEL_FORM
#undef PORT_PIXEL_FORM_OF_EIGHT

/* ---- what the queue tells the kept levels (graphics_kept.c) ---- */

void port_pixel_kept_moved(void);                             /* the memory may have changed anywhere */
void port_pixel_kept_changes(void const *bits, size_t bytes);  /* some memory may change */
void port_pixel_kept_written(void const *bits, size_t bytes);  /* a draw, clear or copy may write this range */
void port_pixel_kept_beat(void);                              /* one more draw, clear or copy */
void port_pixel_kept_tidy(unsigned long queued, unsigned long drawn);
int port_pixel_kept_none(void);                               /* 1 until a level or a written range is kept */
void port_pixel_kept_report(FILE *out);

#endif
