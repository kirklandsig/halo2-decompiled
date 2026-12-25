/* port/graphics/graphics_level.c: the shapes of pixel stage a level can draw with, worked out from
   the materials the game has loaded for it.

   The list a run leaves behind (graphics_shapes.c) helps with a level this computer has drawn
   before. A level never seen has its materials in memory all the same once the game has loaded it,
   and a material's passes say nearly everything a draw's shape is made of: its pixel program, its
   render states (the blend, the depth test, the alpha test, the colour mask), its stages' filters
   and address modes, and which of its bitmaps a stage reads. So before a level's first frame this
   file goes through every material the game has loaded, sets the device's states as the game would
   for each pass (and puts them back), and calls the drawing backend for each different one
   (vulkan/level_shapes.h, port_vk_level_pass), which makes the shape's key as at a draw.

   What is read is the player's own data, where the game has it in memory; nothing of it is kept,
   written or told on. How it lies there is read from the game's own code: shader_pass_apply (a pass
   set up), shader_pass_set (the states under every pass), shader_state_apply_render_states and
   shader_state_apply_samplers (a pass's render and stage states), shader_state_build_combiners (a
   program put together from parts), shader_state_load_bitmaps and shader_load_textures (the stages'
   textures), texture_cache_level_build_texture (a bitmap's texture header).

   What the materials do not say is taken as the game's drawing has it most often, with the other
   ways after it: the stencil and the stipple of the layer a pass is drawn in, the textures the game
   sets itself, and how many lights a program put together from parts is for. The passes come in the
   order of how likely a draw is: those wanted least last, for a backend that stops at some number.

   Every address is looked at before it is read: a table that does not lie in the game's memory ends
   the pass, not the game. */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_pixel.h"
#include "graphics_shapes.h"

/* The game's own pointers: its table of loaded tags, the level's
   structure, the level itself and the globals' bitmaps. Named by the
   game's symbols in their Microsoft form and defined here weakly, null, as
   port/runtime's gamepad script names the game's time (its comment says
   why a definition and not a weak reference): in the game's image the
   game's own definitions take their place, and in a program without the
   game there is no level. A game built with names of another form leaves
   them null, and its shapes are made at their draws. */
volatile port_game_address port_level_tags __asm__("?g_tag_instances@@3PAUs_tag_instance@@A") __attribute__((weak)) = 0;
volatile port_game_address port_level_lightmap __asm__("?g_level_baked_lighting@@3PAUs_lightmap_tag_view@@A") __attribute__((weak)) = 0;
volatile port_game_address port_level_structure __asm__("?g_loaded_level_section@@3PAUs_structure_bsp_tag@@A") __attribute__((weak)) = 0;
volatile port_game_address port_level_scenario __asm__("?g_scenario@@3PAUs_loaded_scenario@@A") __attribute__((weak)) = 0;
volatile port_game_address port_level_globals __asm__("?g_render_globals_definition@@3PAEA") __attribute__((weak)) = 0;

#define PORT_LEVEL_TAGS 32768            /* the most tags gone through */
#define PORT_LEVEL_ENTRIES 8192          /* the most different passes kept */
#define PORT_LEVEL_SLOTS 16384           /* the table they are found by */
#define PORT_LEVEL_NONE 0xffffffffu
#define PORT_LEVEL_FAR 4                 /* the steps from the likeliest way of drawing a pass that few draws are off it */
#define PORT_LEVEL_FARTHEST 8            /* and those that none seen was */

/* one different pass: what its shape is made of */
struct port_level_entry
{
	DWORD record, tables;                /* the implementation's record, and the pass's tables (addresses) */
	DWORD format[PORT_TEXTURE_STAGES], size[PORT_TEXTURE_STAGES];   /* the texture headers; 0 no texture */
	unsigned char parts[8];              /* a program from parts: which of each part's ways */
	unsigned char layer, surfaces;       /* the stages that read what the game has drawn, a bit each */
	unsigned char small;                 /* its textures of few levels taken with one (port_level_bitmap) */
	unsigned char rank;                  /* how far from the likeliest way (0) */
	unsigned char kind;                  /* the first of the pass's implementations that comes to it */
	unsigned char flat;                  /* its own states turn the depth test off */
	unsigned uses, order;                /* the passes that come to it, and the first one's place */
};

static struct port_level_entry *port_level_entries;
static unsigned short *port_level_slots;
static unsigned port_level_count;
static struct port_level_counts port_level_told;

/* ---- the game's memory ---- */

/* the bytes at an address of the game's, or NULL where they do not all lie
   in its memory. The game's pointers are cached addresses (0x80000000 and
   up); its block for a map's data ends where the device's own memory
   begins, and is there when the tag table lies in it (port/runtime makes
   it before the game loads a map). */
#define PORT_LEVEL_BLOCK 0x80061000u
static unsigned char const *port_level_at(DWORD address, DWORD bytes)
{
	DWORD from = 0x80000000u + PORT_VIDEO_PHYSICAL_START, end = 0x80000000u + PORT_VIDEO_PHYSICAL_END;
	DWORD tags = (DWORD)(uintptr_t)port_level_tags;
	if (tags >= PORT_LEVEL_BLOCK && tags < from)
		from = PORT_LEVEL_BLOCK;
	if (address < from || address >= end || bytes > end - address)
		return NULL;
	return (unsigned char const *)(uintptr_t)address;
}

static DWORD port_level_dword(unsigned char const *at)
{
	DWORD value;
	memcpy(&value, at, sizeof(value));
	return value;
}

static unsigned port_level_word(unsigned char const *at)
{
	return at[0] | (unsigned)at[1] << 8;
}

/* a table: how many, and where (the game keeps the two together) */
struct port_level_table
{
	DWORD count, at;
};

static struct port_level_table port_level_table_of(unsigned char const *at)
{
	struct port_level_table t;
	t.count = port_level_dword(at);
	t.at = port_level_dword(at + 4);
	return t;
}

/* a table's entry, or NULL past its end or outside the game's memory */
static unsigned char const *port_level_entry_of(struct port_level_table t, DWORD index, DWORD bytes)
{
	if (index >= t.count || t.count > 0x100000u)
		return NULL;
	return port_level_at(t.at + index * bytes, bytes);
}

/* a range in a table, packed in a word: the first in nine bits, how many
   in the seven above */
struct port_level_range
{
	DWORD first, count;
};

static struct port_level_range port_level_range_of(unsigned char const *at)
{
	struct port_level_range r;
	unsigned packed = port_level_word(at);
	r.first = packed & 0x1ff;
	r.count = packed >> 9;
	return r;
}

/* the tag table's entry of a handle: its group, its handle, its address
   and its size, 16 bytes; NULL for no tag */
static unsigned char const *port_level_tag(DWORD handle, DWORD *data)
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
static void port_level_header_linear(DWORD format, int powers, DWORD *header, DWORD *size)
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
static int port_level_bitmap(DWORD tag, DWORD index, DWORD *header, DWORD *size)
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

static DWORD port_level_other(DWORD tag, DWORD index)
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
static int port_level_global(DWORD at, DWORD index, DWORD *header, DWORD *size)
{
	unsigned char const *globals = port_level_at((DWORD)(uintptr_t)port_level_globals + at, 4);
	return globals && port_level_bitmap(port_level_dword(globals), index, header, size) != 0;
}

/* the ways a pass's textures may be. The functions that look at one way give back a bit for each other one there is */
enum
{
	PORT_LEVEL_LIKELIEST,
	PORT_LEVEL_PICTURE_WORDS,      /* an interface's own picture in words of four bits a channel, */
	PORT_LEVEL_PICTURE_SWIZZLED,   /* or swizzled */
	PORT_LEVEL_SMALL,              /* a bitmap of one level as yet; an interface's picture whose sides are powers of two */
	PORT_LEVEL_OTHER,              /* the bitmap's other picture (port_level_other) */
	PORT_LEVEL_TARGET,             /* one of the game's own targets, of the rarer kind: far from the likeliest */
	PORT_LEVEL_LETTER              /* the picture of the letters */
};
#define PORT_LEVEL_BIT(way) (1u << (way))

/* the texture the game sets itself for a stage (texture_stage_set_engine_source's modes,
   and 11, the structure's own light map): 2 where it is one the game has
   drawn into */
static int port_level_own(int mode, int way, DWORD *header, DWORD *size)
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

/* ---- the walk ---- */

static unsigned port_level_hash(struct port_level_entry const *e)
{
	uint32_t const hash = port_hash32(PORT_HASH32, e, offsetof(struct port_level_entry, rank));
	return hash ^ hash >> 15;
}

/* a pass kept, or counted at the one like it */
static void port_level_keep(struct port_level_entry const *e)
{
	size_t bytes = offsetof(struct port_level_entry, rank);
	unsigned slot = port_level_hash(e) % PORT_LEVEL_SLOTS;
	struct port_level_entry *had;
	while (port_level_slots[slot])
	{
		had = &port_level_entries[port_level_slots[slot] - 1];
		if (!memcmp(had, e, bytes))
		{
			had->uses++;
			if (e->rank < had->rank)
				had->rank = e->rank;
			if (e->kind < had->kind)
				had->kind = e->kind;
			return;
		}
		slot = (slot + 1) % PORT_LEVEL_SLOTS;
	}
	if (port_level_count == PORT_LEVEL_ENTRIES)
	{
		port_level_told.over++;
		return;
	}
	had = &port_level_entries[port_level_count++];
	*had = *e;
	had->uses = 1;
	had->order = port_level_count;
	port_level_slots[slot] = (unsigned short)port_level_count;
}

/* an implementation of a pass, as a material gives it */
struct port_level_use
{
	struct port_level_table bitmaps, layout;   /* the material's own bitmaps; which of them goes to which of the pass's */
	struct port_level_range places;            /* places, in this range of the layout */
	DWORD tables, record;                      /* the pass's tables, and the implementation's record */
	int kind, layer;                           /* which of the pass's implementations it is; the layer drawn in */
	unsigned const *kinds;                     /* the material's two kinds of light */
};

/* whether the record sets the depth test off (1) or not; -1 where its tables do not hold */
static int port_level_flat(unsigned char const *t, unsigned char const *record)
{
	struct port_level_range const range = port_level_range_of(record + 2);
	int flat = 0;
	DWORD i;
	for (i = 0; i < range.count; i++)
	{
		unsigned char const *b = port_level_entry_of(port_level_table_of(t + 0x10), range.first + i, 5);
		if (!b)
			return -1;
		if (b[0] == D3DRS_ZENABLE)
			flat = !port_level_dword(b + 1);
	}
	return flat;
}

/* a stage's texture from a place of the pass: the material's bitmap, or the globals' where it names none */
static unsigned port_level_stage_place(struct port_level_use const *use, unsigned char name, DWORD stage, int way,
	struct port_level_entry *e)
{
	unsigned more = 0;
	DWORD k;
	for (k = 0; k < use->places.count; k++)
	{
		unsigned char const *place = port_level_entry_of(use->layout, use->places.first + k, 4), *bitmap;
		DWORD other;
		int found;
		if (!place || place[0] != name)
			continue;
		bitmap = port_level_entry_of(use->bitmaps, place[3], 12);
		found = bitmap ? port_level_bitmap(port_level_dword(bitmap), port_level_dword(bitmap + 4), &e->format[stage],
			&e->size[stage]) : 0;
		if (!found)
		{
			port_level_global(0x64, 0, &e->format[stage], &e->size[stage]);
			continue;
		}
		if (found == 2 && way == PORT_LEVEL_SMALL)
		{
			e->format[stage] = (e->format[stage] & ~0xf0000u) | 0x10000u;
			e->small = 1;
		}
		else if (found == 2)
			more |= PORT_LEVEL_BIT(PORT_LEVEL_SMALL);
		other = port_level_other(port_level_dword(bitmap), port_level_dword(bitmap + 4));
		if (other != PORT_LEVEL_NONE && way == PORT_LEVEL_OTHER)
			port_level_bitmap(port_level_dword(bitmap), other, &e->format[stage], &e->size[stage]);
		else if (other != PORT_LEVEL_NONE)
			more |= PORT_LEVEL_BIT(PORT_LEVEL_OTHER);
	}
	return more;
}

/* the textures of the record's stages: the other ways they may be; -1 where its tables do not hold */
static int port_level_stages(struct port_level_use const *use, unsigned char const *t, unsigned char const *record, int way,
	struct port_level_entry *e)
{
	struct port_level_range const range = port_level_range_of(record);
	unsigned more = 0;
	DWORD i;
	for (i = 0; i < range.count; i++)
	{
		unsigned char const *b = port_level_entry_of(port_level_table_of(t + 8), range.first + i, 4);
		DWORD stage;
		if (!b)
			return -1;
		stage = b[2];
		if (stage >= PORT_TEXTURE_STAGES)
			continue;
		if (b[0] != 0xff)
			more |= port_level_stage_place(use, b[0], stage, way, e);
		else if (b[1])
		{
			if (port_level_own((signed char)b[1], way, &e->format[stage], &e->size[stage]) == 2)
			{
				e->surfaces |= (unsigned char)(1u << stage);
				more |= PORT_LEVEL_BIT(PORT_LEVEL_TARGET);
			}
			if (b[1] == 16)
				more |= PORT_LEVEL_BIT(PORT_LEVEL_PICTURE_WORDS) | PORT_LEVEL_BIT(PORT_LEVEL_PICTURE_SWIZZLED) |
					PORT_LEVEL_BIT(PORT_LEVEL_SMALL);
			if (b[1] == 13)
				more |= PORT_LEVEL_BIT(PORT_LEVEL_TARGET);
		}
	}
	return (int)more;
}

/* the pass kept once for each way of its program's parts: each part has several, the material names two of them, and the
   rest are the lights' and the objects' (shader_external_index_get), of which every way is taken, the likeliest first */
static void port_level_keep_parts(struct port_level_use const *use, unsigned char const *t, unsigned char const *record,
	int rank, struct port_level_entry *e)
{
	struct port_level_range const range = port_level_range_of(record + 0xf6);
	DWORD const parts = range.count < 8 ? range.count : 8;
	DWORD ways[8], choice[8], i, k;            /* a part nobody names has its number of ways, else 0 and the way named */
	for (i = 0; i < parts; i++)
	{
		unsigned char const *b = port_level_entry_of(port_level_table_of(t + 0x20), range.first + i, 4);
		struct port_level_range blocks;
		unsigned source;
		if (!b)
			return;
		source = port_level_word(b);
		blocks = port_level_range_of(b + 2);
		ways[i] = choice[i] = 0;
		if (source == 0xffff || !blocks.count)
			continue;
		if (source != 4 && source != 5)
		{
			ways[i] = blocks.count;
			continue;
		}
		choice[i] = use->kinds[source - 4];
		if (choice[i] >= blocks.count)
			return;
	}
	for (k = 0; k < 64; k++)
	{
		DWORD left = k;
		int far_from = 0;
		for (i = 0; i < parts; i++)
		{
			e->parts[i] = (unsigned char)(ways[i] ? left % ways[i] : choice[i]);
			if (ways[i])
			{
				far_from += left % ways[i] != 0;
				left /= ways[i];
			}
		}
		if (left)
			break;
		e->rank = (unsigned char)(rank + 2 * far_from);
		port_level_keep(e);
	}
}

/* an implementation of a pass kept, with its textures as WAY says, and in every other way they may be; RANK: how far
   from the likeliest */
static void port_level_implementation(struct port_level_use const *use, int rank, int way)
{
	unsigned char const *t = port_level_at(use->tables, 0x38), *record = port_level_at(use->record, 0x132);
	struct port_level_entry e;
	int more, flat, other;
	if (!t || !record)
		return;
	memset(&e, 0, sizeof(e));
	e.record = use->record;
	e.tables = use->tables;
	e.layer = (unsigned char)use->layer;
	e.rank = (unsigned char)rank;
	e.kind = (unsigned char)(use->kind < 255 ? use->kind : 255);
	flat = port_level_flat(t, record);
	more = flat < 0 ? -1 : port_level_stages(use, t, record, way, &e);
	if (more < 0)
		return;
	e.flat = (unsigned char)flat;
	/* a letter is drawn with a material whose one bitmap is the game's own
	   picture of the letters it has made so far: linear words of four bits a
	   channel, its sides powers of two */
	if (e.flat && e.format[0] && !e.format[1] && !e.format[2] && !e.format[3] && !e.surfaces)
	{
		if (way == PORT_LEVEL_LETTER)
			port_level_header_linear(0x1d, 1, &e.format[0], &e.size[0]);
		else
			more |= PORT_LEVEL_BIT(PORT_LEVEL_LETTER);
	}
	for (other = PORT_LEVEL_LIKELIEST + 1; other <= PORT_LEVEL_LETTER && way == PORT_LEVEL_LIKELIEST; other++)
		if (more & PORT_LEVEL_BIT(other))
			port_level_implementation(use, rank + (other != PORT_LEVEL_TARGET ? 1 : PORT_LEVEL_FAR), other);
	/* the program: whole in the record, or put together from parts */
	if (record[0xf7] & 0xfe)
		port_level_keep_parts(use, t, record, rank, &e);
	else
		port_level_keep(&e);
}

/* a material: its parameters' template has levels of detail, each with a
   pass or more for every layer the game draws in, each pass with an
   implementation or more */
static void port_level_material(DWORD parameters, unsigned const kinds[2])
{
	unsigned char const *p = port_level_at(parameters, 0x40), *t, *at;
	struct port_level_use use;
	DWORD data, lod, layer, pass, i;
	if (!p || !port_level_tag(port_level_dword(p), &data) || !(at = port_level_at(data, 0x60)) ||
		!(t = port_level_at(port_level_dword(at + 0x5c), 0x28)))
		return;
	port_level_told.materials++;
	use.bitmaps = port_level_table_of(p + 4);
	use.layout = port_level_table_of(t + 0x20);
	use.kinds = kinds;
	for (lod = 0; lod < port_level_dword(t) && lod < 16; lod++)
	{
		struct port_level_range layers;
		if (!(at = port_level_entry_of(port_level_table_of(t), lod, 10)))
			return;
		layers = port_level_range_of(at);
		for (layer = 0; layer < layers.count; layer++)
		{
			struct port_level_range passes;
			if (!(at = port_level_entry_of(port_level_table_of(t + 8), layers.first + layer, 2)))
				return;
			passes = port_level_range_of(at);
			for (pass = 0; pass < passes.count; pass++)
			{
				struct port_level_range layouts;
				struct port_level_table records;
				if (!(at = port_level_entry_of(port_level_table_of(t + 0x10), passes.first + pass, 10)))
					return;
				layouts = port_level_range_of(at + 8);
				if (!port_level_tag(port_level_dword(at + 4), &data) || !(at = port_level_at(data, 0x24)))
					continue;
				use.layer = (int)layer;
				use.tables = port_level_dword(at + 0x20);
				if (!(at = port_level_at(use.tables, 0x38)))
					continue;
				records = port_level_table_of(at);
				for (i = 0; i < layouts.count && i < records.count; i++)
				{
					at = port_level_entry_of(port_level_table_of(t + 0x18), layouts.first + i, 6);
					if (!at || !port_level_at(records.at + i * 0x132, 0x132))
						break;
					port_level_told.passes++;
					use.places = port_level_range_of(at);
					use.record = records.at + i * 0x132;
					use.kind = (int)i;
					port_level_implementation(&use, lod != 0, PORT_LEVEL_LIKELIEST);
				}
			}
		}
	}
}

/* ---- the states of a pass ---- */

/* a program put together from its parts, as shader_state_build_combiners does it, over
   the record's own */
static int port_level_program(unsigned char const *t, unsigned char const *record, unsigned char const parts[8],
	D3DPIXELSHADERDEF *program)
{
	struct port_level_range range = port_level_range_of(record + 0xf6);
	DWORD output = 0, i, j;
	int final = 0;
	memset(program, 0, sizeof(*program));
	program->PSTextureModes = port_level_dword(record + 0xde);
	program->PSDotMapping = port_level_dword(record + 0xe2);
	program->PSInputTexture = port_level_dword(record + 0xe6);
	for (i = 0; i < range.count && i < 8; i++)
	{
		unsigned char const *b = port_level_entry_of(port_level_table_of(t + 0x20), range.first + i, 4), *block;
		struct port_level_range steps;
		if (!b)
			return 0;
		block = port_level_entry_of(port_level_table_of(t + 0x28), port_level_range_of(b + 2).first + parts[i], 6);
		if (!block)
			return 0;
		steps = port_level_range_of(block + 4);
		for (j = 0; j < steps.count; j++)
		{
			unsigned char const *v = port_level_entry_of(port_level_table_of(t + 0x30), steps.first + j, 32);
			if (!v)
				return 0;
			if ((block[2] & 1) && j + 1 == steps.count)
			{
				program->PSFinalCombinerInputsABCD = port_level_dword(v);
				program->PSFinalCombinerInputsEFG = port_level_dword(v + 8);
				program->PSFinalCombinerConstant0 = port_level_dword(v + 16);
				program->PSFinalCombinerConstant1 = port_level_dword(v + 20);
				final = 1;
				break;
			}
			if (output >= 8)
				return 0;
			program->PSRGBInputs[output] = port_level_dword(v);
			program->PSRGBOutputs[output] = port_level_dword(v + 4);
			program->PSAlphaInputs[output] = port_level_dword(v + 8);
			program->PSAlphaOutputs[output] = port_level_dword(v + 12);
			output++;
		}
	}
	if (!final)
	{
		program->PSFinalCombinerInputsABCD = 0xc;
		program->PSFinalCombinerInputsEFG = 0x2000;
	}
	program->PSCombinerCount = (output ? output : 1) | 0x11100;
	return 1;
}

/* the device's states as the game's pass would set them, over those under
   every pass (shader_pass_set): 0 where the pass's tables do not hold */
static int port_level_states(struct port_level_entry const *e, struct D3DBaseTexture *headers)
{
	unsigned char const *t = port_level_at(e->tables, 0x38), *record = port_level_at(e->record, 0x132), *b;
	struct port_level_range range;
	DWORD i, stage;
	if (!t || !record)
		return 0;
	D3D__RenderState[D3DRS_ZENABLE] = 2;
	D3D__RenderState[D3DRS_ZFUNC] = 0x203;
	D3D__RenderState[D3DRS_ZWRITEENABLE] = 1;
	D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHABLENDENABLE] = 0;
	D3D__RenderState[D3DRS_BLENDOP] = 0x8006;
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = 0x01010101u;
	D3D__RenderState[D3DRS_FOGENABLE] = 1;
	D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = 0;
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	/* the light's depths are compared so (shadow_map_states_end's map) */
	D3D__RenderState[D3DRS_SHADOWFUNC] = 0x204;
	range = port_level_range_of(record + 2);
	for (i = 0; i < range.count; i++)
	{
		if (!(b = port_level_entry_of(port_level_table_of(t + 0x10), range.first + i, 5)))
			return 0;
		D3D__RenderState[b[0] % PORT_RENDER_STATE_COUNT] = port_level_dword(b + 1);
	}
	range = port_level_range_of(record + 4);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD *s = D3D__TextureState[stage];
		s[D3DTSS_ALPHAKILL] = 0;
		if (stage < range.count)
		{
			if (!(b = port_level_entry_of(port_level_table_of(t + 0x18), range.first + stage, 0x18)))
				return 0;
			s[D3DTSS_ADDRESSU] = b[4];
			s[D3DTSS_ADDRESSV] = b[5];
			s[D3DTSS_ADDRESSW] = b[6];
			s[D3DTSS_MAGFILTER] = b[1] & 15;
			s[D3DTSS_MINFILTER] = b[0] >> 4;
			s[D3DTSS_MIPFILTER] = b[1] >> 4;
			s[D3DTSS_MIPMAPLODBIAS] = port_level_dword(b + 0x14);
			s[D3DTSS_MAXMIPLEVEL] = b[3] >> 4;
			s[D3DTSS_MAXANISOTROPY] = b[3] & 15;
			s[D3DTSS_COLORSIGN] = port_level_dword(b + 0x10);
			s[D3DTSS_ALPHAKILL] = b[2] & 15;
			s[D3DTSS_BORDERCOLOR] = port_level_dword(b + 8);
		}
		memset(&headers[stage], 0, sizeof(headers[stage]));
		port_graphics.textures[stage] = NULL;
		if (e->format[stage])
		{
			struct D3DPixelContainer *header = (struct D3DPixelContainer *)&headers[stage];
			header->Common = 0x40001;
			header->Data = 0x61000u;     /* (a place that is there: nothing of it is read) */
			header->Format = e->format[stage];
			header->Size = e->size[stage];
			port_graphics.textures[stage] = &headers[stage];
		}
	}
	if (!(record[0xf7] & 0xfe))
		memcpy(&port_graphics.pixel_shader_program, record + 6, sizeof(port_graphics.pixel_shader_program));
	else if (!port_level_program(t, record, e->parts, &port_graphics.pixel_shader_program))
		return 0;
	port_graphics.has_pixel_shader_program = 1;
	return 1;
}

/* what a layer's draws have beside their passes' states: the stencil on
   (every pixel marked, render_state_set_stencil_mode's modes 1 and 2), the stipple, and a
   target that has no depth buffer */
struct port_level_way
{
	unsigned char stencil, stipple, flat, rank;
};

static int port_level_ways(int layer, struct port_level_way out[4])
{
	static struct port_level_way const solid[3] = {{1, 0, 0, 0}, {0, 0, 0, 1}, {1, 1, 0, 2}};
	static struct port_level_way const clear[4] = {{0, 0, 0, 0}, {1, 0, 0, 1}, {0, 0, 1, 2}, {0, 1, 0, PORT_LEVEL_FAR}};
	static struct port_level_way const casters[2] = {{0, 0, 0, 0}, {0, 0, 1, 2}};
	if (layer == 1 || layer == 3)
	{
		memcpy(out, solid, sizeof(solid));
		return 3;
	}
	if (layer == 10)
	{
		memcpy(out, casters, sizeof(casters));
		return 2;
	}
	/* (an object that fades in or out takes its stipple to every layer it is
	   drawn in, though few are ever seen so) */
	memcpy(out, clear, sizeof(clear));
	if (layer == 15)
		return 4;
	out[1] = clear[3];
	return 2;
}

/* Which passes a draw is likely for. Of all a level's shapes only one
   in ten or so is ever drawn, and where the host device is the processor
   the likeliest 120 are all that is made (graphics_vulkan.c). So for each
   kind of pass this is how many of a hundred were drawn, counted over runs
   on four maps. What tells most is the layer and what the layer's drawing
   adds to a pass; then, for the layer that is drawn with the light map
   (3), which of the pass's implementations it is (the first is the level's
   own ground and walls, the third the objects'; the second and the fourth
   are drawn seldom), whether the pass turns the depth test off itself
   (then the first layer never marks the stencil), and whether it is a
   lesser level of detail's, a bitmap's second way or a part nobody names
   (the entry's rank). How many materials share a pass says next to
   nothing: only the order among passes as likely as each other. */
static unsigned port_level_chance(struct port_level_entry const *e, struct port_level_way const *way)
{
	int usual = !way->stencil && !way->stipple && !way->flat, second = e->rank != 0;
	switch (e->layer)
	{
	case 1:
		if (way->stipple)
			return 0;
		if (way->stencil)
			return e->flat ? 0 : second ? 10 : 31;
		return second ? 10 : e->flat ? 24 : 19;
	case 3:
		if (!way->stencil)
			return second ? 1 : 5;
		if (way->stipple)
			return second ? 3 : 4;
		if (second)
			return e->kind == 2 ? 16 : 6;
		return e->kind == 0 ? 41 : e->kind == 2 ? 28 : 10;
	case 15:
		return way->flat ? 1 : way->stencil ? 9 : second ? 5 : 20;
	case 2: case 7: case 8:
		return second ? 10 : 35;
	case 10:
		return way->flat ? 30 : 12;
	case 11: case 16: case 17:
		return second ? 5 : 13;
	case 12:
		return second ? 1 : 3;
	default:
		/* (never drawn in those runs, but few enough to say little) */
		return usual && !second ? 4 : 2;
	}
}

/* ---- the trails ---- */

/* What leaves a trail behind it, a rocket, a grenade, a spark of an
   explosion, has a definition of the trail among the level's tags. The
   game draws it with a program of its own code and the definition's blend,
   filter and bitmap (contrail_set_shader), so no material tells of it */
#define PORT_LEVEL_TRAIL 0x636f6e74u     /* the tags' group */
#define PORT_LEVEL_TRAILS 64             /* the most different ones kept */
struct port_level_trail
{
	DWORD format, size;                  /* the texture's header */
	unsigned char blend, twice, clamped, nearest;   /* clamped: a bit for u and one for v */
};
static struct port_level_trail port_level_trails[PORT_LEVEL_TRAILS];
static int port_level_trail_count;

static void port_level_trail_keep(DWORD data)
{
	unsigned char const *t = port_level_at(data, 0xf0);
	struct port_level_trail one;
	int other;
	if (!t || port_level_word(t + 0x60) != 1 || port_level_word(t + 0x66) > 9)
		return;
	memset(&one, 0, sizeof(one));
	one.blend = (unsigned char)port_level_word(t + 0x66);
	one.twice = (t[0x64] & 2) != 0;
	one.clamped = t[0x6a] >> 1 & 3;
	one.nearest = t[0x6a] & 1;
	for (other = 0; other < 2; other++)
	{
		DWORD const tag = port_level_dword(t + 0x34), index = other ? port_level_other(tag, 0) : 0;
		int i;
		if (index == PORT_LEVEL_NONE || !port_level_bitmap(tag, index, &one.format, &one.size))
			continue;
		for (i = 0; i < port_level_trail_count && memcmp(&port_level_trails[i], &one, sizeof(one)); i++)
		{
		}
		if (i == port_level_trail_count && i < PORT_LEVEL_TRAILS)
			port_level_trails[port_level_trail_count++] = one;
	}
}

/* the device's states as contrail_set_shader sets them */
static void port_level_trail_states(struct port_level_trail const *one, struct D3DBaseTexture *headers)
{
	/* render_state_set_blend_mode's first ten */
	static DWORD const blends[10][3] = {{0x302, 0x303, 0x8006}, {0x306, 0, 0x8006}, {0x306, 0x300, 0x8006}, {1, 1, 0x8006},
		{1, 1, 0x800b}, {1, 1, 0x8007}, {1, 1, 0x8008}, {1, 0x303, 0x8006}, {0x8001, 0x8002, 0x8006}, {0x8002, 0x8001, 0x8006}};
	D3DPIXELSHADERDEF *p = &port_graphics.pixel_shader_program;
	struct D3DPixelContainer *header = (struct D3DPixelContainer *)&headers[0];
	int n = one->twice ? 3 : 1, i;
	DWORD *s = D3D__TextureState[0];
	D3D__RenderState[D3DRS_ZENABLE] = 2;
	D3D__RenderState[D3DRS_ZFUNC] = 0x203;
	D3D__RenderState[D3DRS_ZWRITEENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHABLENDENABLE] = 1;
	D3D__RenderState[D3DRS_SRCBLEND] = blends[one->blend][0];
	D3D__RenderState[D3DRS_DESTBLEND] = blends[one->blend][1];
	D3D__RenderState[D3DRS_BLENDOP] = blends[one->blend][2];
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = 0x10101u;
	D3D__RenderState[D3DRS_FOGENABLE] = 0;
	D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = 0;
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	memset(p, 0, sizeof(*p));
	p->PSTextureModes = 1;
	p->PSAlphaInputs[0] = 0x18202015;
	p->PSAlphaOutputs[0] = 0xc4;
	p->PSRGBInputs[0] = one->twice ? 0x08080000 : 0x08050000;
	p->PSRGBOutputs[0] = 0xc0;
	if (one->twice)
	{
		p->PSRGBInputs[1] = 0x0c0c0000;
		p->PSRGBOutputs[1] = 0xc0;
		p->PSRGBInputs[2] = 0x250c0508;
		p->PSRGBOutputs[2] = 0xc00;
	}
	switch (one->blend)
	{
	case 0: case 7:
		p->PSAlphaInputs[n] = 0x1c140000;
		p->PSAlphaOutputs[n] = 0xc00;
		if (!one->blend)
			break;
		/* fall through */
	case 3: case 4: case 6:
		p->PSRGBInputs[n] = 0x0c140000;
		p->PSRGBOutputs[n] = 0xc00;
		break;
	case 1: case 5:
		p->PSRGBInputs[n] = 0x0c142034;
		p->PSRGBOutputs[n] = 0xc00;
		break;
	case 2:
		p->PSRGBInputs[n] = 0x0c14a034;
		p->PSRGBOutputs[n] = 0xc00;
		break;
	default:
		break;
	}
	p->PSCombinerCount = (DWORD)n + 1;
	p->PSFinalCombinerInputsABCD = 0xc;
	p->PSFinalCombinerInputsEFG = 0x1c00;
	port_graphics.has_pixel_shader_program = 1;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		memset(&headers[i], 0, sizeof(headers[i]));
		port_graphics.textures[i] = NULL;
		D3D__TextureState[i][D3DTSS_ALPHAKILL] = 0;
	}
	header->Common = 0x40001;
	header->Data = 0x61000u;             /* (a place that is there: nothing of it is read) */
	header->Format = one->format;
	header->Size = one->size;
	port_graphics.textures[0] = &headers[0];
	s[D3DTSS_ADDRESSU] = one->clamped & 1 ? 3 : 1;
	s[D3DTSS_ADDRESSV] = one->clamped & 2 ? 3 : 1;
	s[D3DTSS_MAGFILTER] = s[D3DTSS_MINFILTER] = s[D3DTSS_MIPFILTER] = one->nearest ? 1 : 2;
	s[D3DTSS_MIPMAPLODBIAS] = 0;
	s[D3DTSS_MAXMIPLEVEL] = 0;
	s[D3DTSS_MAXANISOTROPY] = 0;
	s[D3DTSS_COLORSIGN] = 0;
}

struct port_level_turn
{
	unsigned entry;
	unsigned chance;
	unsigned uses, order;
	struct port_level_way way;
};

static int port_level_turns(void const *a, void const *b)
{
	struct port_level_turn const *x = a, *y = b;
	/* (what is far from the likeliest way comes after all the rest,
	   whatever its layer: a backend that stops at some number has none) */
	if ((x->way.rank >= PORT_LEVEL_FAR) != (y->way.rank >= PORT_LEVEL_FAR))
		return x->way.rank < y->way.rank ? -1 : 1;
	if (x->chance != y->chance)
		return x->chance > y->chance ? -1 : 1;
	if (x->way.rank != y->way.rank)
		return x->way.rank < y->way.rank ? -1 : 1;
	if (x->uses != y->uses)
		return x->uses > y->uses ? -1 : 1;
	return x->order < y->order ? -1 : x->order > y->order;
}

/* ---- the calls ---- */

void port_level_save(struct port_level_saved *saved)
{
	memcpy(saved->render, D3D__RenderState, sizeof(saved->render));
	memcpy(saved->stages, D3D__TextureState, sizeof(saved->stages));
	memcpy(saved->textures, port_graphics.textures, sizeof(saved->textures));
	saved->program = port_graphics.pixel_shader_program;
	saved->has_program = port_graphics.has_pixel_shader_program;
}

void port_level_restore(struct port_level_saved const *saved)
{
	memcpy(D3D__RenderState, saved->render, sizeof(saved->render));
	memcpy(D3D__TextureState, saved->stages, sizeof(saved->stages));
	memcpy(port_graphics.textures, saved->textures, sizeof(saved->textures));
	port_graphics.pixel_shader_program = saved->program;
	port_graphics.has_pixel_shader_program = saved->has_program;
}

/* (for own_test.cpp) the program and the textures the device has now */
void port_level_state_of(D3DPIXELSHADERDEF *program, struct D3DBaseTexture *textures[PORT_TEXTURE_STAGES])
{
	*program = port_graphics.pixel_shader_program;
	memcpy(textures, port_graphics.textures, sizeof(port_graphics.textures));
}

/* The level's kind is the word at 0x10 of the level itself: 0 the
   campaign's, 2 the menus' (the game's own reads: src/loading.cpp's
   scenario->type, src/online_y_menu_lists.cpp) */
int port_level_menus(void)
{
	unsigned char const *kind = port_level_at((DWORD)(uintptr_t)port_level_scenario + 0x10, 2);
	return kind && port_level_word(kind) == 2;
}

int port_level_arrived(void)
{
	static port_game_address had[3];
	port_game_address now[3];
	now[0] = port_level_tags;
	now[1] = port_level_structure;
	now[2] = port_level_scenario;
	/* (between two levels the game has none of the three) */
	if (!now[0] || !now[1] || !now[2])
	{
		had[0] = 0;
		return 0;
	}
	if (had[0] == now[0] && had[1] == now[1] && had[2] == now[2])
		return 1;
	memcpy(had, now, sizeof(had));
	return 2;
}

/* the level's tags gone through: its materials' passes kept, and its trails */
static void port_level_walk(void)
{
	unsigned i;
	for (i = 0; i < PORT_LEVEL_TAGS; i++)
	{
		unsigned char const *entry = port_level_at((DWORD)(uintptr_t)port_level_tags + i * 16, 16), *at;
		DWORD group, handle, data;
		unsigned kinds[2] = {0, 0};
		if (!entry)
			break;
		group = port_level_dword(entry);
		handle = port_level_dword(entry + 4);
		data = port_level_dword(entry + 8);
		if (handle == PORT_LEVEL_NONE)
			continue;
		if ((handle & 0xffff) != i)
			break;                       /* (past the table's end) */
		if (group == 0x73686164u && (at = port_level_at(data, 0x4c)))
		{
			/* a material, and its two kinds of light (shader_pass_set) */
			kinds[0] = port_level_word(at + 0x3e);
			kinds[1] = port_level_word(at + 0x40);
			port_level_material(port_level_dword(at + 0x24), kinds);
		}
		else if (group == 0x70727433u)
			port_level_material(data + 0x10, kinds);   /* a particle's own material */
		else if (group == PORT_LEVEL_TRAIL)
			port_level_trail_keep(data);
	}
}

/* the passes kept, each in every way its layer is drawn, the likeliest first: how many, in room for four a pass */
static unsigned port_level_turns_of(struct port_level_turn *turns)
{
	unsigned count = 0, i, k;
	for (i = 0; i < port_level_count; i++)
	{
		struct port_level_entry const *e = &port_level_entries[i];
		struct port_level_way ways[4];
		unsigned const some = (unsigned)port_level_ways(e->layer, ways);
		for (k = 0; k < some; k++)
		{
			struct port_level_turn *turn = &turns[count];
			turn->entry = i;
			turn->uses = e->uses;
			turn->order = e->order;
			turn->way = ways[k];
			turn->chance = port_level_chance(e, &ways[k]);
			turn->way.rank = (unsigned char)(ways[k].rank + e->rank);
			/* (further from the likeliest way than any draw seen) */
			count += turn->way.rank < PORT_LEVEL_FARTHEST;
		}
	}
	qsort(turns, count, sizeof(*turns), port_level_turns);
	return count;
}

/* the states of a pass drawn that way, over those port_level_states set */
static void port_level_way_states(int layer, struct port_level_way const *way)
{
	if (layer == 10)
	{
		/* the light passes' casters: the depth test on z with the
		   depth offset, no colour (shadow_map_states_begin) */
		D3D__RenderState[D3DRS_ZENABLE] = 1;
		D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = 1;
	}
	if (way->flat)
	{
		D3D__RenderState[D3DRS_ZENABLE] = 0;
		D3D__RenderState[D3DRS_ZWRITEENABLE] = 0;
	}
	if (way->stencil)
	{
		D3D__RenderState[D3DRS_STENCILENABLE] = 1;
		D3D__RenderState[D3DRS_STENCILFAIL] = D3DSTENCILOP_KEEP;
		D3D__RenderState[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
		D3D__RenderState[D3DRS_STENCILPASS] = D3DSTENCILOP_REPLACE;
		D3D__RenderState[D3DRS_STENCILFUNC] = 0x207;
		D3D__RenderState[D3DRS_STENCILMASK] = 255;
		D3D__RenderState[D3DRS_STENCILWRITEMASK] = 255;
	}
}

/* each trail and each turn told to PASS, with the device's states set as the game's would be, until it wants no more.
   The trails first: they are few, and every fight has some */
static void port_level_tell(struct port_level_turn const *turns, unsigned count,
	int (*pass)(struct port_level_pass const *, void *), void *context)
{
	static struct D3DBaseTexture headers[PORT_TEXTURE_STAGES];
	struct port_level_pass told;
	unsigned i;
	for (i = 0; i < (unsigned)port_level_trail_count; i++)
	{
		port_level_trail_states(&port_level_trails[i], headers);
		memset(&told, 0, sizeof(told));
		told.layer = PORT_LEVEL_OWN;
		told.uses = 1;
		told.chance = 35;
		port_level_told.told++;
		if (!pass(&told, context))
			return;
	}
	for (i = 0; i < count; i++)
	{
		struct port_level_entry const *e = &port_level_entries[turns[i].entry];
		if (!port_level_states(e, headers))
			continue;
		port_level_way_states(e->layer, &turns[i].way);
		memset(&told, 0, sizeof(told));
		told.layer = e->layer;
		told.uses = e->uses;
		told.rank = turns[i].way.rank;
		told.chance = turns[i].chance;
		told.surfaces = e->surfaces;
		told.stipple = turns[i].way.stipple;
		port_level_told.told++;
		if (!pass(&told, context))
			return;
	}
}

int port_level_passes(int (*pass)(struct port_level_pass const *, void *), void *context)
{
	struct port_level_saved *saved = malloc(sizeof(*saved));
	struct port_level_turn *turns = NULL;
	unsigned count = 0;
	memset(&port_level_told, 0, sizeof(port_level_told));
	port_level_entries = calloc(PORT_LEVEL_ENTRIES, sizeof(*port_level_entries));
	port_level_slots = calloc(PORT_LEVEL_SLOTS, sizeof(*port_level_slots));
	port_level_count = 0;
	port_level_trail_count = 0;
	if (saved && port_level_entries && port_level_slots)
	{
		port_level_walk();
		turns = malloc((size_t)(port_level_count ? port_level_count : 1) * 4 * sizeof(*turns));
	}
	if (turns)
	{
		count = port_level_turns_of(turns);
		port_level_save(saved);
		port_level_tell(turns, count, pass, context);
		port_level_restore(saved);
	}
	port_level_told.different = port_level_count;
	free(turns);
	free(saved);
	free(port_level_entries);
	free(port_level_slots);
	port_level_entries = NULL;
	port_level_slots = NULL;
	return (int)count;
}

void port_level_counts_of(struct port_level_counts *out)
{
	*out = port_level_told;
}
