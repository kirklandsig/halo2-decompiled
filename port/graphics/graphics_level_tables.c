/* port/graphics/graphics_level_tables.c: reads a loaded level's tables
   and builds representative texture headers for its shader shapes.
   Start with port_level_bitmap for a bitmap in a tag or port_level_own
   for a texture the game supplies itself. Both use port_level_at to
   check memory ranges before reading them. */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "graphics_level_internal.h"

/* ---- the game's memory ---- */

#define PORT_LEVEL_BLOCK (PORT_VIDEO_CACHED + PORT_PHYSICAL_START)
#define PORT_LEVEL_MAX_TABLE_ENTRIES 0x100000u
#define PORT_LEVEL_BITMAP_BYTES 0x74

/* Returns a pointer to the bytes at an address of the game's, or NULL
   unless the entire range lies in memory that is accepted here. Cached
   addresses in video memory are accepted. The adjoining map data block
   below it, from PORT_LEVEL_BLOCK up, is accepted too when the tag table
   lies in that block. */
unsigned char const *port_level_at(DWORD address, DWORD bytes)
{
	DWORD from = PORT_VIDEO_CACHED + PORT_VIDEO_PHYSICAL_START, end = PORT_VIDEO_CACHED + PORT_VIDEO_PHYSICAL_END;
	DWORD tags = (DWORD)(uintptr_t)port_level_tags;
	if (tags >= PORT_LEVEL_BLOCK && tags < from)
		from = PORT_LEVEL_BLOCK;
	if (address < from || address >= end || bytes > end - address)
		return NULL;
	return (unsigned char const *)(uintptr_t)address;
}

DWORD port_level_dword(unsigned char const *at)
{
	DWORD value;
	memcpy(&value, at, sizeof(value));
	return value;
}

struct port_level_table port_level_table_of(unsigned char const *at)
{
	struct port_level_table t;
	t.count = port_level_dword(at);
	t.at = port_level_dword(at + 4);
	return t;
}

/* A table's entry, or NULL past its end or outside the game's memory.
   Tables with more than PORT_LEVEL_MAX_TABLE_ENTRIES entries also return NULL. */
unsigned char const *port_level_entry_of(struct port_level_table t, DWORD index, DWORD bytes)
{
	if (index >= t.count || t.count > PORT_LEVEL_MAX_TABLE_ENTRIES)
		return NULL;
	return port_level_at(t.at + index * bytes, bytes);
}

struct port_level_range port_level_range_of(unsigned char const *at)
{
	struct port_level_range r;
	unsigned packed = port_word16(at);
	r.first = packed & 0x1ff;
	r.count = packed >> 9;
	return r;
}

/* the tag table's entry of a handle: its group, its handle, its address
   and its size, 16 bytes; NULL for no tag */
unsigned char const *port_level_tag(DWORD handle, DWORD *data)
{
	DWORD table = (DWORD)(uintptr_t)port_level_tags;
	unsigned char const *entry;
	if (handle == PORT_LEVEL_NONE || (handle & 0xffff) >= PORT_LEVEL_TAGS)
		return NULL;
	entry = port_level_at(table + (handle & 0xffff) * 16, 16);
	if (!entry || port_level_dword(entry + 4) == PORT_LEVEL_NONE)
		return NULL;
	*data = port_level_dword(entry + 8);
	return entry;
}

/* ---- the textures ---- */

static int port_level_is_power_of_two(int size)
{
	return size > 0 && !(size & (size - 1));
}

static int port_level_floor_log2(int size)
{
	int log = 0;
	while (size > 1)
	{
		size >>= 1;
		log++;
	}
	return log;
}

/* Device codes from bitmap_layout.h. Linear textures store consecutive rows.
   The two OWN_COLOR codes are for 32-bit bitmaps with the flag PORT_BITMAP_OWN_COLOR. */
enum
{
	PORT_DEVICE_GRAY8 = 0x00,
	PORT_DEVICE_ALPHA_GRAY8 = 0x01,
	PORT_DEVICE_XRGB8888 = 0x07,
	PORT_DEVICE_PALETTE = 0x0b,
	PORT_DEVICE_DXT1 = 0x0c,
	PORT_DEVICE_DXT3 = 0x0e,
	PORT_DEVICE_DXT5 = 0x0f,
	PORT_DEVICE_ARGB8888_LINEAR = 0x12,
	PORT_DEVICE_GRAY8_LINEAR = 0x13,
	PORT_DEVICE_ALPHA8 = 0x19,
	PORT_DEVICE_ALPHA8_GRAY8 = 0x1a,
	PORT_DEVICE_ALPHA_GRAY8_LINEAR = 0x1b,
	PORT_DEVICE_XRGB8888_LINEAR = 0x1e,
	PORT_DEVICE_ALPHA8_LINEAR = 0x1f,
	PORT_DEVICE_ALPHA8_GRAY8_LINEAR = 0x20,
	PORT_DEVICE_OWN_COLOR = 0x33,
	PORT_DEVICE_OWN_COLOR_LINEAR = 0x36
};

/* Gives texture formats that make the same shader shape a common format.
   The shape depends on layout, power-of-two dimensions, mipmaps and channel
   divisors. Many differences between eight-bit formats do not affect it. */
static DWORD port_level_format(DWORD format)
{
	switch (format)
	{
	case PORT_DEVICE_GRAY8: case PORT_DEVICE_ALPHA_GRAY8: case PORT_DEVICE_XRGB8888:
	case PORT_DEVICE_PALETTE: case PORT_DEVICE_DXT1: case PORT_DEVICE_DXT3: case PORT_DEVICE_DXT5:
	case PORT_DEVICE_ALPHA8: case PORT_DEVICE_ALPHA8_GRAY8:
		return D3DFMT_A8R8G8B8;
	case PORT_DEVICE_GRAY8_LINEAR: case PORT_DEVICE_ALPHA_GRAY8_LINEAR: case PORT_DEVICE_XRGB8888_LINEAR:
	case PORT_DEVICE_ALPHA8_LINEAR: case PORT_DEVICE_ALPHA8_GRAY8_LINEAR:
		return PORT_DEVICE_ARGB8888_LINEAR;
	default:
		return format;
	}
}

/* a swizzled texture's header, 32 texels a side, with one level or with
   several. type: the game's (1 a volume, 2 a cube map) */
void port_level_header_swizzled(DWORD format, int type, int levels, DWORD *header, DWORD *size)
{
	*header = (type == 1 ? 5u << 28 : 0) | 5u << 24 | 5u << 20 | (levels > 1 ? 4u : 1u) << 16 |
		port_level_format(format) << 8 | (type == 1 ? 0x30u : 0x20u) | (type == 2 ? PORT_FORMAT_CUBEMAP : 0) | PORT_FORMAT_BASE;
	*size = 0;
}

/* Builds the header of a linear texture or a surface with one level. With
   POWERS set it is 64 by 64 texels. Otherwise it is 60 by 60, so that its
   sides are no powers of two. */
void port_level_header_linear(DWORD format, int powers, DWORD *header, DWORD *size)
{
	DWORD side = powers ? 64 : 60;
	*header = port_level_format(format) << 8 | 0x10029u;
	*size = port_linear_size_word(side, side, 256);
}

/* Bind a temporary header for shape selection, or clear the stage for format 0.
   The device needs a valid data address but reads no texels. */
void port_level_bind_texture(struct D3DBaseTexture *headers, DWORD stage, DWORD format, DWORD size)
{
	struct D3DBaseTexture *header = &headers[stage];
	memset(header, 0, sizeof(*header));
	port_graphics.textures[stage] = NULL;
	if (format)
	{
		header->Common = PORT_COMMON_TYPE_TEXTURE | 1;
		header->Data = PORT_PHYSICAL_START;
		header->Format = format;
		header->Size = size;
		port_graphics.textures[stage] = header;
	}
}

/* Return the tag's bitmap table, empty if the tag or header is missing. */
static struct port_level_table port_level_bitmap_table(DWORD tag)
{
	DWORD data;
	unsigned char const *entry;
	if (!port_level_tag(tag, &data) || !(entry = port_level_at(data, 0x4c)))
		return (struct port_level_table){0, 0};
	return port_level_table_of(entry + 0x44);
}

/* Bitmap flags and formats from bitmap_sequences.h. */
enum
{
	PORT_BITMAP_LINEAR = 0x10,
	PORT_BITMAP_OWN_COLOR = 0x20,
	PORT_BITMAP_RGB565 = 6,
	PORT_BITMAP_ARGB1555 = 8,
	PORT_BITMAP_ARGB4444 = 9,
	PORT_BITMAP_COLOR_8 = 10,
	PORT_BITMAP_ALPHA_8_COLOR_8 = 11
};

/* Builds a representative bitmap header using the rules in texture_cache_level_build_texture.
   Returns 0 if unavailable, 1 on success or 2 for a bitmap with one or two extra levels.
   The game can drop the largest levels to save memory. */
int port_level_bitmap(DWORD tag, DWORD index, DWORD *header, DWORD *size)
{
	unsigned char const *b = port_level_entry_of(port_level_bitmap_table(tag), index, PORT_LEVEL_BITMAP_BYTES);
	int width, height, depth, type, format, flags, extra_levels, most, side, linear, device_format, sides_are_powers;
	if (!b)
		return 0;
	width = (short)port_word16(b + 4);
	height = (short)port_word16(b + 6);
	depth = (signed char)b[8];
	type = (short)port_word16(b + 0xa);
	format = (short)port_word16(b + 0xc);
	flags = (int)port_word16(b + 0xe);
	linear = (flags & PORT_BITMAP_LINEAR) != 0;
	device_format = port_format_of_bitmap(format, linear);
	if (width <= 0 || height <= 0 || device_format < 0)
		return 0;
	if ((flags & PORT_BITMAP_OWN_COLOR) && (format == PORT_BITMAP_COLOR_8 || format == PORT_BITMAP_ALPHA_8_COLOR_8))
		device_format = linear ? PORT_DEVICE_OWN_COLOR_LINEAR : PORT_DEVICE_OWN_COLOR;
	sides_are_powers = port_level_is_power_of_two(width) && port_level_is_power_of_two(height);
	if (linear)
	{
		port_level_header_linear((DWORD)device_format, sides_are_powers, header, size);
		return 1;
	}
	/* Extra levels need power-of-two dimensions. Count the longer side
	   in blocks for compressed formats and include depth in the limit. */
	most = 0;
	if (sides_are_powers && port_level_is_power_of_two(depth))
	{
		side = width > height ? width : height;
		if (port_format_compressed((DWORD)device_format))
			side /= 4;
		most = port_level_floor_log2(side > depth ? side : depth);
	}
	extra_levels = (short)port_word16(b + 0x14);
	if (extra_levels > most)
		extra_levels = most;
	if (extra_levels < 0)
		extra_levels = 0;

	port_level_header_swizzled((DWORD)device_format, type, extra_levels + 1, header, size);
	return extra_levels == 1 || extra_levels == 2 ? 2 : 1;
}

/* Groups bitmap formats by channel precision. The packed formats below
   each need their own group. All other formats share group 0. */
static int port_level_precision_group(unsigned char const *b)
{
	switch ((short)port_word16(b + 0xc))
	{
	case PORT_BITMAP_RGB565: return 1;
	case PORT_BITMAP_ARGB1555: return 2;
	case PORT_BITMAP_ARGB4444: return 3;
	default: return 0;
	}
}

/* Searches the first 256 bitmaps for the first one whose channel
   precision group differs from that of the bitmap at index.
   Returns its index or PORT_LEVEL_NONE if none is found.
   A particle can cycle through bitmaps with different channel precision. */
DWORD port_level_other(DWORD tag, DWORD index)
{
	struct port_level_table const bitmaps = port_level_bitmap_table(tag);
	unsigned char const *b = port_level_entry_of(bitmaps, index, PORT_LEVEL_BITMAP_BYTES);
	DWORD i;
	int reference_group;
	if (!b)
		return PORT_LEVEL_NONE;
	reference_group = port_level_precision_group(b);
	for (i = 0; i < bitmaps.count && i < 256 && (b = port_level_entry_of(bitmaps, i, PORT_LEVEL_BITMAP_BYTES)); i++)
		if (port_level_precision_group(b) != reference_group)
			return i;
	return PORT_LEVEL_NONE;
}

/* Builds a texture header for bitmap index using the handle at byte
   offset at in the render globals. Returns 1 if the header is available
   and 0 otherwise, even when port_level_bitmap distinguishes two
   kinds of success. */
int port_level_global(DWORD at, DWORD index, DWORD *header, DWORD *size)
{
	unsigned char const *globals = port_level_at((DWORD)(uintptr_t)port_level_globals + at, 4);
	return globals && port_level_bitmap(port_level_dword(globals), index, header, size) != 0;
}

/* Engine sources from e_engine_texture in shader_pass_records.h. The shadow depth
   and interface picture also select variants in graphics_level.c (graphics_pixel.h). */
enum
{
	PORT_LEVEL_GLOBALS_0C = 1,
	PORT_LEVEL_CLEARED = 4,
	PORT_LEVEL_OBJECT_SHADOW_MAP = 8,
	PORT_LEVEL_SPHERICAL_LIGHT = 9,
	PORT_LEVEL_LIGHT = 10,
	PORT_LEVEL_LIGHTMAP = 11,
	PORT_LEVEL_LIGHT_BITMAP = 12,
	PORT_LEVEL_DEPTH_LOOKUP_FIRST = 14,
	PORT_LEVEL_DEPTH_LOOKUP_SECOND = 15,
	PORT_LEVEL_MATERIAL_BITMAP = 26,
	PORT_LEVEL_CROSSHAIR = 27
};

/* Builds a header for an engine texture in the variant selected by way.
   mode is the texture's number in e_engine_texture.
   Returns 0 for no header, 1 for a texture or 2 to mark this stage in the pass's surfaces mask.
   The light map uses bitmap 0 of the first lighting record, or the default bitmap if that fails.
   Unlike shader_load_textures, it skips the count, section checksum and current bitmap index checks. */
int port_level_own(int mode, int way, DWORD *header, DWORD *size)
{
	unsigned char const *at;
	switch (mode)
	{
	case PORT_LEVEL_GLOBALS_0C:
		return port_level_global(0xc, 0, header, size);
	case PORT_LEVEL_SPHERICAL_LIGHT:
		return port_level_global(4, 0, header, size);
	case PORT_LEVEL_DEPTH_LOOKUP_FIRST:
		return port_level_global(0x14, 0, header, size);
	case PORT_LEVEL_DEPTH_LOOKUP_SECOND:
		return port_level_global(0x14, 1, header, size);
	case PORT_LEVEL_LIGHT: case PORT_LEVEL_LIGHT_BITMAP: case PORT_LEVEL_CROSSHAIR:
			/* Build a representative header for the light or crosshair.
			   This example uses a compressed texture with six levels.
			   The game can also bind a render target.
			   For shader selection, port_level_header_swizzled
			   represents DXT1 as A8R8G8B8 and several levels as four. */
		port_level_header_swizzled(PORT_DEVICE_DXT1, 0, 6, header, size);
		return 1;
	case PORT_LEVEL_LIGHTMAP:
		at = port_level_at((DWORD)(uintptr_t)port_level_lightmap, 0x88);
		at = at ? port_level_at(port_level_dword(at + 0x84), 0x20) : NULL;
		if (at && port_level_bitmap(port_level_dword(at + 0x1c), 0, header, size))
			return 1;
		return port_level_global(0x64, 0, header, size);
	case PORT_LEVEL_INTERFACE_PICTURE:
		if (way == PORT_LEVEL_PICTURE_SWIZZLED)
			port_level_header_swizzled(PORT_DEVICE_ALPHA8_GRAY8, 0, 1, header, size);
		else
			port_level_header_linear(way == PORT_LEVEL_PICTURE_WORDS || way == PORT_LEVEL_SMALL ?
				PORT_DEVICE_ARGB4444_LINEAR : PORT_DEVICE_ARGB8888_LINEAR, way == PORT_LEVEL_SMALL, header, size);
		return 1;
	case PORT_LEVEL_MATERIAL_BITMAP:
		port_level_header_swizzled(PORT_DEVICE_ALPHA8_GRAY8, 0, 1, header, size);
		return 1;
	case PORT_LEVEL_OBJECT_SHADOW_MAP:
		port_level_header_linear(PORT_DEVICE_ARGB8888_LINEAR, 1, header, size);
		return 2;
	case PORT_LEVEL_SHADOW_DEPTH:
		/* The light's depths, read through the shadow compare.
		   The two headers represent sides that are powers of two and sides that are not. */
		port_level_header_linear(PORT_SHADOW_FORMAT, way != PORT_LEVEL_TARGET, header, size);
		return 1;
	case PORT_LEVEL_CLEARED:
		return 0;
	default:
		/* (a few of its targets are swizzled, with sides that are powers of
		   two: the water's own picture) */
		if (way == PORT_LEVEL_TARGET)
			port_level_header_swizzled(D3DFMT_A8R8G8B8, 0, 1, header, size);
		else
			port_level_header_linear(PORT_DEVICE_ARGB8888_LINEAR, 0, header, size);
		return 2;
	}
}
