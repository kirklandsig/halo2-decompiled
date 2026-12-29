/* port/graphics/graphics_raster_hidden.c: skip parts of a triangle that
   lie entirely behind pixels already drawn.

   Start with port_raster_coarse_box. It trims one triangle's box for
   one band. Before the first triangle, port_raster_coarse_serves checks
   whether the draw allows this shortcut and port_raster_coarse_begin
   starts the band's depth cache for the draw.

   Test the depth buffer in 8 by 8 blocks. If the farthest stored depth
   is nearer than the nearest point on the triangle's plane in a block,
   no pixel there can pass. Trim hidden columns of blocks from both sides
   of the triangle's box, then hidden rows from the top and bottom.

   Each band caches a block's farthest depth on first use for this draw.
   Only this band's triangles can change it during the walk. With less,
   equal or less-or-equal tests, the block's farthest depth can only stay
   put or get nearer. Half-resolution drawing can copy a farther depth
   to a neighbor within the block. A stale value can make us miss a chance
   to skip a block.
   The shortcut requires depth on w and no stencil change on a failed test.

   The maximum of 1/w over a rectangle is at a corner because 1/w varies
   linearly across the screen. Allow for rounding in the plane calculation
   and add two steps to the stored depth. Keep blocks at maximum depth
   because farther pixels clamp to that depth and can pass an equality test.

   After PORT_COARSE_TRIES attempts, a band stops testing if it trims or
   discards fewer than one box in 16.

   HALO2_PORT_RASTER_COARSE selects the shortcut for eligible draws.
   0 disables it, 1 enables it, and check also verifies the skipped pixels
   and reports the counts on standard error. By default it runs only when
   port_raster_counts() is off, as skipped pixels escape the hidden count. */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_raster_internal.h"
#include "graphics_shader_internal.h"   /* PORT_SHADER_COMPARE_LESS */

#define PORT_COARSE_COLUMNS 128
#define PORT_COARSE_ROWS 96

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
static unsigned long port_raster_coarse_counts[3];             /* the check's: boxes trimmed or discarded per band, pixels left out, wrong */

/* Report how many skipped pixels the depth check found could pass. */
static void port_raster_coarse_report(void)
{
	fprintf(stderr,
		"graphics: hidden blocks check: at the end, %lu triangles made smaller or left out, %lu pixels of theirs "
		"asked for, %lu not hidden\n",
		port_raster_coarse_counts[0], port_raster_coarse_counts[1], port_raster_coarse_counts[2]);
}

/* Read and remember the hidden block setting and arrange the final report in check mode. */
static __attribute__((noinline)) int port_raster_coarse_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_COARSE");
	int mode = asked && *asked ? port_graphics_check_mode(asked) : !port_raster_counts();
	if (mode == 2)
		port_at_end(port_raster_coarse_report, &told);
	__atomic_store_n(&port_raster_coarse_value, mode, __ATOMIC_RELAXED);
	return mode;
}

/* Returns the mode for skipping hidden blocks that the draw's depth and stencil settings allow. */
int port_raster_coarse_serves(struct port_pixel_state const *pixel)
{
	int mode = __atomic_load_n(&port_raster_coarse_value, __ATOMIC_RELAXED);
	if (mode < 0)
		mode = port_raster_coarse_read();
	/* (not with the depth offset on: a pixel's word is then not its w,
	   which is what a block's test reads) */
	if (!mode || pixel->depth != D3DZB_USEW || pixel->depth_function < PORT_SHADER_COMPARE_LESS ||
		pixel->depth_function > D3DCMP_LESSEQUAL ||
		!(pixel->depth_near_test > 0.0f) || pixel->depth_width > 8 * PORT_COARSE_COLUMNS ||
		pixel->depth_height > 8 * PORT_COARSE_ROWS || pixel->depth_offset)
		return 0;
	return pixel->stencil && (pixel->stencil_fail != D3DSTENCILOP_KEEP ||
		pixel->stencil_depth_fail != D3DSTENCILOP_KEEP) ? 0 : mode;
}

/* Start a new draw on this band, invalidating its cached depths. */
void port_raster_coarse_begin(unsigned band)
{
	struct port_raster_coarse *coarse = &port_raster_coarses[band];
	if (!++coarse->walk)
	{
		memset(coarse, 0, sizeof(*coarse));
		coarse->walk = 1;
	}
}

/* Keep the larger signed 32-bit integer in each lane using SSE2 operations. */
static inline __attribute__((always_inline)) __m128i port_signed_maximum(__m128i a, __m128i b)
{
	__m128i take_a = _mm_cmpgt_epi32(a, b);
	return _mm_or_si128(_mm_and_si128(take_a, a), _mm_andnot_si128(take_a, b));
}

/* Return the largest 24-bit depth in block (ACROSS, DOWN), ignoring
   pixels outside the depth buffer and dropping the stencil byte. */
static __attribute__((noinline)) DWORD port_raster_block_far(struct port_pixel_state const *pixel,
	long across, long down)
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
			most = port_signed_maximum(a, most);
			other = port_signed_maximum(b, other);
		}
		most = port_signed_maximum(most, other);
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

/* Return 1 if the whole block can be skipped. MOST is an upper bound
   on 1/w over the part of the block inside the triangle's box. */
static inline __attribute__((always_inline)) int port_raster_block_hidden(struct port_raster_coarse *coarse,
	struct port_pixel_state const *pixel, long across, long down, float most)
{
	if (coarse->block[down][across].walk != coarse->walk)
	{
		coarse->block[down][across].far = port_raster_block_far(pixel, across, down);
		coarse->block[down][across].walk = coarse->walk;
	}
	return coarse->block[down][across].far < PORT_DEPTH_MAX &&
		most * ((float)(int)coarse->block[down][across].far + 2.0f) < 0.999999f;
}

/* Check the pixels removed from BEFORE on this band's rows. LEFT says
   whether any box remains in AFTER. Count every in-range depth that
   could pass a less-or-equal test, even outside the triangle's edges. */
static __attribute__((noinline)) void port_raster_coarse_check(struct port_pixel_state const *pixel, unsigned band,
	unsigned bands, float const plane[5], long const before[4], long const after[4], int left)
{
	unsigned long pixels = 0, wrong = 0;
	long row, column;
	for (row = before[2]; row <= before[3]; row++)
	{
		if (!port_raster_owns_row(row, band, bands))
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
				(w < (float)PORT_DEPTH_MAX ? (DWORD)(w + 0.5f) : PORT_DEPTH_MAX) <= word;
		}
	}
	__atomic_add_fetch(&port_raster_coarse_counts[0], 1, __ATOMIC_RELAXED);
	__atomic_add_fetch(&port_raster_coarse_counts[1], pixels, __ATOMIC_RELAXED);
	__atomic_add_fetch(&port_raster_coarse_counts[2], wrong, __ATOMIC_RELAXED);
}

/* The depth test for one triangle on one band. MOST holds the part of
   each block row's 1/w bound shared by all columns. */
struct port_raster_block_test
{
	struct port_raster_coarse *coarse;
	struct port_pixel_state const *pixel;
	float const *plane;
	long const *box;
	long rows[PORT_COARSE_ROWS];
	float most[PORT_COARSE_ROWS];
	int count;
};

/* Return 1/w at the triangle's first corner (PLANE[0]) plus an allowance
   for rounding. The allowance is a millionth of the summed sizes of the
   plane's terms: PLANE[0] and the change to both ends of the box on each axis. */
static inline __attribute__((always_inline)) float port_raster_bound_start(float const plane[5], long const box[4])
{
	float rounds, ends[2];
	ends[0] = plane[1] * ((float)box[0] - plane[3]);
	ends[1] = plane[1] * ((float)box[1] - plane[3]);
	rounds = __builtin_fabsf(plane[0]) + __builtin_fabsf(ends[0]) + __builtin_fabsf(ends[1]);
	ends[0] = plane[2] * ((float)box[2] - plane[4]);
	ends[1] = plane[2] * ((float)box[3] - plane[4]);
	return 1e-6f * (rounds + __builtin_fabsf(ends[0]) + __builtin_fabsf(ends[1])) + plane[0];
}

/* List this band's block rows, taking the end of each row that gives the larger 1/w inside the box. */
static inline __attribute__((always_inline)) void port_raster_collect_rows(struct port_raster_block_test *test,
	unsigned band, unsigned bands)
{
	float const *plane = test->plane;
	long from = test->box[2], to = test->box[3], row;
	int count = 0;
	float const bounded_start = port_raster_bound_start(plane, test->box);
	for (row = from >> 3; row <= to >> 3; row++)
	{
		long high = row * 8 > from ? row * 8 : from, low = row * 8 + 7 < to ? row * 8 + 7 : to;
		if (!port_raster_owns_row(row * 8, band, bands))
			continue;
		test->rows[count] = row;
		test->most[count++] = bounded_start + plane[2] * ((float)(plane[2] > 0.0f ? low : high) - plane[4]);
	}
	test->count = count;
}

/* Return the largest contribution to 1/w from this block column inside the box. */
static inline __attribute__((always_inline)) float port_raster_bound_column(struct port_raster_block_test const *test,
	long column)
{
	float const *plane = test->plane;
	long const *box = test->box;
	long end = plane[1] > 0.0f ?
		(column * 8 + 7 < box[1] ? column * 8 + 7 : box[1]) :
		(column * 8 > box[0] ? column * 8 : box[0]);
	return plane[1] * ((float)end - plane[3]);
}

/* Return 1 if every block of this column in the band is hidden. */
static inline __attribute__((always_inline)) int port_raster_column_hidden(struct port_raster_block_test const *test,
	long column)
{
	float add = port_raster_bound_column(test, column);
	int k;
	for (k = 0; k < test->count && port_raster_block_hidden(test->coarse, test->pixel, column,
		test->rows[k], test->most[k] + add); k++)
		;
	return k >= test->count;
}

/* Return 1 if the blocks from LEFT through RIGHT are all hidden in row K of the list. */
static inline __attribute__((always_inline)) int port_raster_row_hidden(struct port_raster_block_test const *test,
	int k, long left, long right)
{
	long column;
	for (column = left; column <= right && port_raster_block_hidden(test->coarse, test->pixel, column,
		test->rows[k], test->most[k] + port_raster_bound_column(test, column)); column++)
		;
	return column > right;
}

/* Trim hidden columns and rows of blocks from this band's triangle box.
   Return 0 if nothing remains, 1 if unchanged, or 2 if smaller. */
int port_raster_coarse_box(struct port_pixel_state const *pixel, unsigned band, unsigned bands, float const plane[5],
	long box[4], int mode)
{
	struct port_raster_coarse *coarse = &port_raster_coarses[band];
	long const before[4] = { box[0], box[1], box[2], box[3] };
	long left = box[0] >> 3, right = box[1] >> 3, column;
	int first = 0, last, trimmed = 0;
	struct port_raster_block_test test;

	test.coarse = coarse;
	test.pixel = pixel;
	test.plane = plane;
	test.box = box;
	port_raster_collect_rows(&test, band, bands);
	if (!test.count)
		return 0;
	last = test.count - 1;

	/* A column can be trimmed only if all its blocks in this band are hidden. */
	for (column = left; column <= right; column++)
		if (!port_raster_column_hidden(&test, column))
			break;
	if (column > right)
	{
		if (mode == 2)
			port_raster_coarse_check(pixel, band, bands, plane, before, box, 0);
		return 0;
	}
	trimmed = column > left;
	left = column;
	for (column = right; column > left; column--)
		if (!port_raster_column_hidden(&test, column))
			break;
	trimmed |= column < right;
	right = column;

	/* After the column tests at least one row holds a block that is not hidden. */
	for (; first < last; first++)
		if (!port_raster_row_hidden(&test, first, left, right))
			break;
	for (; last > first; last--)
		if (!port_raster_row_hidden(&test, last, left, right))
			break;
	trimmed |= first > 0 || last < test.count - 1;
	if (!trimmed)
		return 1;

	if (left * 8 > box[0])
		box[0] = left * 8;
	if (right * 8 + 7 < box[1])
		box[1] = right * 8 + 7;
	if (first > 0)
		box[2] = test.rows[first] * 8;
	if (last < test.count - 1)
		box[3] = test.rows[last] * 8 + 7;
	if (mode == 2)
		port_raster_coarse_check(pixel, band, bands, plane, before, box, 1);
	return 2;
}
