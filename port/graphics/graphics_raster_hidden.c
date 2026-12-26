/* port/graphics/graphics_raster_hidden.c: the hidden blocks of a triangle.

   Many of the triangles a band goes to have nothing to show there because
   every pixel of theirs lies behind what is drawn already. Here the depth
   is looked at in blocks of eight columns and eight rows: a block whose
   farthest depth word lies before the nearest point the triangle's plane
   has over it holds no pixel that passes. The box the triangle's rows are
   walked in loses its hidden columns of blocks at the left and at the
   right, then its hidden rows of blocks at the top and at the bottom; when
   nothing is left, the triangle is done.

   The farthest word of a block is read from the depth itself, the first
   time a draw's band asks for it, and kept until that band's walk ends. So
   nothing has to be told of a clear, of a copy into the depth, or of
   another draw. Within the walk only its own triangles write there, and
   the pixels let through by the tests this way serves (less, equal, less
   or equal) never move a word away from the eye: a kept word may lie too
   far, which leaves a block out less often, never too near. A draw whose
   test runs the other way, or whose stencil operation changes a word where
   a test fails, goes the longer way, as does one with the depth on z.

   The bound: 1/w is even over the screen, so its most over a block is at a
   corner; the sum of what the three products can lose by rounding is added
   to it, and two whole steps to the depth word. A block with a word at the
   largest of all is never hidden: a pixel past the largest is held there
   (the sky's), and is equal to it.

   Most hidden triangles are small, so the walk has little to lose on them:
   a draw that finds fewer than one in 16 stops asking after
   PORT_COARSE_TRIES triangles.

   HALO2_PORT_RASTER_COARSE: 0, never; unset, wherever nobody reads the
   counts (HALO2_PORT_RASTER_COUNTS: the pixels left out here are not
   counted as hidden); 1, always; check, always, and every pixel of the box
   left out goes through the test itself (the counts on the error output,
   "graphics: hidden blocks check: ..."). */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_raster_internal.h"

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
static unsigned long port_raster_coarse_counts[3];             /* the check's: triangles, pixels left out, wrong */

static void port_raster_coarse_report(void)
{
	fprintf(stderr, "graphics: hidden blocks check: at the end, %lu triangles made smaller or left out, %lu pixels of theirs "
		"asked for, %lu not hidden\n", port_raster_coarse_counts[0], port_raster_coarse_counts[1], port_raster_coarse_counts[2]);
}

static __attribute__((noinline)) int port_raster_coarse_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_COARSE");
	int mode = !asked || !*asked ? !port_raster_counts() : strcmp(asked, "0") == 0 ? 0 : strcmp(asked, "check") == 0 ? 2 : 1;
	if (mode == 2)
		port_at_end(port_raster_coarse_report, &told);
	port_raster_coarse_value = mode;
	return mode;
}

int port_raster_coarse_serves(struct port_pixel_state const *pixel)
{
	int mode = port_raster_coarse_value >= 0 ? port_raster_coarse_value : port_raster_coarse_read();
	/* (not with the depth offset on: a pixel's word is then not its w,
	   which is what a block's test reads) */
	if (!mode || pixel->depth != 2 || pixel->depth_function < 0x201 || pixel->depth_function > D3DCMP_LESSEQUAL ||
		!(pixel->depth_near_test > 0.0f) || pixel->depth_width > 8 * PORT_COARSE_COLUMNS ||
		pixel->depth_height > 8 * PORT_COARSE_ROWS || pixel->depth_offset)
		return 0;
	return pixel->stencil && (pixel->stencil_fail != D3DSTENCILOP_KEEP || pixel->stencil_depth_fail != D3DSTENCILOP_KEEP) ? 0 : mode;
}

void port_raster_coarse_begin(unsigned band)
{
	struct port_raster_coarse *coarse = &port_raster_coarses[band];
	if (!++coarse->walk)
	{
		memset(coarse, 0, sizeof(*coarse));
		coarse->walk = 1;
	}
}

/* the farthest depth word of a block (its part within the depth) */
static __attribute__((noinline)) DWORD port_raster_block_far(struct port_pixel_state const *pixel, long across, long down)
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
			__m128i over = _mm_cmpgt_epi32(a, most), past = _mm_cmpgt_epi32(b, other);
			most = _mm_or_si128(_mm_and_si128(over, a), _mm_andnot_si128(over, most));
			other = _mm_or_si128(_mm_and_si128(past, b), _mm_andnot_si128(past, other));
		}
		{
			__m128i over = _mm_cmpgt_epi32(most, other);
			most = _mm_or_si128(_mm_and_si128(over, most), _mm_andnot_si128(over, other));
		}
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

/* whether no pixel of a block is before what is drawn: MOST, the most 1/w
   of the triangle's plane over it */
static inline __attribute__((always_inline)) int port_raster_block_hidden(struct port_raster_coarse *coarse,
	struct port_pixel_state const *pixel, long across, long down, float most)
{
	if (coarse->block[down][across].walk != coarse->walk)
	{
		coarse->block[down][across].far = port_raster_block_far(pixel, across, down);
		coarse->block[down][across].walk = coarse->walk;
	}
	return coarse->block[down][across].far < 16777215 &&
		most * ((float)(int)coarse->block[down][across].far + 2.0f) < 0.999999f;
}

/* the check: every pixel of the box BEFORE outside the box AFTER, through
   the test itself */
static __attribute__((noinline)) void port_raster_coarse_check(struct port_pixel_state const *pixel, unsigned band,
	unsigned bands, float const plane[5], long const before[4], long const after[4], int left)
{
	unsigned long pixels = 0, wrong = 0;
	long row, column;
	for (row = before[2]; row <= before[3]; row++)
	{
		if (bands > 1 && (unsigned)(row / PORT_RASTER_BAND_ROWS) % bands != band)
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
				(w < 16777215.0f ? (DWORD)(w + 0.5f) : 16777215) <= word;
		}
	}
	__atomic_add_fetch(&port_raster_coarse_counts[0], 1, __ATOMIC_RELAXED);
	__atomic_add_fetch(&port_raster_coarse_counts[1], pixels, __ATOMIC_RELAXED);
	__atomic_add_fetch(&port_raster_coarse_counts[2], wrong, __ATOMIC_RELAXED);
}

int port_raster_coarse_box(struct port_pixel_state const *pixel, unsigned band, unsigned bands, float const plane[5],
	long box[4], int mode)
{
	struct port_raster_coarse *coarse = &port_raster_coarses[band];
	long const before[4] = { box[0], box[1], box[2], box[3] };
	long from = box[2], to = box[3], left = box[0] >> 3, right = box[1] >> 3, rows[2 * PORT_COARSE_ROWS / 2], row, column;
	int count = 0, first = 0, last, k, trimmed = 0;
	float most[PORT_COARSE_ROWS], rounds, ends[2];
	/* the band's block rows in the box, and the most each adds to 1/w */
	ends[0] = plane[1] * ((float)box[0] - plane[3]);
	ends[1] = plane[1] * ((float)box[1] - plane[3]);
	rounds = __builtin_fabsf(plane[0]) + __builtin_fabsf(ends[0]) + __builtin_fabsf(ends[1]);
	ends[0] = plane[2] * ((float)from - plane[4]);
	ends[1] = plane[2] * ((float)to - plane[4]);
	rounds = 1e-6f * (rounds + __builtin_fabsf(ends[0]) + __builtin_fabsf(ends[1])) + plane[0];
	for (row = from >> 3; row <= to >> 3; row++)
	{
		long high = row * 8 > from ? row * 8 : from, low = row * 8 + 7 < to ? row * 8 + 7 : to;
		if (bands > 1 && (unsigned)(row * 8 / PORT_RASTER_BAND_ROWS) % bands != band)
			continue;
		rows[count] = row;
		most[count++] = rounds + plane[2] * ((float)(plane[2] > 0.0f ? low : high) - plane[4]);
	}
	if (!count)
		return 0;
	last = count - 1;
#define PORT_COARSE_COLUMN(at) (plane[1] * ((float)(plane[1] > 0.0f ? ((at) * 8 + 7 < box[1] ? (at) * 8 + 7 : box[1]) : \
	((at) * 8 > box[0] ? (at) * 8 : box[0])) - plane[3]))
	/* from the left, then from the right */
	for (column = left; column <= right; column++)
	{
		float add = PORT_COARSE_COLUMN(column);
		for (k = 0; k < count && port_raster_block_hidden(coarse, pixel, column, rows[k], most[k] + add); k++)
			;
		if (k < count)
			break;
	}
	if (column > right)
	{
		if (mode == 2)
			port_raster_coarse_check(pixel, band, bands, plane, before, box, 0);
		return 0;
	}
	trimmed = column > left;
	left = column;
	for (column = right; column > left; column--)
	{
		float add = PORT_COARSE_COLUMN(column);
		for (k = 0; k < count && port_raster_block_hidden(coarse, pixel, column, rows[k], most[k] + add); k++)
			;
		if (k < count)
			break;
	}
	trimmed |= column < right;
	right = column;
	/* the rows of blocks (one row at least holds a block that is not
	   hidden) */
	for (; first < last; first++)
	{
		for (column = left; column <= right && port_raster_block_hidden(coarse, pixel, column, rows[first],
			most[first] + PORT_COARSE_COLUMN(column)); column++)
			;
		if (column <= right)
			break;
	}
	for (; last > first; last--)
	{
		for (column = left; column <= right && port_raster_block_hidden(coarse, pixel, column, rows[last],
			most[last] + PORT_COARSE_COLUMN(column)); column++)
			;
		if (column <= right)
			break;
	}
#undef PORT_COARSE_COLUMN
	trimmed |= first > 0 || last < count - 1;
	if (!trimmed)
		return 1;
	if (left * 8 > box[0])
		box[0] = left * 8;
	if (right * 8 + 7 < box[1])
		box[1] = right * 8 + 7;
	if (first > 0)
		box[2] = rows[first] * 8;
	if (last < count - 1)
		box[3] = rows[last] * 8 + 7;
	if (mode == 2)
		port_raster_coarse_check(pixel, band, bands, plane, before, box, 1);
	return 2;
}
