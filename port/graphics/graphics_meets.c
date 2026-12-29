/* port/graphics/graphics_meets.c: finds which earlier draws a queued
   draw must wait for by comparing the memory they read and write.

   Start with port_pipe_ranges_of. It records the memory ranges for one
   draw. port_pipe_same_writes groups consecutive draws with matching
   writes. port_pipe_apart uses those groups to rule out waits quickly.
   port_pipe_meets checks the remaining pairs and finds which bands
   must wait. graphics_bands.c calls these functions.

   Two draws meet if one reads memory the other writes outside the same
   band's own rows, or if they write overlapping memory with different
   layouts. A different start, pitch or swizzle can put the same bytes
   in different bands.

   Writes to the same rows in the same layout need no wait. Each band
   draws its rows in order. Two draws that only test the same depth
   buffer need no wait either.

   Usually the later draw waits for the earlier one to finish. Some
   full-screen passes can wait for individual bands instead.

   port_pipe_stage_hash also helps graphics_bands.c check whether a
   stage's texture changes while a draw is in the queue. It skips
   textures that overlap the draw's own target or depth buffer. */

#define _GNU_SOURCE

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_queue.h"

/* Describe the bytes and layout of one surface, including either side of a copy. */
static inline __attribute__((always_inline)) void port_pipe_set_range(struct port_pipe_range *r, BYTE const *bits,
	DWORD pitch, DWORD width, DWORD height, DWORD format, enum port_range_kind kind, int swizzled)
{
	memset(r, 0, sizeof(*r));
	r->from = bits;
	r->to = bits + (size_t)pitch * height;
	r->pitch = pitch;
	r->width = width;
	r->height = height;
	r->format = format;
	r->kind = kind;
	r->swizzled = swizzled;
}

/* ---- a full-screen pass that follows the bands of the one before ----

   The game's post-process draws come one after the other, each a quad
   over a whole target that reads the target the draw before it wrote (or
   writes the one that draw read). If each waited for the whole earlier
   draw, the bands would run dry at the end of every such pass until its
   last band was done.

   For a flat texture read (mode 1) with one level, constant q and no
   perspective correction, the texture row varies linearly across the
   triangle. port_pipe_sources finds the rows each band may read across
   the triangle's full width. It allows an extra pixel on each side and
   two extra rows at each end for rounding and filtering.

   Each band waits for the bands that wrote those rows (port_pipe_behind).
   If the earlier pass reads what the later one writes, we reverse the
   lookup. Each writing band waits for the bands that read its rows.

   This works for textures in rows and for swizzled targets copied back
   by port_raster_swizzled_close. Each band of the copy writes its own
   rows. Swizzled coordinates are fractions of the texture's dimensions.

   Other reads and incompatible layouts require the whole earlier draw
   to finish. Bands wait only for earlier draws, so the earliest unfinished
   draw can always proceed.

   A triangle with perspective correction (1/w) is not bounded here, because
   its texture row does not lie on a plane. The draw then waits for the whole
   earlier one. Finding the bounds from the edges and corners would save a
   third of the waits at hand-over, but the device thread still limits the
   frame when processors are free. With fewer processors, checking waiting
   bands adds work for the drawing threads.

   HALO2_PORT_RASTER_PASSES=0: every such draw waits for the whole one
   before it. The bands' check (HALO2_PORT_RASTER_PIPE=check) compares a
   stage's bytes over a whole draw, so it turns this off. */
#define PORT_PIPE_SOURCE_TRIANGLES 16   /* a pass's triangles at most */
static int port_pipe_passes_value = -1;

int port_pipe_passes(void)
{
	if (port_pipe_passes_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_RASTER_PASSES");
		port_pipe_passes_value = !(asked && !strcmp(asked, "0")) && !port_pipe_check;
	}
	return port_pipe_passes_value;
}

#define PORT_ADDRESS_MIRROR 2

/* the bands holding the rows FIRST to LAST of a texture HEIGHT rows high
   as the stage's address mode brings them inside */
static unsigned long long port_pipe_source_bands(long first, long last, long height, DWORD address)
{
	unsigned bands = port_pipe_band_count;
	if (address == D3DTADDRESS_WRAP || address == PORT_ADDRESS_MIRROR)
	{
		/* Rows inside the texture are read where they lie. Outside it, mirror may read any band, and so may
		   a wrap over a full height or more. A shorter wrap reads one run of rows, or two where it passes
		   the texture's end. */
		if (first >= 0 && last < height)
			return port_raster_rows_bands(first, last, bands);
		if (address == PORT_ADDRESS_MIRROR || last - first + 1 >= height)
			return port_raster_rows_bands(0, height - 1, bands);
		first = (first % height + height) % height;
		last = (last % height + height) % height;
		if (first <= last)
			return port_raster_rows_bands(first, last, bands);
		return port_raster_rows_bands(first, height - 1, bands) | port_raster_rows_bands(0, last, bands);
	}
	first = first < 0 ? 0 : first >= height ? height - 1 : first;
	last = last < 0 ? 0 : last >= height ? height - 1 : last;
	return port_raster_rows_bands(first, last, bands);
}

/* A triangle's texture row as a plane over the screen. ROW is the texture
   row at corner zero, Y that corner's place down the screen and GY the
   change from one screen row to the next. ACROSS0 and ACROSS1 are the
   changes from corner zero to either edge of the expanded screen rectangle.
   LOW and HIGH are the least and the greatest texture row at a corner.
   MARGIN widens the rows at both ends for rounding and filtering. TOP and
   BOTTOM are the triangle's screen rows, with one more at each end. */
struct port_pipe_row_plane
{
	double row, y, gy, across0, across1;
	double low, high, margin;
	long top, bottom;
};

/* Return 1 with a plane and conservative row bounds if the triangle permits linear interpolation. */
static inline __attribute__((always_inline)) int port_pipe_find_plane(struct port_triangle const *triangle,
	unsigned stage, double scale, struct port_pipe_row_plane *plane)
{
	double x[3], y[3], v[3], q0 = triangle->texture[0][stage][3];
	double twice_signed_area, gx, gy, left, right, up, down, most = 0.0, wide;
	unsigned i;
	if (port_triangle_perspective(triangle) || !(fabs(q0) < 1e6) || (q0 != 0.0 && fabs(q0) < 1e-3))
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
	plane->low = fmin(v[0], fmin(v[1], v[2]));
	plane->high = fmax(v[0], fmax(v[1], v[2]));
	left = fmin(x[0], fmin(x[1], x[2]));
	right = fmax(x[0], fmax(x[1], x[2]));
	up = fmin(y[0], fmin(y[1], y[2]));
	down = fmax(y[0], fmax(y[1], y[2]));
	twice_signed_area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
	/* Reject thin triangles when the band walk's single-precision error could exceed the margin. */
	wide = fmax(right - left, down - up) + 1.0;
	if (!(fabs(twice_signed_area) >= 1.0) || !(1e-6 * most * wide * wide <= 0.25 * fabs(twice_signed_area)))
		return 0;
	gx = ((v[1] - v[0]) * (y[2] - y[0]) - (v[2] - v[0]) * (y[1] - y[0])) / twice_signed_area;
	gy = ((x[1] - x[0]) * (v[2] - v[0]) - (x[2] - x[0]) * (v[1] - v[0])) / twice_signed_area;
	plane->across0 = gx * (left - 1.0 - x[0]);
	plane->across1 = gx * (right + 1.0 - x[0]);
	plane->margin = 2.0 + fabs(gx) + fabs(gy);
	plane->top = (long)floor(up) - 1;
	plane->bottom = (long)ceil(down) + 1;
	plane->row = v[0];
	plane->y = y[0];
	plane->gy = gy;
	return 1;
}

/* Add the source bands this triangle can read in each block of screen rows. */
static inline __attribute__((always_inline)) void port_pipe_add_source_bands(struct port_pipe_draw *d,
	unsigned stage, struct port_pipe_row_plane const *plane)
{
	struct port_sampler const *s = &d->q->pixel.samplers[stage];
	unsigned long long *sources = d->sources[stage];
	long block, top = plane->top, bottom = plane->bottom;
	if (top < (long)d->q->y0)
		top = (long)d->q->y0;
	if (bottom >= (long)d->y1)
		bottom = (long)d->y1 - 1;

	/* Bound the texture rows over each block of screen rows.
	   Successive blocks go to the bands in turn. */
	for (block = top / PORT_RASTER_BAND_ROWS;
		top <= bottom && block <= bottom / PORT_RASTER_BAND_ROWS; block++)
	{
		double a = plane->row + plane->gy * ((double)(block * PORT_RASTER_BAND_ROWS - 1) - plane->y);
		double b = plane->row + plane->gy * ((double)((block + 1) * PORT_RASTER_BAND_ROWS + 1) - plane->y);
		double from = fmin(a, b) + fmin(plane->across0, plane->across1);
		double to = fmax(a, b) + fmax(plane->across0, plane->across1);
		/* (a pixel's place is inside the triangle: no further than its
		   corners' rows) */
		from = fmin(fmax(from, plane->low), plane->high);
		to = fmax(fmin(to, plane->high), plane->low);
		sources[(unsigned long)block % port_pipe_band_count] |= port_pipe_source_bands((long)floor(from - plane->margin),
			(long)floor(to + plane->margin), (long)s->height, s->address_v);
	}
}

/* Records in sources[stage][band] a bit for each band whose texture rows
   this band may read. Returns 0 if the rows cannot be bounded in advance. */
static int port_pipe_sources(struct port_pipe_draw *d, unsigned stage)
{
	struct port_raster_queued const *q = d->q;
	struct port_sampler const *s = &q->pixel.samplers[stage];
	unsigned long long *sources = d->sources[stage];
	/* a swizzled texture's coordinate is a fraction of its height
	   (graphics_texel_reads.c's reads multiply it out at level 0, the only level
	   here); a texture in rows has it in texels */
	double scale = s->linear ? 1.0 : (double)s->height;
	unsigned const count = q->triangles.band_list.count;
	unsigned t;
	if (!port_pipe_passes() || !count || count > PORT_PIPE_SOURCE_TRIANGLES ||
		q->pixel.texture_modes[stage] != PORT_MODE_FLAT || !s->linear == !s->swizzled ||
		s->cube || s->volume || s->mip_levels != 1 ||
		s->format == PORT_SHADOW_FORMAT || !s->height || s->height > 8192 || !d->y1 || q->y0 >= d->y1)
		return 0;
	memset(sources, 0, sizeof(d->sources[stage]));
	for (t = 0; t < count; t++)
	{
		struct port_triangle triangle;
		struct port_pipe_row_plane plane;
		port_band_triangle(&triangle, &q->triangles.band_list, t);
		if (!port_pipe_find_plane(&triangle, stage, scale, &plane))
			return 0;
		port_pipe_add_source_bands(d, stage, &plane);
	}
	return 1;
}

/* Can the read's source bands identify the bands that write those rows?
   Both ranges must start together. Linear rows need the same pitch.
   A swizzled read needs a copy back of the same width and height,
   since port_pipe_rows_done copies each band's own texels. */
static int port_pipe_sourced(struct port_pipe_range const *read, struct port_pipe_range const *write)
{
	if (!read->sourced || read->from != write->from)
		return 0;
	if (read->swizzled)
		return write->kind == PORT_RANGE_SWIZZLED && read->width == write->width && read->height == write->height;
	return read->pitch == write->pitch && !write->swizzled && write->kind != PORT_RANGE_SWIZZLED;
}

/* Find the outer bounds of the ranges. An empty list keeps inverted bounds so it overlaps nothing. */
static inline __attribute__((always_inline)) void port_pipe_find_bounds(struct port_pipe_range const *ranges,
	unsigned count, BYTE const **from, BYTE const **to)
{
	unsigned i;
	*from = (BYTE const *)~(size_t)0;
	*to = NULL;
	for (i = 0; i < count; i++)
	{
		if (ranges[i].from < *from)
			*from = ranges[i].from;
		if (ranges[i].to > *to)
			*to = ranges[i].to;
	}
}

/* Tag both copies of a swizzled target so the queue can match their layouts. */
static inline __attribute__((always_inline)) DWORD port_pipe_format_tag(DWORD format, int swizzled)
{
	return format ^ (swizzled ? 0x80000000u : 0);
}

/* a swizzled target's pixels put into rows, or back: one of the two memories
   is read and the other written, and each band has its own rows of both */
static void port_pipe_swizzle_ranges(struct port_pipe_draw *d)
{
	struct port_raster_queued const *q = d->q;
	struct port_target const *t = &q->target;
	DWORD const format = port_pipe_format_tag(t->format, 1);
	int const to_rows = q->kind == PORT_QUEUED_UNSWIZZLE;
	struct port_pipe_range *swizzled = to_rows ? d->reads : d->writes;
	struct port_pipe_range *rows = to_rows ? d->writes : d->reads;
	port_pipe_set_range(swizzled, t->bits, t->pitch, t->width, t->height, format, PORT_RANGE_SWIZZLED, 1);
	port_pipe_set_range(rows, q->rows, t->pitch, t->width, t->height, format, PORT_RANGE_TARGET, 1);
	d->reads[0].banded = 1;
	d->read_count = d->write_count = 1;
}

/* Adds a stage's texture to D's reads, and its palette if it has one. */
static void port_pipe_reads_of(struct port_pipe_draw *d, unsigned stage)
{
	struct port_sampler const *s = &d->q->pixel.samplers[stage];
	struct port_pipe_range *r = &d->reads[d->read_count++];
	memset(r, 0, sizeof(*r));
	r->from = s->bits;
	r->to = s->bits + port_raster_stage_bytes(s);
	/* (the texture's size and layout, for port_pipe_sourced) */
	r->pitch = s->pitch;
	r->width = s->width;
	r->height = s->height;
	r->swizzled = s->swizzled != 0;
	r->sourced = port_pipe_sources(d, stage) ? (int)stage + 1 : 0;
	if (!s->palette)
		return;
	r = &d->reads[d->read_count++];
	memset(r, 0, sizeof(*r));
	r->from = (BYTE const *)s->palette;
	r->to = (BYTE const *)(s->palette + PORT_PALETTE_ENTRIES);
}

/* Fills in D's read and write ranges and the outer bounds of each. A frame copy's source counts as a write. */
void port_pipe_ranges_of(struct port_pipe_draw *d)
{
	struct port_raster_queued const *q = d->q;
	struct port_target const *t = &q->target;
	unsigned stage;
	d->write_count = d->read_count = 0;
	if (q->kind == PORT_QUEUED_UNSWIZZLE || q->kind == PORT_QUEUED_SWIZZLE)
		port_pipe_swizzle_ranges(d);
	else if (t->bits)
		port_pipe_set_range(&d->writes[d->write_count++], t->bits, t->pitch, t->width, t->height,
			port_pipe_format_tag(t->format, t->swizzled),
			q->kind == PORT_QUEUED_DRAW ? PORT_RANGE_TARGET : PORT_RANGE_CLEAR_OR_COPY, t->swizzled != 0);
	if (q->pixel_on)
	{
		struct port_pixel_state const *p = &q->pixel;
		if (p->depth_bits)
		{
			struct port_pipe_range *depth = &d->writes[d->write_count++];
			port_pipe_set_range(depth, p->depth_bits, p->depth_pitch, p->depth_width, p->depth_height,
				0, PORT_RANGE_DEPTH, 0);
			/* (a band stores a depth word only with depth writes on, or the
			   stencil: port_raster_pixel_out, port_raster_tests_word) */
			depth->tested_only = !(p->depth && p->writes_depth) && !p->stencil;
		}
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (p->samplers[stage].on && p->samplers[stage].bits)
				port_pipe_reads_of(d, stage);
	}
	port_pipe_find_bounds(d->reads, d->read_count, &d->read_from, &d->read_to);
	port_pipe_find_bounds(d->writes, d->write_count, &d->write_from, &d->write_to);
}

static int port_pipe_meet(struct port_pipe_range const *a, struct port_pipe_range const *b)
{
	return a->from < b->to && b->from < a->to;
}

/* a read made band by band against a write of the same memory laid out the
   same way: a band reads only what it wrote itself, in the draws' order,
   so neither waits for the other */
static int port_pipe_banded(struct port_pipe_range const *read, struct port_pipe_range const *write)
{
	if (!read->banded || read->from != write->from || read->pitch != write->pitch)
		return 0;
	/* (a swizzled target's own memory alone with the same size) */
	if (read->kind == PORT_RANGE_SWIZZLED || write->kind == PORT_RANGE_SWIZZLED)
		return read->kind == write->kind && read->width == write->width && read->height == write->height;
	return 1;
}

/* Do both writes assign the same bytes to the same band?
   The start and pitch must match. That suffices for two linear writes
   or when either range is PORT_RANGE_CLEAR_OR_COPY. Otherwise the kind,
   dimensions and format must match too. */
static int port_pipe_alike(struct port_pipe_range const *a, struct port_pipe_range const *b)
{
	if (a->from != b->from || a->pitch != b->pitch)
		return 0;
	if (a->kind == PORT_RANGE_CLEAR_OR_COPY || b->kind == PORT_RANGE_CLEAR_OR_COPY || (!a->swizzled && !b->swizzled))
		return 1;
	return a->kind == b->kind && a->width == b->width && a->height == b->height && a->format == b->format;
}

/* Makes NEEDS ready to take the bands of the earlier draw that each band
   waits for. The first call for two draws finds *PASSES at 0, empties NEEDS
   and sets *PASSES to 1. Later calls leave NEEDS as it is. */
static void port_pipe_needs_begin(unsigned long long *needs, int *passes)
{
	if (!*passes)
		memset(needs, 0, PORT_RASTER_BANDS * sizeof(*needs));
	*passes = 1;
}

/* Returns the reason N must wait for all of the earlier draw M.
   1   Their writes overlap with different layouts.
   2   M reads what N writes.
   3   N reads what M writes.
   0   No whole-draw wait. Individual bands may still have to wait.

   Pass NULL for NEEDS to disable waits by band. Otherwise start *PASSES
   at 0. If the result is 0 and *PASSES is 1, NEEDS[band] has a bit for
   each band of M that this band of N depends on.

   For case 3 we compare whole memory ranges. Nearly all such draws read
   a whole target just drawn. Comparing the drawn rectangle with the
   reachable texels would save about one wait in a hundred. */
int port_pipe_meets(struct port_pipe_draw const *n, struct port_pipe_draw const *m,
	unsigned long long *needs, int *passes)
{
	unsigned i, j, band;
	for (i = 0; i < n->write_count; i++)
	{
		struct port_pipe_range const *w = &n->writes[i];
		for (j = 0; j < m->write_count; j++)
		{
			struct port_pipe_range const *o = &m->writes[j];
			if (!(w->tested_only && o->tested_only) && port_pipe_meet(w, o) && !port_pipe_alike(w, o))
				return 1;
		}
		for (j = 0; j < m->read_count && !w->tested_only; j++)
		{
			struct port_pipe_range const *r = &m->reads[j];
			int sourced;
			if (!port_pipe_meet(w, r) || port_pipe_banded(r, w))
				continue;
			/* Save the stage number plus one for the array index below.
			   port_pipe_sourced checks SOURCED again for zero. Always use
			   the saved value for the index because another thread may
			   already be preparing M's slot for a later draw. If the slot
			   changes hands, port_pipe_find_met in graphics_bands.c
			   discards the answer. */
			sourced = __atomic_load_n(&r->sourced, __ATOMIC_RELAXED);
			if (!needs || !sourced || !port_pipe_sourced(r, w))
				return 2;
			port_pipe_needs_begin(needs, passes);
			/* Reverse M's source masks. Each band of N must wait for
			   every band of M that reads the rows it will overwrite. */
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
			if (w->tested_only || !port_pipe_meet(r, w) || port_pipe_banded(r, w))
				continue;
			if (!needs || !port_pipe_sourced(r, w))
				return 3;
			port_pipe_needs_begin(needs, passes);
			for (band = 0; band < port_pipe_band_count; band++)
				needs[band] |= n->sources[r->sourced - 1][band];
		}
	return 0;
}

/* Gives consecutive draws with identical write ranges and layouts the
   same nonzero number for port_pipe_apart. Leaves it at 0 if the draw's
   own write ranges overlap. */
void port_pipe_same_writes(struct port_pipe_draw *d, struct port_pipe_draw const *before)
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
int port_pipe_apart(struct port_pipe_draw const *n, struct port_pipe_draw const *m)
{
	return n->same_writes && n->same_writes == m->same_writes &&
		(n->read_to <= m->write_from || m->write_to <= n->read_from) &&
		(m->read_to <= n->write_from || n->write_to <= m->read_from);
}

/* a stage's bytes hashed for the bands' check: 0 for one that is off, 1 for
   one over the draw's own target or depth buffer */
unsigned long long port_pipe_stage_hash(struct port_pipe_draw const *d, unsigned stage)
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
	return port_raster_stage_hash(&d->q->pixel, stage);
}
