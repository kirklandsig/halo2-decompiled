// @flags /O2 /arch:SSE /Gr
/* Works with the pixels of bitmaps in memory: the sizes of formats and mipmap levels, the address of a pixel,
   reading a pixel as a 32-bit color or a palette index, and allocating bitmaps at run time.
   A mipmap level is a copy at a different resolution. Level zero is the full image.
   S3TC compression, which Direct3D calls DXT, stores pixels in blocks of four rows and four columns.
   For reading a pixel, start at bitmap_sample_color, at the end. */

#include "bitmap_sequences.h"
#include "real_math_types.h"
#include <xtl.h>
#include <string.h>
#include "bitmap_pixels.h"
#include "texture_cache_bitmaps.h"
#include "color_packing.h"
#include "s3tc.h"
#include "bitmap_layout.h"
#include "tag_groups.h"

enum
{
	k_cube_face_count = 6
};

#define k_bits_per_byte 8
#define k_s3tc_block_coordinate_mask (k_s3tc_block_dimension - 1)
#define k_bitmap_display_scale 100.0f
#define k_opaque_white 0xffffffff
#define k_opaque_alpha 0xff000000

/* The bits per pixel of each format, 0 for the numbers that no format has. */
extern short const g_bitmap_bits_per_pixel_table[k_bitmap_format_count] =
{
	8, 8, 8, 16, 0, 0, 16, 0, 16, 16, 32, 32, 0, 0,
	4, 8, 8, 8, 8, 128, 96, 48, 16, 16
};

// Releases the texture of a bitmap and, if it was created at run time, frees its pixels and itself.
// @retail 0x1359d0
void bitmap_release_texture_and_memory(s_bitmap_element *bitmap)
{
	if (bitmap)
	{
		// The texture cache uses its own view of the same bitmap record.
		texture_cache_bitmap_unload((s_bitmap_data *)bitmap);
		if (bitmap->texture)
		{
			D3DResource_Release(bitmap->texture);
			bitmap->texture = NULL;
		}
		if (bitmap->flags & k_bitmap_is_allocated_flag)
		{
			if (bitmap->base_address && !VirtualFree(bitmap->base_address, 0, MEM_RELEASE))
			{
				GetLastError();
			}
			if (!VirtualFree(bitmap, 0, MEM_RELEASE))
			{
				GetLastError();
			}
		}
	}
}

// Gets the number of bits per pixel of a bitmap format, or 0 if there is no format.
// @retail 0x1358c0
short bitmap_format_bit_count(short format)
{
	long bits = 0;
	if (format != NONE)
	{
		bits = g_bitmap_bits_per_pixel_table[format];
	}
	return bits;
}

// Counts the pixels of one mipmap level of a bitmap. A compressed level is padded to whole blocks, and a cube
// map counts all six faces.
// @retail 0x1364e0
long bitmap_level_count_pixels(s_bitmap_element const *bitmap, short mipmap_index)
{
	short depth = 0;
	short width = bitmap->width >> mipmap_index > 1 ? bitmap->width >> mipmap_index : 1;
	if (bitmap->flags & k_bitmap_is_compressed_flag)
	{
		width += -width & k_s3tc_block_coordinate_mask;
	}
	short height = bitmap->height >> mipmap_index > 1 ? bitmap->height >> mipmap_index : 1;
	if (bitmap->flags & k_bitmap_is_compressed_flag)
	{
		height += -height & k_s3tc_block_coordinate_mask;
	}
	depth = bitmap->depth >> mipmap_index > 1 ? bitmap->depth >> mipmap_index : 1;
	long pixels = height * width * depth;
	if (bitmap->type == _bitmap_type_cube_map)
	{
		pixels *= k_cube_face_count;
	}
	return pixels;
}

// Counts the bytes of all levels of a bitmap, with all faces of a cube map.
// @retail 0x136490
long bitmap_count_bytes_all_levels(s_bitmap_element const *bitmap)
{
	long pixels = 0;
	for (short mipmap_index = 0; mipmap_index <= bitmap->mipmap_count; mipmap_index++)
	{
		pixels += bitmap_level_count_pixels(bitmap, mipmap_index);
	}
	short bits = bitmap_format_bit_count(bitmap->format);
	return bits * pixels / k_bits_per_byte;
}

// Returns the bytes in a row of pixels at the given mipmap level.
// For compressed bitmaps the width is padded to whole blocks of 4 by 4 pixels, and the row size averages the
// bytes of a block over its four rows.
// @retail 0x1365a0
long bitmap_get_row_size(s_bitmap_element const *bitmap, short mipmap_index)
{
	short width = bitmap->width >> mipmap_index > 1 ? bitmap->width >> mipmap_index : 1;
	if (bitmap->flags & k_bitmap_is_compressed_flag)
	{
		width += -width & k_s3tc_block_coordinate_mask;
	}
	short bits = bitmap_format_bit_count(bitmap->format);
	return bits * width / k_bits_per_byte;
}

// Returns the bits per pixel of the format, or zero for NONE, like bitmap_format_bit_count.
// The format comes twice, in two sizes, to match the original's code.
PRIVATE __forceinline short bitmap_format_lookup_bits(short format, long format_index)
{
	long bits = 0;
	if (format != NONE)
		bits = g_bitmap_bits_per_pixel_table[format_index];
	return bits;
}

// Computes the bytes of one mipmap level of a bitmap with the given size and format. Each row is rounded up
// to a multiple of the alignment, which is a power of two, or 0 for none.
// @retail 0x136600
long bitmap_compute_mipmap_size(short width, short height, short mipmap_index, short depth, short format, short alignment)
{
	short mipmap_width = width >> mipmap_index > 1 ? width >> mipmap_index : 1;
	short mipmap_height = height >> mipmap_index > 1 ? height >> mipmap_index : 1;
	short mipmap_depth = depth >> mipmap_index > 1 ? depth >> mipmap_index : 1;
	long format_index = format;
	if (format_index >= _bitmap_format_dxt1 && format_index <= _bitmap_format_dxt5)
	{
		mipmap_width += -mipmap_width & k_s3tc_block_coordinate_mask;
		mipmap_height += -mipmap_height & k_s3tc_block_coordinate_mask;
	}
	short row_size = bitmap_format_lookup_bits(format, format_index) * mipmap_width / k_bits_per_byte;
	if (alignment > 0)
	{
		row_size = (row_size + alignment - 1) & ~(alignment - 1);
	}
	return row_size * mipmap_depth * mipmap_height;
}

// Adds up the bytes of the full image and its smaller mipmap levels.
// Keep this sum out of line in the original compiler.
__declspec(noinline) long bitmap_compute_total_size(short width, short height, short depth,
	short format, short alignment, long mipmap_count);

// Adds up the bytes of the full size and of mipmap_count smaller levels.
// @retail 0x1366d0
long bitmap_compute_total_size(short width, short height, short depth,
	short format, short alignment, long mipmap_count)
{
	long total = 0;
	for (short mipmap_index = 0; mipmap_index <= (short)mipmap_count; mipmap_index++)
	{
		total += bitmap_compute_mipmap_size(width, height, mipmap_index, depth, format, alignment);
	}
	return total;
}

// Allocates a flat bitmap or returns null if the record allocation fails.
// With k_bitmap_without_pixels_flag, or if there is no memory for the pixels, the bitmap
// still comes back, with a null base_address.
// @retail 0x1358e0
s_bitmap_element *bitmap_allocate_at_run_time(short width, short height, short mipmap_count, short format, word flags)
{
	s_bitmap_element *bitmap = (s_bitmap_element *)VirtualAlloc(NULL, sizeof(s_bitmap_element), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!bitmap)
	{
		GetLastError();
	}
	else
	{
		memset(bitmap, 0, sizeof(*bitmap));
		bitmap->type = _bitmap_type_flat;
		bitmap->width = width;
		bitmap->signature = _tag_code_bitmap;
		bitmap->height = height;
		bitmap->depth = 1;
		bitmap->format = format;
		bitmap->flags = flags | k_bitmap_is_allocated_flag;
		bitmap->mipmap_count = mipmap_count;
		if (!(width & (width - 1)) && !(height & (height - 1)))
		{
			bitmap->flags |= k_bitmap_is_power_of_two_flag;
		}
		if (format >= _bitmap_format_dxt1 && format <= _bitmap_format_dxt5)
		{
			bitmap->flags |= k_bitmap_is_compressed_flag;
		}
		if (format == _bitmap_format_palette_normals)
		{
			bitmap->flags |= k_bitmap_has_palette_flag;
		}
		bitmap->base_address = NULL;
		if (!(flags & k_bitmap_without_pixels_flag))
		{
			long size = bitmap_count_bytes_all_levels(bitmap);
			void *base_address = VirtualAlloc(NULL, size, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
			if (!base_address)
			{
				GetLastError();
			}
			bitmap->base_address = base_address;
		}
	}
	return bitmap;
}

// Returns the address of a pixel in consecutive rows of a flat bitmap, largest level first.
// Swizzled bitmaps interleave the bits of the column and row to form the pixel index.
// For swizzled or compressed bitmaps, use column and row zero to find the start of the level.
// @retail 0x135a30
void *bitmap_locate_pixel(s_bitmap_element const *bitmap, short mipmap_index, short column, short row)
{
	short width = bitmap->width;
	long offset = 0;
	short minimum = (bitmap->flags & k_bitmap_is_compressed_flag) ? k_s3tc_block_dimension : 1;
	short height = bitmap->height;
	long bits = bitmap_format_bit_count(bitmap->format);

	for (short i = 0; i < mipmap_index; i++)
	{
		offset += width * height;
		width = minimum > width >> 1 ? minimum : width >> 1;
		height = minimum > height >> 1 ? minimum : height >> 1;
	}

	return (byte *)bitmap->base_address + bits * (column + row * width + offset) / k_bits_per_byte;
}

// Returns the address of a pixel in consecutive rows of a volume bitmap. For swizzled or compressed data,
// use zero coordinates to find the level's start.
// @retail 0x135af0
void *bitmap_pixel_address_volume(s_bitmap_element const *bitmap, short column, short row, short slice,
	short mipmap_index)
{
	short width = bitmap->width;
	short minimum = (bitmap->flags & k_bitmap_is_compressed_flag) ? k_s3tc_block_dimension : 1;
	short height = bitmap->height;
	short depth = bitmap->depth;
	long offset = 0;
	long bits = bitmap_format_bit_count(bitmap->format);

	for (short i = 0; i < mipmap_index; i++)
	{
		offset += width * height * depth;
		width = minimum > width >> 1 ? minimum : width >> 1;
		height = minimum > height >> 1 ? minimum : height >> 1;
		depth = 1 > depth >> 1 ? 1 : depth >> 1;
	}

	return (byte *)bitmap->base_address + bits * (column + width * (row + height * slice) + offset) / k_bits_per_byte;
}

// Returns a pixel address assuming consecutive rows on each face of a cube map. The six faces of one level
// lie together. For swizzled or compressed data, use zero coordinates to find the face's start.
// @retail 0x135c00
void *bitmap_pixel_address_cube(s_bitmap_element const *bitmap, short column, short row, short face,
	short mipmap_index)
{
	long offset = 0;
	short minimum = (bitmap->flags & k_bitmap_is_compressed_flag) ? k_s3tc_block_dimension : 1;
	short size = bitmap->width;
	long bits = bitmap_format_bit_count(bitmap->format);

	for (short i = 0; i < mipmap_index; i++)
	{
		offset += size * size * k_cube_face_count;
		size = minimum > size >> 1 ? minimum : size >> 1;
	}

	return (byte *)bitmap->base_address + bits * (column + size * (row + size * face) + offset) / k_bits_per_byte;
}

// Normal vectors packed as colors. Only the last palette entry is transparent.
dword g_bitmap_normal_palette_table[k_bitmap_normal_palette_count] =
{
	0xff7e7eff, 0xff7e7fff, 0xff7e80ff, 0xff7e81ff, 0xff7f7eff, 0xff7f7fff, 0xff7f80ff, 0xff7f81ff,
	0xff807eff, 0xff807fff, 0xff8080ff, 0xff8081ff, 0xff817eff, 0xff817fff, 0xff8180ff, 0xff8181ff,
	0xff7f82ff, 0xff837fff, 0xff7d7fff, 0xff8183ff, 0xff817cff, 0xff7c82ff, 0xff8481ff, 0xff7d7cff,
	0xff7f85ff, 0xff847dff, 0xff7a80ff, 0xff8484ff, 0xff807aff, 0xff7c85ff, 0xff877fff, 0xff7a7cff,
	0xff8288ff, 0xff8479ff, 0xff7883ff, 0xff8884ff, 0xff7c77ff, 0xff7d89ff, 0xff897bff, 0xff767dff,
	0xff8689ff, 0xff8275ff, 0xff7787ff, 0xff8c81ff, 0xff7877ff, 0xff808dff, 0xff8977ff, 0xff7381ff,
	0xff8b88ff, 0xff7e72ff, 0xff788cff, 0xff8e7cff, 0xff7379ff, 0xff858eff, 0xff8671ff, 0xff7187fe,
	0xff9085fe, 0xff7871fe, 0xff7c91fe, 0xff8e76fe, 0xff6e7efe, 0xff8c8efe, 0xff816dfe, 0xff728efe,
	0xff937ffe, 0xff7173fe, 0xff8394fe, 0xff8c6ffe, 0xff6b85fe, 0xff938bfe, 0xff796bfe, 0xff7794fe,
	0xff9577fd, 0xff6a78fd, 0xff8b95fd, 0xff8669fd, 0xff6c8dfd, 0xff9884fd, 0xff716cfd, 0xff7e99fd,
	0xff936ffd, 0xff6680fd, 0xff9392fd, 0xff7e65fd, 0xff6f96fd, 0xff9b7bfc, 0xff6871fc, 0xff879bfc,
	0xff8d67fc, 0xff658afc, 0xff9b8bfc, 0xff7365fc, 0xff779dfc, 0xff9b71fc, 0xff6279fc, 0xff929afc,
	0xff8460fb, 0xff6795fb, 0xffa181fb, 0xff6969fb, 0xff81a1fb, 0xff9666fb, 0xff5e84fb, 0xff9c94fb,
	0xff785efb, 0xff6e9ffb, 0xffa275fa, 0xff5f71fa, 0xff8ea2fa, 0xff8d5dfa, 0xff5f91fa, 0xffa48afa,
	0xff6c60fa, 0xff79a6fa, 0xff9f68f9, 0xff597df9, 0xff9b9df9, 0xff8058f9, 0xff659ef9, 0xffa97cf9,
	0xff5f67f9, 0xff87a9f8, 0xff975cf8, 0xff578bf8, 0xffa694f8, 0xff7157f8, 0xff6fa8f8, 0xffa86df8,
	0xff5673f7, 0xff96a7f7, 0xff8a54f7, 0xff5b9af7, 0xffae86f7, 0xff625cf7, 0xff7eaff7, 0xffa25ef6,
	0xff5082f6, 0xffa59ff6, 0xff7a50f6, 0xff64a8f6, 0xffb075f6, 0xff5567f5, 0xff8fb0f5, 0xff9552f5,
	0xff5194f5, 0xffb092f5, 0xff6852f4, 0xff72b2f4, 0xffac64f4, 0xff4c77f4, 0xffa1aaf4, 0xff854af4,
	0xff58a5f3, 0xffb780f3, 0xff575bf3, 0xff85b7f3, 0xffa254f3, 0xff498af2, 0xffb09ef2, 0xff7149f2,
	0xff65b3f2, 0xffb66cf2, 0xff4a6af1, 0xff99b5f1, 0xff9248f1, 0xff4c9ef1, 0xffbb8df0, 0xff5d4ff0,
	0xff78bcf0, 0xffaf59f0, 0xff427df0, 0xffacacef, 0xff7d42ef, 0xff58b0ef, 0xffbf78ef, 0xff4c5cee,
	0xff8ebfee, 0xffa048ee, 0xff4294ee, 0xffbb9ced, 0xff6743ed, 0xff69beed, 0xffbb61ed, 0xff3f6fed,
	0xffa4b9ec, 0xff8c3dec, 0xff4aaaec, 0xffc486eb, 0xff514deb, 0xff80c5eb, 0xffaf4deb, 0xff3a86ea,
	0xffb8abea, 0xff743aea, 0xff5abcea, 0xffc56de9, 0xff405fe9, 0xff99c4e9, 0xff9c3de9, 0xff3e9fe8,
	0xffc696e8, 0xff5b40e8, 0xff70c9e7, 0xffbd55e7, 0xff3576e7, 0xffb1bae7, 0xff8334e6, 0xff4ab6e6,
	0xffcd7de6, 0xff454ee5, 0xff8acde5, 0xffad40e5, 0xff3391e4, 0xffc4a7e4, 0xff6834e4, 0xff5ec8e3,
	0xffca61e3, 0xff3465e3, 0xffa5c8e3, 0xff9531e2, 0xff3bace2, 0xffd18ee2, 0xff4e3fe1, 0xff79d3e1,
	0xffbd48e1, 0xff2c80e0, 0xffbeb9e0, 0xff792ce0, 0xff4cc3df, 0xffd471df, 0xff3852df, 0xff96d3de,
	0xffa833de, 0xff2f9edd, 0xffd1a1dd, 0xff5b31dd, 0xff66d4dc, 0xffcc54dc, 0xff296ddc, 0xffb3c9db,
	0xff8c27db, 0xff3bbadb, 0xffda84da, 0xff4040da, 0xff84dbd9, 0xffbb3ad9, 0xff258cd9, 0xffcbb5d8,
	0xff6c26d8, 0xff52d0d8, 0xffd964d7, 0xff2b59d7, 0xffa4d7d6, 0xffa027d6, 0xff2cacd6, 0x008080ff,
};

// Converts a packed 16-bit number to a real. The body is in visibility_query.cpp.
inline real real_from_half_float(word value);

// Scales a floating point channel for display and clamps it to [0, 1], even for alpha.
static __forceinline real bitmap_display_component(real value)
{
	value *= k_bitmap_display_scale;
	return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

// Returns an uncompressed pixel as 8 bits each of alpha, red, green and blue. For
// _bitmap_format_palette it returns the palette index instead. Compressed and unknown formats give 0.
// @retail 0x135ca0
dword bitmap_decode_pixel(void const *pixels, short format, long index)
{
	switch (format)
	{
	// Repeat the high bits of each short channel to fill an eight-bit channel.
	case _bitmap_format_red_5_green_6_blue_5:
		{
			dword value = ((word const *)pixels)[index];
			long result = 0xffffffe0 | (value >> 11);
			result = (result << 3) | (value >> 13);
			result = (result << 6) | ((value >> 5) & 0x3f);
			result = (result << 2) | ((value >> 9) & 3);
			result = (result << 5) | (value & 0x1f);
			return (result << 3) | ((value >> 2) & 7);
		}
	case _bitmap_format_alpha_1_color_5:
		{
			word value = ((word const *)pixels)[index];
			dword result = (value >> 10) & 0x1f;
			result = (result << 3) | ((value >> 12) & 7);
			result = (result << 5) | ((value >> 5) & 0x1f);
			result = (result << 3) | ((value >> 7) & 7);
			result = (result << 5) | (value & 0x1f);
			return (result << 3) | ((value >> 2) & 7) | ((value >> 15) * k_opaque_alpha);
		}
	case _bitmap_format_alpha_4_color_4:
		{
			dword value = ((word const *)pixels)[index];
			dword red = (value >> 8) & 0xf;
			dword green = (value >> 4) & 0xf;
			dword blue = value & 0xf;
			long result = ((value >> 12) << 4) | (value >> 12);
			result = (result << 4) | red;
			result = (result << 4) | red;
			result = (result << 4) | green;
			result = (result << 4) | green;
			result = (result << 4) | blue;
			return (result << 4) | blue;
		}
	case _bitmap_format_color_8:
	case _bitmap_format_alpha_8_color_8:
		return ((dword const *)pixels)[index];
	case _bitmap_format_alpha_8:
		return ((byte const *)pixels)[index] << 24;
	case _bitmap_format_gray_8:
		{
			dword value = ((byte const *)pixels)[index];
			return (((value | 0xffffff00) << 8 | value) << 8) | value;
		}
	case _bitmap_format_alpha_gray_8:
		{
			dword value = ((byte const *)pixels)[index];
			return (((value << 8 | value) << 8 | value) << 8) | value;
		}
	case _bitmap_format_alpha_8_gray_8: /* gray in the low byte, alpha in the high byte */
		{
			word value = ((word const *)pixels)[index];
			dword intensity = (byte)value;
			dword result = value >> 8;
			result = (result << 8) | intensity;
			result = (result << 8) | intensity;
			return (result << 8) | intensity;
		}

	// Normal maps have a built-in palette. Other palettes belong to the caller.
	case _bitmap_format_palette_normals:
		return g_bitmap_normal_palette_table[((byte const *)pixels)[index]];
	case _bitmap_format_palette:
		return ((byte const *)pixels)[index];

	// Convert floating point components to display colors.
	case _bitmap_format_alpha_color_floats:
		{
			color4f color = ((color4f const *)pixels)[index];
			color.alpha = bitmap_display_component(color.alpha);
			color.red = bitmap_display_component(color.red);
			color.green = bitmap_display_component(color.green);
			color.blue = bitmap_display_component(color.blue);
			return pack_color4f(&color);
		}
	case _bitmap_format_color_floats:
		{
			color3f color = ((color3f const *)pixels)[index];
			color.red = bitmap_display_component(color.red);
			color.green = bitmap_display_component(color.green);
			color.blue = bitmap_display_component(color.blue);
			return pack_color3f(&color);
		}
	case _bitmap_format_color_half_floats:
		{
			struct s_half_color
			{
				word red, green, blue;
			};
			s_half_color color = ((s_half_color const *)pixels)[index];
			color4f converted;
			converted.alpha = 1.0f;
			converted.red = bitmap_display_component(real_from_half_float(color.red));
			converted.green = bitmap_display_component(real_from_half_float(color.green));
			converted.blue = bitmap_display_component(real_from_half_float(color.blue));
			return pack_color4f(&converted);
		}

	// Supply opaque alpha and leave the missing channel black.
	case _bitmap_format_red_8_green_8: /* red in the low byte, green in the high byte */
		{
			dword value = ((word const *)pixels)[index];
			return ((value | 0xffffff00) << 16) | (value & 0xffffff00);
		}
	case _bitmap_format_green_8_blue_8: /* blue in the low byte, green in the high byte */
		return ((word const *)pixels)[index] | k_opaque_alpha;
	default:
		return 0;
	}
}

// Set the first time a compressed block starts outside the bitmap memory. Only bitmap_read_pixel looks at it.
bool g_bitmap_pixel_read_out_of_bounds;

// Reads a color or palette index from a compressed, swizzled or linear mipmap level at pixels. Only the
// start of a compressed block is checked against the bitmap memory given by base and size. If it falls
// outside, the read sets g_bitmap_pixel_read_out_of_bounds and uses the first pixel at base.
// @retail 0x136140
dword __fastcall bitmap_read_pixel(void const *base, long size, void const *pixels, short column, word unsigned_row,
	word unsigned_width, short height, short format, word flags)
{
	short row = unsigned_row;
	short width = unsigned_width;
	if (flags & k_bitmap_is_compressed_flag)
	{
		// Keep the inline lookup and its long result for the original compiler.
		long bits = 0;
		if (format != NONE)
			bits = g_bitmap_bits_per_pixel_table[format];
		short block_bytes = (short)((short)bits * k_s3tc_block_pixel_count / k_bits_per_byte);
		byte const *block = (byte const *)pixels +
			((short)(row / k_s3tc_block_dimension) * width / k_s3tc_block_dimension +
				(short)(column / k_s3tc_block_dimension)) * block_bytes;
		column &= k_s3tc_block_coordinate_mask;
		row &= k_s3tc_block_coordinate_mask;
		if (block < base || block >= (byte const *)base + size)
		{
			if (!g_bitmap_pixel_read_out_of_bounds)
				g_bitmap_pixel_read_out_of_bounds = true;
			block = (byte const *)base;
			column = row = 0;
		}
		dword result;
		switch (format)
		{
		case _bitmap_format_dxt1:
			s3tc_decode_dxt1_pixel((S3TCBlockRGB const *)block, (S3TC_COLOR *)&result, column, row);
			break;
		case _bitmap_format_dxt3:
			s3tc_decode_dxt3_pixel((S3TCBlockRGBA_explicit const *)block, (S3TC_COLOR *)&result, column, row);
			break;
		case _bitmap_format_dxt5:
			s3tc_decode_dxt5_pixel((S3TCBlockRGBA_interpolated const *)block, (S3TC_COLOR *)&result, column, row);
			break;
		default:
			return 0;
		}
		return result;
	}
	long index;
	if (flags & k_bitmap_is_swizzled_flag)
	{
		dword offsets[2];
		bitmap_get_swizzled_offsets(width, column, row, height, offsets);
		index = offsets[0] | offsets[1];
	}
	else
		index = row * width + column;
	return bitmap_decode_pixel(pixels, format, index);
}

// Rounds a real to a whole number with the floating point unit's current rounding mode, like real_to_long in
// x87_round.h. Using that shared helper here changes the code for bitmap_sample_color.
__forceinline long bitmap_round(real value)
{
	long result;
	__asm { fld value }
	__asm { fistp result }
	return result;
}

// Samples the nearest pixel at wrapping texture coordinates on the first slice or face. Detail from 1 to 0
// selects levels from full size to the smallest by rounding to the nearest level. _bitmap_format_palette
// gives a palette index. Missing pixels give opaque white. For compressed images, set level_sizes[0]
// to the number of bytes available at base_address.
// @retail 0x1362b0
dword bitmap_sample_color(s_bitmap_element const *bitmap, point2f const *uv, real detail)
{
	if (bitmap->base_address)
	{
		short mipmap;
		if (detail < 1.0f && bitmap->mipmap_count > 0)
			mipmap = bitmap_round((1.0f - detail) * bitmap->mipmap_count);
		else
			mipmap = 0;
		short width = bitmap->width >> mipmap > 1 ? bitmap->width >> mipmap : 1;
		if (bitmap->flags & k_bitmap_is_compressed_flag)
			width += -width & k_s3tc_block_coordinate_mask;
		short height = bitmap->height >> mipmap > 1 ? bitmap->height >> mipmap : 1;
		if (bitmap->flags & k_bitmap_is_compressed_flag)
			height += -height & k_s3tc_block_coordinate_mask;

		// Wrap about pixel centers, including negative coordinates.
		short x;
		if (!(width & (width - 1)))
			x = bitmap_round(width * uv->x - 0.5f) & (width - 1);
		else
			x = (bitmap_round(width * uv->x - 0.5f) % width + width) % width;
		short y;
		if (!(height & (height - 1)))
			y = bitmap_round(height * uv->y - 0.5f) & (height - 1);
		else
			y = (bitmap_round(height * uv->y - 0.5f) % height + height) % height;

		// Find the start of the chosen level before decoding its pixel layout.
		void *pixels;
		switch (bitmap->type)
		{
		case _bitmap_type_flat:
			pixels = bitmap_locate_pixel(bitmap, mipmap, 0, 0);
			break;
		case _bitmap_type_volume:
			pixels = bitmap_pixel_address_volume(bitmap, 0, 0, 0, mipmap);
			break;
		default:
			pixels = bitmap_pixel_address_cube(bitmap, 0, 0, 0, mipmap);
			break;
		}
		return bitmap_read_pixel(bitmap->base_address, bitmap->level_sizes[0], pixels,
			x, y, width, height, bitmap->format, bitmap->flags);
	}
	return k_opaque_white;
}
