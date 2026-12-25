/* port/graphics/graphics_stages.h: what the files of the software drawing
   share with each other and with no one else (graphics.h has what the rest of
   the port calls):

     graphics_triangles.c   a draw's vertices become triangles
     graphics_raster.c      which pixels they cover, the queue and the threads
     graphics_pixel.c       a pixel's textures, colour program, tests, blend

   The last two work on several pixels side by side. Those parts are written
   once, in graphics_raster_lanes.h and graphics_pixel_lanes.h, and built in
   the forms that graphics_lanes.h lists. */

#ifndef PORT_GRAPHICS_STAGES_H
#define PORT_GRAPHICS_STAGES_H

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <emmintrin.h>
#include "graphics.h"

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

/* the nearest whole number as the rounding in force has it. A value that is no
   number gives the lowest one, as it does on a PC by itself (on ARM it would be
   0): an alpha or a depth of that kind has to fail the same tests everywhere */
static inline __attribute__((always_inline)) long port_whole_of(float value)
{
	return value == value ? lrintf(value) : -2147483647L - 1;
}

/* REPORT called at the end of the run, for a check's last counts. The whole
   game ends its process before any destructor runs (port/link/start.cpp), but
   what is given to atexit once it has started does run, so a check gives its
   report when its setting is first read. TOLD, the check's own, keeps two
   threads that read it at once from giving it twice. */
static inline void port_at_end(void (*report)(void), int *told)
{
	if (!__atomic_exchange_n(told, 1, __ATOMIC_RELAXED))
		atexit(report);
}

/* ---- the forms the pixels are worked in (graphics_lanes.h) ---- */

enum port_form { PORT_FORM_FOUR, PORT_FORM_HALVES, PORT_FORM_EIGHT };
enum port_form port_form(void);

/* WHAT done for each form that is built, by the letter in its functions'
   names; and the function NAME of the form in use. Some parts exist for eight
   pixels alone: those ask for the form first */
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

/* ---- what the raster stage asks of the pixel stage (graphics_pixel.c) ---- */

int port_pixel_wide_mode(void);
unsigned port_pixel_plan_wide(struct port_pixel_plan const *plan);
void port_pixel_plan_dark(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD mask);
unsigned port_pixel_spreads(struct port_pixel_state const *state);
DWORD port_pixel_plan_near(struct port_pixel_plan const *plan, struct port_lod_planes const *planes, long left, long right,
	long top, long bottom);
void port_pixel_plan_walk_alone(struct port_pixel_plan *plan);
int port_pixel_plan_rows_apart(struct port_pixel_plan const *plan);
unsigned port_pixel_plan_alike(struct port_pixel_plan const *plan);
int port_pixel_plan_points(struct port_pixel_plan const *plan);
/* a span's levels of detail at once: each pixel's inputs kept as it comes,
   then the span's levels worked out together and its textures read */
int port_pixel_plan_span_waits(struct port_pixel_plan const *plan);
void port_pixel_plan_span_wait(struct port_pixel_plan *plan, unsigned band, unsigned lane, float const diffuse[4],
	float const specular[4], float const texture[4][4], float fog);
void port_pixel_plan_span_lods(struct port_pixel_plan *plan, unsigned band, unsigned lanes,
	struct port_pixel_state *state, struct port_lod_planes const *planes, long const columns[], long row);

#define PORT_PIXEL_FORM(form) \
	int port_wide##form##_levels(struct port_pixel_plan const *plan, struct port_pixel_state const *state, \
		struct port_lod_planes const *planes, int const *columns, int const *rows, void *levels); \
	void port_wide##form##_shade(struct port_pixel_plan *plan, unsigned band, unsigned lanes, \
		struct port_pixel_state *state, void const *inputs, void const *levels, void *colours); \
	void port_wide##form##_span(struct port_pixel_plan *plan, unsigned band, unsigned lanes, \
		struct port_pixel_state *state, struct port_lod_planes const *planes, int const *columns, int const *rows, \
		void const *inputs, void *colours);
#define PORT_PIXEL_FORM_OF_EIGHT(form) \
	int port_wide##form##_even_begin(struct port_pixel_plan const *plan, unsigned band, \
		struct port_pixel_state const *state, struct port_lod_planes const *planes, float const (*corner)[4], \
		float const (*across)[4], float const (*down)[4], float fx, float fy, long left, long right, long *least, \
		long *most, void (*places)(void const *of, long column, long row, void *inputs), void const *of); \
	int port_wide##form##_even_shade(struct port_pixel_plan *plan, unsigned band, struct port_pixel_state *state, \
		long column, long row, void const *inputs, void *colours);
PORT_EACH_FORM(PORT_PIXEL_FORM)
PORT_EACH_FORM_OF_EIGHT(PORT_PIXEL_FORM_OF_EIGHT)
#undef PORT_PIXEL_FORM
#undef PORT_PIXEL_FORM_OF_EIGHT

/* ---- what the queue's notes ask of graphics_triangles.c ---- */

/* the line of the queue's notes about the triangles left out before they
   were put together (graphics_triangles.c) */
void port_triangles_note(void);

#endif
