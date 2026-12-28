// @flags /O2 /arch:SSE /Gr
/* How bitmaps are laid out in memory: the format word of a texture header, the place of a pixel in a swizzled
   bitmap, where the bits of its column and row are interleaved, and the number of mipmap levels, the
   smaller copies of the image. */

#include "base_definitions.h"
#include "bitmap_layout.h"
#include "bitmap_sequences.h"
#include "bitset.h"

#define MAXIMUM(a, b) ((a) > (b) ? (a) : (b))
#define IS_POWER_OF_TWO(x) (!((x) & ((x) - 1)))

enum
{
	k_texture_format_byte_bits = 8,
	k_texture_dimension_bits = 4,
	k_texture_width_shift = 20,
	k_dxt_block_side = 4,
	k_swizzle_input_bits = 6,
	k_swizzle_output_bits = 2 * k_swizzle_input_bits,
	k_swizzle_table_size = 1 << k_swizzle_input_bits,
	k_swizzle_input_mask = k_swizzle_table_size - 1
};

// Packs the format word of a flat texture. The level count includes the full image. For swizzled textures,
// the word stores the exponents of the smallest powers of two that cover the width and height.
// Each exponent is at least one. A depth texture gets the linear device format even if linear is false, but no
// caller asks for that combination.
// @retail 0x1d6f0
dword texture_pack_format(bool linear, bool is_depth, dword mipmap_count, long width, long height)
{
	// Taking both addresses keeps the dimensions in their parameter slots.
	long const *width_reference = &width;
	long const *height_reference = &height;
	dword device_format = linear ? (is_depth ? k_device_format_depth_linear : k_device_format_color_linear) :
		(is_depth ? k_device_format_depth_linear : k_device_format_color);
	// The parameter becomes the format word, to match the original's code.
	mipmap_count = (((mipmap_count << k_texture_format_byte_bits) | device_format) << k_texture_format_byte_bits)
		| k_texture_format_flat_base;
	if (!linear)
	{
		long width_bits = 1;
		long height_bits = 1;
		while ((1 << width_bits) < *width_reference)
			++width_bits;
		while ((1 << height_bits) < *height_reference)
			++height_bits;
		mipmap_count |= (width_bits | (height_bits << (long)k_texture_dimension_bits)) << (long)k_texture_width_shift;
	}
	return mipmap_count;
}

// The entry for each number of six bits has these bits spread over the even bits of a word.
word const g_bitmap_swizzle_bits_table[k_swizzle_table_size] =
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

// Returns the base 2 logarithm of a dimension, rounded down, or 0 for 0.
// The swizzle log2 loop is inlined to match the original's code. Mipmap counts call log2_floor in bitset.cpp.
PRIVATE inline long swizzle_log2(dword dimension)
{
	long result = 0;
	if (dimension > 0)
	{
		result = 0;
		if (dimension != 1)
		{
			do
			{
				dimension >>= 1;
				++result;
			}
			while (dimension != 1);
		}
	}
	return result;
}

// Gives the offsets of a column and a row in a swizzled bitmap. OR the two to locate the pixel.
// The column and row bits that both dimensions have are interleaved, and the remaining bits of the longer
// dimension go above them.
/* The assignments of the coordinates inside each branch are written this way to match the original's code. */
// @retail 0x358d0
void bitmap_get_swizzled_offsets(short width, short column, short row, short height, dword *offsets)
{
	short width_bits = (short)swizzle_log2(width);
	short height_bits = (short)swizzle_log2(height);
	short common_bits = width_bits > height_bits ? height_bits : width_bits;
	short mask = (short)((1 << common_bits) - 1);
	long x_value;
	long y_value;
	dword x_bits;
	dword y_bits;

	// Use two lookups per axis when the shared part exceeds six bits.
	if (mask <= k_swizzle_input_mask)
	{
		long low_mask = mask;
		x_value = column;
		y_value = row;
		x_bits = g_bitmap_swizzle_bits_table[x_value & low_mask];
		y_bits = g_bitmap_swizzle_bits_table[y_value & low_mask];
	}
	else
	{
		long high_mask = mask >> (long)k_swizzle_input_bits;
		x_value = column;
		y_value = row;
		x_bits = (g_bitmap_swizzle_bits_table[(x_value >> k_swizzle_input_bits) & high_mask] << (long)k_swizzle_output_bits)
			| g_bitmap_swizzle_bits_table[x_value & k_swizzle_input_mask];
		y_bits = (g_bitmap_swizzle_bits_table[(y_value >> k_swizzle_input_bits) & high_mask] << (long)k_swizzle_output_bits)
			| g_bitmap_swizzle_bits_table[y_value & k_swizzle_input_mask];
	}

	// Move rows to the odd bits, then append any bits that have no partner.
	y_bits <<= 1;
	if (width_bits > common_bits)
		x_bits |= (x_value >> common_bits) << (common_bits * 2);
	else if (height_bits > common_bits)
		y_bits |= (y_value >> common_bits) << (common_bits * 2);
	offsets[0] = x_bits;
	offsets[1] = y_bits;
}

static inline bool bitmap_format_uses_block_compression(long format)
{
	return format >= _bitmap_format_dxt1 && format <= _bitmap_format_dxt5;
}

/* Counts levels below full size up to maximum_levels. Pass width and height in pixels and depth in slices.
   For compressed formats, the function divides width and height by four to count blocks. Depth still
   counts slices. The largest resulting dimension sets the count. Linear bitmaps and bitmaps with a
   dimension that is not a power of two have no smaller levels. */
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
			result = (short)log2_floor(MAXIMUM(width / k_dxt_block_side, MAXIMUM(height / k_dxt_block_side, depth)));
		}
		else
		{
			result = (short)log2_floor(MAXIMUM(width, MAXIMUM(height, depth)));
		}
	}
	return maximum_levels > result ? result : maximum_levels;
}
