/* port/graphics/graphics_level_tables.c: a loaded level's tables as the game has them in memory, and the texture headers
   the game would make of its bitmaps. Every address is looked at before it is read (port_level_at), so a table that does
   not lie in the game's memory ends what reads it, not the game. */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "graphics_level_internal.h"

/* ---- the game's memory ---- */

/* the bytes at an address of the game's, or NULL where they do not all lie
   in its memory. The game's pointers are cached addresses (0x80000000 and
   up); its block for a map's data ends where the device's own memory
   begins, and is there when the tag table lies in it (port/runtime makes
   it before the game loads a map). */
#define PORT_LEVEL_BLOCK 0x80061000u
unsigned char const *port_level_at(DWORD address, DWORD bytes)
{
	DWORD from = 0x80000000u + PORT_VIDEO_PHYSICAL_START, end = 0x80000000u + PORT_VIDEO_PHYSICAL_END;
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

unsigned port_level_word(unsigned char const *at)
{
	return at[0] | (unsigned)at[1] << 8;
}

struct port_level_table port_level_table_of(unsigned char const *at)
{
	struct port_level_table t;
	t.count = port_level_dword(at);
	t.at = port_level_dword(at + 4);
	return t;
}

/* a table's entry, or NULL past its end or outside the game's memory */
unsigned char const *port_level_entry_of(struct port_level_table t, DWORD index, DWORD bytes)
{
	if (index >= t.count || t.count > 0x100000u)
		return NULL;
	return port_level_at(t.at + index * bytes, bytes);
}

struct port_level_range port_level_range_of(unsigned char const *at)
{
	struct port_level_range r;
	unsigned packed = port_level_word(at);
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

static int port_level_power(int size)
{
	return size > 0 && !(size & (size - 1));
}

static int port_level_log(int size)
{
	int log = 0;
	while (size > 1)
	{
		size >>= 1;
		log++;
	}
	return log;
}

/* A shape holds of a texture whether it is linear, a cube map or a volume,
   whether its sides are powers of two, whether it has levels, and the
   whole number its channels are out of; not its size, nor which of the
   formats of eight bits a channel it is. So the many bitmaps come to a few
   headers here, and the passes that differ in nothing else to one. */
static DWORD port_level_format(DWORD format)
{
	switch (format)
	{
	case 0x00: case 0x01: case 0x07: case 0x0b: case 0x0c: case 0x0e: case 0x0f: case 0x19: case 0x1a:
		return 0x06;
	case 0x13: case 0x1b: case 0x1e: case 0x1f: case 0x20:
		return 0x12;
	default:
		return format;
	}
}

/* a swizzled texture's header, 32 texels a side, with one level or with
   several. type: the game's (1 a volume, 2 a cube map) */
static void port_level_header(DWORD format, int type, int levels, DWORD *header, DWORD *size)
{
	*header = (type == 1 ? 5u << 28 : 0) | 5u << 24 | 5u << 20 | (levels > 1 ? 4u : 1u) << 16 |
		port_level_format(format) << 8 | (type == 1 ? 0x30u : 0x20u) | (type == 2 ? PORT_FORMAT_CUBEMAP : 0) | 9;
	*size = 0;
}

/* a linear texture's or a surface's (64 by 64, or sides that are no powers
   of two) */
void port_level_header_linear(DWORD format, int powers, DWORD *header, DWORD *size)
{
	DWORD side = powers ? 63 : 59;
	*header = port_level_format(format) << 8 | 0x10029u;
	*size = 3u << 24 | side << 12 | side;
}

/* the header the game makes for a bitmap of a tag (texture_cache_level_build_texture): 1
   with it, 0 where there is no such bitmap; 2 where it has two levels or
   three. The game keeps a bitmap at its whole size, a half or a quarter,
   as its textures' memory has room (bitmap_get_texture_wait), and leaves out as many
   levels: such a bitmap may then have one alone, which is another shape. */
int port_level_bitmap(DWORD tag, DWORD index, DWORD *header, DWORD *size)
{
	DWORD data;
	unsigned char const *entry = port_level_tag(tag, &data), *b;
	int width, height, depth, type, format, flags, levels, most, side;
	if (!entry || !(entry = port_level_at(data, 0x4c)))
		return 0;
	b = port_level_entry_of(port_level_table_of(entry + 0x44), index, 0x74);
	if (!b)
		return 0;
	width = (short)port_level_word(b + 4);
	height = (short)port_level_word(b + 6);
	depth = (signed char)b[8];
	type = (short)port_level_word(b + 0xa);
	format = (short)port_level_word(b + 0xc);
	flags = (int)port_level_word(b + 0xe);
	if (width <= 0 || height <= 0 || format < 0 || format >= 24 || port_format_of_bitmap(format, (flags & 0x10) != 0) < 0)
		return 0;
	if (flags & 0x10)
	{
		port_level_header_linear((flags & 0x20) && (format == 10 || format == 11) ? 0x36 : (DWORD)port_format_of_bitmap(format, 1),
			port_level_power(width) && port_level_power(height), header, size);
		return 1;
	}
	/* the levels after the first: as many as the bitmap says, no more than
	   its sides have (the blocks' formats stop at a block) */
	most = 0;
	if (port_level_power(width) && port_level_power(height) && port_level_power(depth))
	{
		int blocks = format >= 14 && format <= 16;
		side = blocks ? (width > height ? width : height) / 4 : width > height ? width : height;
		most = port_level_log(side > depth ? side : depth);
	}
	levels = (short)port_level_word(b + 0x14);
	if (levels > most)
		levels = most;
	if (levels < 0)
		levels = 0;
	port_level_header((flags & 0x20) && (format == 10 || format == 11) ? 0x33 : (DWORD)port_format_of_bitmap(format, 0), type,
		levels + 1, header, size);
	return levels == 1 || levels == 2 ? 2 : 1;
}

/* A particle shows one bitmap of its set after the other, and a set may
   hold some of 5-6-5 or 1-5-5-5 beside others in blocks or words: the
   first of the set whose channels are out of other whole numbers than
   INDEX's, PORT_LEVEL_NONE where all are alike */
static int port_level_steps(unsigned char const *b)
{
	switch ((short)port_level_word(b + 0xc))
	{
	case 6: return 1;                    /* 5-6-5 */
	case 8: return 2;                    /* 1-5-5-5 */
	case 9: return 3;                    /* 4-4-4-4 */
	default: return 0;
	}
}

DWORD port_level_other(DWORD tag, DWORD index)
{
	DWORD data, i;
	unsigned char const *entry = port_level_tag(tag, &data), *b;
	struct port_level_table bitmaps;
	int steps;
	if (!entry || !(entry = port_level_at(data, 0x4c)))
		return PORT_LEVEL_NONE;
	bitmaps = port_level_table_of(entry + 0x44);
	if (!(b = port_level_entry_of(bitmaps, index, 0x74)))
		return PORT_LEVEL_NONE;
	steps = port_level_steps(b);
	for (i = 0; i < bitmaps.count && i < 256 && (b = port_level_entry_of(bitmaps, i, 0x74)); i++)
		if (port_level_steps(b) != steps)
			return i;
	return PORT_LEVEL_NONE;
}

/* a bitmap of the globals' (a handle at some place in them) */
int port_level_global(DWORD at, DWORD index, DWORD *header, DWORD *size)
{
	unsigned char const *globals = port_level_at((DWORD)(uintptr_t)port_level_globals + at, 4);
	return globals && port_level_bitmap(port_level_dword(globals), index, header, size) != 0;
}

/* the texture the game sets itself for a stage (texture_stage_set_engine_source's modes,
   and 11, the structure's own light map): 2 where it is one the game has
   drawn into */
int port_level_own(int mode, int way, DWORD *header, DWORD *size)
{
	unsigned char const *at;
	switch (mode)
	{
	case 1:
		return port_level_global(0xc, 0, header, size);
	case 9:
		return port_level_global(4, 0, header, size);
	case 14:
		return port_level_global(0x14, 0, header, size);
	case 15:
		return port_level_global(0x14, 1, header, size);
	case 10: case 12: case 27:
		/* what a light shines through: its own bitmap, which its object
		   has and no material: blocks with levels, as the ones met */
		port_level_header(0xc, 0, 6, header, size);
		return 1;
	case 11:
		at = port_level_at((DWORD)(uintptr_t)port_level_lightmap, 0x88);
		at = at ? port_level_at(port_level_dword(at + 0x84), 0x20) : NULL;
		if (at && port_level_bitmap(port_level_dword(at + 0x1c), 0, header, size))
			return 1;
		return port_level_global(0x64, 0, header, size);
	case 16:
		/* the interface's own pictures: linear words mostly */
		port_level_header_linear(way == PORT_LEVEL_PICTURE_WORDS || way == PORT_LEVEL_SMALL ? 0x1d : 0x12,
			way == PORT_LEVEL_SMALL, header, size);
		if (way == PORT_LEVEL_PICTURE_SWIZZLED)
			port_level_header(0x1a, 0, 1, header, size);
		return 1;
	case 26:
		port_level_header(0x1a, 0, 1, header, size);
		return 1;
	case 8:
		port_level_header_linear(0x12, 1, header, size);
		return 2;
	case 13:
		/* the light's depths, read through the shadow compare: a square one's,
		   or those of a target as large as the picture */
		port_level_header_linear(PORT_SHADOW_FORMAT, way != PORT_LEVEL_TARGET, header, size);
		return 1;
	case 4:
		return 0;
	default:
		/* (a few of its targets are swizzled, with sides that are powers of
		   two: the water's own picture) */
		if (way == PORT_LEVEL_TARGET)
			port_level_header(0x06, 0, 1, header, size);
		else
			port_level_header_linear(0x12, 0, header, size);
		return 2;
	}
}
