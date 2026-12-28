/* port/graphics/levels_test.h: builds and draws the test levels for levels_test.cpp and room_test.cpp.
   Start with build. It writes the game's tag tables, which map level resources to their data in device memory.
   level_there sets the game's pointers to those tables or clears them while a level loads.
   frame draws the materials and returns a hash of the picture.

   Follow one material through build_material and material_draw. Both use the same rules for
   its program, render states and textures. The backend reads the tables to prepare for the draws.

   Only one file in each program may include this header. It defines the game's pointers to
   loaded tags in place of the weak definitions in graphics_level.c. */
#ifndef PORT_GRAPHICS_LEVELS_TEST_H
#define PORT_GRAPHICS_LEVELS_TEST_H

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480
};

struct s_tag_instance;
struct s_lightmap_tag_view;
struct s_structure_bsp_tag;
struct s_loaded_scenario;
s_tag_instance *g_tag_instances;                   /* the table of loaded tags */
s_lightmap_tag_view *g_level_baked_lighting;          /* the level's light map */
s_structure_bsp_tag *g_loaded_level_section;                  /* the level's structure */
s_loaded_scenario *g_scenario;         /* the level itself */
unsigned char *g_render_globals_definition;                    /* the globals' bitmaps */

typedef struct port_vulkan_level_counts level_counts;

static void *g_device;
static D3DSurface *back, *depth;
/* the materials' three bitmaps as the game has them in memory: one with a
   level alone; one with six; and the small one the game draws the second
   with until all of it has been read from the disk */
static D3DTexture *pictures[3];
static DWORD g_pixels[WIDTH * HEIGHT];

static int start(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_device);
	if (!g_device)
	{
		printf("FAIL no device\n");
		return 0;
	}
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	for (int i = 0; i < 3; i++)
	{
		int const side = i == 2 ? 8 : 32, levels = i == 1 ? 6 : 1;
		pictures[i] = D3DDevice_CreateTexture2(side, side, 1, levels, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		for (int level = 0; level < levels; level++)
		{
			D3DLOCKED_RECT r;
			int const texels = (side >> level) * (side >> level);
			D3DTexture_LockRect(pictures[i], level, &r, NULL, 0);
			for (int k = 0; k < texels; k++)
				((DWORD *)r.pBits)[k] = i ? 0xff000000 | (DWORD)(k * 40503 + level * 0x283c50 + i * 0x101010) % 0xffffff : 0xff806040;
			D3DTexture_UnlockRect(pictures[i], level);
		}
	}
	return 1;
}

/* ---- a level's materials ---- */

enum { MATERIALS = 24, TEXTURE_SLOT = 7 };

/* Pixel program registers and input mappings as read by graphics_pixel_colour.c. */
enum
{
	CONSTANT1_REGISTER = 2, RESULT_REGISTER = 12,
	MAPPING_SHIFT = 5, INVERT_INPUT = 1 << MAPPING_SHIFT, INPUT_ONE = INVERT_INPUT,  /* inverted zero */
	SUM_TO_RESULT = RESULT_REGISTER << 8, DOUBLE_OUTPUT = 1 << 16
};

/* Pack the four inputs to A * B + C * D in order from the high byte. */
static inline __attribute__((always_inline)) DWORD combiner_inputs(DWORD a, DWORD b, DWORD c, DWORD d)
{
	return a << 24 | b << 16 | c << 8 | d;
}

/* Write the RGB inputs, RGB outputs, alpha inputs and alpha outputs of one
   combiner step, in that order. The level and material numbers determine
   how the first step maps its inputs, so the programs differ. */
static void material_step(int level, int m, int step, DWORD out[4])
{
	int const which = level * MATERIALS + m;
	out[1] = out[3] = SUM_TO_RESULT;
	if (step == 0)
	{
		/* Multiply mapped colour by mapped texture, then add the colour with its own mapping.
		   Each group of three bits selects one mapping. Odd materials double the RGB sum. */
		DWORD const a = VERTEX_COLOR_REGISTER | (DWORD)(which & 7) << MAPPING_SHIFT;
		DWORD const b = FIRST_TEXTURE_REGISTER | (DWORD)(which >> 3 & 7) << MAPPING_SHIFT;
		DWORD const c = VERTEX_COLOR_REGISTER | (DWORD)(which >> 6 & 7) << MAPPING_SHIFT;
		out[0] = combiner_inputs(a, b, c, INPUT_ONE);
		if (m & 1)
			out[1] |= DOUBLE_OUTPUT;
		out[2] = combiner_inputs(ALPHA_INPUT | VERTEX_COLOR_REGISTER, ALPHA_INPUT | FIRST_TEXTURE_REGISTER, 0, 0);
		return;
	}
	/* Add the vertex colour or texture times constant C1, keeping the previous alpha. */
	DWORD const source = step == 1 ? VERTEX_COLOR_REGISTER : FIRST_TEXTURE_REGISTER;
	out[0] = combiner_inputs(RESULT_REGISTER, INPUT_ONE, source, CONSTANT1_REGISTER);
	out[2] = combiner_inputs(ALPHA_INPUT | RESULT_REGISTER, ALPHA_INPUT | INPUT_ONE, 0, 0);
}

/* a material's bitmap, and how its stage reads it: the filters (the
   smaller one's, the larger one's, the one between levels), the address
   mode, and the most reads along a slant for the anisotropic filter */
enum { ANISOTROPIC_FILTER = 3 };
struct stage_kind { int bitmap; DWORD smaller, larger, between, address, most; };
static stage_kind const kinds[4] = {
	{ 0, D3DTEXF_POINT, D3DTEXF_POINT, D3DTEXF_NONE, D3DTADDRESS_CLAMP, 0 },
	{ 1, D3DTEXF_POINT, D3DTEXF_POINT, D3DTEXF_NONE, D3DTADDRESS_WRAP, 0 },
	{ 1, ANISOTROPIC_FILTER, D3DTEXF_LINEAR, D3DTEXF_LINEAR, D3DTADDRESS_WRAP, 4 },
	{ 1, D3DTEXF_LINEAR, D3DTEXF_POINT, D3DTEXF_POINT, D3DTADDRESS_WRAP, 0 }
};

/* Returns true for the last four materials, whose programs have two parts
   of one step each. The material selects the first part's block. The second
   part has two possible blocks, so the backend tries both. */
static bool of_parts(int m) { return m >= MATERIALS - 4; }

static void material_program(int level, int m, int way, D3DPIXELSHADERDEF *p)
{
	enum { MUX_ALPHA_MSB = 0x100, PER_STAGE_C0 = 0x1000, PER_STAGE_C1 = 0x10000 };
	int const steps = of_parts(m) ? 2 : 1;
	memset(p, 0, sizeof(*p));
	p->PSTextureModes = 1;
	p->PSCombinerCount = MUX_ALPHA_MSB | PER_STAGE_C0 | PER_STAGE_C1 | steps;
	for (int i = 0; i < steps; i++)
	{
		DWORD v[4];
		material_step(level, m, i ? 1 + way : 0, v);
		p->PSRGBInputs[i] = v[0];
		p->PSRGBOutputs[i] = v[1];
		p->PSAlphaInputs[i] = v[2];
		p->PSAlphaOutputs[i] = v[3];
	}
	p->PSFinalCombinerInputsABCD = RESULT_REGISTER;
	/* (with no last part of its own a program from parts has an alpha of one) */
	p->PSFinalCombinerInputsEFG = (of_parts(m) ? INPUT_ONE : ALPHA_INPUT | RESULT_REGISTER) << 8;
}

/* the render states a pass has of its own, five bytes each in its table */
enum { MAX_MATERIAL_STATES = 5 };
struct own_state { DWORD state, value; };
static int material_states(int m, own_state out[MAX_MATERIAL_STATES])
{
	int n = 0;
	own_state const fog = { D3DRS_FOGENABLE, 0 };
	out[n++] = fog;
	if (m % 3 == 1)
	{
		own_state const blend[3] = {
			{ D3DRS_ALPHABLENDENABLE, 1 },
			{ D3DRS_SRCBLEND, D3DBLEND_SRCALPHA },
			{ D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA }
		};
		for (int i = 0; i < 3; i++)
			out[n++] = blend[i];
	}
	if (m % 3 == 2)
	{
		own_state const no_write = { D3DRS_ZWRITEENABLE, 0 };
		out[n++] = no_write;
	}
	return n;
}

static DWORD base;                          /* the level's tables */
static DWORD at;
static BYTE *place(DWORD address) { return (BYTE *)address; }
static void word_at(DWORD address, DWORD value) { memcpy(place(address), &value, 2); }
static void dword_at(DWORD address, DWORD value) { memcpy(place(address), &value, 4); }
static DWORD take(DWORD bytes)
{
	DWORD const here = at;
	at += (bytes + 15) & ~15u;
	return here;
}
/* a table: how many and where */
static void table_at(DWORD address, DWORD count, DWORD where)
{
	dword_at(address, count);
	dword_at(address + 4, where);
}

/* Pack a table range as port_level_range_of reads it. */
static DWORD range_of(DWORD first, DWORD count)
{
	enum { FIRST_INDEX_BITS = 9 };
	return first | count << FIRST_INDEX_BITS;
}

enum { TAG_ENTRY_BYTES = 16, TAGS_PER_MATERIAL = 3 };
static DWORD handle_of(DWORD i) { return 0xe1740000u | i; }
static void tag_at(DWORD tags, DWORD i, DWORD group, DWORD data)
{
	DWORD const entry = tags + i * TAG_ENTRY_BYTES;
	dword_at(entry, group);
	dword_at(entry + 4, handle_of(i));
	dword_at(entry + 8, data);
	dword_at(entry + 12, 0);
}

enum { TAG_BITMAP, TAG_LEVELS, TAG_MATERIALS };         /* (three tags a material after the two bitmaps) */
enum { ROOM = 256 * 1024 };

/* the two bitmaps: 32 by 32, eight bits a channel, the second with five smaller levels */
static void build_bitmaps(DWORD tags)
{
	enum
	{
		BITMAPS_TAG = 0x6269746d, BITMAP_TAG_BYTES = 0x4c, BITMAP_TABLE = 0x44,
		BITMAP_BYTES = 0x74, BITMAP_WIDTH = 4, BITMAP_HEIGHT = 6, BITMAP_DEPTH = 8,
		BITMAP_FORMAT = 0xc, BITMAP_EXTRA_LEVELS = 0x14, BITMAP_ALPHA_8_COLOR_8 = 11
	};
	for (int i = 0; i < 2; i++)
	{
		DWORD const bitmap = take(BITMAP_TAG_BYTES), one = take(BITMAP_BYTES);
		table_at(bitmap + BITMAP_TABLE, 1, one);
		word_at(one + BITMAP_WIDTH, 32);
		word_at(one + BITMAP_HEIGHT, 32);
		place(one + BITMAP_DEPTH)[0] = 1;
		word_at(one + BITMAP_FORMAT, BITMAP_ALPHA_8_COLOR_8);
		word_at(one + BITMAP_EXTRA_LEVELS, i * 5);
		tag_at(tags, TAG_BITMAP + i, BITMAPS_TAG, bitmap);
	}
}

/* Build the pass's program as two parts in its record and tables.
   Each part has two alternative blocks of one step each. The material
   selects one block of the first part. It leaves the second choice open,
   so the backend tries both blocks of the second part. */
static void build_parts(int level, int m, DWORD record, DWORD tables)
{
	enum { FIRST_MATERIAL_SWITCH = 4, EXTERNAL_SWITCH = 1 };
	enum { PART_BYTES = 4, BLOCK_BYTES = 6, STEP_BYTES = 32 };
	enum { TEXTURE_MODES = 0xde, PART_RANGE = 0xf6, PARTS_TABLE = 0x20, BLOCKS_TABLE = 0x28, STEPS_TABLE = 0x30 };
	DWORD const parts = take(2 * PART_BYTES), blocks = take(4 * BLOCK_BYTES), steps = take(4 * STEP_BYTES);
	dword_at(record + TEXTURE_MODES, 1);     /* the stages' modes */
	word_at(record + PART_RANGE, range_of(0, 2));
	table_at(tables + PARTS_TABLE, 2, parts);
	word_at(parts, FIRST_MATERIAL_SWITCH);
	word_at(parts + 2, range_of(0, 2));
	word_at(parts + PART_BYTES, EXTERNAL_SWITCH);
	word_at(parts + PART_BYTES + 2, range_of(2, 2));
	table_at(tables + BLOCKS_TABLE, 4, blocks);
	table_at(tables + STEPS_TABLE, 4, steps);
	for (int k = 0; k < 4; k++)
	{
		DWORD v[4];
		material_step(level, m, k < 2 ? 0 : k - 1, v);
		if (k < 2 && k != (m & 1))
			v[0] ^= INVERT_INPUT;
		for (int i = 0; i < 4; i++)
			dword_at(steps + k * STEP_BYTES + i * 4, v[i]);
		word_at(blocks + k * BLOCK_BYTES + 4, range_of(k, 1));
	}
}

/* Write the pass tag and its one implementation, with a single texture read and stage. */
static void build_pass(int level, int m, DWORD tags, DWORD index)
{
	enum
	{
		PASS_GROUP = 0x73706173, PASS_BYTES = 0x24, PASS_TABLES = 0x20, TABLES_BYTES = 0x38,
		READS_TABLE = 8, STATES_TABLE = 0x10, STAGES_TABLE = 0x18,
		IMPLEMENTATION_BYTES = 0x132, READ_BYTES = 4, STATE_BYTES = 5, STAGE_BYTES = 0x18,
		STATE_RANGE = 2, STAGE_RANGE = 4, PROGRAM_OFFSET = 6
	};
	DWORD const pass = take(PASS_BYTES), tables = take(TABLES_BYTES), record = take(IMPLEMENTATION_BYTES);
	DWORD const reads = take(READ_BYTES), states = take(MAX_MATERIAL_STATES * STATE_BYTES);
	DWORD const stages = take(STAGE_BYTES);
	own_state own[MAX_MATERIAL_STATES];
	int const count = material_states(m, own);
	stage_kind const &kind = kinds[m % 4];
	tag_at(tags, index, PASS_GROUP, pass);
	dword_at(pass + PASS_TABLES, tables);
	table_at(tables, 1, record);
	table_at(tables + READS_TABLE, 1, reads);
	place(reads)[0] = TEXTURE_SLOT;
	table_at(tables + STATES_TABLE, count, states);
	for (int i = 0; i < count; i++)
	{
		place(states + i * STATE_BYTES)[0] = (BYTE)own[i].state;
		dword_at(states + i * STATE_BYTES + 1, own[i].value);
	}
	table_at(tables + STAGES_TABLE, 1, stages);
	place(stages)[0] = (BYTE)(kind.smaller << 4);
	place(stages)[1] = (BYTE)(kind.larger | kind.between << 4);
	place(stages)[3] = (BYTE)kind.most;
	place(stages)[4] = place(stages)[5] = place(stages)[6] = (BYTE)kind.address;
	word_at(record, range_of(0, 1));
	word_at(record + STATE_RANGE, range_of(0, count));
	word_at(record + STAGE_RANGE, range_of(0, 1));
	if (of_parts(m))
		build_parts(level, m, record, tables);
	else
	{
		D3DPIXELSHADERDEF program;
		material_program(level, m, 0, &program);
		memcpy(place(record + PROGRAM_OFFSET), &program, sizeof(program));
	}
}

/* Material zero and every eighth material after it use the stencil, which puts the pass in layer 1. */
static inline __attribute__((always_inline)) bool material_uses_stencil(int m)
{
	return m % 8 == 0;
}

/* Write one level of detail with the pass in the last layer and one texture slot in its layout. */
static void build_template(int m, DWORD tags, DWORD index)
{
	enum
	{
		TEMPLATE_GROUP = 0x7374656d, TEMPLATE_BYTES = 0x60, TEMPLATE_TABLES = 0x5c, TABLES_BYTES = 0x28,
		LAYERS_TABLE = 8, PASSES_TABLE = 0x10, LAYOUTS_TABLE = 0x18, PLACES_TABLE = 0x20,
		LOD_BYTES = 10, LAYER_BYTES = 2, PASS_ENTRY_BYTES = 10, LAYOUT_BYTES = 6, PLACE_BYTES = 4,
		PASS_HANDLE = 4, LAYOUT_RANGE = 8
	};
	DWORD const material_template = take(TEMPLATE_BYTES), tables = take(TABLES_BYTES);
	DWORD const lods = take(LOD_BYTES), layers = take(2 * LAYER_BYTES), passes = take(PASS_ENTRY_BYTES);
	DWORD const layouts = take(LAYOUT_BYTES), places = take(PLACE_BYTES);
	DWORD const layer = material_uses_stencil(m) ? 1 : 0;
	tag_at(tags, index, TEMPLATE_GROUP, material_template);
	dword_at(material_template + TEMPLATE_TABLES, tables);
	table_at(tables, 1, lods);
	word_at(lods, range_of(0, layer + 1));
	table_at(tables + LAYERS_TABLE, 2, layers);
	word_at(layers + layer * LAYER_BYTES, range_of(0, 1));
	table_at(tables + PASSES_TABLE, 1, passes);
	dword_at(passes + PASS_HANDLE, handle_of(index + 1));
	word_at(passes + LAYOUT_RANGE, range_of(0, 1));
	table_at(tables + LAYOUTS_TABLE, 1, layouts);
	word_at(layouts, range_of(0, 1));
	table_at(tables + PLACES_TABLE, 1, places);
	place(places)[0] = TEXTURE_SLOT;
}

/* Write three consecutive tags for the material, its template and its pass. */
static void build_material(int level, int m, DWORD tags)
{
	enum
	{
		MATERIAL_GROUP = 0x73686164, MATERIAL_BYTES = 0x4c, PARAMETERS = 0x24,
		SECONDARY_COLOR_MODE = 0x3e, MATERIAL_SWITCH = 0x40,
		PARAMETER_BYTES = 0x40, BITMAPS_TABLE = 4, BITMAP_ENTRY_BYTES = 12
	};
	DWORD const mine = TAG_MATERIALS + TAGS_PER_MATERIAL * m;
	DWORD const material = take(MATERIAL_BYTES), parameters = take(PARAMETER_BYTES), bitmaps = take(BITMAP_ENTRY_BYTES);
	tag_at(tags, mine, MATERIAL_GROUP, material);
	dword_at(material + PARAMETERS, parameters);
	word_at(material + SECONDARY_COLOR_MODE, m & 1);
	word_at(material + MATERIAL_SWITCH, 0);
	dword_at(parameters, handle_of(mine + 1));
	table_at(parameters + BITMAPS_TABLE, 1, bitmaps);
	dword_at(bitmaps, handle_of(TAG_BITMAP + kinds[m % 4].bitmap));
	build_template(m, tags, mine + 1);
	build_pass(level, m, tags, mine + 2);
}

/* level LEVEL's tables replace the previous level's. Returns the tag table
   (past its end no entry has its own number) */
static DWORD build(int level)
{
	DWORD tags;
	memset(place(base), 0, ROOM);
	at = base;
	tags = take((TAG_MATERIALS + TAGS_PER_MATERIAL * MATERIALS + 1) * TAG_ENTRY_BYTES);
	build_bitmaps(tags);
	for (int m = 0; m < MATERIALS; m++)
		build_material(level, m, tags);
	return tags;
}

/* the game's pointers to a level, or none of them. Even with no level,
   write its kind in the word at base + ROOM + 32 */
static int level_kind;
static void level_there(DWORD tags)
{
	word_at(base + ROOM + 16 + 0x10, level_kind);
	g_tag_instances = (s_tag_instance *)tags;
	g_loaded_level_section = (s_structure_bsp_tag *)(tags ? base + ROOM : 0);
	g_scenario = (s_loaded_scenario *)(tags ? base + ROOM + 16 : 0);
}

/* ---- drawing ---- */

static void clear_all(DWORD color)
{
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, color, 1.0f, 0);
}

struct cell_corners { float x[4], y[4]; };

/* Return the four corners clockwise from the top left, leaving an eight-pixel gap between cells. */
static inline __attribute__((always_inline)) cell_corners corners_of_cell(int cell)
{
	float const x = (float)(cell % 8 * 80), y = (float)(cell / 8 * 120);
	return { { x, x + 72, x + 72, x }, { y, y, y + 112, y + 112 } };
}

/* Draw one material as a rectangle in its cell. Set the states common to all passes first,
   then the pass's own states. When small is set, use the small bitmap in place of the
   six-level bitmap to simulate loading the full bitmap from disk. */
static void material_draw(int level, int m, int way, int cell, int small)
{
	stage_kind const &kind = kinds[m % 4];
	D3DPIXELSHADERDEF program;
	own_state own[MAX_MATERIAL_STATES];
	int const count = material_states(m, own), stencil = material_uses_stencil(m);
	cell_corners const corners = corners_of_cell(cell);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, WRITE_ALL);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, stencil);
	if (stencil)
	{
		D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		D3DDevice_SetRenderState(D3DRS_STENCILREF, 1);
		D3DDevice_SetRenderState(D3DRS_STENCILMASK, 255);
		D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 255);
	}
	for (int i = 0; i < count; i++)
		D3DDevice_SetRenderState((D3DRENDERSTATETYPE)own[i].state, own[i].value);
	D3DDevice_SetTexture(0, pictures[kind.bitmap && small ? 2 : kind.bitmap]);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, kind.address);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, kind.address);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, kind.address);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, kind.larger);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, kind.smaller);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, kind.between);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, kind.most);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
	material_program(level, m, way, &program);
	D3DDevice_SetPixelShaderProgram(&program);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		/* (smaller across than down, so that levels come into it) */
		D3DDevice_SetVertexData4f(2, i == 1 || i == 2 ? 7.0f : 0.0f, i >= 2 ? 3.0f : 0.0f, 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(9, 0xffc08050);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (corners.x[i] - 320.0f) / 320.0f, (240.0f - corners.y[i]) / 240.0f, 0.5f, 1.0f);
	}
	D3DDevice_End();
}

static void level_draw(int level, int small)
{
	int cell = 0;
	for (int m = 0; m < MATERIALS; m++)
	{
		material_draw(level, m, 0, cell++, small);
		if (of_parts(m))
			material_draw(level, m, 1, cell++, small);
	}
}

/* Hash the RGB channels of the last picture read back, ignoring alpha. */
static DWORD hash_level_pixels(void)
{
	DWORD hash = 2166136261u;
	for (DWORD i = 0; i < WIDTH * HEIGHT; i++)
		hash = (hash ^ (g_pixels[i] & 0xffffff)) * 16777619u;
	return hash;
}

/* a frame of the level, and its picture's hash */
static DWORD frame(int level, int small)
{
	clear_all(0xff203040);
	level_draw(level, small);
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	D3DDevice_Swap(0);
	return hash_level_pixels();
}

#endif
