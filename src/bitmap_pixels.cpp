// @flags /O2 /arch:SSE /Gr
/* Works with the pixels of bitmaps in memory: the sizes of formats and mipmap levels, the address of a pixel,
   reading a pixel of any format as a 32 bit color, and bitmaps that are allocated while the game runs. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "font_prediction_argument.h"
#include <xtl.h>
#include <string.h>

/* One bitmap. Its flags: 1 both sides are powers of two, 2 compressed in blocks of 4 by 4 pixels, 4
   palettized (format 17), 8 swizzled, 0x100 allocated at run time, 0x800 allocated without memory for its
   pixels. mipmap_count does not count the full size level. */
struct s_bitmap_element
{
	dword signature;
	short width;
	short height;
	char depth;
	byte more_flags;
	short type;
	short format;
	word flags;
	short registration_point[2];
	short mipmap_count;
	byte unknown16[0x50 - 0x16];
	D3DResource *resource;
	void *base_address;
	byte unknown58[0x74 - 0x58];
};

enum
{
	_enum_value_9146b9 = 2, /* the type of a cube map; type 0 is flat and type 1 a volume */
	bitmap_format_count = 24
};

/* The bits per pixel of each format, 0 for the numbers that no format has. */
extern short const g_bitmap_bits_per_pixel_table[bitmap_format_count] = { 8, 8, 8, 16, 0, 0, 16, 0, 16, 16, 32, 32, 0, 0, 4, 8, 8, 8, 8, 128, 96, 48, 16, 16 };

struct s_bitmap_data;
void texture_cache_bitmap_unload(s_bitmap_data *bitmap);

// Releases the texture of a bitmap and, if it was created at run time, frees its pixels and itself.
// @retail 0x1359d0
void bitmap_release_texture_and_memory(s_bitmap_element *bitmap)
{
	if (bitmap)
	{
		texture_cache_bitmap_unload((s_bitmap_data *)bitmap);
		if (bitmap->resource)
		{
			D3DResource_Release(bitmap->resource);
			bitmap->resource = NULL;
		}
		if (bitmap->flags & 0x100)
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

static inline short bitmap_format_bit_depth(short format)
{
	return bitmap_format_bit_count(format);
}

// Counts the pixels of one mipmap level of a bitmap. A compressed level is padded to whole blocks, and a cube
// map counts all six faces.
// @retail 0x1364e0
long bitmap_level_count_pixels(s_bitmap_element const *bitmap, short mipmap_index)
{
	short depth = 0;
	short width = bitmap->width >> mipmap_index > 1 ? bitmap->width >> mipmap_index : 1;
	if (bitmap->flags & 2)
	{
		width += -width & 3;
	}
	short height = bitmap->height >> mipmap_index > 1 ? bitmap->height >> mipmap_index : 1;
	if (bitmap->flags & 2)
	{
		height += -height & 3;
	}
	depth = bitmap->depth >> mipmap_index > 1 ? bitmap->depth >> mipmap_index : 1;
	long pixels = height * width * depth;
	if (bitmap->type == _enum_value_9146b9)
	{
		pixels *= 6;
	}
	return pixels;
}

// Computes the number of bytes that all mipmap levels of a bitmap take.
// @retail 0x136490
long bitmap_count_bytes_all_levels(s_bitmap_element const *bitmap)
{
	long pixels = 0;
	for (short mipmap_index = 0; mipmap_index <= bitmap->mipmap_count; mipmap_index++)
	{
		pixels += bitmap_level_count_pixels(bitmap, mipmap_index);
	}
	short bits = bitmap_format_bit_depth(bitmap->format);
	return bits * pixels / 8;
}

// Computes the number of bytes in one row of pixels of a mipmap level.
// @retail 0x1365a0
long bitmap_get_row_size(s_bitmap_element const *bitmap, short mipmap_index)
{
	short width = bitmap->width >> mipmap_index > 1 ? bitmap->width >> mipmap_index : 1;
	if (bitmap->flags & 2)
	{
		width += -width & 3;
	}
	short bits = bitmap_format_bit_depth(bitmap->format);
	return bits * width / 8;
}

// The same as bitmap_format_bit_count. The format comes twice, in two sizes, to match the original's code.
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
	if (format_index >= 14 && format_index <= 16)
	{
		mipmap_width += -mipmap_width & 3;
		mipmap_height += -mipmap_height & 3;
	}
	short row_size = bitmap_format_lookup_bits(format, format_index) * mipmap_width / 8;
	if (alignment > 0)
	{
		row_size = (row_size + alignment - 1) & ~(alignment - 1);
	}
	return row_size * mipmap_depth * mipmap_height;
}

__declspec(noinline) long bitmap_compute_total_size(short width, short height, short depth, short format, short alignment, long mipmap_count);

// Computes the bytes of all mipmap levels of a bitmap with the given size, format and row alignment.
// @retail 0x1366d0
long bitmap_compute_total_size(short width, short height, short depth, short format, short alignment, long mipmap_count)
{
	long total = 0;
	for (short mipmap_index = 0; mipmap_index <= (short)mipmap_count; mipmap_index++)
	{
		total += bitmap_compute_mipmap_size(width, height, mipmap_index, depth, format, alignment);
	}
	return total;
}

// Allocates a flat bitmap of the given size and format, with memory for its pixels unless flag 0x800 is set.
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
		bitmap->type = 0;
		bitmap->width = width;
		bitmap->signature = 'bitm';
		bitmap->height = height;
		bitmap->depth = 1;
		bitmap->format = format;
		bitmap->flags = flags | 0x100;
		bitmap->mipmap_count = mipmap_count;
		if (!(width & (width - 1)) && !(height & (height - 1)))
		{
			bitmap->flags |= 1;
		}
		if (format >= 14 && format <= 16)
		{
			bitmap->flags |= 2;
		}
		if (format == 17)
		{
			bitmap->flags |= 4;
		}
		bitmap->base_address = NULL;
		if (!(flags & 0x800))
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

// Returns the address of a pixel in a mipmap level of a flat bitmap. The levels follow each other from the
// largest on, and those of a compressed bitmap take at least 4 pixels a side.
// @retail 0x135a30
void *bitmap_locate_pixel(s_bitmap_element const *bitmap, short mipmap_index, short x, short y)
{
	short width = bitmap->width;
	long offset = 0;
	short minimum = (bitmap->flags & 2) ? 4 : 1;
	short height = bitmap->height;
	long bits = bitmap_format_bit_depth(bitmap->format);

	for (short i = 0; i < mipmap_index; i++)
	{
		offset += width * height;
		width = minimum > width >> 1 ? minimum : width >> 1;
		height = minimum > height >> 1 ? minimum : height >> 1;
	}

	return (byte *)bitmap->base_address + bits * (x + y * width + offset) / 8;
}

// Returns the address of a pixel in a mipmap level of a volume bitmap. Each level also halves the depth.
// @retail 0x135af0
void *bitmap_pixel_address_volume(s_bitmap_element const *bitmap, short x, short y, short z, short mipmap_index)
{
	short width = bitmap->width;
	short minimum = (bitmap->flags & 2) ? 4 : 1;
	short height = bitmap->height;
	short depth = bitmap->depth;
	long offset = 0;
	long bits = bitmap_format_bit_depth(bitmap->format);

	for (short i = 0; i < mipmap_index; i++)
	{
		offset += width * height * depth;
		width = minimum > width >> 1 ? minimum : width >> 1;
		height = minimum > height >> 1 ? minimum : height >> 1;
		depth = 1 > depth >> 1 ? 1 : depth >> 1;
	}

	return (byte *)bitmap->base_address + bits * (x + width * (y + height * z) + offset) / 8;
}

// Returns the address of a pixel on a face of a cube map. The six faces of one level lie together, before the
// faces of the next smaller level.
// @retail 0x135c00
void *bitmap_pixel_address_cube(s_bitmap_element const *bitmap, short x, short y, short face, short mipmap_index)
{
	long offset = 0;
	short minimum = (bitmap->flags & 2) ? 4 : 1;
	short size = bitmap->width;
	long bits = bitmap_format_bit_depth(bitmap->format);

	for (short i = 0; i < mipmap_index; i++)
	{
		offset += size * size * 6;
		size = minimum > size >> 1 ? minimum : size >> 1;
	}

	return (byte *)bitmap->base_address + bits * (x + size * (y + size * face) + offset) / 8;
}

/* The palette of format 17: normal vectors packed as colors. Only the last entry has an alpha of 0. */
dword g_bitmap_normal_palette_table[256] =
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

dword __cdecl pack_color4f(color4f const *color);
dword __cdecl pack_color3f(color3f const *color);
inline real real_from_half_float(word value);

/* Scales a component of a floating point format by 100 and limits it to the range 0 to 1. */
static __forceinline real bitmap_display_component(real value)
{
	value *= 100.0f;
	return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

// Reads a pixel of an uncompressed format as 8 bits each of alpha, red, green and blue. Gives 0 for the
// compressed formats (14 to 16) and for numbers that no format has.
// @retail 0x135ca0
dword bitmap_decode_pixel(void const *pixels, short format, long index)
{
	switch (format)
	{
	case 6: /* 5 bits of red, 6 of green, 5 of blue */
		{
			dword value = ((word const *)pixels)[index];
			long result = 0xffffffe0 | (value >> 11);
			result = (result << 3) | (value >> 13);
			result = (result << 6) | ((value >> 5) & 0x3f);
			result = (result << 2) | ((value >> 9) & 3);
			result = (result << 5) | (value & 0x1f);
			return (result << 3) | ((value >> 2) & 7);
		}
	case 8: /* 1 bit of alpha, 5 bits of each color */
		{
			word value = ((word const *)pixels)[index];
			dword result = (value >> 10) & 0x1f;
			result = (result << 3) | ((value >> 12) & 7);
			result = (result << 5) | ((value >> 5) & 0x1f);
			result = (result << 3) | ((value >> 7) & 7);
			result = (result << 5) | (value & 0x1f);
			return (result << 3) | ((value >> 2) & 7) | ((value >> 15) * 0xff000000);
		}
	case 9: /* 4 bits of alpha and of each color */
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
	case 10: /* 32 bit colors */
	case 11:
		return ((dword const *)pixels)[index];
	case 0: /* only alpha */
		return ((byte const *)pixels)[index] << 24;
	case 1: /* one gray value */
		{
			dword value = ((byte const *)pixels)[index];
			return (((value | 0xffffff00) << 8 | value) << 8) | value;
		}
	case 2: /* one value for alpha and gray */
		{
			dword value = ((byte const *)pixels)[index];
			return (((value << 8 | value) << 8 | value) << 8) | value;
		}
	case 3: /* gray in the low byte, alpha in the high byte */
		{
			word value = ((word const *)pixels)[index];
			dword intensity = (byte)value;
			dword result = value >> 8;
			result = (result << 8) | intensity;
			result = (result << 8) | intensity;
			return (result << 8) | intensity;
		}
	case 17: /* an index into the palette of normal vectors */
		return g_bitmap_normal_palette_table[((byte const *)pixels)[index]];
	case 18: /* an index into a palette the caller looks up (lightmap_sample_bitmap) */
		return ((byte const *)pixels)[index];
	case 19: /* four floating point values */
		{
			color4f color = ((color4f const *)pixels)[index];
			color.alpha = bitmap_display_component(color.alpha);
			color.red = bitmap_display_component(color.red);
			color.green = bitmap_display_component(color.green);
			color.blue = bitmap_display_component(color.blue);
			return pack_color4f(&color);
		}
	case 20: /* three floating point values, without alpha */
		{
			color3f color = ((color3f const *)pixels)[index];
			color.red = bitmap_display_component(color.red);
			color.green = bitmap_display_component(color.green);
			color.blue = bitmap_display_component(color.blue);
			return pack_color3f(&color);
		}
	case 21: /* three 16 bit floating point values, without alpha */
		{
			struct s_half_color { word red, green, blue; };
			s_half_color color = ((s_half_color const *)pixels)[index];
			color4f converted;
			converted.alpha = 1.0f;
			converted.red = bitmap_display_component(real_from_half_float(color.red));
			converted.green = bitmap_display_component(real_from_half_float(color.green));
			converted.blue = bitmap_display_component(real_from_half_float(color.blue));
			return pack_color4f(&converted);
		}
	case 22: /* red in the low byte, green in the high byte */
		{
			dword value = ((word const *)pixels)[index];
			return ((value | 0xffffff00) << 16) | (value & 0xffffff00);
		}
	case 23: /* blue in the low byte, green in the high byte */
		return ((word const *)pixels)[index] | 0xff000000;
	default:
		return 0;
	}
}

#include "timing_counters_and_fixups.h"
struct S3TCBlockRGB;
struct S3TCBlockRGBA_explicit;
struct S3TCBlockRGBA_interpolated;
void s3tc_decode_dxt1_pixel(S3TCBlockRGB const *block, S3TC_COLOR *out, short x, short y);
void DecodeBlockRGBA_explicit__single_pixel(S3TCBlockRGBA_explicit const *block, S3TC_COLOR *out, short x, short y);
void DecodeBlockRGBA_interpolated__single_pixel(S3TCBlockRGBA_interpolated const *block, S3TC_COLOR *out, short x, short y);
void bitmap_get_swizzled_offsets(short width, short x, short y, short height, dword *out);
bool g_bitmap_pixel_read_out_of_bounds;

// Reads the color of a pixel of the mipmap level at pixels, which may be compressed, swizzled or linear. base
// and size are the memory of the whole bitmap. A compressed block outside of it sets
// g_bitmap_pixel_read_out_of_bounds, and the first pixel of the bitmap is read instead.
// @retail 0x136140
dword __fastcall bitmap_read_pixel(void const *base, long size, void const *pixels, short x, word unsigned_y, word unsigned_width, short height, short format, word flags)
{
	short y = unsigned_y;
	short width = unsigned_width;
	if (flags & 2)
	{
		long bits = 0;
		if (format != NONE)
			bits = g_bitmap_bits_per_pixel_table[format];
		short block_bytes = (short)((short)bits * 16 / 8);
		byte const *block = (byte const *)pixels + ((short)(y / 4) * width / 4 + (short)(x / 4)) * block_bytes;
		x &= 3;
		y &= 3;
		if (block < base || block >= (byte const *)base + size)
		{
			if (!g_bitmap_pixel_read_out_of_bounds)
				g_bitmap_pixel_read_out_of_bounds = true;
			block = (byte const *)base;
			x = y = 0;
		}
		dword result;
		switch (format)
		{
		case 14: s3tc_decode_dxt1_pixel((S3TCBlockRGB const *)block, (S3TC_COLOR *)&result, x, y); break;
		case 15: DecodeBlockRGBA_explicit__single_pixel((S3TCBlockRGBA_explicit const *)block, (S3TC_COLOR *)&result, x, y); break;
		case 16: DecodeBlockRGBA_interpolated__single_pixel((S3TCBlockRGBA_interpolated const *)block, (S3TC_COLOR *)&result, x, y); break;
		default: return 0;
		}
		return result;
	}
	long index;
	if (flags & 8)
	{
		dword offsets[2];
		bitmap_get_swizzled_offsets(width, x, y, height, offsets);
		index = offsets[0] | offsets[1];
	}
	else
		index = y * width + x;
	return bitmap_decode_pixel(pixels, format, index);
}

__forceinline long bitmap_round(real value)
{
	long result;
	__asm { fld value }
	__asm { fistp result }
	return result;
}

// Gets the color of the nearest pixel at texture coordinates that wrap. A detail of 1 reads the full size
// level and lower values read smaller ones. Of a volume only the first slice is read, of a cube map only the
// first face. Gives opaque white when the pixels are not in memory.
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
		if (bitmap->flags & 2)
			width += -width & 3;
		short height = bitmap->height >> mipmap > 1 ? bitmap->height >> mipmap : 1;
		if (bitmap->flags & 2)
			height += -height & 3;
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
		void *pixels;
		switch (bitmap->type)
		{
		case 0: pixels = bitmap_locate_pixel(bitmap, mipmap, 0, 0); break;
		case 1: pixels = bitmap_pixel_address_volume(bitmap, 0, 0, 0, mipmap); break;
		default: pixels = bitmap_pixel_address_cube(bitmap, 0, 0, 0, mipmap); break;
		}
		return bitmap_read_pixel(bitmap->base_address, *(long *)((byte *)bitmap + 0x34), pixels, x, y, width, height, bitmap->format, bitmap->flags);
	}
	return 0xffffffff;
}

