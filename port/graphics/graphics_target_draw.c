/* port/graphics/graphics_target_draw.c: a draw's way from its vertices to the path that draws it. The vertices become
   triangles (graphics_triangles.c), which are cut, culled, stepped onto the grid the pixels are covered by and left out
   where they lie beside the draw's rectangle, alike for both paths; then they go to the drawing backend
   (graphics_vulkan.c) or to the software path (graphics_queue.c). */

#define _GNU_SOURCE
#include <emmintrin.h>   /* the corners' step four at a time */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_target_internal.h"
#include "graphics_vulkan.h"
#include "graphics_visibility.h"
#include "graphics_time.h"
#include "graphics_passed.h"

/* ---- drawing in the memory ---- */

/* the colour word's bytes the game lets a draw write: one bit per byte of
   the word in D3DRS_COLORWRITEENABLE (the game writes 0x1010101 for all
   four and 0x10101 for the colours without the alpha, the top byte:
   light_transfer_set_section_offsets's passes) */
static DWORD port_write_mask(void)
{
	return (D3D__RenderState[D3DRS_COLORWRITEENABLE] & 0x01010101u) * 0xffu;
}

/* the software rasteriser drew a draw: its pixels (those that passed the
   draw's tests) are counted, and go to a visibility test that counts
   (graphics_visibility.c): as the test's answer when the software path
   alone drew the draw, as the check's twin when the backend drew it too */
static void port_target_drawn(unsigned long pixels, int answer)
{
	if (answer)
		port_visibility_draw(2, 0);
	port_target_counts.pixels += pixels;
	port_visibility_software(pixels, answer);
}

/* the software rasteriser's draw on a target; on a swizzled
   one in its copy in rows, which goes back to the memory in the swizzled
   order (the copy brings the backend's newer pixels to the memory first);
   the pixels drawn */
static unsigned long port_target_raster(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_target rows;
	unsigned long pixels;
	/* the software rasteriser's time */
	port_time_enter(PORT_TIME_RASTER);
	if (!target->swizzled)
		pixels = port_raster(target, triangles, count, x0, y0, x1, y1, mask, pixel);
	else if (!port_swizzled_open(target, &rows))
	{
		port_target_counts.undrawn++;
		pixels = 0;
	}
	else
	{
		pixels = port_raster(&rows, triangles, count, x0, y0, x1, y1, mask, pixel);
		port_swizzled_close(target, &rows);
	}
	/* the memory changed, or will by the next wait (a queued
	   draw): every compare after this is in the next epoch, and waits
	   before it reads (graphics_target.h) */
	port_memory_changes();
	port_time_leave();
	return pixels;
}

/* a draw the backend did not take, by the software path in the memory
   (pixel: NULL for none) */
static void port_target_software(struct port_target const *target, struct port_triangle const *triangles, unsigned made,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	/* the software path reads the textures in memory: a render target's
	   image brings its pixels there first (a read) */
	if (pixel)
	{
		DWORD stage, level;
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			/* every image over any of the texture, not only one over
			   its first byte: another target may lie over a later face,
			   level or row of it */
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
	port_target_drawn(port_target_raster(target, triangles, made, x0, y0, x1, y1, mask, pixel), 1);
	port_target_counts.software_draws++;
}

/* ---- the triangles cut ---- */

/* triangles, and the room their list has */
struct port_target_list
{
	struct port_triangle *at;
	unsigned room;
};

/* room for so many; 0 with no memory for them */
static int port_target_list_for(struct port_target_list *list, unsigned count)
{
	struct port_triangle *more;
	if (list->room >= count)
		return 1;
	more = realloc(list->at, (size_t)count * sizeof(*more));
	if (!more)
		return 0;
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

/* 1 where some triangle has a corner whose w is not at or past
   near (graphics_triangles.c's port_clip_w's own test, so a w of no number
   among them). Only then does the near plane's cut change the list: where
   none has, port_clip_near gives every triangle as it is, in the same
   order, and counts no cut, so the draw goes on with its own list */
static int port_near_cut_needed(struct port_triangle const *triangles, unsigned count, float near)
{
	unsigned t;
	for (t = 0; t < count; t++)
		if (!(triangles[t].w[0] >= near && triangles[t].w[1] >= near && triangles[t].w[2] >= near))
			return 1;
	return 0;
}

/* The triangles cut as the draw's depth test asks, for both paths alike
   (graphics_triangles.c), and how many they are then; 0 in *room where there was
   no memory for them:

   - the test on w: at the near plane, where one has a corner short of it
     (port_near_cut_needed);
   - the test on z with D3DRS_DEPTHCLIPCONTROL's bit 0 set: at the depth's
     range, 0 to the largest. It is set by the light passes that draw the
     casters into the shadow map: shadow_map_states_begin sets 1, or 0x10 when
     g_render_view_storage.flags's bit 4 is set; shadow_compare_states_begin
     sets 0x10 for the passes that read the map, and shadow_map_states_end,
     depth_range_apply_parameters and shadow_compare_states_end 0. That leaves
     out their parts at or behind the eye too. Under any other value a depth
     outside the range is held at its end;
   - no test: those with a corner of no finite place are left out and the rest
     cut at the eye's plane (w at PORT_EYE_NEAR). The second level has millions
     with a corner at or behind the eye in draws with no depth test, which
     would be drawn through infinity. */
static unsigned port_target_cut(struct port_target_list *triangles, unsigned made, struct port_pixel_state const *pixel,
	int *room)
{
	static struct port_target_list cut, between;
	float const near = pixel->depth_near > 0.0f ? pixel->depth_near : 1.0f;
	unsigned i;
	*room = 1;
	if (pixel->depth == 2 && port_near_cut_needed(triangles->at, made, near))
	{
		if (!(*room = port_target_list_for(&cut, 2 * made)))
			return 0;
		made = port_clip_near(triangles->at, made, cut.at, near);
	}
	else if (pixel->depth == 1 && port_depth_culled())
	{
		if (!(*room = port_target_list_for(&cut, 8 * made) && port_target_list_for(&between, 4 * made)))
			return 0;
		made = port_clip_depth_range(triangles->at, made, cut.at, between.at, (float)PORT_DEPTH_MAX);
	}
	else if (pixel->depth == 0 && port_eye_cut_needed(triangles->at, made))
	{
		if (!(*room = port_target_list_for(&cut, 2 * made)))
			return 0;
		made = port_clip_eye(triangles->at, made, cut.at);
	}
	else
	{
		/* on z without the cut at the depth range, the triangles with a corner
		   at or behind the eye, which no cut leaves out, counted for the notes
		   (whole games' runs found none) */
		for (i = 0; pixel->depth == 1 && i < made; i++)
			if (!(triangles->at[i].w[0] > 0.0f && triangles->at[i].w[1] > 0.0f && triangles->at[i].w[2] > 0.0f))
				port_pixel_counts.behind_eye_z++;
		return made;
	}
	port_target_swap(triangles, &cut);
	return made;
}

/* the triangles with a corner far outside the window cut at the guard lines
   (graphics_triangles.c), for both paths alike */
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

/* the triangles that cannot touch a pixel of the draw's
   rectangle are left out before either path sees them, and a draw with no
   other triangle is not made at all. In the easy run's hall past volume 8
   about a sixth of the draws covered no pixel (whole objects beside the
   view, which the game's own test lets through), and on the backend each
   still cost its record, its state and the host device's own look at it.
   A triangle is left out where its three corners lie more than a pixel
   outside the same side of the rectangle: a pixel is drawn where its
   middle lies in the triangle, so neither path has one there, however its
   corners are rounded. A corner at or behind the eye makes no
   difference: with no depth test and on w the cuts above leave none, and
   on z both paths draw at the corners' window places. One of no number
   keeps its triangle. The list is packed only where at least one in eight
   goes, since the triangles after the first one left out are moved. A
   draw a visibility test counts keeps its list where all would go, so
   the test still has its answer.

   With the backend's check on, the memory's twin of the draw is made with
   the whole list (port_outside_whole), so a pixel lost here would show in
   the check. HALO2_PORT_OUTSIDE: unset or 1, so; 0, every triangle drawn.
   -1 not read yet */
static int port_outside_mode = -1;

/* triangles left out, draws not made */
static unsigned long port_outside_counts[2];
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

/* for the test (outside_test.cpp) */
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
	if (!out || out < count / 8 || (out == count && port_visibility_serial()))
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

/* each corner at the 1/256 step both rasterisers cover pixels by
   (port_raster_snap; a place too far out stays as it is), so that the
   planes of the depth, the colours and the coordinates are taken through
   the corners the pixels are chosen by. Taken through the places before the
   step, a thin triangle's pixels would lie outside its planes' corners: a
   depth up to a tenth of the range off. A corner on its step already stays
   as it is */
static void port_target_step_corners(struct port_triangle *triangles, unsigned count)
{
	typedef char port_triangle_places_in_a_row[offsetof(struct port_triangle, y) == 12 &&
		offsetof(struct port_triangle, z) == 24 ? 1 : -1];
	__m128 const half = _mm_set1_ps(0.5f), steps = _mm_set1_ps(256.0f), back = _mm_set1_ps(1.0f / 256.0f);
	__m128 const most = _mm_set1_ps(1048576.0f), sign = _mm_set1_ps(-0.0f);
	unsigned i;
	(void)sizeof(port_triangle_places_in_a_row);
	for (i = 0; i < count; i++)
	{
		/* x of the three corners and y of the first; y of the other two */
		__m128 a = _mm_loadu_ps(triangles[i].x), b = _mm_castpd_ps(_mm_load_sd((double const *)&triangles[i].y[1]));
		__m128 near_a = _mm_cmplt_ps(_mm_andnot_ps(sign, a), most), near_b = _mm_cmplt_ps(_mm_andnot_ps(sign, b), most);
		__m128 on_a = _mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtps_epi32(_mm_mul_ps(_mm_sub_ps(a, half), steps))),
			back), half);
		__m128 on_b = _mm_add_ps(_mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtps_epi32(_mm_mul_ps(_mm_sub_ps(b, half), steps))),
			back), half);
		_mm_storeu_ps(triangles[i].x, _mm_or_ps(_mm_and_ps(near_a, on_a), _mm_andnot_ps(near_a, a)));
		_mm_store_sd((double *)&triangles[i].y[1],
			_mm_castps_pd(_mm_or_ps(_mm_and_ps(near_b, on_b), _mm_andnot_ps(near_b, b))));
	}
}

/* the depth bias (D3DRS_ZBIAS), which the game sets for what it lays on
   a surface already drawn (render_device.cpp: 1 and 8): each step of it
   brings a triangle towards the eye by one step of the depth word and by
   the change of its depth across one pixel, so its pixels are no further than the surface's own, whose
   triangles are cut another way. The console's own step is not known here:
   this one is a choice (port/speed/README.md). On z the three depths move;
   on w the three w do, by a part in some thousands at most, and never past
   the near plane. Both paths draw these corners */
static void port_target_bias(struct port_triangle *triangles, unsigned count, struct port_pixel_state const *pixel, DWORD bias)
{
	float const steps = (float)(bias > 16 ? 16 : bias);
	unsigned t, k;
	for (t = 0; t < count; t++)
	{
		struct port_triangle *g = &triangles[t];
		float at[3], x1 = g->x[1] - g->x[0], y1 = g->y[1] - g->y[0], x2 = g->x[2] - g->x[0], y2 = g->y[2] - g->y[0];
		float twice = x1 * y2 - x2 * y1, across, down, most;
		for (k = 0; k < 3; k++)
			at[k] = pixel->depth == 2 ? 1.0f / g->w[k] : g->z[k];
		across = ((at[1] - at[0]) * y2 - (at[2] - at[0]) * y1) / twice;
		down = ((at[2] - at[0]) * x1 - (at[1] - at[0]) * x2) / twice;
		most = fabsf(across) > fabsf(down) ? fabsf(across) : fabsf(down);
		/* (no area, or a corner of no number: nothing to draw or no slope) */
		if (!(most < 1.0e30f))
			most = 0.0f;
		for (k = 0; k < 3; k++)
			if (pixel->depth == 2)
			{
				/* the change of w across a pixel, from that of 1/w; and the
				   last bits a w that large loses in single precision */
				float w = g->w[k], by = steps * (1.0f + w * w * most + w * (1.0f / 4194304.0f));
				if (by > w * (1.0f / 64.0f))
					by = w * (1.0f / 64.0f);
				if (w - by >= pixel->depth_near && w > by)
					g->w[k] = w - by;
			}
			else
			{
				g->z[k] -= steps * (1.0f + most);
				if (g->z[k] < 0.0f)
					g->z[k] = 0.0f;
			}
	}
}

/* a texture coordinate that is no number. One that is not a number, or infinite,
   at a corner makes the whole triangle's none, and the weights its texels are
   weighed by. What comes of it is an accident of each path's arithmetic: a colour
   of no number, drawn as 0 by the one and at times as 1 by the other. The draw that
   darkens the floor under an object by its shadow's texture would then make all of
   the floor black in the software path and leave it as it is in the backend.

   The port's choice, for both paths (port/speed/README.md): it is a place
   far before the texture's first texel, the whole triangle over, so
   each address mode answers as for any place out there (the border mode the
   border's colour, here the white that darkens nothing). The fourth part,
   which divides the others, is 1. In the stages the draw reads alone */
#define PORT_TARGET_NOWHERE -1073741824.0f

static __attribute__((noinline)) void port_target_place(struct port_triangle *t, unsigned stage)
{
	unsigned part;
	for (part = 0; part < 4; part++)
		if (!isfinite(t->texture[0][stage][part]) || !isfinite(t->texture[1][stage][part]) ||
			!isfinite(t->texture[2][stage][part]))
			t->texture[0][stage][part] = t->texture[1][stage][part] = t->texture[2][stage][part] =
				part == 3 ? 1.0f : PORT_TARGET_NOWHERE;
	port_graphics_note("graphics: a texture coordinate that is no number was read as a place off the texture");
}

static void port_target_places(struct port_triangle *triangles, unsigned count, struct port_pixel_state const *pixel)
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
			/* (a number less itself is 0; one that is none, or infinite, is
			   none after it, and so is a sum with it) */
			a = _mm_add_ps(_mm_sub_ps(a, a), _mm_add_ps(_mm_sub_ps(b, b), _mm_sub_ps(c, c)));
			if (__builtin_expect(_mm_movemask_ps(_mm_cmpunord_ps(a, a)) != 0, 0))
				port_target_place(&triangles[i], stage);
		}
	}
}

/* ---- a draw that names its vertices ---- */

/* the draw's different vertices and the order it names them in, while
   port_target_draw_named has one: the backend's draw is made from them
   (port_target_draw_corners); any other way of drawing takes the list with
   every vertex written out where the draw names it */
static struct
{
	struct port_vertex_out *vertices;
	unsigned const *order;
	unsigned used, room;
} port_named;

/* the named draw's list written out, NULL with no memory */
static struct port_vertex_out const *port_named_list(struct port_vertex_out const *vertices, unsigned count)
{
	static struct port_vertex_out *list;
	static unsigned room;
	unsigned i;
	if (!port_named.vertices || !port_named.order)
		return vertices;
	if (room < count)
	{
		struct port_vertex_out *more = realloc(list, (size_t)count * sizeof(*more));
		if (!more)
			return NULL;
		list = more;
		room = count;
	}
	for (i = 0; i < count; i++)
		list[i] = vertices[port_named.order[i]];
	return list;
}

/* ---- a draw by its triangles' places ----

   Where no cut touches a draw, its triangles are only its vertices in another order. Written out
   they take 348 bytes each, and writing and reading them back were most of what a triangle cost. So
   port_assemble_places gives them as their three vertices' numbers, after the same cull, and the
   backend's record reads the vertices themselves. The draw is the same: the same triangles in the
   same order, the same ones left out beside the rectangle, the same counts.

   The draws the backend draws take it, with its check off (the check's twin in the memory needs the
   triangles). A draw that call hands back (a cut may touch it, or it is of lines or points) has its
   triangles written out, and one the backend hands back has them written out for the software path
   then.

   HALO2_PORT_PLACES: unset or 1, so; 0, every draw's triangles written out; check, both, every
   triangle of the places' list compared with the one written out, byte for byte, and the written
   out list drawn. -1 not read yet */
static int port_places_mode = -1;
static unsigned long port_places_counts[5];

static int port_places_on(void)
{
	if (port_places_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_PLACES");
		port_places_mode = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? 2 : 1;
	}
	return port_places_mode;
}

void port_target_places_counts(unsigned long counts[5])
{
	int i;
	for (i = 0; i < 5; i++)
		counts[i] = port_places_counts[i];
}

/* port_target_inside of a list of places: a vertex's sides of the
   rectangle it lies past, a bit each, once; a triangle is left out where
   its three share one */
static unsigned port_places_inside(struct port_vertex_out const *vertices, unsigned vertex_count, unsigned (*places)[3],
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	static unsigned char *sides;
	static unsigned room;
	float const left = (float)x0 - 1.0f, top = (float)y0 - 1.0f, right = (float)x1 + 1.0f, bottom = (float)y1 + 1.0f;
	unsigned t, first = count, out = 0, made;
	unsigned any = 0;
	if (!port_outside_on())
		return count;
	if (room < vertex_count)
	{
		unsigned char *more = realloc(sides, vertex_count);
		if (!more)
			return count;
		sides = more;
		room = vertex_count;
	}
	for (t = 0; t < vertex_count; t++)
	{
		float const x = vertices[t].x, y = vertices[t].y;
		any |= sides[t] = (unsigned char)((x < left) | (x > right) << 1 | (y < top) << 2 | (y > bottom) << 3);
	}
	if (!any)
		return count;
	for (t = 0; t < count; t++)
		if (sides[places[t][0]] & sides[places[t][1]] & sides[places[t][2]])
		{
			if (!out++)
				first = t;
		}
	if (!out || out < count / 8 || (out == count && port_visibility_serial()))
		return count;
	port_outside_counts[0] += out;
	if (out == count)
	{
		port_outside_counts[1]++;
		return 0;
	}
	for (made = first, t = first + 1; t < count; t++)
		if (!(sides[places[t][0]] & sides[places[t][1]] & sides[places[t][2]]))
		{
			places[made][0] = places[t][0];
			places[made][1] = places[t][1];
			places[made++][2] = places[t][2];
		}
	return made;
}

/* the list of places a draw is made from; the check keeps it for
   port_places_compare */
static unsigned (*port_places)[3];
static unsigned port_places_room, port_places_made;
static struct port_vertex_out const *port_places_vertices;   /* the check's draw, NULL for none */

/* what is done to a draw's triangles before either path
   draws them, for a draw made from its places: each corner at
   the step the pixels are covered by, and a texture coordinate that is no
   number read as a place far off the texture. A corner's step hangs on its
   own place alone, so the vertices take it themselves (they are this
   draw's own, written anew for the next: graphics_draw.c). A coordinate of
   no number is a matter of the whole triangle, which shares its corners
   with others: such a draw is written out. The third, the depth bias, is
   the triangle's own slope: a draw with one is written out from the
   start */
static void port_places_step(struct port_vertex_out const *vertices, unsigned count)
{
	struct port_vertex_out *own = (struct port_vertex_out *)vertices;
	struct port_triangle three;
	unsigned i, k;
	/* (three vertices at a time by the triangles' own step, so there is one
	   rule of it) */
	for (i = 0; i < count; i += 3)
	{
		unsigned const n = count - i < 3 ? count - i : 3;
		for (k = 0; k < 3; k++)
		{
			three.x[k] = k < n ? own[i + k].x : 0.0f;
			three.y[k] = k < n ? own[i + k].y : 0.0f;
		}
		port_target_step_corners(&three, 1);
		for (k = 0; k < n; k++)
		{
			own[i + k].x = three.x[k];
			own[i + k].y = three.y[k];
		}
	}
}

/* 1 where a coordinate the draw reads is no number at some vertex */
static int port_places_nowhere(struct port_vertex_out const *vertices, unsigned count, struct port_pixel_state const *pixel)
{
	unsigned stage, i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		__m128 sum = _mm_setzero_ps();
		if (!pixel->samplers[stage].on)
			continue;
		for (i = 0; i < count; i++)
		{
			__m128 const at = _mm_loadu_ps(vertices[i].texture[stage]);
			sum = _mm_add_ps(sum, _mm_sub_ps(at, at));
		}
		if (_mm_movemask_ps(_mm_cmpunord_ps(sum, sum)))
			return 1;
	}
	return 0;
}

/* a draw's places to the backend, or its triangles written out to the
   software path */
static void port_target_give_places(struct port_vertex_out const *vertices, unsigned (*places)[3], unsigned made, int nowhere,
	struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	int pixel_on)
{
	int done = 0;
	unsigned i;
	port_places_counts[0]++;
	port_places_counts[1] += made;
	if (!nowhere)
		done = port_vulkan_pixel_draw_places(target, vertices, (unsigned const (*)[3])places, made, x0, y0, x1, y1,
			mask, pixel);
	if (!done)
	{
		/* its triangles written out: for the software path, and first for
		   the backend where the coordinates needed it */
		static struct port_triangle *triangles;
		static unsigned room;
		if (room < made)
		{
			struct port_triangle *more = realloc(triangles, (size_t)made * sizeof(*more));
			if (!more)
			{
				port_target_counts.undrawn++;
				return;
			}
			triangles = more;
			room = made;
		}
		for (i = 0; i < made; i++)
			port_triangle_of_places(&triangles[i], vertices, places[i]);
		if (nowhere)
		{
			port_target_places(triangles, made, pixel);
			done = port_vulkan_pixel_draw(target, triangles, made, x0, y0, x1, y1, mask, pixel);
		}
		if (!done)
		{
			port_places_counts[2]++;
			port_target_software(target, triangles, made, x0, y0, x1, y1, mask, pixel_on ? pixel : NULL);
			return;
		}
	}
	port_target_counts.backend_draws++;
	port_visibility_draw(2, 0);
}

/* 1 when the draw was made from its places (or none of its triangles was
   left to make) */
static int port_target_draw_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target const *target, DWORD mask)
{
	struct port_pixel_state pixel;
	DWORD x0, y0, x1, y1;
	unsigned made;
	int pixel_on, nowhere = 0;
	port_places_vertices = NULL;
	if (!port_places_on() || !port_vulkan_on() || port_vulkan_checking() || D3D__RenderState[D3DRS_ZBIAS])
		return 0;
	if (port_places_room < count)
	{
		void *more = realloc(port_places, (size_t)count * sizeof(*port_places));
		if (!more)
			return 0;
		port_places = more;
		port_places_room = count;
	}
	if (port_places_mode == 2)
	{
		/* (the call counts what it culls: the draw goes on to count it
		   again) */
		unsigned long const culled = port_pixel_counts.culled;
		if (port_assemble_places(primitive, vertices, count, port_places, port_places_room, &port_places_made))
			port_places_vertices = vertices;
		port_pixel_counts.culled = culled;
		return 0;
	}
	if (!port_assemble_places(primitive, vertices, count, port_places, port_places_room, &made))
		return 0;
	pixel_on = port_pixel_begin(&pixel);
	port_visibility_draw(1, made);
	if (!made)
		return 1;
	port_target_counts.triangles += made;
	port_places_step(vertices, count);
	nowhere = pixel_on && port_places_nowhere(vertices, count, &pixel);
	port_viewport_rectangle(target, &x0, &y0, &x1, &y1);
	made = port_places_inside(vertices, count, port_places, made, x0, y0, x1, y1);
	if (!made)
		return 1;
	port_target_give_places(vertices, port_places, made, nowhere, target, x0, y0, x1, y1, mask, &pixel, pixel_on);
	return 1;
}

/* a named draw (port_target_draw_named) by graphics_triangles.c's
   port_assemble_named: the cut triangles too, and every step of the list
   above in one look at each different vertex. 1 when the draw is done
   with; pixel and pixel_on: the draw's pixel state, begun here (-1 left
   where it was not) */
static int port_target_draw_corners(D3DPRIMITIVETYPE primitive, unsigned count, struct port_target const *target, DWORD mask,
	struct port_pixel_state *pixel, int *pixel_on)
{
	DWORD at[4];
	unsigned (*places)[3], made[5], left;
	if (port_places_on() != 1 || !port_named_on() || !port_vulkan_on() || port_vulkan_checking() ||
		D3D__RenderState[D3DRS_ZBIAS] || !port_primitive_culled(primitive) || count < 3)
		return 0;
	*pixel_on = port_pixel_begin(pixel);
	port_viewport_rectangle(target, &at[0], &at[1], &at[2], &at[3]);
	if (!port_assemble_named(primitive, port_named.vertices, port_named.used, port_named.room, port_named.order, count,
		pixel, *pixel_on, at, &places, made))
		return 0;
	port_visibility_draw(1, made[1]);
	port_target_counts.triangles += made[1];
	left = made[0];
	/* (port_places_inside's rule) */
	if (port_outside_on() && made[2] && made[2] >= left / 8 && !(made[2] == left && port_visibility_serial()))
	{
		port_outside_counts[0] += made[2];
		if (made[2] == left)
		{
			port_outside_counts[1]++;
			return 1;
		}
		left = port_named_inside(left);
	}
	if (left)
		port_target_give_places(port_named.vertices, places, left, made[4], target, at[0], at[1], at[2], at[3], mask, pixel,
			*pixel_on);
	return 1;
}

/* the check: the list written out, as it goes to the backend, against the
   places' */
static void port_places_compare(struct port_triangle const *triangles, unsigned count, unsigned vertex_count,
	struct port_pixel_state const *pixel, DWORD x0, DWORD y0, DWORD x1, DWORD y1)
{
	unsigned long before[2] = { port_outside_counts[0], port_outside_counts[1] };
	struct port_triangle one;
	unsigned made, i;
	int same;
	if (!port_places_vertices)
		return;
	port_places_step(port_places_vertices, vertex_count);
	made = port_places_inside(port_places_vertices, vertex_count, port_places, port_places_made, x0, y0, x1, y1);
	port_outside_counts[0] = before[0];
	port_outside_counts[1] = before[1];
	same = made == count;
	for (i = 0; i < made && same; i++)
	{
		port_triangle_of_places(&one, port_places_vertices, port_places[i]);
		if (pixel)
			port_target_places(&one, 1, pixel);
		same = !memcmp(&one, &triangles[i], sizeof(one));
	}
	port_places_counts[3]++;
	if (!same && port_places_counts[4]++ < 8)
		fprintf(stderr, "graphics: a draw's %u places are not its %u triangles written out (at %u)\n", made, count, i);
	port_places_vertices = NULL;
}

/* ---- a draw by its triangles ---- */

/* The draw's triangles to the path that draws them (pixel: NULL for no pixel
   stage). With the drawing backend on every draw goes to the backend's pixel
   stage first: it weighs a pixel's colours in the software path's own steps,
   and the depths an equal-depth test compares later are then all written by
   one rasteriser. One it does not take is drawn by the software path, in
   memory: the backend's images of the target and the depth buffer come to the
   memory first, as for the game's own writes, and the memory goes back to them
   before the backend works on them again */
static void port_target_drawn_by(struct port_target const *target, struct port_triangle const *triangles, unsigned made,
	DWORD const at[4], DWORD mask, struct port_pixel_state *state, int pixel_on)
{
	struct port_pixel_state *pixel = pixel_on ? state : NULL;
	int const backend = port_vulkan_on();
	int const done = backend ? port_vulkan_pixel_draw(target, triangles, made, at[0], at[1], at[2], at[3], mask, state) : 0;
	if (backend && !done)
	{
		port_target_software(target, triangles, made, at[0], at[1], at[2], at[3], mask, pixel);
		return;
	}
	if (!backend)
		port_target_drawn(port_target_raster(target, triangles, made, at[0], at[1], at[2], at[3], mask, pixel), 1);
	else
	{
		port_target_counts.backend_draws++;
		port_visibility_draw(2, 0);
		if (done == 1)
			return;
		/* 2: the check wants the same draw in memory, and the kept copies
		   follow it */
		port_target_drawn(port_target_raster(target, port_outside_count ? port_outside_whole : triangles,
			port_outside_count ? port_outside_count : made, at[0], at[1], at[2], at[3], mask, pixel), 0);
	}
	port_target_counts.software_draws++;
	if (backend)
		port_vulkan_software_drew(target, at[0], at[1], at[2], at[3], state);
}

/* the vertices as triangles: how many, 0 for none. A list of n vertices makes
   at most 2 n, whatever its kind (a strip of lines two for each line) */
static unsigned port_target_assemble(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target_list *triangles)
{
	float stroke_width;                  /* (the line width state is a float: graphics_triangles.c's port_line_triangles) */
	DWORD const bits = D3D__RenderState[D3DRS_LINEWIDTH];
	unsigned made;
	if (!port_target_list_for(triangles, 2 * count))
		return 0;
	memcpy(&stroke_width, &bits, sizeof(stroke_width));
	made = port_assemble(primitive, vertices, count, triangles->at, triangles->room, stroke_width,
		D3D__RenderState[D3DRS_POINTSPRITEENABLE] != 0);
	if (made && primitive == D3DPT_POINTLIST)
		port_target_counts.point_draws++;
	else if (made && !port_primitive_culled(primitive))
		port_target_counts.line_draws++;
	return made;
}

/* a draw on a target the device works on */
static void port_target_draw_on(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target target)
{
	static struct port_target_list triangles;
	struct port_pixel_state pixel;
	DWORD at[4], mask = port_write_mask();        /* the rectangle: left, top, right, bottom */
	unsigned made;
	int pixel_on = -1, room;
	/* the window takes its waiting events within a long frame
	   (port/window/window.h; at once and nothing done off the presenting
	   thread, with no window, or within 50 ms of the last time) */
	port_target_window_answer();
	/* by its triangles' places, where no cut touches it (its triangles are
	   the vertices' own numbers, with one colour a vertex: not with the
	   back's colours on) */
	if (!port_two_sided() && port_named.vertices &&
		port_target_draw_corners(primitive, count, &target, mask, &pixel, &pixel_on))
		return;
	if (!(vertices = port_named_list(vertices, count)))
	{
		port_target_counts.undrawn++;
		return;
	}
	if (pixel_on < 0 && !port_two_sided() && port_target_draw_places(primitive, vertices, count, &target, mask))
		return;
	made = port_target_assemble(primitive, vertices, count, &triangles);
	if (!made)
	{
		port_target_counts.undrawn++;
		return;
	}
	/* the pixel stage's state, the cuts it asks for, then the cull (lines and
	   points are drawn whichever way they turn) */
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
	port_visibility_draw(1, made);
	if (!made)
		return;
	port_target_counts.triangles += made;
	made = port_target_cut_guard(&triangles, made);
	if (!made)
		return;
	port_target_step_corners(triangles.at, made);
	if (pixel_on && pixel.depth && D3D__RenderState[D3DRS_ZBIAS])
		port_target_bias(triangles.at, made, &pixel, D3D__RenderState[D3DRS_ZBIAS]);
	if (pixel_on)
		port_target_places(triangles.at, made, &pixel);
	/* the draw stays within the viewport, as the clear does: only the
	   triangles that can touch it */
	port_viewport_rectangle(&target, &at[0], &at[1], &at[2], &at[3]);
	made = port_target_inside(triangles.at, made, at[0], at[1], at[2], at[3]);
	port_places_compare(triangles.at, made, count, pixel_on ? &pixel : NULL, at[0], at[1], at[2], at[3]);
	if (made)
		port_target_drawn_by(&target, triangles.at, made, at, mask, &pixel, pixel_on);
	/* (the check's twin draws those left out in the memory, where no pixel
	   may change) */
	else if (port_outside_count)
		port_target_drawn(port_target_raster(&target, port_outside_whole, port_outside_count, at[0], at[1], at[2], at[3],
			mask, pixel_on ? &pixel : NULL), 0);
}

/* ---- the device's draws ---- */

static void port_target_draw_timed(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count)
{
	struct port_target target;
	port_visibility_draw(0, 0);
	if (count && port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		port_target_draw_on(primitive, vertices, count, target);
		return;
	}
	/* a swizzled target, drawn in its copy in rows by the
	   software path. Drawn as any target, by the drawing
	   backend on its image of the target when it takes the draw, else by
	   the software path in the copy in rows (port_target_raster) */
	if (count && port_swizzled_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		unsigned long backend = port_target_counts.backend_draws;
		port_target_draw_on(primitive, vertices, count, target);
		port_target_counts.swizzled_draws++;
		port_swizzled_count(&target, 0);
		if (port_target_counts.backend_draws != backend)
			port_target_counts.swizzled_backend_draws++;
		return;
	}
	port_target_counts.undrawn++;
}

/* a draw's time (its parts take theirs out: graphics_time.c) */
void port_target_draw(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count)
{
	port_time_enter(PORT_TIME_DRAW);
	port_stop_begin();
	if (port_passed_asked())
		port_passed_draw(primitive);
	port_target_draw_timed(primitive, vertices, count);
	port_stop_end();
	port_time_leave();
}

void port_target_draw_named(D3DPRIMITIVETYPE primitive, struct port_vertex_out *vertices, unsigned used, unsigned room,
	unsigned const *order, unsigned count)
{
	port_named.vertices = vertices;
	port_named.order = order;
	port_named.used = used;
	port_named.room = room;
	port_target_draw(primitive, vertices, count);
	port_named.vertices = NULL;
}
