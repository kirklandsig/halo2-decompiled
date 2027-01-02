/* port/graphics/graphics_level.c: finds the pixel shader shapes a level can use
   from the materials and trails the game has loaded.

   Start with port_level_passes. port_level_walk collects distinct passes
   and trails. port_level_turns_of ranks the combinations of passes and
   layer states. port_level_tell calls the backend for the combinations it
   can set up. port_level_passes restores the original state.

   The list a run leaves behind (graphics_shapes.c) helps with a level this computer has drawn
   before. A level never seen has its materials in memory all the same once the game has loaded it,
   and a material's passes say nearly everything a draw's shape is made of: its pixel program, its
   render states (the blend, the depth test, the alpha test, the color mask), its stages' filters
   and address modes, and which of its bitmaps a stage reads. When Vulkan prepares a level at a clear,
   this file goes through the materials it finds in shader and particle tags, sets representative
   device states for each pass (and puts them back), and calls the drawing backend for the turns it
   can set up. port_vk_level_pass in vulkan/level_shapes.h can then record the shape's key.

   What is read is the player's own data, where the game has it in memory. The backend keeps shape
   keys that include pixel program words and can save them for later runs.
   How it lies there is read from the game's own code: shader_pass_apply (a pass
   set up), shader_pass_set (defaults when dirty), shader_state_apply_render_states and
   shader_state_apply_samplers (a pass's render and stage states), shader_state_build_combiners (a
   program put together from parts), shader_state_load_bitmaps and shader_load_textures (the stages'
   textures), texture_cache_level_build_texture (a bitmap's texture header).

   What the materials do not say is taken as the game's drawing has it most often, with the other
   ways after it: the stencil and the stipple of the layer a pass is drawn in, the textures the game
   sets itself, and the light settings that select blocks in a program built from parts. Within each
   of two rank groups the passes come in order of estimated chance of a draw.

   The game's tables are read through graphics_level_tables.c, which looks at every address first: a
   table outside the game's memory can cost a pass or a texture. The trails of shots and
   sparks, which no material tells of, are graphics_level_trails.c's. */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_level_internal.h"
#include "graphics_plan.h"
#include "graphics_shapes.h"

/* the game's own pointers (graphics_level_internal.h), and its names for them */
volatile port_game_address port_level_tags __attribute__((weak)) = 0;       /* g_tag_instances */
volatile port_game_address port_level_lightmap __attribute__((weak)) = 0;   /* g_level_baked_lighting */
volatile port_game_address port_level_structure __attribute__((weak)) = 0;  /* g_loaded_level_section */
volatile port_game_address port_level_scenario __attribute__((weak)) = 0;   /* g_scenario */
volatile port_game_address port_level_globals __attribute__((weak)) = 0;    /* g_render_globals_definition */

#define PORT_LEVEL_SHADER 0x73686164u    /* shad */
#define PORT_LEVEL_PARTICLE 0x70727433u  /* prt3 */
#define PORT_LEVEL_TAG_BYTES 16
#define PORT_LEVEL_TABLES_BYTES 0x38
#define PORT_LEVEL_DETAIL_BYTES 10
#define PORT_LEVEL_LAYER_BYTES 2
#define PORT_LEVEL_PASS_BYTES 10
#define PORT_LEVEL_LAYOUT_BYTES 6
#define PORT_LEVEL_PLACE_BYTES 4
#define PORT_LEVEL_BITMAP_REFERENCE_BYTES 12
#define PORT_LEVEL_READ_BYTES 4
#define PORT_LEVEL_STATE_BYTES 5
#define PORT_LEVEL_SAMPLER_BYTES 0x18
#define PORT_LEVEL_IMPLEMENTATION_BYTES 0x132
#define PORT_LEVEL_PART_BYTES 4
#define PORT_LEVEL_BLOCK_BYTES 6
#define PORT_LEVEL_STEP_BYTES 32
#define PORT_LEVEL_PARTS 8               /* the most parts considered in one program */
#define PORT_LEVEL_MIP_COUNT_MASK 0xf0000u
#define PORT_LEVEL_ONE_MIP_LEVEL 0x10000u
#define PORT_LEVEL_ENTRIES 8192          /* the most different passes kept */
#define PORT_LEVEL_SLOTS 16384           /* the table they are found by */
#define PORT_LEVEL_FAR 4                 /* Ranks this high come last. Few observed draws reach this rank. */
#define PORT_LEVEL_FARTHEST 8            /* Discard ranks this high. No observed draw reaches this rank. */

/* one different pass: what its shape is made of */
struct port_level_entry
{
	DWORD record, tables;                /* the implementation's record, and the pass's tables (addresses) */
	DWORD format[PORT_TEXTURE_STAGES], size[PORT_TEXTURE_STAGES];   /* the texture headers; 0 no texture */
	unsigned char parts[PORT_LEVEL_PARTS];   /* the block selected for each program part */
	unsigned char layer, surfaces;       /* the layer drawn in, and the stages marked as surfaces, a bit each */
	unsigned char small;                 /* its textures of few levels taken with one (port_level_bitmap) */
	unsigned char rank;                  /* how far from the likeliest way (0) */
	unsigned char first_implementation;  /* the first of the pass's implementations that comes to it */
	unsigned char disables_depth_test;
	unsigned uses, order;                /* the passes that come to it, and the first one's place */
};

/* Rank and the fields after it describe uses of the pass and do not identify it. */
#define PORT_LEVEL_KEY_BYTES offsetof(struct port_level_entry, rank)

static struct port_level_entry *port_level_entries;
static unsigned short *port_level_slots;
static unsigned port_level_count;
static struct port_level_counts port_level_told;

/* ---- the walk ---- */

static unsigned port_level_hash(struct port_level_entry const *e)
{
	uint32_t const hash = port_hash32(PORT_HASH32, e, PORT_LEVEL_KEY_BYTES);
	return hash ^ hash >> 15;
}

/* Adds a pass to port_level_entries. If a pass with the same key is there already, adds a use to it
   and lowers its rank and first implementation to this one's where these are smaller. When the
   table is full, a new pass is left out and counted in OVER. */
static void port_level_keep(struct port_level_entry const *e)
{
	unsigned slot = port_level_hash(e) % PORT_LEVEL_SLOTS;
	struct port_level_entry *had;
	while (port_level_slots[slot])
	{
		had = &port_level_entries[port_level_slots[slot] - 1];
		if (!memcmp(had, e, PORT_LEVEL_KEY_BYTES))
		{
			had->uses++;
			if (e->rank < had->rank)
				had->rank = e->rank;
			if (e->first_implementation < had->first_implementation)
				had->first_implementation = e->first_implementation;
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
	int first_implementation, layer;           /* which of the pass's implementations it is; the layer drawn in */
	unsigned const *material_switches;         /* the material's values of shader switches 4 and 5 */
};

/* Read a state number and its unaligned four-byte value. Return 0 for a missing entry. */
static inline __attribute__((always_inline)) int port_level_read_state(unsigned char const *tables, DWORD index,
	DWORD *state, DWORD *value)
{
	unsigned char const *entry = port_level_entry_of(port_level_table_of(tables + 0x10), index, PORT_LEVEL_STATE_BYTES);
	if (!entry)
		return 0;
	*state = entry[0];
	*value = port_level_dword(entry + 1);
	return 1;
}

/* whether the record sets the depth test off (1) or not; -1 where its tables do not hold */
static int port_level_depth_off(unsigned char const *t, unsigned char const *record)
{
	struct port_level_range const range = port_level_range_of(record + 2);
	int disables_depth_test = 0;
	DWORD i;
	for (i = 0; i < range.count; i++)
	{
		DWORD state, value;
		if (!port_level_read_state(t, range.first + i, &state, &value))
			return -1;
		if (state == D3DRS_ZENABLE)
			disables_depth_test = !value;
	}
	return disables_depth_test;
}

/* Sets the stage's texture format and size in e from the material's
   bitmap. Tries the default bitmap from the render globals if the
   material supplies no usable bitmap for a matching place.
   Returns a mask of additional texture variants to try. */
static unsigned port_level_stage_place(struct port_level_use const *use, unsigned char name, DWORD stage, int way,
	struct port_level_entry *e)
{
	unsigned more = 0;
	DWORD k;
	for (k = 0; k < use->places.count; k++)
	{
		unsigned char const *place = port_level_entry_of(use->layout, use->places.first + k, PORT_LEVEL_PLACE_BYTES);
		unsigned char const *bitmap;
		DWORD other;
		int found;
		if (!place || place[0] != name)
			continue;
		bitmap = port_level_entry_of(use->bitmaps, place[3], PORT_LEVEL_BITMAP_REFERENCE_BYTES);
		found = bitmap ? port_level_bitmap(port_level_dword(bitmap), port_level_dword(bitmap + 4), &e->format[stage],
			&e->size[stage]) : 0;
		if (!found)
		{
			port_level_global(0x64, 0, &e->format[stage], &e->size[stage]);
			continue;
		}
		if (found == 2 && way == PORT_LEVEL_SMALL)
		{
			e->format[stage] = (e->format[stage] & ~PORT_LEVEL_MIP_COUNT_MASK) | PORT_LEVEL_ONE_MIP_LEVEL;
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

/* Fills in the texture formats, sizes and surface mask in e for the
   requested variant. Returns a mask of suggested variants, with
   one PORT_LEVEL_BIT per variant, or -1 if a stage entry is missing. */
static int port_level_stages(struct port_level_use const *use, unsigned char const *t, unsigned char const *record, int way,
	struct port_level_entry *e)
{
	struct port_level_range const range = port_level_range_of(record);
	unsigned more = 0;
	DWORD i;
	for (i = 0; i < range.count; i++)
	{
		unsigned char const *b = port_level_entry_of(port_level_table_of(t + 8), range.first + i, PORT_LEVEL_READ_BYTES);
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
			if (b[1] == PORT_LEVEL_INTERFACE_PICTURE)
				more |= PORT_LEVEL_BIT(PORT_LEVEL_PICTURE_WORDS) | PORT_LEVEL_BIT(PORT_LEVEL_PICTURE_SWIZZLED) |
					PORT_LEVEL_BIT(PORT_LEVEL_SMALL);
			if (b[1] == PORT_LEVEL_SHADOW_DEPTH)
				more |= PORT_LEVEL_BIT(PORT_LEVEL_TARGET);
		}
	}
	return (int)more;
}

/* Returns the range of the parts that the record's pixel program is built from (port_level_program).
   If the range is empty, the record holds a whole program instead. */
static struct port_level_range port_level_read_parts(unsigned char const *record)
{
	return port_level_range_of(record + 0xf6);
}

/* Return the program part and fill in its block range, or return NULL for a missing part. */
static inline __attribute__((always_inline)) unsigned char const *port_level_read_part(unsigned char const *tables,
	DWORD index, struct port_level_range *blocks)
{
	unsigned char const *part = port_level_entry_of(port_level_table_of(tables + 0x20), index, PORT_LEVEL_PART_BYTES);
	if (part)
		*blocks = port_level_range_of(part + 2);
	return part;
}

/* Keeps the pass for up to 64 combinations of blocks from the first
   eight program parts. Each block contains combiner stages. A switch
   selects a block for each part (shader_external_index_get).
   The material sets switches 4 and 5. A switch number of 0xffff or
   an empty block range leaves the choice at 0. For other switches,
   the search starts at block 0 and varies the first part fastest.
   Each part for which the search chooses a block above 0 adds 2 to
   the rank. Keeps nothing if a part is missing or the material
   selects a block outside the part's nonempty range. */
static void port_level_keep_parts(struct port_level_use const *use, unsigned char const *t, struct port_level_range range,
	int rank, struct port_level_entry *e)
{
	DWORD const parts = range.count < PORT_LEVEL_PARTS ? range.count : PORT_LEVEL_PARTS;
	/* For part i, try ways[i] blocks or use choice[i] when ways[i] is zero. */
	DWORD ways[PORT_LEVEL_PARTS], choice[PORT_LEVEL_PARTS], i, k;
	for (i = 0; i < parts; i++)
	{
		struct port_level_range blocks;
		unsigned char const *part = port_level_read_part(t, range.first + i, &blocks);
		unsigned source;
		if (!part)
			return;
		source = port_word16(part);
		ways[i] = choice[i] = 0;
		if (source == 0xffff || !blocks.count)
			continue;
		if (source != 4 && source != 5)
		{
			ways[i] = blocks.count;
			continue;
		}
		choice[i] = use->material_switches[source - 4];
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

/* Keeps a pass implementation with the texture variant selected by way.
   Only the call for PORT_LEVEL_LIKELIEST calls itself to try alternatives.
   It tries each variant separately. Rank measures how far this choice
   is from the most likely one. */
static void port_level_implementation(struct port_level_use const *use, int rank, int way)
{
	unsigned char const *t = port_level_at(use->tables, PORT_LEVEL_TABLES_BYTES),
		*record = port_level_at(use->record, PORT_LEVEL_IMPLEMENTATION_BYTES);
	struct port_level_entry e;
	struct port_level_range parts;
	int more, disables_depth_test, other;
	if (!t || !record)
		return;
	memset(&e, 0, sizeof(e));
	e.record = use->record;
	e.tables = use->tables;
	e.layer = (unsigned char)use->layer;
	e.rank = (unsigned char)rank;
	e.first_implementation = (unsigned char)(use->first_implementation < 255 ? use->first_implementation : 255);
	disables_depth_test = port_level_depth_off(t, record);
	more = disables_depth_test < 0 ? -1 : port_level_stages(use, t, record, way, &e);
	if (more < 0)
		return;
	e.disables_depth_test = (unsigned char)disables_depth_test;
	/* a letter is drawn with a material whose one bitmap is the game's own
	   picture of the letters it has made so far: linear words of four bits a
	   channel, its sides powers of two */
	if (e.disables_depth_test && e.format[0] && !e.format[1] && !e.format[2] && !e.format[3] && !e.surfaces)
	{
		if (way == PORT_LEVEL_LETTER)
			port_level_header_linear(PORT_DEVICE_ARGB4444_LINEAR, 1, &e.format[0], &e.size[0]);
		else
			more |= PORT_LEVEL_BIT(PORT_LEVEL_LETTER);
	}
	for (other = PORT_LEVEL_LIKELIEST + 1; other <= PORT_LEVEL_LETTER && way == PORT_LEVEL_LIKELIEST; other++)
		if (more & PORT_LEVEL_BIT(other))
			port_level_implementation(use, rank + (other != PORT_LEVEL_TARGET ? 1 : PORT_LEVEL_FAR), other);
	parts = port_level_read_parts(record);
	if (parts.count)
		port_level_keep_parts(use, t, parts, rank, &e);
	else
		port_level_keep(&e);
}

/* Try each implementation of a material pass that has both a layout and a record. */
static void port_level_material_pass(struct port_level_use *use, unsigned char const *template_tables,
	unsigned char const *pass, int rank)
{
	struct port_level_range const layouts = port_level_range_of(pass + 8);
	struct port_level_table records;
	unsigned char const *pass_tag, *tables;
	DWORD data, i;
	if (!port_level_tag(port_level_dword(pass + 4), &data) || !(pass_tag = port_level_at(data, 0x24)))
		return;
	use->tables = port_level_dword(pass_tag + 0x20);
	tables = port_level_at(use->tables, PORT_LEVEL_TABLES_BYTES);
	if (!tables)
		return;
	records = port_level_table_of(tables);
	for (i = 0; i < layouts.count && i < records.count; i++)
	{
		unsigned char const *layout = port_level_entry_of(port_level_table_of(template_tables + 0x18), layouts.first + i,
			PORT_LEVEL_LAYOUT_BYTES);
		use->record = records.at + i * PORT_LEVEL_IMPLEMENTATION_BYTES;
		if (!layout || !port_level_at(use->record, PORT_LEVEL_IMPLEMENTATION_BYTES))
			break;
		port_level_told.passes++;
		use->places = port_level_range_of(layout);
		use->first_implementation = (int)i;
		port_level_implementation(use, rank, PORT_LEVEL_LIKELIEST);
	}
}

/* Collects the passes a material can draw with. Walks up to 16 levels
   of detail in its template and every layer in each range. It tries
   each implementation of each pass without checking the layer mask. */
static void port_level_material(DWORD parameters, unsigned const material_switches[2])
{
	unsigned char const *material = port_level_at(parameters, 0x40), *template_tag, *template_tables;
	struct port_level_use use;
	DWORD data, lod, layer, pass;
	if (!material || !port_level_tag(port_level_dword(material), &data))
		return;
	template_tag = port_level_at(data, 0x60);
	if (!template_tag)
		return;
	template_tables = port_level_at(port_level_dword(template_tag + 0x5c), 0x28);
	if (!template_tables)
		return;
	port_level_told.materials++;
	use.bitmaps = port_level_table_of(material + 4);
	use.layout = port_level_table_of(template_tables + 0x20);
	use.material_switches = material_switches;
	for (lod = 0; lod < port_level_dword(template_tables) && lod < 16; lod++)
	{
		unsigned char const *detail = port_level_entry_of(port_level_table_of(template_tables), lod,
			PORT_LEVEL_DETAIL_BYTES);
		struct port_level_range layers;
		if (!detail)
			return;
		layers = port_level_range_of(detail);
		for (layer = 0; layer < layers.count; layer++)
		{
			unsigned char const *layer_entry = port_level_entry_of(port_level_table_of(template_tables + 8),
				layers.first + layer, PORT_LEVEL_LAYER_BYTES);
			struct port_level_range passes;
			if (!layer_entry)
				return;
			passes = port_level_range_of(layer_entry);
			use.layer = (int)layer;
			for (pass = 0; pass < passes.count; pass++)
			{
				unsigned char const *pass_entry = port_level_entry_of(port_level_table_of(template_tables + 0x10),
					passes.first + pass, PORT_LEVEL_PASS_BYTES);
				if (!pass_entry)
					return;
				port_level_material_pass(&use, template_tables, pass_entry, lod != 0);
			}
		}
	}
}

/* ---- the states of a pass ---- */

/* PSCombinerCount flags read by port_combine in graphics_pixel_colors.c. */
enum
{
	PORT_LEVEL_MUX_MSB = 0x100,
	PORT_LEVEL_C0_PER_STAGE = 0x1000,
	PORT_LEVEL_C1_PER_STAGE = 0x10000
};

/* Invert the constant zero in input G for an opaque pixel. */
enum { PORT_FINAL_ALPHA_ONE = 0x20 << PORT_FINAL_G_SHIFT };

/* Builds the pixel program in program for shape selection from the record's
   texture settings and the selected parts. Unlike shader_state_build_combiners,
   it uses at most eight parts and leaves ordinary stage constants at zero.
   Returns 1 on success. Returns 0 if a required table entry is missing
   or the parts need more than eight ordinary combiner stages. */
static int port_level_program(unsigned char const *t, unsigned char const *record, struct port_level_range range,
	unsigned char const parts[PORT_LEVEL_PARTS], D3DPIXELSHADERDEF *program)
{
	DWORD output = 0, i, j;
	int final = 0;
	memset(program, 0, sizeof(*program));
	program->PSTextureModes = port_level_dword(record + 0xde);
	program->PSDotMapping = port_level_dword(record + 0xe2);
	program->PSInputTexture = port_level_dword(record + 0xe6);
	for (i = 0; i < range.count && i < PORT_LEVEL_PARTS; i++)
	{
		struct port_level_range blocks;
		unsigned char const *part = port_level_read_part(t, range.first + i, &blocks);
		unsigned char const *block;
		struct port_level_range steps;
		if (!part)
			return 0;
		block = port_level_entry_of(port_level_table_of(t + 0x28), blocks.first + parts[i],
			PORT_LEVEL_BLOCK_BYTES);
		if (!block)
			return 0;
		steps = port_level_range_of(block + 4);
		for (j = 0; j < steps.count; j++)
		{
			unsigned char const *v = port_level_entry_of(port_level_table_of(t + 0x30), steps.first + j,
				PORT_LEVEL_STEP_BYTES);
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
		/* With A, B and C zero, input D supplies RGB. */
		program->PSFinalCombinerInputsABCD = PORT_REG_R0;
		program->PSFinalCombinerInputsEFG = PORT_FINAL_ALPHA_ONE;
	}
	program->PSCombinerCount = (output ? output : 1) | PORT_LEVEL_MUX_MSB | PORT_LEVEL_C0_PER_STAGE |
		PORT_LEVEL_C1_PER_STAGE;
	return 1;
}

/* Sets the device state for a pass. Starts with common settings,
   including defaults from shader_pass_set, then applies the pass's own.
   Returns 1 on success. Returns 0 if a required entry is missing or
   the pixel program cannot be built. Some states may already be set. */
static int port_level_states(struct port_level_entry const *e, struct D3DBaseTexture *headers)
{
	unsigned char const *t = port_level_at(e->tables, PORT_LEVEL_TABLES_BYTES),
		*record = port_level_at(e->record, PORT_LEVEL_IMPLEMENTATION_BYTES), *b;
	struct port_level_range range;
	DWORD i, stage;
	if (!t || !record)
		return 0;
	D3D__RenderState[D3DRS_ZENABLE] = D3DZB_USEW;
	D3D__RenderState[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
	D3D__RenderState[D3DRS_ZWRITEENABLE] = 1;
	D3D__RenderState[D3DRS_ALPHATESTENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHABLENDENABLE] = 0;
	D3D__RenderState[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = PORT_WRITE_RGBA;
	D3D__RenderState[D3DRS_FOGENABLE] = 1;
	D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = 0;
	D3D__RenderState[D3DRS_STENCILENABLE] = 0;
	/* the light's depths are compared so (shadow_compare_states_begin) */
	D3D__RenderState[D3DRS_SHADOWFUNC] = D3DCMP_GREATER;
	range = port_level_range_of(record + 2);
	for (i = 0; i < range.count; i++)
	{
		DWORD state, value;
		if (!port_level_read_state(t, range.first + i, &state, &value))
			return 0;
		D3D__RenderState[state % PORT_RENDER_STATE_COUNT] = value;
	}
	range = port_level_range_of(record + 4);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		DWORD *s = D3D__TextureState[stage];
		s[D3DTSS_ALPHAKILL] = 0;
		if (stage < range.count)
		{
			if (!(b = port_level_entry_of(port_level_table_of(t + 0x18), range.first + stage, PORT_LEVEL_SAMPLER_BYTES)))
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
		port_level_bind_texture(headers, stage, e->format[stage], e->size[stage]);
	}
	range = port_level_read_parts(record);
	if (!range.count)
		memcpy(&port_graphics.pixel_shader_program, record + 6, sizeof(port_graphics.pixel_shader_program));
	else if (!port_level_program(t, record, range, e->parts, &port_graphics.pixel_shader_program))
		return 0;
	port_graphics.has_pixel_shader_program = 1;
	return 1;
}

/* Layer indices in the material template follow e_render_mode in render_modes.h. */
enum
{
	PORT_LAYER_OFFSCREEN = 1,
	PORT_LAYER_AFTER_LIGHTS = 2,
	PORT_LAYER_LIGHTMAP = 3,
	PORT_LAYER_LAST_BEFORE_LIGHTS = 7,
	PORT_LAYER_BEFORE_LIGHTS = 8,
	PORT_LAYER_SHADOW_CASTERS = 10,
	PORT_LAYER_SHADOW_RECEIVERS = 11,
	PORT_LAYER_LIGHT_COLOR = 12,
	PORT_LAYER_TRANSPARENT = 15,
	PORT_LAYER_FOG = 16,
	PORT_LAYER_BLOOM_MASK = 17
};

/* what a layer's draws have beside their passes' states: the stencil on
   (pixels that pass the depth test marked, render_state_set_stencil_mode's modes 1 and 2), the stipple, and a
   target that has no depth buffer */
struct port_level_way
{
	unsigned char stencil, stipple, no_depth_buffer, rank;
};

static int port_level_ways(int layer, struct port_level_way out[4])
{
	/* (the stencil is off for the player's own weapon and for what is seen through, visible_entry_begin_draw, and
	   those fade too) */
	static struct port_level_way const solid[4] = {{1, 0, 0, 0}, {0, 0, 0, 1}, {1, 1, 0, 2}, {0, 1, 0, PORT_LEVEL_FAR}};
	static struct port_level_way const clear[4] = {{0, 0, 0, 0}, {1, 0, 0, 1}, {0, 0, 1, 2}, {0, 1, 0, PORT_LEVEL_FAR}};
	static struct port_level_way const casters[2] = {{0, 0, 0, 0}, {0, 0, 1, 2}};
	if (layer == PORT_LAYER_OFFSCREEN || layer == PORT_LAYER_LIGHTMAP)
	{
		memcpy(out, solid, sizeof(solid));
		return 4;
	}
	if (layer == PORT_LAYER_SHADOW_CASTERS)
	{
		memcpy(out, casters, sizeof(casters));
		return 2;
	}
	/* A fading object can reuse the current stipple pattern. The render
	   mode controls whether the pattern takes effect. */
	memcpy(out, clear, sizeof(clear));
	if (layer == PORT_LAYER_TRANSPARENT)
		return 4;
	out[1] = clear[3];
	return 2;
}

/* Estimates how many out of 100 passes like this one the game draws.
   The estimates come from runs on four maps. Only about one in ten
   shapes gets drawn. When the processor draws, the default limit is 120 shapes.
   Some previously drawn shapes fall outside the limit. Returning menus can
   have a shorter list (vulkan/level_shapes.h).

   The best clues are the layer and the states it adds to the pass.
   On the light map layer (3), the first implementation draws the ground
   and walls. The third draws objects. The second and fourth see little use.
   On the offscreen layer (1), a stencil pass with depth testing off gets a score of 0.

   The entry's rank also matters. A higher rank can mean less detail,
   another bitmap variant or a program part the material does not select.
   The number of times the walk finds the same pass tells us little.
   port_level_turns uses it only to break ties. */
static unsigned port_level_chance(struct port_level_entry const *e, struct port_level_way const *way)
{
	int const usual = !way->stencil && !way->stipple && !way->no_depth_buffer;
	int const nonzero_rank = e->rank != 0;
	switch (e->layer)
	{
	case PORT_LAYER_OFFSCREEN:
		if (way->stipple)
			return 0;
		if (way->stencil)
			return e->disables_depth_test ? 0 : nonzero_rank ? 10 : 31;
		return nonzero_rank ? 10 : e->disables_depth_test ? 24 : 19;
	case PORT_LAYER_LIGHTMAP:
		if (!way->stencil)
			return way->stipple ? 0 : nonzero_rank ? 1 : 5;
		if (way->stipple)
			return nonzero_rank ? 3 : 4;
		if (nonzero_rank)
			return e->first_implementation == 2 ? 16 : 6;
		return e->first_implementation == 0 ? 41 : e->first_implementation == 2 ? 28 : 10;
	case PORT_LAYER_TRANSPARENT:
		return way->no_depth_buffer ? 1 : way->stencil ? 9 : nonzero_rank ? 5 : 20;
	case PORT_LAYER_AFTER_LIGHTS: case PORT_LAYER_LAST_BEFORE_LIGHTS: case PORT_LAYER_BEFORE_LIGHTS:
		return nonzero_rank ? 10 : 35;
	case PORT_LAYER_SHADOW_CASTERS:
		return way->no_depth_buffer ? 30 : 12;
	case PORT_LAYER_SHADOW_RECEIVERS: case PORT_LAYER_FOG: case PORT_LAYER_BLOOM_MASK:
		return nonzero_rank ? 5 : 13;
	case PORT_LAYER_LIGHT_COLOR:
		return nonzero_rank ? 1 : 3;
	default:
		/* (never drawn in those runs, but few enough to say little) */
		return usual && !nonzero_rank ? 4 : 2;
	}
}

/* A turn is one pass in one of the states its layer can have. ENTRY is the pass's index in
   port_level_entries. USES and ORDER are copied from there. */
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
	   whatever its layer: a backend that stops early may have none) */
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

void port_device_save(struct port_device_saved *saved)
{
	memcpy(saved->render, D3D__RenderState, sizeof(saved->render));
	memcpy(saved->stages, D3D__TextureState, sizeof(saved->stages));
	memcpy(saved->textures, port_graphics.textures, sizeof(saved->textures));
	saved->program = port_graphics.pixel_shader_program;
	saved->has_program = port_graphics.has_pixel_shader_program;
}

void port_device_restore(struct port_device_saved const *saved)
{
	memcpy(D3D__RenderState, saved->render, sizeof(saved->render));
	memcpy(D3D__TextureState, saved->stages, sizeof(saved->stages));
	memcpy(port_graphics.textures, saved->textures, sizeof(saved->textures));
	port_graphics.pixel_shader_program = saved->program;
	port_graphics.has_pixel_shader_program = saved->has_program;
}

/* Copies the device's current pixel program and texture pointers
   for own_test.cpp. */
void port_level_state_of(D3DPIXELSHADERDEF *program, struct D3DBaseTexture *textures[PORT_TEXTURE_STAGES])
{
	*program = port_graphics.pixel_shader_program;
	memcpy(textures, port_graphics.textures, sizeof(port_graphics.textures));
}

/* Returns 1 if the loaded level is the menus', and 0 if it is another
   one or none is loaded. The word at 0x10 of the scenario gives the
   level's kind: 0 the campaign's, 2 the menus' (the game's own reads:
   src/maps/loading.cpp's scenario->type, src/menus_and_screens/online_y_menu_lists.cpp) */
int port_level_menus(void)
{
	unsigned char const *kind = port_level_at((DWORD)(uintptr_t)port_level_scenario + 0x10, 2);
	return kind && port_word16(kind) == 2;
}

int port_level_arrived(void)
{
	static port_game_address had[3];
	port_game_address now[3];
	now[0] = port_level_tags;
	now[1] = port_level_structure;
	now[2] = port_level_scenario;
	/* A section change alone can clear the structure pointer. */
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
		unsigned char const *entry = port_level_at((DWORD)(uintptr_t)port_level_tags + i * PORT_LEVEL_TAG_BYTES,
			PORT_LEVEL_TAG_BYTES), *at;
		DWORD group, handle, data;
		unsigned material_switches[2] = {0, 0};
		if (!entry)
			break;
		group = port_level_dword(entry);
		handle = port_level_dword(entry + 4);
		data = port_level_dword(entry + 8);
		if (handle == PORT_LEVEL_NONE)
			continue;
		if ((handle & 0xffff) != i)
			break;                       /* treat a mismatched index as the table's end */
		if (group == PORT_LEVEL_SHADER && (at = port_level_at(data, 0x4c)))
		{
			/* a material, and its values of shader switches 4 and 5 (shader_pass_set) */
			material_switches[0] = port_word16(at + 0x3e);
			material_switches[1] = port_word16(at + 0x40);
			port_level_material(port_level_dword(at + 0x24), material_switches);
		}
		else if (group == PORT_LEVEL_PARTICLE && (at = port_level_at(data, 0x94)))
		{
			/* particle_render_sprite_pass uses the first shader in s_particle_tag_view. */
			if ((int32_t)port_level_dword(at + 0x8c) > 0)
				port_level_material(port_level_dword(at + 0x90), material_switches);
		}
		else if (group == PORT_LEVEL_TRAIL)
			port_level_trail_keep(data);
	}
}

/* Fill turns with pairs of material passes and layer states, far ranks
   last, likeliest first in each group. Allow four pairs per pass.
   Return the number of pairs kept after dropping ranks at or above
   PORT_LEVEL_FARTHEST. Trails are separate. */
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

/* Changes the states that port_level_states has set to those of this layer and way: the shadow casters' depth
   test and offset, a target without a depth buffer, and the stencil. The stipple is no state here.
   port_level_tell passes it on in port_level_pass. */
static void port_level_way_states(int layer, struct port_level_way const *way)
{
	if (layer == PORT_LAYER_SHADOW_CASTERS)
	{
		/* the light passes' casters: the depth test on z with the
		   depth offset (shadow_map_states_begin) */
		D3D__RenderState[D3DRS_ZENABLE] = 1;
		D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = 1;
	}
	if (way->no_depth_buffer)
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
		D3D__RenderState[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
		D3D__RenderState[D3DRS_STENCILMASK] = 255;
		D3D__RenderState[D3DRS_STENCILWRITEMASK] = 255;
	}
}

/* Tell PASS the trails first, then the turns whose states we can set,
   until it wants no more. */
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

/* Calls pass for trails first, then for material turns in the order
   port_level_turns gives, skipping failed setups. Each turn pairs a
   pass with one combination of layer states. port_level_pass carries
   the stipple flag separately.
   Calls stop when pass returns 0. The original device state is restored.
   Returns the number of material turns prepared, excluding trails,
   even if pass stops early. */
int port_level_passes(int (*pass)(struct port_level_pass const *, void *), void *context)
{
	struct port_device_saved *saved = malloc(sizeof(*saved));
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
		port_device_save(saved);
		port_level_tell(turns, count, pass, context);
		port_device_restore(saved);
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
