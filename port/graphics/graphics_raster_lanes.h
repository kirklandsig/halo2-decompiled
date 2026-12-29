/* port/graphics/graphics_raster_lanes.h draws a triangle's rows in one band,
   four or eight columns at a time. Start at PORT_W(rows_of) for the row
   loop. PORT_W(rows_one_group_of) is a shorter loop for a small triangle no
   wider than one group. PORT_W(rows) chooses between the two and their
   forms. PORT_W(covered) separately finds
   the rows of a small triangle that have a covered pixel. The parts this
   file includes take a span of pixels on from there:

     graphics_raster_lanes_spans.h    through the pixel stage, or into the
                                      pixels that wait for a whole span
     graphics_raster_lanes_finish.h   through the blend, the depth and the
                                      stencil to the target

   graphics_raster.c includes this file once for each form in graphics_lanes.h.
   Its section "the band walk four or eight columns at a time" explains
   what each lane does. */

#include "graphics_lanes.h"

/* the lanes' numbers */
PORT_W_INLINE wide_ivec PORT_W(count)(void)
{
#if PORT_WIDE_LANES == 8
	return (wide_ivec){ 0, 1, 2, 3, 4, 5, 6, 7 };
#else
	return (wide_ivec){ 0, 1, 2, 3 };
#endif
}

/* Space for up to a span of waiting pixels followed by one more
   group of lanes. */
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
	if (bits == PORT_KEEPS_LESS_EQUAL)   /* (most draws' depth test) */
		return ~(a > b);
	if (bits & 1)
		kept |= a > b;
	if (bits & 2)
		kept |= a == b;
	if (bits & 4)
		kept |= a < b;
	return kept;
}

#include "graphics_raster_lanes_finish.h"
#include "graphics_raster_lanes_spans.h"

/* the rows of a small triangle's box (at most eight columns and
   PORT_RASTER_COVERED_ROWS rows) with a pixel its edges keep, a bit a row
   from the box's first; every bit where its numbers may not fit. HALF: 1,
   the even rows alone; 2, even rows with a pixel kept in an even column */
static __attribute__((noinline)) unsigned PORT_W(covered)(struct port_raster_corners const *c, int half)
{
	wide_ivec at[3], down[3], edge_threshold[3], ahead[3];
	wide_ivec inside = PORT_W(count)() < port_w_splati((int)(c->right - c->left) + 1);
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
		edge_threshold[i] = port_w_splati(port_top_left(c->x[a], c->y[a], c->x[b], c->y[b]) ? -1 : 0);
	}
	for (; bit != all; bit += bit)
	{
		if (port_w_bits((at[0] > edge_threshold[0]) & (at[1] > edge_threshold[1]) &
				(at[2] > edge_threshold[2]) & inside) ||
			(two && port_w_bits((at[0] - ahead[0] > edge_threshold[0]) & (at[1] - ahead[1] > edge_threshold[1]) &
				(at[2] - ahead[2] > edge_threshold[2]) & rest)))
			rows |= bit;
		for (i = 0; i < 3; i++)
			at[i] += down[i];
	}
	return half ? rows & (c->top & 1 ? 0xaaaaaaaau : 0x55555555u) : rows;
}

/* ---- a triangle's rows in this band ----

   What stays the same over the triangle is worked out first (edges_of). Each
   row then finds its columns (row_near, or row_far where the edges' values
   are too large for 32 bits), and each group of them loses lanes to the
   edges, the pattern of holes, the depth and the stencil. A whole group goes
   straight to the pixel stage (whole_out). For a partial group, wait appends
   the surviving lanes to the waiting pixels. Once a span is full, part_out
   draws it and moves any remaining pixels to the front. One kind of group is not
   shaded: where the texels of a group before it have shown that the row
   keeps its colors, leave_group writes only its depths and stencils. Every
   step is a part of rows_of's loop, so each form has them all in one
   function. */

/* These fields describe the triangle's three edges in w->order.
   START is the edge value at the box's first pixel. Each column to the
   right subtracts STEP. Each row down adds DOWN.
   If PORT_W(near) guarantees that 32 bits suffice, edges_of sets the
   NARROW fields directly. Otherwise it computes START, STEP and DOWN
   in 64 bits and checks whether the values fit in 32 bits.
   Read START, STEP and DOWN only when FITS is 0. Read the NARROW
   fields only when FITS is 1. */
struct PORT_W(edges)
{
	long long start[3], step[3], down[3];
	int top_left[3];
	/* FITS: the values fit 32 bits everywhere in the box and two groups to
	   its right. The NARROW fields are then the three above in 32 bits.
	   STEPS is what each lane loses against its group's first column.
	   A kept pixel's value is above EDGE_THRESHOLD. AHEAD is what the next
	   group loses. SMALL: the box is at most two groups across, so every
	   group of it is taken. Else OVER_STEP, 1 over a column's step, finds
	   where a row begins and ends */
	int fits, small;
	int narrow_start[3], narrow_step[3], narrow_down[3];
	double over_step[3];
	wide_ivec steps[3], edge_threshold[3], ahead[3];
};

/* a row: its first and last column to check, from the box's left side, and
   the edges' values at the group's lanes, in 32 bits (NARROW) or in doubles,
   half a group each, with what the next group loses */
struct PORT_W(row)
{
	long first, last;
	int narrow;
	wide_ivec at[3];
#if PORT_WIDE_LANES == 8
	__m256d low[3], high[3], over[3];
#else
	__m128d low[3], high[3], over[3];
#endif
};

/* whether the edges' values, given in 64 bits, fit 32 */
PORT_W_INLINE int PORT_W(edges_fit)(struct PORT_W(edges) const *e, long across_columns, long down_rows)
{
	int i;
	for (i = 0; i < 3; i++)
	{
		long long across = e->step[i] * across_columns, down = e->down[i] * down_rows;
		long long a = e->start[i], b = a - across, c = a + down, d = c - across, low = a, high = a;
		low = b < low ? b : low;
		low = c < low ? c : low;
		low = d < low ? d : low;
		high = b > high ? b : high;
		high = c > high ? c : high;
		high = d > high ? d : high;
		if (low < INT_MIN || high > INT_MAX || across < INT_MIN || across > INT_MAX || down < INT_MIN || down > INT_MAX)
			return 0;
	}
	return 1;
}

/* 1 if the triangle is so small that its edges' values surely fit 32 bits
   anywhere in its box (64 are two or more instructions each here). Its
   corners lie within PORT_RASTER_NARROW steps of the box's corner, and the
   box is no larger. An edge's value is then a sum of two products of at
   most 2^27 and two steps' under 2^28 (32 columns and two groups across,
   32 rows down) */
PORT_W_INLINE int PORT_W(near)(struct port_raster_wide const *w)
{
	unsigned long const over = PORT_RASTER_NARROW, twice = 2ul * PORT_RASTER_NARROW;
	int i, near = w->right - w->left <= PORT_RASTER_NARROW / PORT_RASTER_STEP &&
		w->bottom - w->top <= PORT_RASTER_NARROW / PORT_RASTER_STEP;
	for (i = 0; i < 3; i++)
		near &= (unsigned long)(w->x[i] - w->left * PORT_RASTER_STEP) + over <= twice &&
			(unsigned long)(w->y[i] - w->top * PORT_RASTER_STEP) + over <= twice;
	return near;
}

PORT_W_INLINE void PORT_W(edges_of)(struct port_raster_wide const *w, struct PORT_W(edges) *e, wide_ivec columns, int span,
	int near)
{
	long const left = w->left, right = w->right;
	int i;
	for (i = 0; i < 3; i++)
	{
		int a = w->order[i], b = w->order[(i + 1) % 3];
		e->top_left[i] = port_top_left(w->x[a], w->y[a], w->x[b], w->y[b]);
		if (near)
		{
			int dx = (int)(w->x[b] - w->x[a]), dy = (int)(w->y[b] - w->y[a]);
			e->narrow_step[i] = dy * PORT_RASTER_STEP;
			e->narrow_down[i] = dx * PORT_RASTER_STEP;
			e->narrow_start[i] = dx * (int)(w->top * PORT_RASTER_STEP - w->y[a]) - dy * (int)(left * PORT_RASTER_STEP - w->x[a]);
			continue;
		}
		e->step[i] = (long long)(w->y[b] - w->y[a]) * PORT_RASTER_STEP;
		e->down[i] = (long long)(w->x[b] - w->x[a]) * PORT_RASTER_STEP;
		e->start[i] = port_edge(w->x[a], w->y[a], w->x[b], w->y[b], left * PORT_RASTER_STEP, w->top * PORT_RASTER_STEP);
	}
	e->small = right - left < 2 * span;
	e->fits = near || PORT_W(edges_fit)(e, right - left + 2 * span, w->bottom - w->top);
	if (!e->fits)
		return;
	for (i = 0; i < 3; i++)
	{
		if (!near)
		{
			e->narrow_start[i] = (int)e->start[i];
			e->narrow_down[i] = (int)e->down[i];
			e->narrow_step[i] = (int)e->step[i];
		}
		e->steps[i] = columns * port_w_splati(e->narrow_step[i]);
		e->edge_threshold[i] = port_w_splati(e->top_left[i] ? -1 : 0);
		e->ahead[i] = port_w_splati(span * e->narrow_step[i]);
		e->over_step[i] = e->small || !e->narrow_step[i] ? 0.0 : 1.0 / (double)e->narrow_step[i];
	}
}

/* Narrow R's columns FIRST to LAST to those the edges may keep in ROW, and
   write the edges' values at the first group's lanes to AT. Return 0 if
   the bounds cross before alignment. Aligning FIRST to an even column can
   also leave an empty row, but then return 1. This is for edges whose values
   fit 32 bits. The caller sets FIRST and LAST to the ends of the box. The
   columns may be a few too many at both ends, as each group asks the edges.
   With APART 2 the row starts at an even column. */
PORT_W_INLINE int PORT_W(row_near)(struct port_raster_wide const *w, struct PORT_W(edges) const *e, struct PORT_W(row) *r,
	long row, int apart)
{
	int from[3], i;
	for (i = 0; i < 3; i++)
		from[i] = e->narrow_start[i] + e->narrow_down[i] * (int)(row - w->top);
	if (!e->small)
	{
		/* (an edge's crossing is worked out within a thousandth of a
		   column: two more on its side hold every column kept) */
		for (i = 0; i < 3; i++)
		{
			double q = (double)from[i] * e->over_step[i];
			long k;
			if (e->narrow_step[i] == 0)
				continue;
			q = q > 1e9 ? 1e9 : q < -1e9 ? -1e9 : q;
			k = (long)q;
			if (e->narrow_step[i] > 0 && k + 2 < r->last)
				r->last = k + 2;
			else if (e->narrow_step[i] < 0 && k - 2 > r->first)
				r->first = k - 2;
		}
		if (r->first > r->last)
			return 0;
	}
	/* (from an even column) */
	if (apart == 2)
		r->first += (w->left + r->first) & 1;
	for (i = 0; i < 3; i++)
		r->at[i] = port_w_splati(from[i] - (int)r->first * e->narrow_step[i]) - e->steps[i];
	return 1;
}

/* Prepare the first group's edge values and the steps to the next
   group for perspective interpolation. The triangle needs 64-bit edge
   calculations, but the trimmed row may fit in 32 bits. Use 32-bit
   integers if every edge fits at both ends of the row. Otherwise use
   doubles. */
PORT_W_INLINE void PORT_W(row_far_lanes)(struct PORT_W(edges) *e, struct PORT_W(row) *r, long long const edge[3],
	wide_ivec columns, int apart)
{
	int const span = PORT_WIDE_LANES * apart;
	int i;
	for (i = 0; i < 3; i++)
	{
		long long at_last = edge[i] - (long long)(r->last - r->first) * e->step[i];
		if (edge[i] < INT_MIN || edge[i] > INT_MAX || at_last < INT_MIN || at_last > INT_MAX)
			r->narrow = 0;
	}
	for (i = 0; i < 3; i++)
		if (r->narrow)
		{
			/* (a lane past the row's last column may wrap: it is never
			   used) */
			r->at[i] = (wide_ivec)((PORT_W(uvec))port_w_splati(edge[i]) -
				(PORT_W(uvec))columns * (PORT_W(uvec))port_w_splati(e->step[i]));
			e->ahead[i] = port_w_splati((long long)span * e->step[i]);
		}
		else
		{
			double from = (double)edge[i], by = (double)e->step[i] * apart;
#if PORT_WIDE_LANES == 8
			r->low[i] = PORT_M(setr_pd)(from, from - by, from - 2.0 * by, from - 3.0 * by);
			r->high[i] = PORT_M(setr_pd)(from - 4.0 * by, from - 5.0 * by, from - 6.0 * by, from - 7.0 * by);
			r->over[i] = PORT_M(set1_pd)(8.0 * by);
#else
			r->low[i] = _mm_setr_pd(from, from - by);
			r->high[i] = _mm_setr_pd(from - 2.0 * by, from - 3.0 * by);
			r->over[i] = _mm_set1_pd(4.0 * by);
#endif
		}
}

/* a row whose edges' values do not fit: its columns narrowed and then
   trimmed to exactly those kept, as the plain way does; 0 where it has none */
PORT_W_INLINE int PORT_W(row_far)(struct port_raster_wide const *w, struct PORT_W(edges) *e, struct PORT_W(row) *r,
	long row, wide_ivec columns, int apart)
{
	long long edge[3];   /* at the row's first column */
	int i;
	for (i = 0; i < 3; i++)
		edge[i] = e->start[i] + e->down[i] * (row - w->top);
	for (i = 0; i < 3; i++)
	{
		double q;
		long k;
		if (e->step[i] == 0)
			continue;
		q = (double)edge[i] / (double)e->step[i];
		q = q > 1e9 ? 1e9 : q < -1e9 ? -1e9 : q;
		k = (long)q;
		if (e->step[i] > 0 && k + 1 < r->last)
			r->last = k + 1;
		else if (e->step[i] < 0 && k - 1 > r->first)
			r->first = k - 1;
	}
	if (r->first > r->last)
		return 0;
	for (i = 0; i < 3; i++)
		edge[i] -= (long long)r->first * e->step[i];
	while (r->first <= r->last && !port_raster_edges_keep(edge, e->step, e->top_left, 0))
	{
		for (i = 0; i < 3; i++)
			edge[i] -= e->step[i];
		r->first++;
	}
	while (r->last >= r->first && !port_raster_edges_keep(edge, e->step, e->top_left, r->last - r->first))
		r->last--;
	if (apart == 2 && ((w->left + r->first) & 1))
	{
		for (i = 0; i < 3; i++)
			edge[i] -= e->step[i];
		r->first++;
	}
	if (r->first > r->last)
		return 0;
	if (w->perspective)
		PORT_W(row_far_lanes)(e, r, edge, columns, apart);
	return 1;
}

/* Join LOW's and HIGH's doubles, half a group each, to one vector of floats. */
#if PORT_WIDE_LANES == 8
PORT_W_INLINE wide_vec PORT_W(joined_floats)(__m256d low, __m256d high)
{
	return (wide_vec)PORT_M(insertf128_ps)(PORT_M(castps128_ps256)(PORT_M(cvtpd_ps)(low)), PORT_M(cvtpd_ps)(high), 1);
}
#else
PORT_W_INLINE wide_vec PORT_W(joined_floats)(__m128d low, __m128d high)
{
	return (wide_vec)_mm_movelh_ps(_mm_cvtpd_ps(low), _mm_cvtpd_ps(high));
}
#endif

/* Write the edges' values at the group's lanes to EDGE as floats.
   PORT_W(inputs_of) makes the shares from them: how much of the pixel's
   inputs comes from the corner opposite each edge. */
PORT_W_INLINE void PORT_W(row_shares)(struct PORT_W(row) const *r, wide_vec edge[3])
{
	int i;
	for (i = 0; i < 3; i++)
		edge[i] = r->narrow ? port_w_float(r->at[i]) : PORT_W(joined_floats)(r->low[i], r->high[i]);
}

#if PORT_WIDE_LANES == 8
/* edge I's values at the lanes of the group that lies GROUPS further right */
PORT_W_INLINE wide_vec PORT_W(share_ahead)(struct PORT_W(row) const *r, struct PORT_W(edges) const *e, int i, int groups)
{
	__m256d past;
	if (r->narrow)
		return port_w_float(r->at[i] - e->ahead[i] * groups);
	past = r->over[i] * PORT_M(set1_pd)((double)groups);
	return PORT_W(joined_floats)(r->low[i] - past, r->high[i] - past);
}
#endif

/* Advance all three edge values to the next group of columns. */
PORT_W_INLINE void PORT_W(row_on)(struct PORT_W(row) *r, struct PORT_W(edges) const *e)
{
	int i;
	if (r->narrow)
		for (i = 0; i < 3; i++)
			r->at[i] = (wide_ivec)((PORT_W(uvec))r->at[i] - (PORT_W(uvec))e->ahead[i]);
	else
		for (i = 0; i < 3; i++)
		{
			r->low[i] -= r->over[i];
			r->high[i] -= r->over[i];
		}
}

/* the lanes the stipple pattern keeps: its row, turned to the group's first
   column (columns start at 0) */
PORT_W_INLINE int PORT_W(holes_keep)(DWORD pattern, long column, int apart)
{
	DWORD turned = pattern >> (column & 31) | pattern << (-column & 31);
	if (apart == 2)
	{
		/* (the even columns' bits side by side) */
		turned &= 0x5555;
		turned = (turned | turned >> 1) & 0x3333;
		turned = (turned | turned >> 2) & 0x0f0f;
		turned |= turned >> 4;
	}
	return (int)turned;
}

/* the lanes where a pixel of an earlier triangle waits (a lane of the
   record's past those that wait counts for nothing) */
PORT_W_INLINE int PORT_W(waits_here)(struct port_raster_carry const *carry, long column, wide_ivec rows_at, int apart)
{
	wide_ivec from = *(wide_ivec const *)(void const *)carry->numbers[PORT_RASTER_CARRY_COLUMN] - port_w_splati(column);
	wide_ivec here = (*(wide_ivec const *)(void const *)carry->numbers[PORT_RASTER_CARRY_ROW] == rows_at) &
		(from > -1) & (from < PORT_WIDE_LANES * apart) & (PORT_W(count)() < (int)carry->pending);
	int waiting = port_w_bits(here), hit = 0;
	for (; waiting; waiting &= waiting - 1)
		hit |= 1 << from[__builtin_ctz((unsigned)waiting)] / apart;
	return hit;
}

/* the pixels the tests left out, for the draw's counts */
struct PORT_W(left_out)
{
	unsigned long clipped, tested, stencil;
};

/* the depths D as a depth buffer keeps them (DEPTH_KIND D3DZB_USEW: on w,
   clipped at the near and the far end); the lanes of BITS that are left */
PORT_W_INLINE int PORT_W(depths_of)(struct port_pixel_state const *pixel, DWORD depth_kind, wide_vec d, int bits,
	wide_ivec *depth, struct PORT_W(left_out) *out)
{
	wide_ivec inside;
	if (depth_kind == D3DZB_USEW)
	{
		int kept;
		d = (wide_vec)((wide_ivec)(port_w_splat(1.0f) / d) & (d > port_w_splat(0.0f)));
		kept = port_w_bits((d >= port_w_splat(pixel->depth_near_test)) & (d <= port_w_splat(pixel->depth_far)));
		if (bits & ~kept)
			out->clipped += (unsigned long)__builtin_popcount((unsigned)(bits & ~kept));
		bits &= kept;
		/* the depth offset on w, as the plain way adds it */
		if (pixel->depth_offset)
			d += port_w_splat(pixel->depth_offset_units);
	}
	/* held at 0 and the largest, else add half and cut toward 0 */
	inside = d > port_w_splat(0.0f);
	*depth = port_w_whole(d + port_w_splat(0.5f)) & (inside | (d != d));
	inside = d >= port_w_splat(16777215.0f);
	*depth = (*depth & ~inside) | (inside & 16777215);
	return bits;
}

/* the group's words of the depth buffer (0 past its last column) */
PORT_W_INLINE wide_ivec PORT_W(words_at)(DWORD const *depths, long column, long width, int apart)
{
	DWORD __attribute__((aligned(32))) own[PORT_WIDE_LANES] = { 0 };
	int lane;
	if (column + PORT_WIDE_LANES * apart <= width)
		return apart == 2 ? PORT_W(evens)(depths + column) : port_w_load(depths + column);
	for (lane = 0; column + lane * apart < width; lane++)
		own[lane] = depths[column + lane * apart];
	return *(wide_ivec const *)own;
}

/* Return a mask of the lanes whose depth passes TEST against the stored depth in WORDS.
   TEST comes from port_raster_compare_bits. A NaN z depth becomes 0x80000000
   and must compare above every stored depth. Flip the sign bit of both operands
   so the signed comparison gives unsigned ordering. Depths on w need no flip. */
PORT_W_INLINE int PORT_W(depth_passes)(unsigned test, DWORD depth_kind, wide_ivec depth, wide_ivec words)
{
	wide_ivec const turn = port_w_splati(depth_kind == D3DZB_USEW ? 0 : 0x80000000u);
	return port_w_bits(PORT_W(compares)(test, depth ^ turn, port_w_down(words, 8) ^ turn));
}

/* AFTER back into the depth buffer, into a skipped row too; with columns
   skipped, only changed words, each in two columns of two rows */
PORT_W_INLINE void PORT_W(words_back)(struct port_raster_wide const *w, DWORD *depths, long column, wide_ivec words,
	wide_ivec after, int apart)
{
	struct port_pixel_state const *pixel = w->pixel;
	long const width = (long)pixel->depth_width;
	int lane;
	if (apart == 2)
	{
		/* (a word that changed, in two columns of two rows) */
		for (lane = 0; lane < PORT_WIDE_LANES; lane++)
			if (after[lane] != words[lane])
			{
				DWORD *word = depths + column + 2 * lane;
				word[0] = word[1] = (DWORD)after[lane];
				word = (DWORD *)((BYTE *)word + pixel->depth_pitch);
				word[0] = word[1] = (DWORD)after[lane];
			}
	}
	else if (column + PORT_WIDE_LANES <= width)
		port_w_store(depths + column, after);
	else
		for (lane = 0; column + lane < width; lane++)
			depths[column + lane] = (DWORD)after[lane];
	if (w->half == 1)
		for (lane = 0; lane < PORT_WIDE_LANES && column + lane < width; lane++)
			*(DWORD *)((BYTE *)(depths + column + lane) + pixel->depth_pitch) = (DWORD)after[lane];
}

/* Do the stencil test, then the depth test, and return the lanes of BITS
   that pass both. A lane that fails either does its operation on its word.
   TEST is the depth's compare. W's TEST_BITS holds the same compare in bits
   0 to 2 and the stencil's from bit 3 up. */
PORT_W_INLINE int PORT_W(stencil_passes)(struct port_raster_wide const *w, DWORD *depths, long column, DWORD depth_kind,
	unsigned test, wide_ivec depth, wide_ivec words, int bits, int apart, struct PORT_W(left_out) *out)
{
#if PORT_WIDE_LANES == 8
	wide_ivec const lane_bit = { 1, 2, 4, 8, 16, 32, 64, 128 };
#else
	wide_ivec const lane_bit = { 1, 2, 4, 8 };
#endif
	struct port_pixel_state const *pixel = w->pixel;
	wide_ivec after = words, lost;
	int kept = port_w_bits(PORT_W(compares)(w->test_bits >> 3, port_w_splati(pixel->stencil_reference & pixel->stencil_mask),
		words & port_w_splati(pixel->stencil_mask)));
	int failed = bits & ~kept;
	if (failed)
	{
		out->stencil += (unsigned long)__builtin_popcount((unsigned)failed);
		lost = (port_w_splati(failed) & lane_bit) != 0;
		after = (PORT_W(stencil)(pixel, pixel->stencil_fail, words) & lost) | (after & ~lost);
		bits &= kept;
	}
	if (depth_kind && bits)
	{
		kept = PORT_W(depth_passes)(test, depth_kind, depth, words);
		failed = bits & ~kept;
		if (failed)
		{
			out->tested += (unsigned long)__builtin_popcount((unsigned)failed);
			lost = (port_w_splati(failed) & lane_bit) != 0;
			after = (PORT_W(stencil)(pixel, pixel->stencil_depth_fail, words) & lost) | (after & ~lost);
			bits &= kept;
		}
	}
	if (port_w_bits(after != words))
		PORT_W(words_back)(w, depths, column, words, after, apart);
	return bits;
}

/* Return how many whole groups can be drawn together from the one at COLUMN on, up to column END. */
PORT_W_INLINE int PORT_W(groups_to)(struct PORT_W(edges) const *e, struct PORT_W(row) const *r, long column, long end)
{
	long const groups = (end - column + 1) / PORT_WIDE_LANES;
	return e->fits ? PORT_W(whole_groups)(r->at, e->ahead, e->edge_threshold, groups) : (int)groups;
}

#if PORT_WIDE_LANES == 8
/* The texels of the group P, whose inputs are IN, have just shown that its colors stay as they are. Return the column where
   this ends in the row: every group that begins between P and that column keeps its colors too. P's own column says that
   nothing is known of the next groups. GROUPS counts the row's whole groups from P on.
   This also writes to the triangle's NUMBERS: how far its coordinates reach, and how long no group asks this again. */
static __attribute__((noinline)) long PORT_W(dark_end)(struct port_raster_wide const *numbers, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(waiting) const *p, wide_vec const in[25], int groups)
{
	struct port_raster_wide *w = (struct port_raster_wide *)numbers;
	/* (the groups of parts are the second color's, then a stage's each) */
	unsigned const coordinates = port_wide_dark_stages(w->band) << 1;
	long const left = p->column[0], pixels = groups * (long)PORT_WIDE_LANES - 1;
	struct PORT_W(waiting) last;
	wide_vec to[25];
	float way, left_over_w = 1.0f, right_over_w = 1.0f;
	int i;
	if (w->dark_wait)
	{
		w->dark_wait--;
		return left;
	}
	if (w->dark_reach == PORT_DARK_UNASKED)
		w->dark_reach = port_raster_dark_reach(w);
	if (!coordinates || w->dark_reach < 0.0f)
		return left;
	*(wide_ivec *)last.column = *(wide_ivec const *)p->column + (groups - 1) * PORT_WIDE_LANES;
	*(wide_ivec *)last.row = *(wide_ivec const *)p->row;
	if (w->perspective)
	{
		left_over_w = right_over_w = 0.0f;
		for (i = 0; i < 3; i++)
		{
			float const over_w = w->over_w[w->order[(i + 2) % 3]];
			*(wide_vec *)last.edge[i] = PORT_W(share_ahead)(r, e, i, groups - 1);
			left_over_w += p->edge[i][0] * over_w;
			right_over_w += last.edge[i][PORT_WIDE_LANES - 1] * over_w;
		}
	}
	PORT_W(inputs_of)(w, &last, to, PORT_COORDINATE_GROUPS & ~coordinates);
	way = PORT_W(dark_way)(w->plan, w->band, left, left + pixels, p->row[0], in, to, w->dark_reach);
	/* WAY is a share of the texels between the row's two ends. Make it a share of the pixels, by 1/w at the left and at the
	   right end, and take one pixel off for the rounding. */
	if (way < 1.0f)
		way = way * left_over_w / (right_over_w + way * (left_over_w - right_over_w)) - 1.0f / (float)pixels;
	if (way <= 0.0f)
	{
		w->dark_pause = w->dark_wait = w->dark_pause < PORT_DARK_PAUSE_MOST ? 2 * w->dark_pause + 1 : PORT_DARK_PAUSE_MOST;
		return left;
	}
	w->dark_pause = 0;
	return left + (long)(way * (float)pixels) - (PORT_WIDE_LANES - 1) + 1;
}

/* Draw the whole group P as PORT_W(out) does and return the number
   of pixels that count toward visibility. If PORT_W(span) reports
   unchanged colors and at least PORT_DARK_GROUPS_LEAST whole groups
   remain, including P,
   set *UNTIL to the limit from PORT_W(dark_end), at most END.
   Following groups that start before *UNTIL keep their colors.
   Otherwise leave *UNTIL unchanged. */
static __attribute__((noinline)) unsigned long PORT_W(out_dark)(struct port_raster_wide const *w,
	struct PORT_W(edges) const *e, struct PORT_W(row) const *r, struct PORT_W(waiting) const *p, long end, long *until)
{
	long const column = p->column[0], most = column + PORT_DARK_GROUPS_MOST * PORT_WIDE_LANES - 1;
	int const groups = PORT_W(groups_to)(e, r, column, end < most ? end : most);
	wide_vec in[25], out[4];
	int unchanged;
	PORT_W(inputs)(w, p, in);
	unchanged = PORT_W(span)(w->plan, w->band, PORT_WIDE_LANES, w->pixel, p->column, p->row, in, out);
	if (unchanged && groups >= PORT_DARK_GROUPS_LEAST)
		*until = PORT_W(dark_end)(w, e, r, p, in, groups);
	return PORT_W(finish_shaded)(w, unchanged, p->column, p->row, p->depth, PORT_WIDE_LANES, 1, out);
}
#else
/* With four lanes no group is left out for its texels: draw P alone. */
PORT_W_INLINE unsigned long PORT_W(out_dark)(struct port_raster_wide const *w, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(waiting) const *p, long end, long *until)
{
	(void)e, (void)r, (void)end, (void)until;
	return PORT_W(out)(w, p, PORT_WIDE_LANES, 1);
}
#endif

/* Draw a full group and return the number of pixels that count toward
   visibility. Its pixels
   occupy different places from the waiting pixels, so either order gives
   the same bytes.
   The caller sets *RUN to 1. FREE means there is no stipple pattern,
   no possible overlap with waiting pixels from earlier triangles and
   no depth or stencil test. A single-color triangle or a screen pass
   can then draw several full groups together, up to column END.
   *RUN gives the number of groups drawn. With DARK_TEXELS, *DARK_UNTIL
   is set if the row's next groups are known to keep their colors. */
PORT_W_INLINE unsigned long PORT_W(whole_out)(struct port_raster_wide const *w, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(waiting) *whole, long column, long row, long end, int apart, int free, int *run,
	int dark_texels, long *dark_until)
{
	if (apart == 2)
		return PORT_W(out_apart)(w, whole);
	if (w->still)
	{
		/* one color */
		if (w->still == PORT_STILL_WANTED)
			PORT_W(still_begin)(w, whole);
		if (w->still != PORT_STILL_BLEND_READY)
			return PORT_W(out_still)(w, whole);
		if (free)
			*run = PORT_W(groups_to)(e, r, column, end);
		return PORT_W(still_run)(w, column, row, (unsigned long)*run);
	}
#if PORT_WIDE_LANES == 8
	if (w->even && column >= w->even_least && column <= w->even_most)
	{
		long last = w->even_most + PORT_WIDE_LANES - 1;
		if (!free)
			return PORT_W(out_even)(w, whole);
		*run = PORT_W(groups_to)(e, r, column, end < last ? end : last);
		return PORT_W(even_run)(w, column, row, (unsigned)*run);
	}
#endif
	if (dark_texels)
		return PORT_W(out_dark)(w, e, r, whole, end, dark_until);
	return PORT_W(out)(w, whole, PORT_WIDE_LANES, 1);
}

/* Draw the first span of the pixels that wait and return the number of
   pixels that count toward visibility. Move the pixels past it to the front
   and take the span off *PENDING. */
PORT_W_INLINE unsigned long PORT_W(part_out)(struct port_raster_wide const *w, struct PORT_W(waiting) *waits, unsigned *pending)
{
	unsigned long written = PORT_W(out)(w, waits, PORT_WIDE_LANES, 0);
	int i;
	*pending -= PORT_WIDE_LANES;
	if (*pending)
	{
		*(wide_ivec *)waits->column = *(wide_ivec *)(waits->column + PORT_WIDE_LANES);
		*(wide_ivec *)waits->row = *(wide_ivec *)(waits->row + PORT_WIDE_LANES);
		*(wide_ivec *)waits->depth = *(wide_ivec *)(waits->depth + PORT_WIDE_LANES);
		for (i = 0; i < 3; i++)
			*(wide_vec *)waits->edge[i] = *(wide_vec *)(waits->edge[i] + PORT_WIDE_LANES);
	}
	return written;
}

/* The group of columns that the row loop is at, and what is known of its lanes.
   COLUMN is its first column and END the last column of the row to check.
   SPAN is the width of a group in columns. APART is the step between lanes.
   BITS marks the surviving lanes. DEPTHS is the row's first depth word.
   COLUMNS holds each lane's column, counted from COLUMN. ROWS_AT holds the
   row in every lane. PLACES and DOWN give the horizontal positions and the
   row's contribution to the depth plane. */
struct PORT_W(group)
{
	long column, row, end;
	DWORD *depths;
	int apart, span, bits;
	wide_ivec columns, rows_at, depth;
	wide_vec places, down;
};

/* Keep the lanes inside the triangle and on a set bit of the stipple pattern.
   For edges that need more than 32 bits, row_far already trimmed the row. */
PORT_W_INLINE void PORT_W(keep_covered)(struct port_raster_wide const *w, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(group) *g, int holes)
{
	long const remaining = g->end - g->column;
	g->bits = PORT_W_ALL;
	if (remaining < g->span - g->apart)
		g->bits = (1 << (remaining / g->apart + 1)) - 1;
	g->depth = (wide_ivec){ 0 };
	if (e->fits)
		g->bits &= port_w_bits((r->at[0] > e->edge_threshold[0]) & (r->at[1] > e->edge_threshold[1]) &
			(r->at[2] > e->edge_threshold[2]));
	if (holes)
		g->bits &= PORT_W(holes_keep)(w->holes[g->row & 31], g->column, g->apart);
}

/* Keep the lanes that pass the stencil and depth tests and count the failures. */
PORT_W_INLINE void PORT_W(test_group)(struct port_raster_wide const *w, struct PORT_W(group) *g,
	DWORD depth_kind, unsigned test, int stencil, struct PORT_W(left_out) *out)
{
	wide_ivec words = PORT_W(words_at)(g->depths, g->column, (long)w->pixel->depth_width, g->apart);
	if (stencil)
		g->bits = PORT_W(stencil_passes)(w, g->depths, g->column, depth_kind, test, g->depth, words, g->bits, g->apart, out);
	else
	{
		int kept = PORT_W(depth_passes)(test, depth_kind, g->depth, words);
		if (g->bits & ~kept)
			out->tested += (unsigned long)__builtin_popcount((unsigned)(g->bits & ~kept));
		g->bits &= kept;
	}
}

/* Whole groups go straight to the pixel stage. Other lanes wait here
   across rows until they fill a span or the triangle ends in this band. */
struct PORT_W(spans)
{
	struct PORT_W(waiting) waits, whole;
	unsigned pending;
	unsigned long written;
	int perspective, holes, meets, tested;
	 long dark_until;   /* remaining groups in this row that start before this column keep their colors */
};

/* Draw a whole group or queue the surviving lanes and draw any span they complete.
   Return the number of groups to advance, including any drawn in the same run. */
PORT_W_INLINE int PORT_W(draw_group)(struct port_raster_wide const *w, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(group) const *g, struct PORT_W(spans) *s, int dark_texels)
{
	wide_vec edge[3];
	/* Set up the triangle at its first surviving pixel. */
	if (w->late)
		port_raster_set_up(w);
	if (s->perspective)
		PORT_W(row_shares)(r, edge);
	if (g->bits == PORT_W_ALL)
	{
		int i;
		struct PORT_W(waiting) *whole = &s->whole;
		int run = 1;
		*(wide_ivec *)whole->column = port_w_splati(g->column) + g->columns;
		*(wide_ivec *)whole->row = g->rows_at;
		*(wide_ivec *)whole->depth = g->depth;
		if (s->perspective)
			for (i = 0; i < 3; i++)
				*(wide_vec *)whole->edge[i] = edge[i];
		s->written += PORT_W(whole_out)(w, e, r, whole, g->column, g->row, g->end, g->apart,
			!s->holes && !s->meets && !s->tested, &run, dark_texels, &s->dark_until);
		return run;
	}
	else
	{
		s->pending = PORT_W(wait)(&s->waits, s->pending, g->bits, port_w_splati(g->column) + g->columns,
			g->rows_at, g->depth, edge, s->perspective);
		if (s->pending >= PORT_WIDE_LANES)
			s->written += PORT_W(part_out)(w, &s->waits, &s->pending);
		return 1;
	}
}

/* Take the group G, whose colors are known to stay as they are, without shading it: count its pixels and write the depths and
   stencils that the draw gives them. Return 1 then. Return 0, with nothing done, if G lost lanes to the tests and the draw
   writes a depth or a stencil, for those are written here for a whole group only. */
PORT_W_INLINE int PORT_W(leave_group)(struct port_raster_wide const *w, struct PORT_W(group) const *g, struct PORT_W(spans) *s)
{
	int const column = (int)g->column, row = (int)g->row;
	unsigned const lanes = (unsigned)__builtin_popcount((unsigned)g->bits);
	if (g->bits != PORT_W_ALL && !w->color_alone)
		return 0;
	s->written += PORT_W(finish_shaded)(w, 1, &column, &row, (int const *)&g->depth, lanes, 1, NULL);
	w->pixel->counts->shaded += lanes;
	PORT_TEST_STILL(&test_dark_pixels, lanes);
	return 1;
}

/* Take the group through the tests and draw what is left of it. ACROSS gives the
   depth's plane at its lanes without the row's part. DARK_TEXELS: a draw whose texels can leave a pixel as it is.
   Return the number of groups to advance, including any drawn in the same run. */
PORT_W_INLINE int PORT_W(take_group)(struct port_raster_wide const *w, struct PORT_W(edges) const *e,
	struct PORT_W(row) const *r, struct PORT_W(group) *g, struct PORT_W(spans) *s, DWORD depth_kind, unsigned test,
	int stencil, int dark_texels, wide_vec across, struct PORT_W(left_out) *out)
{
	PORT_W(keep_covered)(w, e, r, g, s->holes);
	if (s->meets && g->bits && (PORT_W(waits_here)(w->carry, g->column, g->rows_at, g->apart) & g->bits))
	{
		s->written += PORT_W(carry_out)(w);
		s->meets = 0;
	}
	if (depth_kind && g->bits)
		g->bits = PORT_W(depths_of)(w->pixel, depth_kind, across + g->down, g->bits, &g->depth, out);
	if (s->tested && g->bits)
		PORT_W(test_group)(w, g, depth_kind, test, stencil, out);
	if (!g->bits || (dark_texels && g->column < s->dark_until && PORT_W(leave_group)(w, g, s)))
		return 1;
	return PORT_W(draw_group)(w, e, r, g, s, dark_texels);
}

/* Find the candidate columns for this row and prepare the edges and
   depth plane at the first group. Return 0 to skip the row. Return 1
   to check the candidate groups. When the edges fit in 32 bits,
   keep_covered can still reject every pixel in the row. */
PORT_W_INLINE int PORT_W(begin_row)(struct port_raster_wide const *w, struct PORT_W(edges) *e, struct PORT_W(row) *r,
	struct PORT_W(group) *g, int tested)
{
	struct port_pixel_state const *pixel = w->pixel;
	if (w->half && (g->row & 1))
		return 0;
	r->narrow = 1;
	r->first = 0;
	r->last = w->right - w->left;
	if (!(e->fits ? PORT_W(row_near)(w, e, r, g->row, g->apart) :
			PORT_W(row_far)(w, e, r, g->row, g->columns, g->apart)))
		return 0;
	g->depths = tested ? (DWORD *)(pixel->depth_bits + (size_t)g->row * pixel->depth_pitch) : NULL;
	g->places = port_w_float(port_w_splati(w->left + r->first) + g->columns);
	g->down = port_w_splat(w->dddy * ((float)g->row - w->fy));
	g->rows_at = port_w_splati(g->row);
	g->end = w->left + r->last;
	return 1;
}

/* Add the triangle's rejected pixels in this band to the draw's counts. */
PORT_W_INLINE void PORT_W(count_rejected)(struct port_pixel_counts *counts, struct PORT_W(left_out) const *out)
{
	counts->depth_clipped += out->clipped;
	counts->depth_tested_out += out->tested;
	counts->stencil_tested_out += out->stencil;
}

/* Begin a triangle in this band: nothing of it is drawn yet, and nothing of it waits.
   MEETS says whether pixels wait and this triangle's box overlaps the combined box of triangles
   that added pixels since the queue was last empty. */
PORT_W_INLINE void PORT_W(spans_begin)(struct port_raster_wide const *w, struct PORT_W(spans) *s, int holes, int tested)
{
	struct port_raster_carry const *carry = w->carry;
	s->written = 0;
	s->pending = 0;
	s->holes = holes;
	s->tested = tested;
	s->perspective = w->perspective;
	/* A waiting pixel of an earlier triangle may cover the same spot. */
	s->meets = carry->pending && w->left <= carry->right && w->right >= carry->left && w->top <= carry->bottom &&
		w->bottom >= carry->top;
}

/* End a triangle in this band. Its last pixels are drawn or join the draw's waiting pixels (PORT_W(rest)), and its
   rejected pixels go into the draw's counts. Return the number of pixels finished since PORT_W(spans_begin), those of
   earlier triangles among them. */
PORT_W_INLINE unsigned long PORT_W(spans_end)(struct port_raster_wide const *w, struct PORT_W(spans) *s,
	struct PORT_W(left_out) const *out)
{
	if (s->pending)
		s->written += PORT_W(rest)(w, &s->waits, s->pending);
	if (s->tested)
		PORT_W(count_rejected)(w->pixel->counts, out);
	return s->written;
}

/* Draw the triangle's rows in this band and return the number of pixels
   finished during this call. The count includes any waiting pixels from
   earlier triangles finished here. It excludes pixels left waiting for
   the next triangle.
   TEST is the depth's compare (port_raster_compare_bits), STENCIL whether the stencil is tested (w->stencil_tests).
   APART is the distance between columns, 1 normally or 2 for even columns only.
   DARK_TEXELS is set for a draw whose texels can leave whole stretches of a row as they are (PORT_W(out_dark)). */
PORT_W_INLINE unsigned long PORT_W(rows_of)(struct port_raster_wide const *w, DWORD depth_kind, unsigned test, int stencil,
	int holes, int apart, int dark_texels)
{
	struct PORT_W(spans) s;
	struct PORT_W(edges) e;
	struct PORT_W(group) g;
	struct PORT_W(left_out) left_out = { 0, 0, 0 };
	long skipped;
	wide_vec step, depth0, dddx, fx;
	g.span = PORT_WIDE_LANES * apart;
	g.row = port_raster_first_row(w->top, w->band, w->bands, &skipped);
	step = port_w_splat((float)g.span);
	depth0 = port_w_splat(w->depth0);
	dddx = port_w_splat(w->dddx);
	fx = port_w_splat(w->fx);
	g.apart = apart;
	g.columns = PORT_W(count)() * apart;
	if (g.row > w->bottom)
		return 0;
	PORT_W(spans_begin)(w, &s, holes, depth_kind || stencil);
	PORT_W(edges_of)(w, &e, g.columns, g.span, PORT_W(near)(w));
	for (; g.row <= w->bottom; g.row += (g.row + 1) % PORT_RASTER_BAND_ROWS ? 1 : 1 + skipped)
	{
		struct PORT_W(row) r;
		if (!PORT_W(begin_row)(w, &e, &r, &g, s.tested))
			continue;
		s.dark_until = w->left;
		for (g.column = w->left + r.first; g.column <= g.end; g.column += g.span)
		{
			int run = PORT_W(take_group)(w, &e, &r, &g, &s, depth_kind, test, stencil, dark_texels,
				depth0 + dddx * (g.places - fx), &left_out);
			if (run > 1)
			{
				int i;
				g.column += --run * g.span;
				g.places += step * (float)run;
				for (i = 0; i < 3 && e.fits; i++)
					r.at[i] -= e.ahead[i] * run;
			}
			g.places += step;
			if (s.perspective || e.fits)
				PORT_W(row_on)(&r, &e);
		}
	}
	return PORT_W(spans_end)(w, &s, &left_out);
}

/* PORT_W(rows_of) for a triangle no wider than a group and with PORT_W(near)'s numbers, in a draw that tests a depth on w
   alone. Two in three of the triangles that come this far are so narrow: figures, plants, things to pick up. Every row is one
   group from the box's left side, so the edges' values go down from row to row, and no row is asked where it begins and ends. */
PORT_W_INLINE unsigned long PORT_W(rows_one_group_of)(struct port_raster_wide const *w, unsigned test)
{
	struct port_pixel_state const *pixel = w->pixel;
	struct PORT_W(spans) s;
	struct PORT_W(edges) e;
	struct PORT_W(row) r;
	struct PORT_W(group) g;
	struct PORT_W(left_out) left_out = { 0, 0, 0 };
	wide_ivec down[3];
	wide_vec across;
	long skipped, last = w->bottom;
	int i;
	g.row = port_raster_first_row(w->top, w->band, w->bands, &skipped);
	if (g.row > last)
		return 0;
	/* Keep to one block of PORT_RASTER_BAND_ROWS rows. A target has one band or PORT_PIPE_BANDS_LEAST and more, so the
	   band's next block lies far below a triangle this small. */
	if (skipped && last > (g.row | (PORT_RASTER_BAND_ROWS - 1)))
		last = g.row | (PORT_RASTER_BAND_ROWS - 1);
	g.span = PORT_WIDE_LANES;
	g.apart = 1;
	g.column = w->left;
	g.end = w->right;
	g.columns = PORT_W(count)();
	g.depths = (DWORD *)(pixel->depth_bits + (size_t)g.row * pixel->depth_pitch);
	across = port_w_splat(w->depth0) + port_w_splat(w->dddx) *
		(port_w_float(port_w_splati(g.column) + g.columns) - port_w_splat(w->fx));
	PORT_W(spans_begin)(w, &s, 0, 1);
	PORT_W(edges_of)(w, &e, g.columns, g.span, 1);
	r.narrow = 1;
	for (i = 0; i < 3; i++)
	{
		down[i] = port_w_splati(e.narrow_down[i]);
		r.at[i] = port_w_splati(e.narrow_start[i] + e.narrow_down[i] * (int)(g.row - w->top)) - e.steps[i];
	}
	for (; g.row <= last; g.row++)
	{
		g.down = port_w_splat(w->dddy * ((float)g.row - w->fy));
		g.rows_at = port_w_splati(g.row);
		PORT_W(take_group)(w, &e, &r, &g, &s, D3DZB_USEW, test, 0, 0, across, &left_out);
		g.depths = (DWORD *)((BYTE *)g.depths + pixel->depth_pitch);
		for (i = 0; i < 3; i++)
			r.at[i] += down[i];
	}
	return PORT_W(spans_end)(w, &s, &left_out);
}

/* the narrow walk's two forms: for equal or nearer depths, as most draws ask, and for any other comparison, TEST */
static __attribute__((noinline)) unsigned long PORT_W(rows_one_group_less_equal)(struct port_raster_wide const *w)
{
	return PORT_W(rows_one_group_of)(w, PORT_KEEPS_LESS_EQUAL);
}

static __attribute__((noinline)) unsigned long PORT_W(rows_one_group)(struct port_raster_wide const *w, unsigned test)
{
	return PORT_W(rows_one_group_of)(w, test);
}

/* Draw the triangle's rows with a less-than-or-equal depth test on w and
   return the pixel count from PORT_W(rows_of). Most draws test depth on w
   alone, and most of those accept equal or nearer depths. This form fixes
   the comparison for the whole loop. */
static __attribute__((noinline)) unsigned long PORT_W(rows_w_less_equal)(struct port_raster_wide const *w)
{
	return PORT_W(rows_of)(w, D3DZB_USEW, PORT_KEEPS_LESS_EQUAL, 0, 0, 1, 0);
}

/* Draw the triangle's rows with a depth test on w by any other comparison, TEST, and return the pixel count. */
static __attribute__((noinline)) unsigned long PORT_W(rows_w)(struct port_raster_wide const *w, unsigned test)
{
	return PORT_W(rows_of)(w, D3DZB_USEW, test, 0, 0, 1, 0);
}

/* Draw the triangle's rows for a draw with a pattern of holes and return the pixel count from PORT_W(rows_of). */
static __attribute__((noinline)) unsigned long PORT_W(rows_holes)(struct port_raster_wide const *w, unsigned test)
{
	return PORT_W(rows_of)(w, w->pixel->depth, test, w->stencil_tests, 1, 1, 0);
}

/* Draw the triangle's rows in the even columns alone, with a depth test on w,
   no stencil test and no pattern of holes. Return the pixel count from
   PORT_W(rows_of). Most draws in even columns take this form. */
static __attribute__((noinline)) unsigned long PORT_W(rows_apart_w)(struct port_raster_wide const *w, unsigned test)
{
	return PORT_W(rows_of)(w, D3DZB_USEW, test, 0, 0, 2, 0);
}

/* Draw the triangle's rows in the even columns alone, by the form that fits
   the draw, and return the pixel count from PORT_W(rows_of). */
static __attribute__((noinline)) unsigned long PORT_W(rows_apart)(struct port_raster_wide const *w, unsigned test)
{
	if (w->pixel->depth == D3DZB_USEW && !w->stencil_tests && !w->holes)
		return PORT_W(rows_apart_w)(w, test);
	return PORT_W(rows_of)(w, w->pixel->depth, test, w->stencil_tests, w->holes != NULL, 2, 0);
}

/* Return 1 if the draw's texels can leave stretches of a row as they are, and the triangle is wide enough to have one. */
PORT_W_INLINE int PORT_W(takes_dark)(struct port_raster_wide const *w)
{
	return PORT_WIDE_LANES == 8 && w->dark_texels && w->right - w->left >= PORT_DARK_GROUPS_LEAST * PORT_WIDE_LANES - 1;
}

/* Draw the triangle's rows and return the pixel count from PORT_W(rows_of).
   Here the texels can show that whole stretches of a row keep their colors.
   Most such draws use rows_dark_w, which tests depth on w and skips the
   stencil test. rows_dark selects that loop or the general one. */
static __attribute__((noinline)) unsigned long PORT_W(rows_dark_w)(struct port_raster_wide const *w, unsigned test)
{
	return PORT_W(rows_of)(w, D3DZB_USEW, test, 0, 0, 1, 1);
}

static __attribute__((noinline)) unsigned long PORT_W(rows_dark)(struct port_raster_wide const *w, unsigned test)
{
	if (w->pixel->depth == D3DZB_USEW && !w->stencil_tests)
		return PORT_W(rows_dark_w)(w, test);
	return PORT_W(rows_of)(w, w->pixel->depth, test, w->stencil_tests, 0, 1, 1);
}

/* Draw the triangle's rows in this band by the form that fits the draw.
   Return the pixel count from PORT_W(rows_of) or PORT_W(rows_one_group_of). */
static __attribute__((noinline)) unsigned long PORT_W(rows)(struct port_raster_wide const *w)
{
	unsigned const test = w->test_bits & 7u;
	if (w->half == 2)
		return PORT_W(rows_apart)(w, test);
	if (w->holes)
		return PORT_W(rows_holes)(w, test);
	if (PORT_W(takes_dark)(w))
		return PORT_W(rows_dark)(w, test);
	if (w->pixel->depth == D3DZB_USEW && !w->stencil_tests)
	{
		if (!w->half && w->right - w->left < PORT_WIDE_LANES && PORT_W(near)(w))
			return test == PORT_KEEPS_LESS_EQUAL ? PORT_W(rows_one_group_less_equal)(w) : PORT_W(rows_one_group)(w, test);
		return test == PORT_KEEPS_LESS_EQUAL ? PORT_W(rows_w_less_equal)(w) : PORT_W(rows_w)(w, test);
	}
	return PORT_W(rows_of)(w, w->pixel->depth, test, w->stencil_tests, 0, 1, 0);
}
