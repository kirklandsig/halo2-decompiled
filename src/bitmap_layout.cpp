// @flags /O2 /arch:SSE /Gr
/* How bitmaps are laid out in memory: the format word of a texture header, the place of a pixel in a swizzled
   bitmap, where the bits of its column and row are interleaved, and the number of mipmap levels. */

#include "base_definitions.h"
#include "bitmap_layout.h"
#include "bitmap_sequences.h"
#include "bitset.h"

#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))
#define IS_POWER_OF_TWO(x) (!((x) & ((x) - 1)))

// Packs the format word of a flat texture. Swizzled textures store the smallest powers of two covering the width and height,
// with each exponent at least one.
// @retail 0x1d6f0
dword texture_pack_format(bool linear, bool is_depth, dword mipmap_count, long width, long height)
{
	long const *width_reference = &width;
	long const *height_reference = &height;
	dword type = linear ? (is_depth ? k_device_format_depth_linear : k_device_format_color_linear) :
		(is_depth ? k_device_format_depth_linear : k_device_format_color);
	// The parameter becomes the format word, to match the original's code.
	mipmap_count = (((mipmap_count << 8) | type) << 8) | k_texture_format_flat_base;
	if (!linear)
	{
		long width_bits = 1;
		long height_bits = 1;
		while ((1 << width_bits) < *width_reference)
			++width_bits;
		while ((1 << height_bits) < *height_reference)
			++height_bits;
		mipmap_count |= (width_bits | (height_bits << 4)) << 20;
	}
	return mipmap_count;
}

/* the six bits of a number from 0 to 63, spread over the even bits of a word */
word const g_bitmap_swizzle_bits_table[64] =
{
	0x000, 0x001, 0x004, 0x005, 0x010, 0x011, 0x014, 0x015,
	0x040, 0x041, 0x044, 0x045, 0x050, 0x051, 0x054, 0x055,
	0x100, 0x101, 0x104, 0x105, 0x110, 0x111, 0x114, 0x115,
	0x140, 0x141, 0x144, 0x145, 0x150, 0x151, 0x154, 0x155,
	0x400, 0x401, 0x404, 0x405, 0x410, 0x411, 0x414, 0x415,
	0x440, 0x441, 0x444, 0x445, 0x450, 0x451, 0x454, 0x455,
	0x500, 0x501, 0x504, 0x505, 0x510, 0x511, 0x514, 0x515,
	0x540, 0x541, 0x544, 0x545, 0x550, 0x551, 0x554, 0x555,
};

/* the base-2 logarithm, rounded down, and 0 for 0 */
PRIVATE inline long swizzle_log2(dword value)
{
	long result = 0;
	if (value > 0)
	{
		result = 0;
		if (value != 1)
		{
			do
			{
				value >>= 1;
				++result;
			} while (value != 1);
		}
	}
	return result;
}

/* Gives the offset of a pixel in a swizzled bitmap in two parts, to be joined with a bitwise or. out[0] has
   the bits of x at the even places and out[1] those of y at the odd ones, as many as the shorter side needs.
   The other bits of the longer side follow above them. */
/* The assignments of the coordinates inside each branch are written this way to match the original's code. */
// @retail 0x358d0
void bitmap_get_swizzled_offsets(short width, short x, short y, short height, dword *out)
{
	short width_bits = (short)swizzle_log2(width);
	short height_bits = (short)swizzle_log2(height);
	short common_bits = width_bits > height_bits ? height_bits : width_bits;
	short mask = (short)((1 << common_bits) - 1);
	long x_value;
	long y_value;
	dword x_bits;
	dword y_bits;
	if (mask <= 63)
	{
		long low_mask = mask;
		x_value = x;
		y_value = y;
		x_bits = g_bitmap_swizzle_bits_table[x_value & low_mask];
		y_bits = g_bitmap_swizzle_bits_table[y_value & low_mask];
	}
	else
	{
		long high_mask = mask >> 6;
		x_value = x;
		y_value = y;
		x_bits = (g_bitmap_swizzle_bits_table[(x_value >> 6) & high_mask] << 12) | g_bitmap_swizzle_bits_table[x_value & 63];
		y_bits = (g_bitmap_swizzle_bits_table[(y_value >> 6) & high_mask] << 12) | g_bitmap_swizzle_bits_table[y_value & 63];
	}
	y_bits <<= 1;
	if (width_bits > common_bits)
		x_bits |= (x_value >> common_bits) << (common_bits * 2);
	else if (height_bits > common_bits)
		y_bits |= (y_value >> common_bits) << (common_bits * 2);
	out[0] = x_bits;
	out[1] = y_bits;
}

static inline bool bitmap_format_uses_block_compression(long format)
{
	return format >= _bitmap_format_dxt1 && format <= _bitmap_format_dxt5;
}

/* Counts levels below full size up to maximum_levels. The largest dimension sets the count. For compressed
   formats, width and height count blocks of 4 pixels while depth still counts slices. Linear bitmaps and
   bitmaps with a dimension that is not a power of two have no smaller levels. */
// @retail 0x359e0
short bitmap_get_mipmap_count(short width, short height, short depth, short format, bool linear, short maximum_levels)
{
	short result = 0;

	if (IS_POWER_OF_TWO(width) && IS_POWER_OF_TWO(height) && IS_POWER_OF_TWO(depth))
	{
		if (linear)
		{
			result = 0;
		}
		else if (bitmap_format_uses_block_compression(format))
		{
			result = (short)log2_floor(MAXIMUM(width / 4, MAXIMUM(height / 4, depth)));
		}
		else
		{
			result = (short)log2_floor(MAXIMUM(width, MAXIMUM(height, depth)));
		}
	}
	return maximum_levels > result ? result : maximum_levels;
}
