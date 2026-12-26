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

/* the bytes of the colour word a draw may write: D3DRS_COLORWRITEENABLE has a bit for each (the game sets 0x1010101
   for all four, and 0x10101 for the colours without the alpha, which is the top byte) */
static DWORD port_write_mask(void)
{
	return (D3D__RenderState[D3DRS_COLORWRITEENABLE] & 0x01010101u) * 0xffu;
}

/* the software path drew a draw: its pixels (those that passed the draw's tests) are counted, also for a visibility
   test (graphics_visibility.c). answer: 1 where they are the test's answer, 0 where the backend drew the draw too and
   they are only held against its count */
static void port_target_drawn(unsigned long pixels, int answer)
{
	if (answer)
		port_visibility_draw(PORT_VISIBILITY_DRAWN, 0);
	port_target_counts.pixels += pixels;
	port_visibility_software(pixels, answer);
}

/* the host has no memory for a draw, which is then not made: a line in the log, as the player sees that something is
   missing */
static void port_target_no_memory(void)
{
	port_graphics_note("graphics: no memory for a draw: what it draws is missing from the picture");
}

/* a draw by the software rasteriser; the pixels drawn. A swizzled target is drawn in a copy of its pixels in rows,
   which goes back to the memory in the swizzled order */
static unsigned long port_target_raster(struct port_target const *target, struct port_triangle const *triangles,
	unsigned count, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
{
	struct port_target rows;
	unsigned long pixels;
	port_time_enter(PORT_TIME_RASTER);
	if (!target->swizzled)
		pixels = port_raster(target, triangles, count, x0, y0, x1, y1, mask, pixel);
	else if (!port_swizzled_open(target, &rows))
	{
		port_target_no_memory();
		port_target_counts.undrawn++;
		pixels = 0;
	}
	else
	{
		pixels = port_raster(&rows, triangles, count, x0, y0, x1, y1, mask, pixel);
		port_swizzled_close(target, &rows);
	}
	/* the memory changed, or will once the queued draw is drawn: a texture over it is compared again, after a wait
	   (port_memory_epoch) */
	port_memory_changes();
	port_time_leave();
	return pixels;
}

/* a draw the backend did not take, by the software path in the memory (pixel: NULL for no pixel stage). The backend's
   newer pixels come to the memory first: those of every texture the draw reads, of its target and of its depth
   buffer */
static void port_target_software(struct port_target const *target, struct port_triangle const *triangles, unsigned made,
	DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel)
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

/* room for so many; 0 with no memory for them, which the log says */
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

/* 1 where some corner's w is not at or past near, a w that is no number among them (port_clip_w's own test,
   graphics_triangles.c). With no such corner port_clip_near would give the same list back */
static int port_near_cut_needed(struct port_triangle const *triangles, unsigned count, float near)
{
	unsigned t;
	for (t = 0; t < count; t++)
		if (!(triangles[t].w[0] >= near && triangles[t].w[1] >= near && triangles[t].w[2] >= near))
			return 1;
	return 0;
}

/* The triangles cut as the draw's depth test asks, for both paths alike (graphics_triangles.c), and how many they are
   then; 0 in *room where there was no memory for them. By pixel->depth:

   - 2, the test on w: at the near plane, where a corner lies short of it;
   - 1, the test on z: at the depth's range, 0 to the largest, unless D3DRS_DEPTHCLIPCONTROL holds depths at its ends
     (port_depth_culled). The game's light passes ask for the cut as they draw the casters into the shadow map
     (shadow_map_states_begin). It takes away what lies at or behind the eye too;
   - 0, no test: at the eye's plane (w at PORT_EYE_NEAR), and a triangle with a corner of no finite place is left out.
     The game gives many with a corner at or behind the eye, which would be drawn through infinity. */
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
		/* on z without that cut nothing leaves out a triangle with a corner at or behind the eye: counted for the
		   notes */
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

/* Triangles that cannot touch a pixel of the draw's rectangle are left out before either path sees them, and a draw
   with no other triangle is not made at all. The game gives many: whole objects beside the view.

   A triangle goes where its three corners lie more than a pixel outside the same side of the rectangle. A pixel is
   drawn where its middle lies in the triangle, so neither path has one there, however the corners are rounded. This
   holds for a corner at or behind the eye too: the cuts above leave none with no depth test and on w, and on z both
   paths draw at the corners' places in the window. A corner that is no number keeps its triangle.

   The list is packed only where at least one in eight goes, since every triangle after the first one left out is
   moved. A draw that a visibility test counts keeps its list where all would go, so that the test has its answer.

   With the backend's check on, the same draw is made in the memory with the whole list (port_outside_whole): a pixel
   lost here would show there.

   HALO2_PORT_OUTSIDE: unset or 1, so; 0, every triangle drawn. -1: not read yet */
static int port_outside_mode = -1;

/* triangles left out, draws not made */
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

/* each corner moved to the 1/256 step that both rasterisers cover pixels by (port_raster_snap; a place too far out
   stays as it is). So the planes of the depth, the colours and the coordinates go through the same corners the pixels
   are chosen by. Otherwise a thin triangle's pixels would lie outside its planes' corners, with a depth up to a tenth
   of the range off */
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

/* the depth bias (D3DRS_ZBIAS), which the game sets to 1 or 8 for what it lays on a surface already drawn
   (render_device.cpp). Each step of it brings a triangle towards the eye by one step of the depth word and by the
   change of its depth across one pixel, so that no pixel of it lies behind the surface's, whose triangles are cut
   another way. The console's own step is not known: this one is a choice (docs/picture_rules.md). On z the corners'
   depths move; on w their w does, by a 64th at most and never past the near plane */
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

/* A texture coordinate that is infinite or no number at one corner is none anywhere in the triangle, and each path
   would draw something else by accident: the floor under an object, which the texture of the object's shadow darkens,
   black by the one and unchanged by the other.

   The port's choice, for both paths (docs/picture_rules.md): the whole triangle reads a place far before the texture's
   first texel, and each address mode answers as for any place out there. (The border mode gives the border's colour,
   which for the shadow is the white that darkens nothing.) The fourth part, which divides the others, is 1. Only the
   stages the draw reads are looked at */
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

/* the draw at hand where it came as its different vertices and the order it names them in
   (port_target_draw_named). The backend's draw is made from them (port_target_draw_corners); every other way of
   drawing takes a list with each vertex written out where the draw names it (port_named_list) */
static struct
{
	struct port_vertex_out *vertices;   /* NULL: the draw at hand is no such draw */
	unsigned const *order;              /* NULL: each once, in their own order */
	unsigned used, room;                /* how many vertices there are, and how many the array can hold */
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
		{
			port_target_no_memory();
			return NULL;
		}
		list = more;
		room = count;
	}
	for (i = 0; i < count; i++)
		list[i] = vertices[port_named.order[i]];
	return list;
}

/* ---- a draw by its triangles' places ----

   Where no cut touches a draw, its triangles are only its vertices in another order. Written out they
   take 348 bytes each, and most of a triangle's time goes into writing and reading them. So
   port_assemble_places names each by its three vertices' numbers, its *places*, and the backend reads
   the vertices themselves. The draw is the same: the same triangles in the same order, the same ones
   culled and left out beside the rectangle, the same counts.

   Only the backend takes such a draw, and only with its check off, which draws the triangles in the
   memory as well. They are written out all the same where a cut may touch the draw, where it is of lines
   or points, and where the backend hands it back to the software path.

   HALO2_PORT_PLACES: unset or 1, so; 0, every draw's triangles written out; check, both: the triangles
   written out are drawn, and each is compared with its places' one, byte for byte. -1: not read yet */
#define PORT_PLACES_CHECK 2
static int port_places_mode = -1;
/* draws made from places, their triangles, and how many of those draws the software path drew after all; with the
   check, draws compared and how many of them differed */
enum
{
	PORT_PLACES_DRAWS, PORT_PLACES_TRIANGLES, PORT_PLACES_SOFTWARE, PORT_PLACES_COMPARED, PORT_PLACES_DIFFERENT,
	PORT_PLACES_COUNTS
};
static unsigned long port_places_counts[PORT_PLACES_COUNTS];

static int port_places_on(void)
{
	if (port_places_mode < 0)
	{
		char const *v = getenv("HALO2_PORT_PLACES");
		port_places_mode = v && !strcmp(v, "0") ? 0 : v && !strcmp(v, "check") ? PORT_PLACES_CHECK : 1;
	}
	return port_places_mode;
}

void port_target_places_counts(unsigned long counts[5])
{
	int i;
	for (i = 0; i < PORT_PLACES_COUNTS; i++)
		counts[i] = port_places_counts[i];
}

/* port_target_inside for a list of places. Each vertex once: which sides of the rectangle it lies past, a bit each. A
   triangle is left out where its three vertices share one */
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

/* the places of the draw at hand, and for the check how many there are and the vertices they name (NULL: the draw at
   hand has none to compare) */
static unsigned (*port_places)[3];
static unsigned port_places_room, port_places_made;
static struct port_vertex_out const *port_places_vertices;

/* port_target_step_corners for a draw made from its places: the vertices themselves are moved, as a corner's step hangs
   on its own place alone and the vertices are this draw's own (graphics_draw.c writes them anew for the next).

   What else is done to corners hangs on the whole triangle, and vertices are shared between triangles. So a draw with a
   depth bias, or with a coordinate that is no number, has its triangles written out */
static void port_places_step(struct port_vertex_out const *vertices, unsigned count)
{
	struct port_vertex_out *own = (struct port_vertex_out *)vertices;
	struct port_triangle three;
	unsigned i, k;
	/* (three vertices at a time, as one triangle, so that there is one rule of the step) */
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

/* a draw's places to the backend, or its triangles written out to the software path. nowhere: a coordinate is no
   number, so the triangles are written out for the backend too (port_target_places) */
static void port_target_give_places(struct port_vertex_out const *vertices, unsigned (*places)[3], unsigned made, int nowhere,
	struct port_target const *target, DWORD x0, DWORD y0, DWORD x1, DWORD y1, DWORD mask, struct port_pixel_state *pixel,
	int pixel_on)
{
	int done = 0;
	unsigned i;
	port_places_counts[PORT_PLACES_DRAWS]++;
	port_places_counts[PORT_PLACES_TRIANGLES] += made;
	if (!nowhere)
		done = port_vulkan_pixel_draw_places(target, vertices, (unsigned const (*)[3])places, made, x0, y0, x1, y1,
			mask, pixel);
	if (!done)
	{
		static struct port_target_list triangles;
		if (!port_target_list_for(&triangles, made))
		{
			port_target_counts.undrawn++;
			return;
		}
		for (i = 0; i < made; i++)
			port_triangle_of_places(&triangles.at[i], vertices, places[i]);
		if (nowhere)
		{
			port_target_places(triangles.at, made, pixel);
			done = port_vulkan_pixel_draw(target, triangles.at, made, x0, y0, x1, y1, mask, pixel);
		}
		if (!done)
		{
			port_places_counts[PORT_PLACES_SOFTWARE]++;
			port_target_software(target, triangles.at, made, x0, y0, x1, y1, mask, pixel_on ? pixel : NULL);
			return;
		}
	}
	port_target_counts.backend_draws++;
	port_visibility_draw(PORT_VISIBILITY_DRAWN, 0);
}

/* a draw made from its places, where it can be; 1 when it is done with (none of its triangles may have been left). With
   the check it is only got ready for port_places_compare, and the answer is 0 */
static int port_target_draw_places(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count,
	struct port_target const *target, DWORD mask)
{
	struct port_pixel_state pixel;
	DWORD x0, y0, x1, y1;
	unsigned made;
	int pixel_on, nowhere = 0;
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
	if (port_places_mode == PORT_PLACES_CHECK)
	{
		/* (what is culled here is counted when the triangles are written out) */
		unsigned long const culled = port_pixel_counts.culled;
		if (port_assemble_places(primitive, vertices, count, port_places, port_places_room, &port_places_made))
			port_places_vertices = vertices;
		port_pixel_counts.culled = culled;
		return 0;
	}
	if (!port_assemble_places(primitive, vertices, count, port_places, port_places_room, &made))
		return 0;
	pixel_on = port_pixel_begin(&pixel);
	port_visibility_draw(PORT_VISIBILITY_TRIANGLES, made);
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

/* a named draw (port_named) made from places by port_assemble_named (graphics_triangles.c), which cuts the triangles
   that need it and does every step above in one look at each different vertex. 1 when the draw is done with.
   *pixel_on: port_pixel_begin's answer for *pixel, left alone where the draw's pixel state was not begun here */
static int port_target_draw_corners(D3DPRIMITIVETYPE primitive, unsigned count, struct port_target const *target, DWORD mask,
	struct port_pixel_state *pixel, int *pixel_on)
{
	DWORD at[4];
	/* made: the triangles left; those the cull left; of the first, those beside the rectangle; the vertices;
	   whether a coordinate is no number */
	unsigned (*places)[3], made[5], left;
	if (port_places_on() != 1 || !port_named_on() || !port_vulkan_on() || port_vulkan_checking() ||
		D3D__RenderState[D3DRS_ZBIAS] || !port_primitive_culled(primitive) || count < 3)
		return 0;
	*pixel_on = port_pixel_begin(pixel);
	port_viewport_rectangle(target, &at[0], &at[1], &at[2], &at[3]);
	if (!port_assemble_named(primitive, port_named.vertices, port_named.used, port_named.room, port_named.order, count,
		pixel, *pixel_on, at, &places, made))
		return 0;
	port_visibility_draw(PORT_VISIBILITY_TRIANGLES, made[1]);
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

/* the check: the triangles written out, as they go to the backend, against the places' */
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
	port_places_counts[PORT_PLACES_COMPARED]++;
	if (!same && port_places_counts[PORT_PLACES_DIFFERENT]++ < 8)
		fprintf(stderr, "graphics: a draw's %u places are not its %u triangles written out (at %u)\n", made, count, i);
	port_places_vertices = NULL;
}

/* ---- a draw by its triangles ---- */

/* The draw's triangles to the path that draws them. With the backend on, every draw is offered to it first, so that
   one rasteriser writes all the depths that a test for equal depth compares later. What it does not take the software
   path draws in the memory (port_target_software) */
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
		port_visibility_draw(PORT_VISIBILITY_DRAWN, 0);
		if (done == 1)
			return;
		/* 2: the check wants the same draw in the memory */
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
	float stroke_width;                  /* (the line width state's bits are a float's) */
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
	/* the window answers its events within a long frame too */
	port_target_window_answer();
	/* (no places to compare yet: a draw that has none must not be held against an earlier one's) */
	port_places_vertices = NULL;
	/* from its triangles' places, where it can be: not with colours for the back, as a vertex has one colour there */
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
	port_visibility_draw(PORT_VISIBILITY_TRIANGLES, made);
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
	/* the draw stays within the viewport: only the triangles that can touch it */
	port_viewport_rectangle(&target, &at[0], &at[1], &at[2], &at[3]);
	made = port_target_inside(triangles.at, made, at[0], at[1], at[2], at[3]);
	port_places_compare(triangles.at, made, count, pixel_on ? &pixel : NULL, at[0], at[1], at[2], at[3]);
	if (made)
		port_target_drawn_by(&target, triangles.at, made, at, mask, &pixel, pixel_on);
	/* (with the check those left out are drawn in the memory, where no pixel may change) */
	else if (port_outside_count)
		port_target_drawn(port_target_raster(&target, port_outside_whole, port_outside_count, at[0], at[1], at[2], at[3],
			mask, pixel_on ? &pixel : NULL), 0);
}

/* ---- the device's draws ---- */

static void port_target_draw_timed(D3DPRIMITIVETYPE primitive, struct port_vertex_out const *vertices, unsigned count)
{
	struct port_target target;
	port_visibility_draw(PORT_VISIBILITY_GIVEN, 0);
	if (count && port_target_describe((struct D3DPixelContainer const *)port_graphics.render_target, &target))
	{
		port_target_draw_on(primitive, vertices, count, target);
		return;
	}
	/* a swizzled target: drawn as any other, but counted by its shape for the notes */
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
