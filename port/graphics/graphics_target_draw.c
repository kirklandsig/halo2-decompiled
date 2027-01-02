/* port/graphics/graphics_target_draw.c turns a draw's vertices into triangles and sends them to Vulkan
   (graphics_vulkan.c) or the software queue (graphics_queue.c). Start at port_target_draw near the end.

   port_target_draw_on first tries to name each triangle by three vertex indices (graphics_triangles_named.c).
   When that route gives the draw back, it writes out each triangle in full (graphics_triangles.c).
   A draw's vertices may come with x, y, z and w alone (port_target_takes_unfinished). The first route
   works out the other results only for the vertices of triangles that it cuts or keeps (port_named_finish).
   The second does so for every vertex (port_vertices_finish_all).
   Both routes clip and cull triangles, round corners to the pixel coverage grid and check which triangles
   lie outside the draw's rectangle. */

#define _GNU_SOURCE
#include <emmintrin.h>   /* the corners' step four at a time */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_target_internal.h"
#include "graphics_triangles_internal.h"
#include "graphics_vulkan.h"
#include "graphics_look.h"
#include "graphics_visibility.h"
#include "graphics_time.h"
#include "graphics_passed.h"

/* ---- drawing in the memory ---- */

/* the bytes of the color word a draw may write: D3DRS_COLORWRITEENABLE has a bit for each (the game sets 0x1010101
   for all four, and 0x10101 for the colors without the alpha, which is the top byte) */
static DWORD port_write_mask(void)
{
	return (D3D__RenderState[D3DRS_COLORWRITEENABLE] & PORT_WRITE_RGBA) * 0xffu;
}

/* Counts the pixels that pass the software draw's tests and reports them to the visibility test
   (graphics_visibility.c). Set answer to 1 when software supplies the test result.
   Set it to 0 for a check against the backend's count. While a visibility test counts,
   a draw keeps its triangles if all of them lie outside the rectangle. */
static void port_target_drawn(unsigned long pixels, int answer)
{
	if (answer)
		port_visibility_log_draw(PORT_VISIBILITY_DRAWN, 0);
	port_target_counts.pixels += pixels;
	port_visibility_software(pixels, answer);
}

/* Logs a memory allocation failure for a draw. If only the places check runs out of memory,
   the draw can still proceed. */
static void port_target_no_memory(void)
{
	port_graphics_note("graphics: no memory for a draw: what it draws is missing from the picture");
}

/* Draws the list with the software rasterizer inside the rectangle AT: left, top, right and bottom, the last two
   exclusive. Returns the pixels drawn, or 0 where the count comes later or there was no memory for the draw.
   A swizzled target is drawn in a copy of its pixels in rows, which goes back to the memory in the swizzled order */
static unsigned long port_target_raster(struct port_target const *target, struct port_triangle_list const *list,
	DWORD const at[4], DWORD mask, struct port_pixel_state *pixel)
{
	struct port_target rows;
	unsigned long pixels;
	port_time_enter(PORT_TIME_RASTER);
	int const ready = !target->swizzled || port_swizzled_open(target, &rows);
	if (ready)
		pixels = port_raster_list(target->swizzled ? &rows : target, list, at[0], at[1], at[2], at[3], mask, pixel);
	else
	{
		port_target_no_memory();
		port_target_counts.undrawn++;
		pixels = 0;
	}
	/* Count the draw even on failure. The copy back expects this epoch and advances it again. */
	port_memory_changes();
	if (ready && target->swizzled)
		port_swizzled_close(target, &rows);
	port_time_leave();
	return pixels;
}

/* Draw in software and use its pixel count as the visibility answer. */
static inline __attribute__((always_inline)) void port_draw_in_memory(struct port_target const *target,
	struct port_triangle_list const *list, DWORD const at[4], DWORD mask, struct port_pixel_state *pixel)
{
	port_target_drawn(port_target_raster(target, list, at, mask, pixel), 1);
	port_target_counts.software_draws++;
}

/* Draws in the memory, by the software path, what the backend did not take (pixel: NULL for no pixel stage). First it
   asks for the backend's newer pixels in memory for every texture the draw reads, for its target and,
   if depth or stencil is on, for its depth buffer */
static void port_target_software(struct port_target const *target, struct port_triangle_list const *list, DWORD const at[4],
	DWORD mask, struct port_pixel_state *pixel)
{
	if (pixel)
	{
		DWORD stage, level;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			/* to the texture's last byte, as another target may lie over a later face, level or row of it */
			struct port_sampler const *read = &pixel->samplers[stage];
			DWORD span = read->size;
			if (!read->on || !read->bits)
				continue;
			for (level = 1; level < read->mip_levels; level++)
				if (read->mips[level].offset + read->mips[level].size > span)
					span = read->mips[level].offset + read->mips[level].size;
			if (read->cube)
				span += 5 * read->face_bytes;
			port_vulkan_memory_range(read->physical, span, PORT_DOWNLOAD_TEXTURE, 0);
		}
	}
	port_vulkan_memory_range(target->physical, target->pitch * target->height, PORT_DOWNLOAD_SOFTWARE, 1);
	port_pixel_counts.software_for_backend++;
	if (pixel && (pixel->depth || pixel->stencil))
		port_vulkan_memory_range(pixel->depth_physical, pixel->depth_pitch * pixel->depth_height, PORT_DOWNLOAD_SOFTWARE, 1);
	port_draw_in_memory(target, list, at, mask, pixel);
}

/* ---- the triangles cut ---- */

struct port_target_list
{
	struct port_triangle *at;
	unsigned room;
};

/* Makes room in the list for the requested number of triangles. Logs the failure and returns 0 if memory runs out. */
static int port_target_list_for(struct port_target_list *list, unsigned count)
{
	struct port_triangle *more;
	if (list->room >= count)
		return 1;
	more = realloc(list->at, (size_t)count * sizeof(*more));
	if (!more)
	{
		port_target_no_memory();
		return 0;
	}
	list->at = more;
	list->room = count;
	return 1;
}

/* a cut's triangles become the draw's: the two lists trade places */
static void port_target_swap(struct port_target_list *one, struct port_target_list *other)
{
	struct port_target_list const list = *one;
	*one = *other;
	*other = list;
}

/* Returns 1 when some corner's w is short of near or NaN, the same test as port_clip_w's. On 0 port_clip_near would
   give the same list back */
static int port_near_cut_needed(struct port_triangle const *triangles, unsigned count, float near)
{
	unsigned t;
	int inside[3];
	for (t = 0; t < count; t++)
		if (!port_triangle_at_or_beyond(&triangles[t], near, inside))
			return 1;
	return 0;
}

/* Cuts the triangles as the draw's depth test asks, for both paths alike (graphics_triangles_cut.c), and returns how
   many there are then. Sets *room to 0 where there was no memory for them, else to 1. By pixel->depth:

   - D3DZB_USEW (2), the test on w: at the near plane, where a corner lies short of it;
   - PORT_DEPTH_WINDOW_Z (1), the test on z: at the depth's range, 0 to the largest, unless D3DRS_DEPTHCLIPCONTROL
     holds depths at its ends
     (port_depth_culled). The game's light passes ask for the cut as they draw the casters into the shadow map
     (shadow_map_states_begin), except that object shadows use clamping. The cut takes away what lies at or
     behind the eye too;
   - PORT_DEPTH_DISABLED (0), no test: at the eye's plane (w at PORT_EYE_NEAR), and a triangle with a corner of no
     finite place is left out.
     The game gives many with a corner at or behind the eye, which would be drawn through infinity. */
static unsigned port_target_cut(struct port_target_list *triangles, unsigned made, struct port_pixel_state const *pixel,
	int *room)
{
	static struct port_target_list cut, between;
	float const near = pixel->depth_near > 0.0f ? pixel->depth_near : 1.0f;
	unsigned i;
	*room = 1;
	if (pixel->depth == D3DZB_USEW && port_near_cut_needed(triangles->at, made, near))
	{
		if (!(*room = port_target_list_for(&cut, 2 * made)))
			return 0;
		made = port_clip_near(triangles->at, made, cut.at, near);
	}
	else if (pixel->depth == PORT_DEPTH_WINDOW_Z && port_depth_culled())
	{
		if (!(*room = port_target_list_for(&cut, 8 * made) && port_target_list_for(&between, 4 * made)))
			return 0;
		made = port_clip_depth_range(triangles->at, made, cut.at, between.at, (float)PORT_DEPTH_MAX);
	}
	else if (pixel->depth == PORT_DEPTH_DISABLED && port_eye_cut_needed(triangles->at, made))
	{
		if (!(*room = port_target_list_for(&cut, 2 * made)))
			return 0;
		made = port_clip_eye(triangles->at, made, cut.at);
	}
	else
	{
		/* With z clamped, count triangles with any w that fails the positive test. */
		for (i = 0; pixel->depth == PORT_DEPTH_WINDOW_Z && i < made; i++)
			if (!port_triangle_in_front(&triangles->at[i]))
				port_pixel_counts.behind_eye_z++;
		return made;
	}
	port_target_swap(triangles, &cut);
	return made;
}

/* Cuts triangles with a corner far outside the window at the guard lines
   (graphics_triangles_cut.c), for both paths alike. The cut requires finite coordinates
   and positive w at every corner. */
static unsigned port_target_cut_guard(struct port_target_list *triangles, unsigned made)
{
	static struct port_target_list guarded;
	unsigned const cuts = port_guard_count(triangles->at, made, PORT_GUARD);
	if (!cuts)
		return made;
	if (!port_target_list_for(&guarded, made + 4 * cuts))
	{
		port_target_counts.undrawn++;
		return 0;
	}
	made = port_clip_guard(triangles->at, made, guarded.at, PORT_GUARD);
	port_target_swap(triangles, &guarded);
	return made;
}

/* ---- the triangles beside the draw's rectangle ---- */

/* The outside test can leave out triangles before dispatch, or skip the draw if all are outside.
   The game gives many: whole objects beside the view.

   A triangle goes where its three corners lie more than a pixel outside the same side of the rectangle. A pixel is
   drawn where its middle lies in the triangle, so neither path has one there, however the corners are rounded. This
   holds for a corner at or behind the eye too: the cuts above leave none with no depth test and on w, and on z both
   paths draw at the corners' places in the window. A coordinate that is NaN rules out neither side on its axis.

   The list is packed only where about one in eight or more go, since the kept triangles after the first one left
   out are moved. A draw that a visibility test counts keeps its list where all would go, so that the test has its answer.

   With the backend's check on, software draws the whole list (port_outside_whole) when the backend takes the
   draw or all triangles are removed. If the backend declines the draw, software draws the shortened list.

   HALO2_PORT_OUTSIDE: unset or 1 enables this test. 0 disables it. -1: not read yet */
static int port_outside_mode = -1;

/* triangles left out, draws with no triangles left */
static unsigned long port_outside_counts[2];
/* the whole list of the draw at hand, for the check */
static struct port_triangle *port_outside_whole;
static unsigned port_outside_room, port_outside_count;   /* the count: 0 where the draw's own list is the whole */

static int port_outside_on(void)
{
	if (port_outside_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_OUTSIDE");
		port_outside_mode = !(v && !strcmp(v, "0"));
	}
	return port_outside_mode;
}

/* Sets whether to remove triangles outside the draw's rectangle and returns the previous setting.
   A nonzero mode enables removal. outside_test.cpp uses the return value to restore the setting. */
int port_outside_choose(int mode)
{
	int const before = port_outside_on();
	port_outside_mode = mode != 0;
	return before;
}

void port_outside_counts_of(unsigned long counts[2])
{
	counts[0] = port_outside_counts[0];
	counts[1] = port_outside_counts[1];
}

static int port_triangle_outside(struct port_triangle const *t, float left, float top, float right, float bottom)
{
	return (t->x[0] < left && t->x[1] < left && t->x[2] < left) || (t->x[0] > right && t->x[1] > right && t->x[2] > right) ||
		(t->y[0] < top && t->y[1] < top && t->y[2] < top) || (t->y[0] > bottom && t->y[1] > bottom && t->y[2] > bottom);
}

/* Remove outside triangles only when enough go to justify packing the list.
   A visibility test needs a draw even when every triangle is outside. */
static inline __attribute__((always_inline)) int port_remove_outside(unsigned out, unsigned count)
{
	return out && out >= count / 8 && (out != count || !port_visibility_serial());
}

/* the triangles of the list left to draw, packed at its start */
static unsigned port_target_inside(struct port_triangle *triangles, unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	float const left = (float)x0 - 1.0f, top = (float)y0 - 1.0f, right = (float)x1 + 1.0f, bottom = (float)y1 + 1.0f;
	unsigned t, first = count, out = 0, made;
	port_outside_count = 0;
	if (!port_outside_on())
		return count;
	for (t = 0; t < count; t++)
		if (port_triangle_outside(&triangles[t], left, top, right, bottom))
		{
			if (!out++)
				first = t;
		}
	if (!port_remove_outside(out, count))
		return count;
	if (port_vulkan_on() && port_vulkan_checking())
	{
		if (port_outside_room < count)
		{
			struct port_triangle *more = realloc(port_outside_whole, (size_t)count * sizeof(*more));
			if (!more)
				return count;
			port_outside_whole = more;
			port_outside_room = count;
		}
		memcpy(port_outside_whole, triangles, (size_t)count * sizeof(*triangles));
		port_outside_count = count;
	}
	port_outside_counts[0] += out;
	if (out == count)
	{
		port_outside_counts[1]++;
		return 0;
	}
	for (made = first, t = first + 1; t < count; t++)
		if (!port_triangle_outside(&triangles[t], left, top, right, bottom))
			triangles[made++] = triangles[t];
	return made;
}

/* ---- the corners as both paths take them ---- */

/* each corner moved to the 1/256 step that both rasterizers cover pixels by (port_raster_snap_corners; a place too far
   out stays as it is). So the planes of the depth, the colors and the coordinates go through the same corners the
   pixels are chosen by. Otherwise a thin triangle's pixels would lie outside its planes' corners, with a depth up to a
   tenth of the range off */
static void port_target_step_corners(struct port_triangle *triangles, unsigned count)
{
	typedef char port_triangle_places_in_a_row[offsetof(struct port_triangle, y) == 12 &&
		offsetof(struct port_triangle, z) == 24 ? 1 : -1];
	unsigned i;
	(void)sizeof(port_triangle_places_in_a_row);
	for (i = 0; i < count; i++)
	{
		/* x of the three corners and y of the first; y of the other two */
		__m128 a = _mm_loadu_ps(triangles[i].x), b = _mm_castpd_ps(_mm_load_sd((double const *)&triangles[i].y[1]));
		_mm_storeu_ps(triangles[i].x, port_step_in_range(a));
		_mm_store_sd((double *)&triangles[i].y[1], _mm_castps_pd(port_step_in_range(b)));
	}
}

/* Each unit of D3DRS_ZBIAS subtracts one depth step and a quarter of the largest
   depth slope. Clamp z at zero. Change w only for a positive result at or beyond
   the near plane. Both paths take the same corners.
   The game uses 1 for placed shapes and 8 in immediate_draw_begin_world. */
static void port_target_bias(struct port_triangle *triangles, unsigned count, struct port_pixel_state const *pixel, DWORD bias)
{
	int const use_w = pixel->depth == D3DZB_USEW;
	unsigned t, k;
	for (t = 0; t < count; t++)
	{
		struct port_triangle *g = &triangles[t];
		float at[3], x1 = g->x[1] - g->x[0], y1 = g->y[1] - g->y[0], x2 = g->x[2] - g->x[0], y2 = g->y[2] - g->y[0];
		float const twice = x1 * y2 - x2 * y1;
		float across, down, slope;
		for (k = 0; k < 3; k++)
			at[k] = use_w ? 1.0f / g->w[k] : g->z[k];
		across = ((at[1] - at[0]) * y2 - (at[2] - at[0]) * y1) / twice;
		down = ((at[2] - at[0]) * x1 - (at[1] - at[0]) * x2) / twice;
		slope = fabsf(across) > fabsf(down) ? fabsf(across) : fabsf(down);
		/* A triangle with no area or a missing depth may have no finite slope. */
		if (!(slope < 1.0e30f))
			slope = 0.0f;
		for (k = 0; k < 3; k++)
		{
			/* The plane gives the slope of 1/w. Multiply by w squared for the
			   magnitude of the slope of w at this corner. */
			float const depth = use_w ? g->w[k] : g->z[k];
			float const change = use_w ? depth * depth * slope : slope;
			float const nearer = depth - (float)bias * (1.0f + 0.25f * change);
			if (use_w)
			{
				if (nearer >= pixel->depth_near && nearer > 0.0f)
					g->w[k] = nearer;
			}
			else
				g->z[k] = nearer < 0.0f ? 0.0f : nearer;
		}
	}
}

/* Replace a nonfinite texture component at all three corners before interpolation.
   Otherwise a single infinity or NaN can make the two paths disagree. A shadow can turn the floor
   black on one path and leave it unchanged on the other.

   The port's choice, for both paths (docs/picture_rules.md): that part of the coordinate lies, at all three corners, far
   before the texture's first texel, and each address mode answers as for any place out there. (The border mode gives the
   border's color, which for the shadow is the white that darkens nothing.) The fourth part, which divides the others,
   becomes 1. Only stages with an enabled sampler are checked. */
#define PORT_TARGET_NOWHERE -1073741824.0f

static __attribute__((noinline)) void port_fix_stage_coordinates(struct port_triangle *t, unsigned stage)
{
	unsigned part;
	for (part = 0; part < 4; part++)
		if (!isfinite(t->texture[0][stage][part]) || !isfinite(t->texture[1][stage][part]) ||
			!isfinite(t->texture[2][stage][part]))
			t->texture[0][stage][part] = t->texture[1][stage][part] = t->texture[2][stage][part] =
				part == 3 ? 1.0f : PORT_TARGET_NOWHERE;
	port_graphics_note("graphics: a texture coordinate that is no number was read as a place off the texture");
}

static void port_fix_texture_coordinates(struct port_triangle *triangles, unsigned count, struct port_pixel_state const *pixel)
{
	unsigned stage, i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (!pixel->samplers[stage].on)
			continue;
		for (i = 0; i < count; i++)
		{
			__m128 a = _mm_loadu_ps(triangles[i].texture[0][stage]), b = _mm_loadu_ps(triangles[i].texture[1][stage]);
			__m128 c = _mm_loadu_ps(triangles[i].texture[2][stage]);
			/* Subtracting a value from itself gives zero for finite values and NaN otherwise. */
			a = _mm_add_ps(_mm_sub_ps(a, a), _mm_add_ps(_mm_sub_ps(b, b), _mm_sub_ps(c, c)));
			if (__builtin_expect(_mm_movemask_ps(_mm_cmpunord_ps(a, a)) != 0, 0))
				port_fix_stage_coordinates(&triangles[i], stage);
		}
	}
}

/* ---- the triangles to the path that draws them ---- */

enum port_draw_result { PORT_DRAW_FALLBACK, PORT_DRAW_DISPATCHED };

/* Send the triangles to the active drawing path. Return PORT_DRAW_FALLBACK only when
   Vulkan declines the draw and port_target_software takes over.
   With pixel_on set to 0 the software path gets no pixel stage.
   When Vulkan is on it gets the first chance at each dispatched draw so one rasterizer
   can write the depths that a later test compares for equality. */
static enum port_draw_result port_target_dispatch(struct port_target const *target, struct port_triangle_list const *list,
	DWORD const at[4], DWORD mask, struct port_pixel_state *state, int pixel_on)
{
	struct port_pixel_state *pixel = pixel_on ? state : NULL;
	int done;
	if (__builtin_expect(port_look_active, 0))
		port_look_draw(target, list, at, mask, state);
	if (!port_vulkan_on())
	{
		port_draw_in_memory(target, list, at, mask, pixel);
		return PORT_DRAW_DISPATCHED;
	}
	done = list->triangles ?
		port_vulkan_pixel_draw(target, list->triangles, list->count, at[0], at[1], at[2], at[3], mask, state) :
		port_vulkan_pixel_draw_places(target, list->vertices, list->used, list->corners, list->count, at[0], at[1], at[2], at[3], mask,
			state);
	if (done <= 0)
	{
		struct port_triangle_list rest = *list;
		if (done < 0)
		{
			unsigned const first = (unsigned)-done;
			if (port_vulkan_checking())
			{
				/* The card supplies the visibility count for these triangles. */
				rest.count = first;
				port_target_drawn(port_target_raster(target, &rest, at, mask, pixel), 0);
				port_vulkan_software_drew(target, at[0], at[1], at[2], at[3], state);
			}
			if (rest.triangles)
				rest.triangles += first;
			else
				rest.corners += first;
			rest.count = list->count - first;
		}
		port_target_software(target, &rest, at, mask, pixel);
		return PORT_DRAW_FALLBACK;
	}
	port_target_counts.backend_draws++;
	port_visibility_log_draw(PORT_VISIBILITY_DRAWN, 0);
	if (done == 2)
	{
		/* the check wants the same draw in the memory */
		struct port_triangle_list const whole = { port_outside_whole, NULL, NULL, port_outside_count, 0 };
		port_target_drawn(port_target_raster(target, port_outside_count ? &whole : list, at, mask, pixel), 0);
		port_target_counts.software_draws++;
		port_vulkan_software_drew(target, at[0], at[1], at[2], at[3], state);
	}
	return PORT_DRAW_DISPATCHED;
}

/* ---- a draw's vertices ---- */

/* the different vertices, USED of them in an array of ROOM, and the COUNT corners that name them:
   by their numbers in ORDER, or (NULL) each once, in a row */
struct port_target_vertices
{
	struct port_vertex_out *at;
	unsigned const *order;
	unsigned used, room, count;
};

/* each corner's vertex, one after another; NULL with no memory */
static struct port_vertex_out const *port_target_corners(struct port_target_vertices const *vertices)
{
	static struct port_vertex_out *list;
	static unsigned room;
	unsigned i;
	if (!vertices->order)
		return vertices->at;
	if (room < vertices->count)
	{
		struct port_vertex_out *more = realloc(list, (size_t)vertices->count * sizeof(*more));
		if (!more)
		{
			port_target_no_memory();
			return NULL;
		}
		list = more;
		room = vertices->count;
	}
	for (i = 0; i < vertices->count; i++)
		list[i] = vertices->at[vertices->order[i]];
	return list;
}

/* ---- a draw by its triangles' places ----

   Written out, a triangle takes 348 bytes, and most of its time goes into writing and reading them. So
   port_assemble_named (graphics_triangles_named.c) names each by its three corners' numbers among the
   draw's vertices, its *places*, already cut, culled and stepped. Normally the backend reads the
   vertices themselves, and the software path copies those that are named into its queue. A nonfinite
   texture coordinate on an active stage calls for full triangles so each can be fixed separately.
   The draw is the same: the same triangles in the same order, the same ones left out beside the
   rectangle, the same counts.

   Every triangle of a draw is written out here where that call gives the draw back, where the draw has a
   depth bias (a triangle's own slope) or colors for the back (a vertex has two colors there), and with
   the backend's check on. The check draws the whole list in memory unless the backend declines the draw.

   HALO2_PORT_PLACES: unset or 1 enables places. 0 writes out every draw's triangles. In check
   mode the full triangles are drawn. Where both lists are made, the check compares them byte for
   byte and compares the counts of cuts and culls. -1: not read yet */
#define PORT_PLACES_CHECK 2
static int port_places_mode = -1;
static unsigned long port_places_counts[PORT_PLACES_COUNTS];

static void port_places_report(void)
{
	fprintf(stderr, "graphics: triangle places check: %lu draws made both ways, %lu different\n",
		port_places_counts[PORT_PLACES_COMPARED], port_places_counts[PORT_PLACES_DIFFERENT]);
}

int port_target_places_on(void)
{
	if (port_places_mode < 0)
	{
		port_places_mode = port_graphics_check_mode(getenv("HALO2_PORT_PLACES"));
		if (port_places_mode == PORT_PLACES_CHECK)
			atexit(port_places_report);
	}
	return port_places_mode;
}

/* whether to try naming triangles by their places, including for the places check */
static int port_places_fit(D3DPRIMITIVETYPE primitive, unsigned count)
{
	return port_target_places_on() && !port_two_sided() && !(port_vulkan_on() && port_vulkan_checking()) &&
		!D3D__RenderState[D3DRS_ZBIAS] && port_primitive_culled(primitive) && count >= 3;
}

/* Returns 1 if the caller can supply just x, y, z and w for each vertex. The draw finishes the vertices
   it needs. The places check needs complete vertices because it also builds full triangles from them. */
int port_target_takes_unfinished(D3DPRIMITIVETYPE primitive, unsigned count)
{
	return port_places_fit(primitive, count) && port_places_mode != PORT_PLACES_CHECK;
}

void port_target_places_counts(unsigned long counts[PORT_PLACES_COUNTS])
{
	int i;
	for (i = 0; i < PORT_PLACES_COUNTS; i++)
		counts[i] = port_places_counts[i];
}

/* Applies port_target_inside's rule to the list of vertex indices and returns the number of triangles left.
   A triangle can be dropped when all its corners lie past the same side of the draw's rectangle. */
static unsigned port_places_inside(struct port_named_triangles const *named)
{
	if (!port_outside_on() || !port_remove_outside(named->past, named->count))
		return named->count;
	port_outside_counts[0] += named->past;
	if (named->past == named->count)
	{
		port_outside_counts[1]++;
		return 0;
	}
	return port_named_inside(named);
}

/* the first COUNT triangles of the places written out; 0 with no memory */
static int port_places_written(struct port_named_triangles const *named, unsigned count,
	struct port_vertex_out const *vertices, struct port_pixel_state const *pixel, struct port_target_list *out)
{
	unsigned i;
	if (!port_target_list_for(out, count))
		return 0;
	for (i = 0; i < count; i++)
		port_triangle_of_places(&out->at[i], vertices, named->corners[i]);
	/* (a coordinate of NaN is a matter of the whole triangle, which shares its corners with others) */
	if (named->nowhere)
		port_fix_texture_coordinates(out->at, count, pixel);
	return 1;
}

/* the first COUNT triangles of the places drawn */
static void port_places_draw(struct port_named_triangles const *named, unsigned count, struct port_vertex_out const *vertices,
	struct port_target const *target, DWORD const at[4], DWORD mask, struct port_pixel_state *pixel, int pixel_on)
{
	static struct port_target_list written;
	struct port_triangle_list list = { NULL, vertices, (unsigned const (*)[3])named->corners, count,
		named->used };
	port_places_counts[PORT_PLACES_DRAWS]++;
	port_places_counts[PORT_PLACES_TRIANGLES] += count;
	if (named->nowhere)
	{
		if (!port_places_written(named, count, vertices, pixel, &written))
		{
			port_target_counts.undrawn++;
			return;
		}
		list.triangles = written.at;
	}
	if (port_target_dispatch(target, &list, at, mask, pixel, pixel_on) == PORT_DRAW_FALLBACK)
		port_places_counts[PORT_PLACES_SOFTWARE]++;
}

/* The places check keeps the triangles built from vertex indices and the counts from that assembly.
   It compares these with the result of building full triangles directly. */
static struct
{
	int asked;                            /* 1 where there is something to compare */
	struct port_target_list triangles;
	unsigned count;
	struct port_triangle_counts counts;   /* once they were made */
} port_places_reference;

/* Builds the reference list for the places check by expanding the vertex indices into full triangles.
   Restore the original vertices and counts so the other assembly starts with the same inputs. */
static void port_prepare_places_reference(D3DPRIMITIVETYPE primitive, struct port_target_vertices const *vertices,
	struct port_pixel_state const *pixel, int pixel_on, DWORD const at[4])
{
	static struct port_vertex_out *kept;
	static unsigned room;
	unsigned long const outside[2] = { port_outside_counts[0], port_outside_counts[1] };
	struct port_named_triangles named;
	struct port_triangle_counts before;
	if (room < vertices->used)
	{
		struct port_vertex_out *more = realloc(kept, (size_t)vertices->used * sizeof(*more));
		if (!more)
			return;
		kept = more;
		room = vertices->used;
	}
	memcpy(kept, vertices->at, (size_t)vertices->used * sizeof(*kept));
	port_triangle_counts_read(&before);
	if (!port_assemble_named(primitive, vertices->at, vertices->used, vertices->room, vertices->order, vertices->count, pixel,
		pixel_on, at, &named))
		return;
	port_triangle_counts_read(&port_places_reference.counts);
	port_places_reference.count = port_places_inside(&named);
	port_places_reference.asked = port_places_written(&named, port_places_reference.count, vertices->at, pixel,
		&port_places_reference.triangles);
	port_triangle_counts_set(&before);
	port_outside_counts[0] = outside[0];
	port_outside_counts[1] = outside[1];
	memcpy(vertices->at, kept, (size_t)vertices->used * sizeof(*kept));
}

/* Compares the full triangles about to be drawn with the reference list, byte for byte.
   It also compares the triangle counts from both assemblies. It counts draws that differ
   and reports the first eight, giving the index where the triangle comparison stops. */
static void port_places_compare(struct port_triangle const *triangles, unsigned count)
{
	struct port_triangle_counts now;
	unsigned i = 0;
	if (!port_places_reference.asked)
		return;
	port_places_reference.asked = 0;
	port_triangle_counts_read(&now);
	while (i < count && i < port_places_reference.count &&
		!memcmp(&port_places_reference.triangles.at[i], &triangles[i], sizeof(*triangles)))
		i++;
	if (++port_places_counts[PORT_PLACES_COMPARED] % 100000 == 0)
		port_places_report();
	if ((i != count || i != port_places_reference.count || memcmp(&now, &port_places_reference.counts, sizeof(now))) &&
		port_places_counts[PORT_PLACES_DIFFERENT]++ < 8)
		fprintf(stderr, "graphics: triangle places check: a draw's %u places are not its %u triangles written out (at %u)\n",
			port_places_reference.count, count, i);
}

/* Tries to draw triangles by their vertex indices. Returns 1 when the caller can stop, even if no
   triangles remain. On 0 the caller must assemble full triangles, including for the comparison in check mode.
   Start *pixel_on at -1. If it stays -1, the caller still needs to start the pixel stage.
   Otherwise pixel and *pixel_on hold the result of port_pixel_begin for the caller to reuse. */
static int port_target_draw_places(D3DPRIMITIVETYPE primitive, struct port_target_vertices const *vertices,
	struct port_target const *target, DWORD mask, struct port_pixel_state *pixel, int *pixel_on)
{
	struct port_named_triangles named;
	DWORD at[4];
	unsigned left;
	port_places_reference.asked = 0;
	if (!port_places_fit(primitive, vertices->count))
		return 0;
	*pixel_on = port_pixel_begin(pixel);
	port_viewport_rectangle(target, &at[0], &at[1], &at[2], &at[3]);
	if (port_places_mode == PORT_PLACES_CHECK)
	{
		port_prepare_places_reference(primitive, vertices, pixel, *pixel_on, at);
		return 0;
	}
	if (!port_assemble_named(primitive, vertices->at, vertices->used, vertices->room, vertices->order, vertices->count, pixel,
		*pixel_on, at, &named))
		return 0;
	port_visibility_log_draw(PORT_VISIBILITY_TRIANGLES, named.before_guard);
	port_target_counts.triangles += named.before_guard;
	left = port_places_inside(&named);
	if (left)
	{
		port_named_finish(&named, left, vertices->at, pixel, *pixel_on);
		port_places_draw(&named, left, vertices->at, target, at, mask, pixel, *pixel_on);
	}
	return 1;
}

/* ---- a draw by its triangles ---- */

/* the vertices as triangles: how many, 0 for none. A list of n vertices makes
   at most 2 n, whatever its kind (a strip of lines two for each line) */
static unsigned port_target_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target_list *triangles, float line_near)
{
	float stroke_width;                  /* (the line width state's bits are a float's) */
	DWORD const bits = D3D__RenderState[D3DRS_LINEWIDTH];
	unsigned made;
	if (!port_target_list_for(triangles, 2 * count))
		return 0;
	memcpy(&stroke_width, &bits, sizeof(stroke_width));
	made = port_assemble(primitive, vertices, count, triangles->at, triangles->room, stroke_width,
		D3D__RenderState[D3DRS_POINTSPRITEENABLE] != 0, line_near);
	if (made && primitive == D3DPT_POINTLIST)
		port_target_counts.point_draws++;
	else if (made && !port_primitive_culled(primitive))
		port_target_counts.line_draws++;
	return made;
}

/* Draws the primitive on a supported target. First try to draw triangles by vertex index.
   If that route returns 0, build full triangles, clip and cull them, adjust their corners and
   apply the outside test if enabled. In places check mode, compare the lists if both were made. */
static void port_target_draw_on(D3DPRIMITIVETYPE primitive, struct port_target_vertices const *vertices,
	struct port_target target)
{
	static struct port_target_list triangles;
	struct port_vertex_out const *corners;
	struct port_pixel_state pixel;
	float line_near = 0.0f;
	DWORD at[4], mask = port_write_mask();        /* the rectangle: left, top, right, bottom */
	unsigned made;
	int pixel_on = -1, room;
	/* the window answers its events within a long frame too */
	port_target_window_answer();
	if (port_target_draw_places(primitive, vertices, &target, mask, &pixel, &pixel_on))
		return;
	port_vertices_finish_all();
	corners = port_target_corners(vertices);
	if (corners && (primitive == D3DPT_LINELIST || primitive == D3DPT_LINESTRIP))
	{
		pixel_on = port_pixel_begin(&pixel);
		if (pixel.depth == D3DZB_USEW)
			line_near = pixel.depth_near > 0.0f ? pixel.depth_near : 1.0f;
		else if (!pixel.depth || port_depth_culled())
			line_near = PORT_EYE_NEAR;
	}
	made = corners ? port_target_assemble(primitive, corners, vertices->count, &triangles, line_near) : 0;
	if (!made)
	{
		port_target_counts.undrawn++;
		return;
	}
	/* the pixel stage's state, the cuts it asks for, then the cull (lines and points are drawn whichever way they
	   turn) */
	if (pixel_on < 0)
		pixel_on = port_pixel_begin(&pixel);
	made = port_target_cut(&triangles, made, &pixel, &room);
	if (!room)
	{
		port_target_counts.undrawn++;
		return;
	}
	if (port_primitive_culled(primitive))
		made = port_cull(triangles.at, made, D3D__RenderState[D3DRS_CULLMODE]);
	port_visibility_log_draw(PORT_VISIBILITY_TRIANGLES, made);
	port_target_counts.triangles += made;
	if (made)
		made = port_target_cut_guard(&triangles, made);
	if (!made)
	{
		port_places_compare(NULL, 0);
		return;
	}
	port_target_step_corners(triangles.at, made);
	if (pixel_on && pixel.depth && D3D__RenderState[D3DRS_ZBIAS])
		port_target_bias(triangles.at, made, &pixel, D3D__RenderState[D3DRS_ZBIAS]);
	if (pixel_on)
		port_fix_texture_coordinates(triangles.at, made, &pixel);
	/* the draw stays within the viewport: leave out triangles wholly past a side */
	port_viewport_rectangle(&target, &at[0], &at[1], &at[2], &at[3]);
	made = port_target_inside(triangles.at, made, at[0], at[1], at[2], at[3]);
	port_places_compare(triangles.at, made);
	if (made)
	{
		struct port_triangle_list const list = { triangles.at, NULL, NULL, made, 0 };
		port_target_dispatch(&target, &list, at, mask, &pixel, pixel_on);
	}
	/* (with the check those left out are drawn in the memory, where no pixel may change) */
	else if (port_outside_count)
	{
		struct port_triangle_list const whole = { port_outside_whole, NULL, NULL, port_outside_count, 0 };
		port_target_drawn(port_target_raster(&target, &whole, at, mask, pixel_on ? &pixel : NULL), 0);
	}
}

/* ---- the device's draws ---- */

static void port_target_draw_timed(D3DPRIMITIVETYPE primitive, struct port_target_vertices const *vertices)
{
	struct port_target target;
	port_visibility_log_draw(PORT_VISIBILITY_GIVEN, 0);
	if (vertices->count && port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		port_target_draw_on(primitive, vertices, target);
		return;
	}
	/* a swizzled target: drawn as any other, but counted by its shape for the notes */
	if (vertices->count && port_swizzled_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		unsigned long backend = port_target_counts.backend_draws;
		port_target_draw_on(primitive, vertices, target);
		port_target_counts.swizzled_draws++;
		port_swizzled_count(&target, 0);
		if (port_target_counts.backend_draws != backend)
			port_target_counts.swizzled_backend_draws++;
		return;
	}
	port_target_counts.undrawn++;
}

/* Draws the primitive on the current render target from the supplied vertices and corner order.
   The time charged to the draw excludes the time its parts record separately (graphics_time.c). */
void port_target_draw(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count)
{
	struct port_target_vertices const named = { vertices, order, used, room, count };
	port_time_enter(PORT_TIME_DRAW);
	port_stop_begin();
	if (port_passed_asked())
		port_passed_draw(primitive);
	port_target_draw_timed(primitive, &named);
	port_stop_end();
	port_time_leave();
}
