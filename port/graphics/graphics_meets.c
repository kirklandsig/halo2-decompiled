/* port/graphics/graphics_meets.c: which memory a queued draw reads and
   writes, and which earlier draws it therefore has to wait for.

   A draw meets an earlier one that is still being drawn when it reads (a
   stage's texture or palette) what the other writes (its target or depth
   buffer), writes what the other reads, or writes what the other writes laid
   out another way: with another start or pitch, or in the swizzled order, a
   pixel of the one is not the pixel of the other at the same place, and may be
   in another band. Draws that write the same rows laid out alike do not meet:
   a row is the same band's in both, and a band draws them in their order. Nor
   do two draws that only test the same depth buffer, which is then read and
   not written.

   Nearly all draws that meet wait for the whole of the earlier one. The
   passes over the whole screen are the exception, below. */

#define _GNU_SOURCE

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_queue.h"

static void port_pipe_write_of(struct port_pipe_draw *d, BYTE const *bits, DWORD pitch, DWORD width, DWORD height,
	DWORD format, enum port_range_kind kind, int swizzled)
{
	struct port_pipe_range *r = &d->writes[d->write_count++];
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

   Such a read's rows are known beforehand: a flat read (mode 1) of a
   texture in rows with one level, by triangles that are flat (the same w
   and the same q at their corners), takes its row from a plane over the
   screen. For each band of the draw port_pipe_sources works out the rows
   its pixels may read (over the triangle's whole width, a pixel more at
   every side, two rows more at both ends, so the filter's second row and
   the rounding are inside), and from them the bands that wrote them. The
   draw then goes to the bands at once, and each of its bands waits only
   until those bands are past the earlier draw (port_pipe_behind); a write
   to memory an earlier pass reads waits for the bands that read its rows
   the same way, the table read the other way round.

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

   A triangle weighed through 1/w has no such plane: its draw waits for the
   whole earlier one. (Its rows can be told from its corners and edges, and
   that spares a third of the hand-over's waits; but with processors free
   the frame waits for the device's thread, not for these, and with fewer
   every band found waiting is one more thread asking for a processor.)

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

/* the bands holding the rows FIRST to LAST of a texture HEIGHT rows high
   as the stage's address mode brings them inside */
static unsigned long long port_pipe_source_bands(long first, long last, long height, DWORD address)
{
	unsigned bands = port_pipe_band_count;
	if (address == 1 || address == 2)
	{
		/* wrap: in one piece or two; mirror, or more than the height: any */
		if (first >= 0 && last < height)
			return port_raster_rows_bands(first, last, bands);
		if (address == 2 || last - first + 1 >= height)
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

/* the bands each band of the draw may read through a stage, into its
   SOURCES; 0 when they are not known beforehand (above) */
static int port_pipe_sources(struct port_pipe_draw *d, unsigned stage)
{
	struct port_raster_queued const *q = d->q;
	struct port_sampler const *s = &q->pixel.samplers[stage];
	unsigned long long *sources = d->sources[stage];
	/* a swizzled texture's coordinate is a fraction of its height
	   (graphics_samplers.c's reads multiply it out at level 0, the only level
	   here); a texture in rows has it in texels */
	double scale = s->linear ? 1.0 : (double)s->height;
	unsigned t, i;
	if (!port_pipe_passes() || !q->count || q->count > PORT_PIPE_SOURCE_TRIANGLES ||
		q->pixel.texture_modes[stage] != 1 || !s->linear == !s->swizzled || s->cube || s->volume || s->mip_levels != 1 ||
		s->format == PORT_SHADOW_FORMAT || !s->height || s->height > 8192 || !d->y1 || q->y0 >= d->y1)
		return 0;
	memset(sources, 0, sizeof(d->sources[stage]));
	/* for each triangle: its corners with the texture's row at each, the plane those
	   rows lie in, and then the rows each of the draw's bands reads */
	for (t = 0; t < q->count; t++)
	{
		struct port_triangle const *triangle = &q->triangles[t];
		double x[3], y[3], v[3], q0 = triangle->texture[0][stage][3], twice, gx, gy, across0, across1, margin;
		double low, high, left, right, up, down, most = 0.0, wide;
		long block, top, bottom;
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
   target's rows back into that memory, of the same size: each
   band of the copy writes the texels of its own rows
   (port_pipe_rows_done), so a texel's band is its row's there too */
static int port_pipe_sourced(struct port_pipe_range const *read, struct port_pipe_range const *write)
{
	if (!read->sourced || read->from != write->from)
		return 0;
	if (read->swizzled)
		return write->kind == PORT_RANGE_SWIZZLED && read->width == write->width && read->height == write->height;
	return read->pitch == write->pitch && !write->swizzled && write->kind != PORT_RANGE_SWIZZLED;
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

/* a swizzled target's pixels put into rows, or back: one of the two memories
   is read and the other written, and each band has its own rows of both */
static void port_pipe_swizzle_ranges(struct port_pipe_draw *d)
{
	struct port_raster_queued const *q = d->q;
	struct port_target const *t = &q->target;
	/* (the rows are laid out as the draws into them have them) */
	DWORD const format = t->format ^ 0x80000000u;
	port_pipe_write_of(d, t->bits, t->pitch, t->width, t->height, format, PORT_RANGE_SWIZZLED, 1);
	port_pipe_write_of(d, q->rows, t->pitch, t->width, t->height, format, PORT_RANGE_TARGET, 1);
	d->reads[0] = d->writes[q->kind == PORT_QUEUED_UNSWIZZLE ? 0 : 1];
	d->reads[0].banded = 1;
	d->read_count = 1;
	if (q->kind == PORT_QUEUED_UNSWIZZLE)
		d->writes[0] = d->writes[1];
	d->write_count = 1;
}

/* a stage's texture, and its palette */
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
	r->to = (BYTE const *)(s->palette + 256);
}

/* the memory a draw reads and writes, worked out when it is set up */
void port_pipe_ranges_of(struct port_pipe_draw *d)
{
	struct port_raster_queued const *q = d->q;
	struct port_target const *t = &q->target;
	unsigned stage;
	d->write_count = d->read_count = 0;
	if (q->kind == PORT_QUEUED_UNSWIZZLE || q->kind == PORT_QUEUED_SWIZZLE)
		port_pipe_swizzle_ranges(d);
	else if (t->bits)
		port_pipe_write_of(d, t->bits, t->pitch, t->width, t->height, t->format ^ (t->swizzled ? 0x80000000u : 0),
			q->kind == PORT_QUEUED_DRAW ? PORT_RANGE_TARGET : PORT_RANGE_CLEARED, t->swizzled != 0);
	if (q->pixel_on)
	{
		struct port_pixel_state const *p = &q->pixel;
		if (p->depth_bits)
		{
			port_pipe_write_of(d, p->depth_bits, p->depth_pitch, p->depth_width, p->depth_height, 0, PORT_RANGE_DEPTH, 0);
			/* (a band stores a depth word only with depth writes on, or the
			   stencil: port_raster_pixel_out, port_raster_tests_word) */
			d->writes[d->write_count - 1].tested_only = !(p->depth && p->writes_depth) && !p->stencil;
		}
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			if (p->samplers[stage].on && p->samplers[stage].bits)
				port_pipe_reads_of(d, stage);
	}
	port_pipe_ends_of(d);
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

/* whether two writes lie alike, so that a row is the same band's in both:
   memory in rows with the same start and pitch, whatever the two sizes and
   formats (a clear writes rows of whole words); a swizzled target's own with
   all of it the same */
static int port_pipe_alike(struct port_pipe_range const *a, struct port_pipe_range const *b)
{
	if (a->from != b->from || a->pitch != b->pitch)
		return 0;
	if (a->kind == PORT_RANGE_CLEARED || b->kind == PORT_RANGE_CLEARED || (!a->swizzled && !b->swizzled))
		return 1;
	return a->kind == b->kind && a->width == b->width && a->height == b->height && a->format == b->format;
}

/* the bands' waits for rows alone: NEEDS takes the bands of the earlier draw
   that each band waits for; emptied at the first such meeting (*PASSES 0) */
static void port_pipe_needs_begin(unsigned long long *needs, int *passes)
{
	if (!*passes)
		memset(needs, 0, PORT_RASTER_BANDS * sizeof(*needs));
	*passes = 1;
}

/* whether draw N must wait for the whole of draw M: 1 their writes are laid
   out differently, 2 M reads what N writes, 3 N reads what M writes; else 0.

   (The wait of kind 3 is for the whole memory M writes, not for the
   rectangle M draws against the texels N can reach: nearly all such waits
   are for a whole target just drawn, one full-screen pass after the
   other, so the finer test would spare one in a hundred.)

   NEEDS, when given, takes the bands of M that each band of N waits for
   where a stage's rows are known (port_pipe_sources), and *PASSES says
   that it did; such a meeting is no other's reason to wait for the whole
   of M */
int port_pipe_meets(struct port_pipe_draw const *n, struct port_pipe_draw const *m, unsigned long long *needs, int *passes)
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
			/* (its number read once: M's place may be set up for a later
			   draw just now, and the caller then drops the answer) */
			sourced = __atomic_load_n(&r->sourced, __ATOMIC_RELAXED);
			if (!needs || !sourced || !port_pipe_sourced(r, w))
				return 2;
			port_pipe_needs_begin(needs, passes);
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

/* a draw's SAME_WRITES, worked out as it is handed over: the one of the draw
   before it when both write alike */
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
